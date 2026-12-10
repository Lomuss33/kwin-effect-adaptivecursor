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

class QComboBox;
class QResizeEvent;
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
        CustomColor = 8,
    };
    Q_ENUM(BackgroundSample)

    struct ColorSampleEvaluation {
        QColor interior;
        QColor perimeter;
        bool hasPerimeter = false;
        bool dualPerimeter = false;
        qreal bgLuminance = 0.0;
        qreal fillContrast = 1.0;
        qreal edgeContrast = 1.0;
    };

    struct Telemetry {
        QImage tipPatch;
        QPoint hotspotInPatch = QPoint(12, 12);
        QColor bgColor = QColor("#808080");
        QColor interiorColor = QColor("#7f7f7f");
        QColor perimeterColor = QColor(Qt::black);
        bool hasPerimeter = false;
        bool dualPerimeter = false;
        bool passthrough = false;
        qreal bgLuminance = 0.21586;
        qreal fillContrast = 1.0;
        qreal edgeContrast = 1.0;
        bool automaticUsesWhole = false;
    };

    explicit AdaptiveCursorPreview(QWidget *parent = nullptr);
    ~AdaptiveCursorPreview() override;

    static ColorSampleEvaluation evaluateGrayscaleSample(qreal srgbGray,
                                                         int renderMode,
                                                         int perimeterMode,
                                                         qreal perimeterWidth,
                                                         int decisionGranularity,
                                                         qreal minimumContrast,
                                                         qreal inversionStrength,
                                                         qreal adaptiveThreshold,
                                                         qreal adaptiveSoftness,
                                                         qreal transitionSoftness);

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

    // Sets a user-chosen solid background and switches to the CustomColor sample.
    void setCustomBackgroundColor(const QColor &color);
    QColor customBackgroundColor() const;

    // Modify or invert colors for the currently selected background mode without switching modes.
    void setModePrimaryColor(const QColor &color);
    QColor modePrimaryColor() const;
    void setModeSecondaryColor(const QColor &color);
    QColor modeSecondaryColor() const;
    bool currentModeSupportsSecondaryColor() const;
    void invertModeColors();
    void resetModeColors();

    void setCursorNormalizedPosition(const QPointF &position);
    QPointF cursorNormalizedPosition() const;
    void setShowInspectorBar(bool show);
    bool showInspectorBar() const;
    QRectF canvasRect() const;
    QString inspectorSummary() const;
    Telemetry latestTelemetry() const;

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

Q_SIGNALS:
    void telemetryUpdated(const AdaptiveCursorPreview::Telemetry &telemetry);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct CachedIntegral;
    struct ModePalette {
        QColor primary;
        QColor secondary;
        bool twoColor = false;
        bool customized = false;
        bool inverted = false;
    };
    static ModePalette defaultModePalette(BackgroundSample sample);

    QIcon makeColorSwatchIcon(const QColor &color) const;
    QIcon makeSamplePreviewIcon(BackgroundSample sample) const;
    void refreshSampleComboIcons();
    void updateSampleControls();
    void updateColorControlButtons();
    void applyControlsBarStyle();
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
    QColor m_customBackgroundColor = QColor(0x2d, 0x37, 0x48);
    std::array<ModePalette, 9> m_modePalettes{};
    QPointF m_cursorNormalizedPos = QPointF(0.5, 0.5);
    bool m_dragging = false;

    QImage m_cachedBackground;
    BackgroundSample m_cachedSample = Panorama;
    QColor m_cachedPrimaryColor;
    QColor m_cachedSecondaryColor;
    bool m_cachedCustomized = false;
    bool m_cachedInverted = false;
    QSize m_cachedSize;
    std::unique_ptr<CachedIntegral> m_cachedIntegral;

    QColor m_inspectedBg = QColor("#808080");
    QColor m_inspectedInterior = QColor("#7f7f7f");
    QColor m_inspectedPerimeter = QColor(Qt::black);
    bool m_inspectedHasPerimeter = true;
    QString m_inspectorSummary;
    Telemetry m_latestTelemetry;

    QComboBox *m_sampleCombo = nullptr;
    QToolButton *m_pickColorButton = nullptr;
    QToolButton *m_pickSecondaryColorButton = nullptr;
    QToolButton *m_invertColorsButton = nullptr;
    QToolButton *m_resetColorsButton = nullptr;
    QToolButton *m_centerButton = nullptr;
    QWidget *m_controlsBar = nullptr;
    bool m_compactColorButtons = false;
    bool m_showInspectorBar = true;
};
