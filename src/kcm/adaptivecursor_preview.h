/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>

class QToolButton;

class AdaptiveCursorPreview final : public QWidget
{
    Q_OBJECT

public:
    enum BackgroundSample {
        Panorama = 0,
        Dark = 1,
        MediumGray = 2,
        Light = 3,
        Gradient = 4,
        Checkerboard = 5,
        Dots = 6,
        SplitField = 7,
    };
    Q_ENUM(BackgroundSample)

    explicit AdaptiveCursorPreview(QWidget *parent = nullptr);
    ~AdaptiveCursorPreview() override;

    void setConfiguration(int geometryMode,
                          int renderMode,
                          int perimeterMode,
                          qreal perimeterWidth,
                          int decisionGranularity,
                          qreal minimumContrast,
                          qreal inversionStrength);

    void setAdvancedConfiguration(qreal regionalRadius,
                                  qreal decisionHysteresis,
                                  qreal adaptiveThreshold,
                                  qreal adaptiveSoftness,
                                  qreal transitionSoftness,
                                  qreal automaticComplexityThreshold);

    void setBackgroundSample(BackgroundSample sample);
    BackgroundSample backgroundSample() const;

    void setCursorNormalizedPosition(const QPointF &position);
    QPointF cursorNormalizedPosition() const;
    QRectF canvasRect() const;
    QString inspectorSummary() const;

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct CachedIntegral;

    void updateSampleButtons();
    void updateCursorFromWidgetPos(const QPointF &widgetPos);
    void ensureCachedScene(const QSize &size);
    void refreshInspectorForScene(const QRect &box,
                                  const QPointF &tip,
                                  qreal unit,
                                  qreal previewScale,
                                  bool automaticUsesWhole,
                                  const QColor &wholeBgColor);

    int m_geometryMode = 0;
    int m_renderMode = 4;
    int m_perimeterMode = 0;
    qreal m_perimeterWidth = 1.0;
    int m_decisionGranularity = 0;
    qreal m_minimumContrast = 4.5;
    qreal m_inversionStrength = 1.0;
    qreal m_regionalRadius = 6.0;
    qreal m_decisionHysteresis = 0.0;
    qreal m_adaptiveThreshold = 0.18;
    qreal m_adaptiveSoftness = 0.08;
    qreal m_transitionSoftness = 0.15;
    qreal m_automaticComplexityThreshold = 0.18;

    BackgroundSample m_backgroundSample = Panorama;
    QPointF m_cursorNormalizedPos = QPointF(0.5, 0.5);
    bool m_dragging = false;

    QImage m_cachedBackground;
    BackgroundSample m_cachedSample = Panorama;
    QSize m_cachedSize;
    std::unique_ptr<CachedIntegral> m_cachedIntegral;

    QColor m_inspectedBg = QColor("#808080");
    QColor m_inspectedInterior = QColor("#7f7f7f");
    QColor m_inspectedPerimeter = QColor(Qt::black);
    bool m_inspectedHasPerimeter = true;
    QString m_inspectorSummary;

    std::array<QToolButton *, 8> m_sampleButtons{};
    QToolButton *m_centerButton = nullptr;
    QWidget *m_controlsBar = nullptr;
};
