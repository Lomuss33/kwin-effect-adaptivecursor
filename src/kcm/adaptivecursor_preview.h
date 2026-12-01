/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QWidget>

class AdaptiveCursorPreview final : public QWidget
{
    Q_OBJECT

public:
    explicit AdaptiveCursorPreview(QWidget *parent = nullptr);

    void setConfiguration(int geometryMode,
                          int renderMode,
                          int perimeterMode,
                          qreal perimeterWidth,
                          int decisionGranularity,
                          qreal minimumContrast,
                          qreal inversionStrength);

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_geometryMode = 0;
    int m_renderMode = 4;
    int m_perimeterMode = 0;
    qreal m_perimeterWidth = 1.0;
    int m_decisionGranularity = 0;
    qreal m_minimumContrast = 4.5;
    qreal m_inversionStrength = 1.0;
};
