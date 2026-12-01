/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{

qreal srgbToLinear(qreal value)
{
    value = std::clamp(value, 0.0, 1.0);
    return value <= 0.04045 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
}

qreal luminance(const QColor &color)
{
    return 0.2126 * srgbToLinear(color.redF())
        + 0.7152 * srgbToLinear(color.greenF())
        + 0.0722 * srgbToLinear(color.blueF());
}

qreal contrast(const QColor &first, const QColor &second)
{
    const qreal firstLuminance = luminance(first);
    const qreal secondLuminance = luminance(second);
    return (std::max(firstLuminance, secondLuminance) + 0.05)
        / (std::min(firstLuminance, secondLuminance) + 0.05);
}

QColor complement(const QColor &color)
{
    return QColor::fromRgbF(1.0 - color.redF(),
                            1.0 - color.greenF(),
                            1.0 - color.blueF());
}

QColor mix(const QColor &first, const QColor &second, qreal amount)
{
    amount = std::clamp(amount, 0.0, 1.0);
    return QColor::fromRgbF(first.redF() * (1.0 - amount) + second.redF() * amount,
                            first.greenF() * (1.0 - amount) + second.greenF() * amount,
                            first.blueF() * (1.0 - amount) + second.blueF() * amount);
}

QColor bestEndpoint(const QColor &reference)
{
    const QColor black(Qt::black);
    const QColor white(Qt::white);
    return contrast(reference, black) >= contrast(reference, white) ? black : white;
}

QColor minimumCorrected(const QColor &background, const QColor &candidate, qreal target)
{
    target = std::clamp(target, 1.0, 21.0);
    if (contrast(background, candidate) >= target) {
        return candidate;
    }
    const QColor endpoint = bestEndpoint(background);
    if (contrast(background, endpoint) < target) {
        return endpoint;
    }
    qreal low = 0.0;
    qreal high = 1.0;
    for (int step = 0; step < 10; ++step) {
        const qreal middle = (low + high) * 0.5;
        if (contrast(background, mix(candidate, endpoint, middle)) >= target) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return mix(candidate, endpoint, high);
}

QPainterPath cursorPath(bool minimal, const QPointF &tip, qreal unit)
{
    const auto point = [tip, unit](qreal x, qreal y) {
        return tip + QPointF(x * unit, y * unit);
    };

    QPainterPath path;
    if (minimal) {
        path.moveTo(point(0.00, 0.00));
        path.lineTo(point(0.02, 0.72));
        path.lineTo(point(0.20, 0.54));
        path.lineTo(point(0.36, 0.84));
        path.lineTo(point(0.48, 0.77));
        path.lineTo(point(0.32, 0.48));
        path.lineTo(point(0.62, 0.47));
    } else {
        path.moveTo(point(0.00, 0.00));
        path.lineTo(point(0.04, 0.82));
        path.lineTo(point(0.25, 0.62));
        path.lineTo(point(0.43, 0.96));
        path.lineTo(point(0.57, 0.88));
        path.lineTo(point(0.39, 0.56));
        path.lineTo(point(0.74, 0.54));
    }
    path.closeSubpath();
    return path;
}

} // namespace

AdaptiveCursorPreview::AdaptiveCursorPreview(QWidget *parent)
    : QWidget(parent)
{
    setAccessibleName(tr("Adaptive cursor appearance preview"));
    setToolTip(tr("Preview of the selected cursor over dark, medium-gray, light, and high-frequency backgrounds."));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void AdaptiveCursorPreview::setConfiguration(int geometryMode,
                                             int renderMode,
                                             int perimeterMode,
                                             qreal perimeterWidth,
                                             int decisionGranularity,
                                             qreal minimumContrast,
                                             qreal inversionStrength)
{
    m_geometryMode = std::clamp(geometryMode, 0, 1);
    m_renderMode = std::clamp(renderMode, 0, 4);
    m_perimeterMode = std::clamp(perimeterMode, 0, 7);
    m_perimeterWidth = std::clamp(perimeterWidth, 0.0, 8.0);
    m_decisionGranularity = std::clamp(decisionGranularity, 0, 3);
    m_minimumContrast = std::clamp(minimumContrast, 1.0, 21.0);
    m_inversionStrength = std::clamp(inversionStrength, 0.0, 1.0);
    update();
}

QSize AdaptiveCursorPreview::minimumSizeHint() const
{
    return QSize(520, 190);
}

QSize AdaptiveCursorPreview::sizeHint() const
{
    return QSize(680, 210);
}

void AdaptiveCursorPreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), palette().window());

    const int margin = 8;
    const int headingHeight = 24;
    const QRectF content = QRectF(rect()).adjusted(margin, headingHeight + margin,
                                                   -margin, -margin);
    painter.setPen(palette().windowText().color());
    painter.drawText(QRectF(margin, 2, width() - 2 * margin, headingHeight),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Live configuration preview — Local Adaptive B/W can split on the patterned tile"));

    const std::array<QString, 4> labels = {
        tr("Dark"), tr("#808080"), tr("Light"), tr("Fine checker")
    };
    const std::array<QColor, 4> representativeBackgrounds = {
        QColor("#20242a"), QColor("#808080"), QColor("#f5f5f5"), QColor("#bcbcbc")
    };

    for (int index = 0; index < 4; ++index) {
        const qreal left = content.left() + content.width() * index / 4.0;
        const qreal right = content.left() + content.width() * (index + 1) / 4.0;
        const QRectF cell(left + 2, content.top(), right - left - 4, content.height());
        painter.save();
        painter.setClipRect(cell);

        if (index == 3) {
            const int tile = 4;
            for (int y = int(cell.top()); y < int(cell.bottom()) + tile; y += tile) {
                for (int x = int(cell.left()); x < int(cell.right()) + tile; x += tile) {
                    painter.fillRect(QRect(x, y, tile, tile),
                                     ((x / tile) + (y / tile)) % 2 ? Qt::white : Qt::black);
                }
            }
        } else {
            painter.fillRect(cell, representativeBackgrounds[index]);
        }

        const QColor background = representativeBackgrounds[index];
        const QColor candidate = mix(background, complement(background), m_inversionStrength);
        const bool forceCoherent = m_decisionGranularity == 2
            || (m_decisionGranularity == 3 && index == 3);
        QColor interior;
        switch (m_renderMode) {
        case 0:
            interior = QColor("#eef5ff");
            break;
        case 1:
            interior = candidate;
            break;
        case 2:
            interior = bestEndpoint(background);
            break;
        case 3:
            interior = minimumCorrected(background, candidate, m_minimumContrast);
            break;
        case 4:
        default:
            interior = forceCoherent
                ? bestEndpoint(background)
                : (contrast(background, candidate) >= m_minimumContrast
                       ? candidate : bestEndpoint(background));
            break;
        }

        QColor perimeter;
        switch (m_perimeterMode) {
        case 1:
            perimeter = Qt::black;
            break;
        case 2:
            perimeter = Qt::white;
            break;
        case 5:
            perimeter = bestEndpoint(interior);
            break;
        case 6:
            perimeter = complement(interior);
            break;
        case 7:
            perimeter = bestEndpoint(background);
            break;
        case 0:
        default:
            perimeter = bestEndpoint(m_renderMode == 4 ? interior : background);
            break;
        }

        const qreal unit = std::min(cell.width() * 0.38, cell.height() * 0.55);
        const QPointF tip(cell.center().x() - unit * 0.28,
                          cell.center().y() - unit * 0.40);
        const QPainterPath path = cursorPath(m_geometryMode == 1, tip, unit);
        const qreal previewScale = std::max<qreal>(1.0, unit / 30.0);
        const qreal stroke = m_perimeterWidth * previewScale;

        if (m_perimeterMode == 3 && stroke > 0.0) {
            QPen outer(Qt::black, stroke * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin);
            painter.setPen(outer);
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
            QPen inner(Qt::white, std::max<qreal>(0.5, stroke), Qt::SolidLine,
                       Qt::RoundCap, Qt::MiterJoin);
            painter.setPen(inner);
            painter.drawPath(path);
        } else if (m_perimeterMode == 7 && index == 3 && stroke > 0.0) {
            // Demonstrate a locally split categorical edge without blurring the
            // visible stroke: each checker region clips the same crisp path and
            // chooses the pure endpoint opposite its own background luminance.
            const int tile = 4;
            painter.setBrush(Qt::NoBrush);
            for (int y = int(cell.top()); y < int(cell.bottom()) + tile; y += tile) {
                for (int x = int(cell.left()); x < int(cell.right()) + tile; x += tile) {
                    const QColor tileBackground = ((x / tile) + (y / tile)) % 2
                        ? QColor(Qt::white) : QColor(Qt::black);
                    painter.save();
                    painter.setClipRect(QRect(x, y, tile, tile), Qt::IntersectClip);
                    painter.setPen(QPen(bestEndpoint(tileBackground), stroke * 2.0,
                                        Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
                    painter.drawPath(path);
                    painter.restore();
                }
            }
        } else if (m_perimeterMode != 4 && stroke > 0.0) {
            painter.setPen(QPen(perimeter, stroke * 2.0, Qt::SolidLine,
                                Qt::RoundCap, Qt::MiterJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }

        if (m_renderMode == 1 && index == 3) {
            // Exact inversion remains local to the background under the body;
            // it is intentionally independent from the perimeter decision.
            const int tile = 4;
            painter.setPen(Qt::NoPen);
            for (int y = int(cell.top()); y < int(cell.bottom()) + tile; y += tile) {
                for (int x = int(cell.left()); x < int(cell.right()) + tile; x += tile) {
                    const QColor tileBackground = ((x / tile) + (y / tile)) % 2
                        ? QColor(Qt::white) : QColor(Qt::black);
                    painter.save();
                    painter.setClipRect(QRect(x, y, tile, tile), Qt::IntersectClip);
                    painter.setBrush(complement(tileBackground));
                    painter.drawPath(path);
                    painter.restore();
                }
            }
        } else {
            painter.setPen(Qt::NoPen);
            painter.setBrush(interior);
            painter.drawPath(path);
        }

        const QColor labelBackground(0, 0, 0, 150);
        const QRectF labelRect(cell.left(), cell.bottom() - 24, cell.width(), 24);
        painter.fillRect(labelRect, labelBackground);
        painter.setPen(Qt::white);
        painter.drawText(labelRect, Qt::AlignCenter, labels[index]);
        painter.restore();

        painter.setPen(QPen(palette().mid().color(), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(cell);
    }
}
