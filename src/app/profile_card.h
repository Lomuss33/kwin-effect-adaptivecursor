/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QString>

namespace AdaptiveCursorApp
{

class ProfileCard final : public QAbstractButton
{
    Q_OBJECT

public:
    enum VisualStyle {
        SmartSplitEdge,
        BoldSplitEdge,
        ExactComplement,
        NativeClassic,
    };

    explicit ProfileCard(VisualStyle style,
                         const QString &title,
                         const QString &subtitle,
                         const QString &badgeText,
                         QWidget *parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

    // Selection accent for the checked frame, tint, and badge. Invalid colors
    // fall back to the palette's Highlight / HighlightedText.
    void setSelectionColors(const QColor &fill, const QColor &text);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void drawMiniCursorSwatches(QPainter &painter, const QRectF &thumbRect) const;

    VisualStyle m_visualStyle;
    QString m_title;
    QString m_subtitle;
    QString m_badgeText;
    QColor m_selectionFill;
    QColor m_selectionText;
    bool m_hovered = false;
};

} // namespace AdaptiveCursorApp
