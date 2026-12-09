/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "profile_card.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace AdaptiveCursorApp
{

namespace
{

QPainterPath buildMiniArrow(const QPointF &tip, qreal unit)
{
    const auto pt = [&](qreal x, qreal y) {
        return QPointF(tip.x() + x * unit, tip.y() + y * unit);
    };
    QPainterPath path;
    path.moveTo(pt(0.00, 0.00));
    path.lineTo(pt(0.03, 0.80));
    path.lineTo(pt(0.24, 0.60));
    path.lineTo(pt(0.42, 0.94));
    path.lineTo(pt(0.55, 0.86));
    path.lineTo(pt(0.37, 0.54));
    path.lineTo(pt(0.73, 0.52));
    path.closeSubpath();
    return path;
}

} // namespace

ProfileCard::ProfileCard(VisualStyle style,
                         const QString &title,
                         const QString &subtitle,
                         const QString &badgeText,
                         QWidget *parent)
    : QAbstractButton(parent)
    , m_visualStyle(style)
    , m_title(title)
    , m_subtitle(subtitle)
    , m_badgeText(badgeText)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(title);
    setAccessibleDescription(subtitle);
}

void ProfileCard::setSelectionColors(const QColor &fill, const QColor &text)
{
    if (m_selectionFill == fill && m_selectionText == text) {
        return;
    }
    m_selectionFill = fill;
    m_selectionText = text;
    update();
}

QSize ProfileCard::minimumSizeHint() const
{
    return QSize(150, 58);
}

QSize ProfileCard::sizeHint() const
{
    return QSize(196, 62);
}

void ProfileCard::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QAbstractButton::enterEvent(event);
}

void ProfileCard::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void ProfileCard::drawMiniCursorSwatches(QPainter &painter, const QRectF &thumbRect) const
{
    painter.save();
    painter.setClipRect(thumbRect);

    const qreal midX = thumbRect.center().x();
    const QRectF leftHalf(thumbRect.left(), thumbRect.top(), midX - thumbRect.left(), thumbRect.height());
    const QRectF rightHalf(midX, thumbRect.top(), thumbRect.right() - midX, thumbRect.height());
    painter.fillRect(leftHalf, QColor("#1c212b"));
    painter.fillRect(rightHalf, QColor("#f3f6fb"));

    const qreal unit = thumbRect.height() * 0.56;
    const QPointF tip(thumbRect.left() + thumbRect.width() * 0.28,
                      thumbRect.top() + thumbRect.height() * 0.21);
    const QPainterPath arrow = buildMiniArrow(tip, unit);

    if (m_visualStyle == NativeClassic) {
        painter.setPen(QPen(QColor("#1c222b"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(QColor("#ffffff"));
        painter.drawPath(arrow);
    } else if (m_visualStyle == ExactComplement) {
        painter.save();
        painter.setClipRect(leftHalf);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#e3ded4"));
        painter.drawPath(arrow);
        painter.restore();

        painter.save();
        painter.setClipRect(rightHalf);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#0c0904"));
        painter.drawPath(arrow);
        painter.restore();
    } else {
        const qreal strokeWidth = (m_visualStyle == BoldSplitEdge) ? 3.2 : 1.9;
        painter.save();
        painter.setClipRect(leftHalf);
        painter.setPen(QPen(QColor("#ffffff"), strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(arrow);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#e3e9f4"));
        painter.drawPath(arrow);
        painter.restore();

        painter.save();
        painter.setClipRect(rightHalf);
        painter.setPen(QPen(QColor("#0a0d12"), strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(arrow);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#11161f"));
        painter.drawPath(arrow);
        painter.restore();
    }

    painter.setClipping(false);
    painter.setPen(QPen(QColor(135, 148, 168, 95), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(thumbRect.adjusted(0.5, 0.5, -0.5, -0.5));
    painter.restore();
}

void ProfileCard::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPalette &pal = palette();
    const QColor highlight = m_selectionFill.isValid() ? m_selectionFill : pal.color(QPalette::Highlight);
    const QColor highlightText = m_selectionText.isValid() ? m_selectionText : pal.color(QPalette::HighlightedText);
    const bool checked = isChecked();

    QColor cardBg = pal.color(QPalette::AlternateBase);
    if (checked) {
        cardBg = QColor::fromRgbF(
            cardBg.redF() * 0.84f + highlight.redF() * 0.16f,
            cardBg.greenF() * 0.84f + highlight.greenF() * 0.16f,
            cardBg.blueF() * 0.84f + highlight.blueF() * 0.16f,
            1.0f);
    } else if (m_hovered) {
        cardBg = cardBg.lighter(108);
        if (cardBg == pal.color(QPalette::AlternateBase)) {
            cardBg = pal.color(QPalette::Button);
        }
    }

    // Cards tile edge-to-edge inside a joined grid: the grid supplies the
    // hairlines, the card fills its whole cell with sharp 90° corners.
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRectF cardRect = QRectF(rect());
    painter.fillRect(rect(), cardBg);
    if (checked || hasFocus()) {
        const qreal inset = checked ? 2.0 : 1.0;
        painter.setPen(QPen(highlight, inset, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(cardRect.adjusted(inset / 2.0, inset / 2.0, -inset / 2.0, -inset / 2.0));
    }
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool compactCard = cardRect.width() < 185.0;
    const qreal pad = compactCard ? 6.0 : 8.0;
    const qreal thumbW = compactCard ? 30.0 : 38.0;
    const qreal gap = compactCard ? 6.0 : 8.0;
    const QRectF thumbRect(cardRect.left() + pad,
                           cardRect.top() + pad,
                           thumbW,
                           cardRect.height() - 2.0 * pad);
    drawMiniCursorSwatches(painter, thumbRect);

    const qreal textLeft = thumbRect.right() + gap;
    const qreal textRight = cardRect.right() - pad;

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 0.3);

    QFont badgeFont = font();
    badgeFont.setPointSizeF(std::max(7.2, badgeFont.pointSizeF() - 1.5));
    badgeFont.setBold(true);

    qreal badgeWidth = 0.0;
    if (!m_badgeText.isEmpty()) {
        const QFontMetricsF badgeFm(badgeFont);
        badgeWidth = badgeFm.horizontalAdvance(m_badgeText) + 12.0;
        const QRectF badgeRect(textRight - badgeWidth, cardRect.top() + 6.5, badgeWidth, 16.5);

        QColor badgeBg = checked ? highlight : pal.color(QPalette::Button);
        QColor badgeFg = checked ? highlightText : pal.color(QPalette::WindowText);
        if (!checked) {
            badgeFg.setAlphaF(0.85f);
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(badgeBg);
        painter.drawRect(badgeRect);
        painter.setFont(badgeFont);
        painter.setPen(badgeFg);
        painter.drawText(badgeRect, Qt::AlignCenter, m_badgeText);
    }

    const qreal titleAvailWidth = std::max(40.0, textRight - textLeft - (badgeWidth > 0.0 ? badgeWidth + 6.0 : 0.0));
    painter.setFont(titleFont);
    painter.setPen(pal.color(QPalette::WindowText));
    const QString elidedTitle = QFontMetricsF(titleFont).elidedText(m_title, Qt::ElideRight, titleAvailWidth);
    painter.drawText(
        QRectF(textLeft, cardRect.top() + 6.5, titleAvailWidth, 18.0),
        Qt::AlignLeft | Qt::AlignVCenter,
        elidedTitle);

    QFont subFont = font();
    subFont.setPointSizeF(std::max(7.8, subFont.pointSizeF() - 1.1));
    QColor subColor = pal.color(QPalette::WindowText);
    subColor.setAlphaF(0.75f);
    painter.setFont(subFont);
    painter.setPen(subColor);
    painter.drawText(
        QRectF(textLeft, cardRect.top() + 24.0, textRight - textLeft, cardRect.bottom() - (cardRect.top() + 26.5)),
        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
        m_subtitle);
}

} // namespace AdaptiveCursorApp
