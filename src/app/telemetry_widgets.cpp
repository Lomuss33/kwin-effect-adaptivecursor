/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "telemetry_widgets.h"

#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace AdaptiveCursorApp
{

namespace
{

qreal linearToSrgbApprox(qreal lum)
{
    lum = std::clamp(lum, 0.0, 1.0);
    return lum <= 0.0031308 ? lum * 12.92 : 1.055 * std::pow(lum, 1.0 / 2.4) - 0.055;
}

qreal ratioToYNorm(qreal ratio)
{
    ratio = std::clamp(ratio, 1.0, 21.0);
    return std::log(ratio) / std::log(21.0);
}

QString wcagBadgeText(qreal ratio, bool hasPerimeter, bool passthrough)
{
    if (passthrough) {
        return QStringLiteral("NATIVE");
    }
    if (ratio >= 7.0) {
        return QStringLiteral("%1:1 AAA").arg(ratio, 0, 'f', 1);
    }
    if (ratio >= 4.5) {
        return QStringLiteral("%1:1 AA").arg(ratio, 0, 'f', 1);
    }
    if (ratio >= 3.0) {
        return QStringLiteral("%1:1 Gfx").arg(ratio, 0, 'f', 1);
    }
    return hasPerimeter
        ? QStringLiteral("%1:1 EDGE").arg(ratio, 0, 'f', 1)
        : QStringLiteral("%1:1 LOW").arg(ratio, 0, 'f', 1);
}

} // namespace

PixelLoupeWidget::PixelLoupeWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setToolTip(tr("Magnified 6x pixel-grid view around the exact cursor hotspot apex."));
}

void PixelLoupeWidget::setTelemetry(const AdaptiveCursorPreview::Telemetry &telemetry)
{
    m_telemetry = telemetry;
    update();
}

void PixelLoupeWidget::setCompactMode(bool compact)
{
    if (m_compactMode == compact) {
        return;
    }
    m_compactMode = compact;
    updateGeometry();
    update();
}

QSize PixelLoupeWidget::minimumSizeHint() const
{
    return m_compactMode ? QSize(98, 98) : QSize(116, 116);
}

QSize PixelLoupeWidget::sizeHint() const
{
    return m_compactMode ? QSize(104, 104) : QSize(128, 128);
}

void PixelLoupeWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor canvasBg = dark ? QColor("#11151b") : QColor("#eef2f6");
    const QColor badgeBg = dark ? QColor(15, 19, 25, 200) : QColor(255, 255, 255, 215);
    const QColor tipTagColor = dark ? QColor("#7dd3fc") : QColor("#0284c7");
    const QColor lumTagColor = dark ? QColor("#cbd5e1") : QColor("#334155");
    const QColor gridLineColor = dark ? QColor(255, 255, 255, 26) : QColor(15, 23, 42, 24);
    const QColor reticleColor = dark ? QColor("#38bdf8") : QColor("#0284c7");

    // Flush tile inside the telemetry dock: no frame, sharp 90° corners.
    painter.fillRect(rect(), canvasBg);

    if (!m_telemetry.tipPatch.isNull()) {
        const QImage scaled = m_telemetry.tipPatch.scaled(
            rect().size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        painter.drawImage(rect().topLeft(), scaled);

        // Faint pixel grid overlay
        const int cols = m_telemetry.tipPatch.width();
        const int rows = m_telemetry.tipPatch.height();
        if (cols > 0 && rows > 0) {
            const qreal cellW = qreal(width()) / cols;
            const qreal cellH = qreal(height()) / rows;
            painter.setPen(QPen(gridLineColor, 1.0));
            for (int c = 1; c < cols; ++c) {
                const qreal x = c * cellW;
                painter.drawLine(QPointF(x, 0.0), QPointF(x, height()));
            }
            for (int r = 1; r < rows; ++r) {
                const qreal y = r * cellH;
                painter.drawLine(QPointF(0.0, y), QPointF(width(), y));
            }

            // Crisp hotspot reticle cell
            const qreal hx = m_telemetry.hotspotInPatch.x() * cellW;
            const qreal hy = m_telemetry.hotspotInPatch.y() * cellH;
            painter.setPen(QPen(reticleColor, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRectF(hx, hy, cellW, cellH));
        }
    }

    QFont badgeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    badgeFont.setPointSizeF(7.5);
    badgeFont.setBold(true);
    painter.setFont(badgeFont);

    const QRectF tagRect(5.0, 5.0, 52.0, 16.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeBg);
    painter.drawRect(tagRect);
    painter.setPen(tipTagColor);
    painter.drawText(tagRect, Qt::AlignCenter, QStringLiteral("TIP 6×"));

    const QRectF lumRect(width() - 63.0, height() - 20.0, 58.0, 15.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeBg);
    painter.drawRect(lumRect);
    painter.setPen(lumTagColor);
    painter.drawText(lumRect, Qt::AlignCenter,
                     QStringLiteral("Y=%1").arg(m_telemetry.bgLuminance, 0, 'f', 2));
}

ContrastScopeWidget::ContrastScopeWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(tr("Live shader contrast curve across background luminance [0..1] (log ratio scale). Cyan = cursor interior, amber = perimeter edge."));
}

void ContrastScopeWidget::setState(const CursorSettingsState &state)
{
    m_state = state;
    update();
}

void ContrastScopeWidget::setTelemetry(const AdaptiveCursorPreview::Telemetry &telemetry)
{
    m_telemetry = telemetry;
    update();
}

void ContrastScopeWidget::setCompactMode(bool compact)
{
    if (m_compactMode == compact) {
        return;
    }
    m_compactMode = compact;
    updateGeometry();
    update();
}

QSize ContrastScopeWidget::minimumSizeHint() const
{
    return m_compactMode ? QSize(170, 98) : QSize(190, 116);
}

QSize ContrastScopeWidget::sizeHint() const
{
    return m_compactMode ? QSize(260, 104) : QSize(300, 128);
}

void ContrastScopeWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor plotBg = dark ? QColor("#12161d") : QColor("#f8fafc");
    const QColor stripBg = dark ? QColor("#181d26") : QColor("#eef2f6");
    const QColor mutedText = dark ? QColor("#cbd5e1") : QColor("#334155");
    const QColor axisLabelText = dark ? QColor("#94a3b8") : QColor("#64748b");
    const QColor cyanCurve = dark ? QColor("#38bdf8") : QColor("#0284c7");
    const QColor amberCurve = dark ? QColor("#fbbf24") : QColor("#d97706");
    const QColor trackerColor = dark ? QColor(255, 255, 255, 95) : QColor(15, 23, 42, 90);
    const QColor dotStroke = dark ? QColor("#0f172a") : QColor("#ffffff");

    painter.fillRect(rect(), plotBg);

    const QFont monoFont = [&]() {
        QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        f.setPointSizeF(7.6);
        return f;
    }();
    painter.setFont(monoFont);

    // Top telemetry strip inside scope
    const QRectF topStrip(0.0, 0.0, width(), 26.0);
    painter.fillRect(topStrip, stripBg);

    const auto drawMetric = [&](qreal x, const QColor &chip, const QString &text, const QColor &textColor) -> qreal {
        const QFontMetricsF fm(monoFont);
        const qreal chipW = 9.0;
        const QRectF chipRect(x, 8.5, chipW, chipW);
        painter.setPen(QPen(dark ? QColor(255, 255, 255, 70) : QColor(15, 23, 42, 70), 1.0));
        painter.setBrush(chip);
        painter.drawRect(chipRect);
        const qreal tw = fm.horizontalAdvance(text);
        painter.setPen(textColor);
        painter.drawText(QRectF(x + chipW + 4.0, 2.0, tw + 2.0, 22.0), Qt::AlignLeft | Qt::AlignVCenter, text);
        return x + chipW + tw + 10.0;
    };

    qreal mx = 8.0;
    mx = drawMetric(mx, m_telemetry.bgColor,
                    QStringLiteral("BG ") + m_telemetry.bgColor.name().toUpper(),
                    mutedText);
    const QColor fillColor = m_telemetry.passthrough
        ? axisLabelText
        : (m_telemetry.fillContrast >= 4.5 ? cyanCurve : amberCurve);
    mx = drawMetric(mx, m_telemetry.interiorColor,
                    wcagBadgeText(m_telemetry.fillContrast, m_telemetry.hasPerimeter, m_telemetry.passthrough),
                    fillColor);
    if (m_telemetry.hasPerimeter && mx + 48.0 < width()) {
        mx = drawMetric(mx, m_telemetry.perimeterColor,
                        QStringLiteral("E ") + QStringLiteral("%1:1").arg(m_telemetry.edgeContrast, 0, 'f', 1),
                        amberCurve);
    }

    QFont labelFont = monoFont;
    labelFont.setPointSizeF(7.0);

    // Compact right-aligned curve legend when horizontal room is available
    {
        const QString fillLabel = tr("Fill");
        const QString edgeLabel = tr("Edge");
        const QFontMetricsF legendFm(labelFont);
        const qreal lineLen = 11.0;
        const qreal fillBlockW = lineLen + 4.0 + legendFm.horizontalAdvance(fillLabel);
        const qreal edgeBlockW = m_telemetry.hasPerimeter
            ? (10.0 + lineLen + 4.0 + legendFm.horizontalAdvance(edgeLabel))
            : 0.0;
        const qreal totalLegendW = fillBlockW + edgeBlockW;
        if (width() - mx >= std::max<qreal>(104.0, totalLegendW + 14.0)) {
            qreal lx = width() - 8.0 - totalLegendW;
            painter.setFont(labelFont);
            painter.setPen(QPen(cyanCurve, 1.8));
            painter.drawLine(QPointF(lx, 13.0), QPointF(lx + lineLen, 13.0));
            lx += lineLen + 4.0;
            painter.setPen(mutedText);
            const qreal fillTw = legendFm.horizontalAdvance(fillLabel);
            painter.drawText(QRectF(lx, 2.0, fillTw + 2.0, 22.0), Qt::AlignLeft | Qt::AlignVCenter, fillLabel);
            lx += fillTw + 10.0;
            if (m_telemetry.hasPerimeter) {
                painter.setPen(QPen(amberCurve, 1.6, Qt::DashLine));
                painter.drawLine(QPointF(lx, 13.0), QPointF(lx + lineLen, 13.0));
                lx += lineLen + 4.0;
                painter.setPen(mutedText);
                const qreal edgeTw = legendFm.horizontalAdvance(edgeLabel);
                painter.drawText(QRectF(lx, 2.0, edgeTw + 2.0, 22.0), Qt::AlignLeft | Qt::AlignVCenter, edgeLabel);
            }
            painter.setFont(monoFont);
        }
    }

    // Graph area
    const QRectF plotRect(30.0, 32.0, std::max(40.0, width() - 40.0), std::max(40.0, height() - 44.0));

    // Danger zone below 3:1
    const qreal y3 = plotRect.bottom() - ratioToYNorm(3.0) * plotRect.height();
    painter.fillRect(QRectF(plotRect.left(), y3, plotRect.width(), plotRect.bottom() - y3),
                     QColor(239, 68, 68, dark ? 22 : 16));

    // Horizontal WCAG reference lines
    struct RefLine {
        qreal ratio;
        const char *label;
        QColor color;
    };
    const std::array<RefLine, 4> refs = {{
        {3.0, "3:1", QColor(239, 68, 68, dark ? 80 : 100)},
        {4.5, "4.5", QColor(cyanCurve.red(), cyanCurve.green(), cyanCurve.blue(), 95)},
        {7.0, "7.0", QColor(16, 185, 129, dark ? 80 : 100)},
        {21.0, "21", QColor(148, 163, 184, dark ? 65 : 95)},
    }};
    painter.setFont(labelFont);
    for (const auto &ref : refs) {
        const qreal y = plotRect.bottom() - ratioToYNorm(ref.ratio) * plotRect.height();
        painter.setPen(QPen(ref.color, 1.0, Qt::DotLine));
        painter.drawLine(QPointF(plotRect.left(), y), QPointF(plotRect.right(), y));
        painter.setPen(axisLabelText);
        painter.drawText(QRectF(2.0, y - 7.0, 25.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QString::fromLatin1(ref.label));
    }

    // Evaluate real contrast curves across sRGB gray ramp [0..1]
    constexpr int Steps = 96;
    QPainterPath fillCurve;
    QPainterPath edgeCurve;
    bool hasAnyEdge = false;

    for (int i = 0; i <= Steps; ++i) {
        const qreal t = qreal(i) / Steps;
        const auto sample = AdaptiveCursorPreview::evaluateGrayscaleSample(
            t,
            m_state.renderMode,
            m_state.outlineStyle,
            m_state.outlineWidth,
            m_state.decisionGranularity,
            m_state.minimumContrast,
            m_state.inversionStrength,
            m_state.adaptiveThreshold,
            m_state.adaptiveSoftness,
            m_state.transitionSoftness);

        const qreal x = plotRect.left() + t * plotRect.width();
        const qreal yFill = plotRect.bottom() - ratioToYNorm(sample.fillContrast) * plotRect.height();
        if (i == 0) {
            fillCurve.moveTo(x, yFill);
        } else {
            fillCurve.lineTo(x, yFill);
        }

        if (sample.hasPerimeter) {
            const qreal yEdge = plotRect.bottom() - ratioToYNorm(sample.edgeContrast) * plotRect.height();
            if (!hasAnyEdge) {
                edgeCurve.moveTo(x, yEdge);
                hasAnyEdge = true;
            } else {
                edgeCurve.lineTo(x, yEdge);
            }
        }
    }

    if (hasAnyEdge) {
        painter.setPen(QPen(amberCurve, 1.6, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(edgeCurve);
    }

    painter.setPen(QPen(cyanCurve, 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(fillCurve);

    // Live inspected background tracker line & point
    const qreal cursorSrgb = linearToSrgbApprox(m_telemetry.bgLuminance);
    const qreal cx = plotRect.left() + cursorSrgb * plotRect.width();
    painter.setPen(QPen(trackerColor, 1.0));
    painter.drawLine(QPointF(cx, plotRect.top()), QPointF(cx, plotRect.bottom()));

    const qreal cyFill = plotRect.bottom() - ratioToYNorm(m_telemetry.fillContrast) * plotRect.height();
    // Square markers keep the scope consistent with the sharp-cornered UI.
    painter.setPen(QPen(dotStroke, 1.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(cyanCurve);
    painter.drawRect(QRectF(cx - 4.0, cyFill - 4.0, 8.0, 8.0));

    if (m_telemetry.hasPerimeter) {
        const qreal cyEdge = plotRect.bottom() - ratioToYNorm(m_telemetry.edgeContrast) * plotRect.height();
        painter.setBrush(amberCurve);
        painter.drawRect(QRectF(cx - 3.5, cyEdge - 3.5, 7.0, 7.0));
    }

    // Bottom gray gradient bar showing background ramp alignment
    const QRectF rampRect(plotRect.left(), plotRect.bottom() + 3.0, plotRect.width(), 5.0);
    QLinearGradient rampGrad(rampRect.topLeft(), rampRect.topRight());
    rampGrad.setColorAt(0.0, Qt::black);
    rampGrad.setColorAt(0.5, QColor("#808080"));
    rampGrad.setColorAt(1.0, Qt::white);
    painter.setPen(Qt::NoPen);
    painter.setBrush(rampGrad);
    painter.drawRect(rampRect);
}

} // namespace AdaptiveCursorApp
