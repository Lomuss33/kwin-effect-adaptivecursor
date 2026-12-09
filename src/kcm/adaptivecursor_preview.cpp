/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QColorDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPen>
#include <QPixmap>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{

struct Rgba {
    qreal r = 0.0;
    qreal g = 0.0;
    qreal b = 0.0;
};

struct PreviewParams {
    int renderMode = 4;
    int perimeterMode = 0;
    qreal perimeterWidth = 1.0;
    int decisionGranularity = 0;
    qreal minimumContrast = 4.5;
    qreal inversionStrength = 1.0;
    qreal adaptiveThreshold = 0.18;
    qreal adaptiveSoftness = 0.08;
    qreal transitionSoftness = 0.15;
    bool automaticUsesWhole = false;
};

struct EvaluatedColors {
    Rgba interior;
    Rgba perimeter;
    bool hasPerimeter = false;
    bool dualPerimeter = false;
};

qreal srgbToLinear(qreal value)
{
    value = std::clamp(value, 0.0, 1.0);
    return value <= 0.04045 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
}

qreal luminance(const Rgba &color)
{
    return 0.2126 * srgbToLinear(color.r)
        + 0.7152 * srgbToLinear(color.g)
        + 0.0722 * srgbToLinear(color.b);
}

qreal contrast(const Rgba &first, const Rgba &second)
{
    const qreal firstLuminance = luminance(first);
    const qreal secondLuminance = luminance(second);
    return (std::max(firstLuminance, secondLuminance) + 0.05)
        / (std::min(firstLuminance, secondLuminance) + 0.05);
}

Rgba complement(const Rgba &color)
{
    return {1.0 - color.r, 1.0 - color.g, 1.0 - color.b};
}

Rgba mix(const Rgba &first, const Rgba &second, qreal amount)
{
    amount = std::clamp(amount, 0.0, 1.0);
    return {
        first.r * (1.0 - amount) + second.r * amount,
        first.g * (1.0 - amount) + second.g * amount,
        first.b * (1.0 - amount) + second.b * amount,
    };
}

qreal smoothstep(qreal edge0, qreal edge1, qreal x)
{
    const qreal span = std::max(1e-6, edge1 - edge0);
    const qreal t = std::clamp((x - edge0) / span, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

Rgba bestEndpoint(const Rgba &reference, qreal threshold)
{
    // Default 0.18 matches equal contrast crossover against black and white.
    return luminance(reference) >= std::clamp(threshold, 0.10, 0.90)
        ? Rgba{0.0, 0.0, 0.0}
        : Rgba{1.0, 1.0, 1.0};
}

Rgba bestBlackOrWhite(const Rgba &background)
{
    const qreal bgLum = luminance(background);
    const qreal blackContrast = (bgLum + 0.05) / 0.05;
    const qreal whiteContrast = 1.05 / (bgLum + 0.05);
    return blackContrast >= whiteContrast ? Rgba{0.0, 0.0, 0.0} : Rgba{1.0, 1.0, 1.0};
}

Rgba thresholdBlackOrWhite(const Rgba &reference, qreal threshold, qreal softness)
{
    const qreal lum = luminance(reference);
    const qreal effectiveSoftness = std::max(softness, 0.0001);
    const qreal high = smoothstep(threshold - effectiveSoftness,
                                  threshold + effectiveSoftness,
                                  lum);
    return mix({1.0, 1.0, 1.0}, {0.0, 0.0, 0.0}, high);
}

Rgba minimumCorrected(const Rgba &background,
                      const Rgba &candidate,
                      qreal target,
                      qreal transitionSoftness)
{
    target = std::clamp(target, 1.0, 21.0);
    if (contrast(background, candidate) >= target) {
        return candidate;
    }
    const Rgba endpoint = bestBlackOrWhite(background);
    const qreal endpointContrast = contrast(background, endpoint);
    if (endpointContrast < target) {
        return endpoint;
    }
    const qreal solvedTarget = std::min(
        endpointContrast, target + std::clamp(transitionSoftness, 0.0, 1.0) * 0.01);
    qreal low = 0.0;
    qreal high = 1.0;
    for (int step = 0; step < 10; ++step) {
        const qreal middle = (low + high) * 0.5;
        if (contrast(background, mix(candidate, endpoint, middle)) >= solvedTarget) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return mix(candidate, endpoint, high);
}

Rgba rgbToRgba(QRgb pixel)
{
    return {
        qRed(pixel) / 255.0,
        qGreen(pixel) / 255.0,
        qBlue(pixel) / 255.0,
    };
}

QRgb rgbaToRgb(const Rgba &color)
{
    return qRgb(std::clamp(int(std::lround(color.r * 255.0)), 0, 255),
                std::clamp(int(std::lround(color.g * 255.0)), 0, 255),
                std::clamp(int(std::lround(color.b * 255.0)), 0, 255));
}

EvaluatedColors evaluateColors(const Rgba &bg,
                               const Rgba &decisionBg,
                               const PreviewParams &params)
{
    const Rgba candidate = mix(bg, complement(bg), params.inversionStrength);
    EvaluatedColors out;

    switch (params.renderMode) {
    case 0:
        out.interior = rgbToRgba(QColor("#eef5ff").rgb());
        break;
    case 1:
        out.interior = candidate;
        break;
    case 2:
        out.interior = bestEndpoint(decisionBg, params.adaptiveThreshold);
        break;
    case 3:
        out.interior = minimumCorrected(bg, candidate, params.minimumContrast,
                                        params.transitionSoftness);
        break;
    case 4:
    default: {
        const bool forceCoherent = params.decisionGranularity == 1
            || params.decisionGranularity == 2
            || (params.decisionGranularity == 3 && params.automaticUsesWhole);
        out.interior = forceCoherent
            ? bestEndpoint(decisionBg, params.adaptiveThreshold)
            : (contrast(bg, candidate) >= params.minimumContrast
                   ? candidate
                   : bestEndpoint(decisionBg, params.adaptiveThreshold));
        break;
    }
    }

    if (params.renderMode == 0 && params.perimeterMode == 4) {
        out.perimeter = {0.12, 0.14, 0.17};
        out.hasPerimeter = true;
        return out;
    }

    if (params.perimeterMode == 4 || params.perimeterWidth <= 0.0) {
        out.hasPerimeter = false;
        return out;
    }

    out.hasPerimeter = true;
    switch (params.perimeterMode) {
    case 1:
        out.perimeter = {0.0, 0.0, 0.0};
        break;
    case 2:
        out.perimeter = {1.0, 1.0, 1.0};
        break;
    case 3:
        out.perimeter = {0.0, 0.0, 0.0};
        out.dualPerimeter = true;
        break;
    case 5:
        out.perimeter = bestBlackOrWhite(out.interior);
        break;
    case 6:
        out.perimeter = complement(out.interior);
        break;
    case 7:
        out.perimeter = bestEndpoint(decisionBg, params.adaptiveThreshold);
        break;
    case 0:
    default:
        out.perimeter = thresholdBlackOrWhite(
            params.renderMode == 4 ? out.interior : decisionBg,
            params.adaptiveThreshold,
            params.adaptiveSoftness);
        break;
    }
    return out;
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

void fillCheckerboard(QPainter &painter, const QRect &rect, int tile)
{
    for (int y = rect.top(); y <= rect.bottom(); y += tile) {
        for (int x = rect.left(); x <= rect.right(); x += tile) {
            const bool isLight = (((x - rect.left()) / tile) + ((y - rect.top()) / tile)) % 2 != 0;
            painter.fillRect(QRect(x, y, tile, tile).intersected(rect),
                             isLight ? Qt::white : Qt::black);
        }
    }
}

void fillDots(QPainter &painter, const QRect &rect, int step, int dotSize)
{
    painter.fillRect(rect, QColor("#1f2329"));
    for (int y = rect.top(); y <= rect.bottom(); y += step) {
        for (int x = rect.left(); x <= rect.right(); x += step) {
            const bool alt = (((x - rect.left()) / step) + ((y - rect.top()) / step)) % 2 == 0;
            painter.fillRect(QRect(x, y, dotSize, dotSize).intersected(rect),
                             alt ? QColor("#f5f5f5") : QColor("#808080"));
        }
    }
}

void paintBackgroundSample(QImage &canvas,
                           AdaptiveCursorPreview::BackgroundSample sample,
                           const QColor &customColor)
{
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRect full = canvas.rect();

    switch (sample) {
    case AdaptiveCursorPreview::CustomColor:
        painter.fillRect(full, customColor);
        break;
    case AdaptiveCursorPreview::Dark:
        painter.fillRect(full, QColor("#20242a"));
        break;
    case AdaptiveCursorPreview::MediumGray:
        painter.fillRect(full, QColor("#808080"));
        break;
    case AdaptiveCursorPreview::Light:
        painter.fillRect(full, QColor("#f5f5f5"));
        break;
    case AdaptiveCursorPreview::Gradient: {
        QLinearGradient gradient(full.topLeft(), full.topRight());
        gradient.setColorAt(0.0, QColor("#14181f"));
        gradient.setColorAt(0.5, QColor("#808080"));
        gradient.setColorAt(1.0, QColor("#f5f5f5"));
        painter.fillRect(full, gradient);
        break;
    }
    case AdaptiveCursorPreview::Checkerboard:
        fillCheckerboard(painter, full, 4);
        break;
    case AdaptiveCursorPreview::Dots:
        fillDots(painter, full, 6, 3);
        break;
    case AdaptiveCursorPreview::SplitField: {
        const int mid = full.width() / 2;
        painter.fillRect(QRect(0, 0, mid, full.height()), Qt::black);
        painter.fillRect(QRect(mid, 0, full.width() - mid, full.height()), Qt::white);
        break;
    }
    case AdaptiveCursorPreview::Panorama:
    default: {
        constexpr int BandCount = 7;
        for (int band = 0; band < BandCount; ++band) {
            const int x0 = full.width() * band / BandCount;
            const int x1 = full.width() * (band + 1) / BandCount;
            const QRect bandRect(x0, 0, x1 - x0, full.height());
            switch (band) {
            case 0:
                painter.fillRect(bandRect, QColor("#20242a"));
                break;
            case 1:
                painter.fillRect(bandRect, QColor("#808080"));
                break;
            case 2: {
                QLinearGradient gradient(bandRect.topLeft(), bandRect.topRight());
                gradient.setColorAt(0.0, QColor("#1a1e24"));
                gradient.setColorAt(1.0, QColor("#efefef"));
                painter.fillRect(bandRect, gradient);
                break;
            }
            case 3: {
                const int mid = bandRect.left() + bandRect.width() / 2;
                painter.fillRect(QRect(bandRect.left(), 0, mid - bandRect.left(), full.height()),
                                 Qt::black);
                painter.fillRect(QRect(mid, 0, bandRect.right() - mid + 1, full.height()),
                                 Qt::white);
                break;
            }
            case 4:
                fillCheckerboard(painter, bandRect, 4);
                break;
            case 5:
                fillDots(painter, bandRect, 6, 3);
                break;
            case 6:
            default:
                painter.fillRect(bandRect, QColor("#f5f5f5"));
                break;
            }
        }
        break;
    }
    }
}

struct IntegralRgb {
    int width = 0;
    int height = 0;
    std::vector<qreal> r;
    std::vector<qreal> g;
    std::vector<qreal> b;

    explicit IntegralRgb(const QImage &image)
        : width(image.width())
        , height(image.height())
        , r(size_t(width + 1) * size_t(height + 1), 0.0)
        , g(size_t(width + 1) * size_t(height + 1), 0.0)
        , b(size_t(width + 1) * size_t(height + 1), 0.0)
    {
        const int stride = width + 1;
        for (int y = 0; y < height; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            qreal rowR = 0.0;
            qreal rowG = 0.0;
            qreal rowB = 0.0;
            for (int x = 0; x < width; ++x) {
                const Rgba px = rgbToRgba(line[x]);
                rowR += px.r;
                rowG += px.g;
                rowB += px.b;
                const size_t idx = size_t(y + 1) * size_t(stride) + size_t(x + 1);
                const size_t above = size_t(y) * size_t(stride) + size_t(x + 1);
                r[idx] = r[above] + rowR;
                g[idx] = g[above] + rowG;
                b[idx] = b[above] + rowB;
            }
        }
    }

    Rgba boxMean(int cx, int cy, int radius) const
    {
        if (width <= 0 || height <= 0) {
            return {0.5, 0.5, 0.5};
        }
        const int x0 = std::max(0, cx - radius);
        const int y0 = std::max(0, cy - radius);
        const int x1 = std::min(width - 1, cx + radius);
        const int y1 = std::min(height - 1, cy + radius);
        const size_t stride = size_t(width + 1);
        const auto sumAt = [&](const std::vector<qreal> &plane) {
            return plane[size_t(y1 + 1) * stride + size_t(x1 + 1)]
                - plane[size_t(y0) * stride + size_t(x1 + 1)]
                - plane[size_t(y1 + 1) * stride + size_t(x0)]
                + plane[size_t(y0) * stride + size_t(x0)];
        };
        const qreal count = qreal((x1 - x0 + 1) * (y1 - y0 + 1));
        return {sumAt(r) / count, sumAt(g) / count, sumAt(b) / count};
    }
};

} // namespace

struct AdaptiveCursorPreview::CachedIntegral {
    IntegralRgb table;

    explicit CachedIntegral(const QImage &image)
        : table(image)
    {
    }
};

AdaptiveCursorPreview::AdaptiveCursorPreview(QWidget *parent)
    : QWidget(parent)
{
    setAccessibleName(tr("Interactive adaptive cursor preview"));
    setToolTip(tr("Drag the cursor across backgrounds (or use arrow keys) and pick samples below to inspect interior inversion and perimeter splitting."));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);

    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->setContentsMargins(6, 28, 6, 4);
    layout->addStretch(1);

    m_controlsBar = new QWidget(this);
    m_controlsBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_controlsBar->setCursor(Qt::ArrowCursor);
    m_controlsBar->setStyleSheet(QStringLiteral(
        "QToolButton { padding: 2px 4px; font-size: 8.5pt; color: palette(button-text); }"));
    auto *barLayout = new QHBoxLayout(m_controlsBar);
    barLayout->setContentsMargins(0, 4, 0, 0);
    barLayout->setSpacing(1);

    const std::array<std::pair<BackgroundSample, QString>, 9> samples = {{
        {Panorama, tr("All")},
        {Dark, tr("Dark")},
        {MediumGray, tr("#808080")},
        {Gradient, tr("Grad")},
        {SplitField, tr("Split")},
        {Checkerboard, tr("Check")},
        {Dots, tr("Dots")},
        {Light, tr("Light")},
        {CustomColor, tr("Hex")},
    }};

    for (size_t i = 0; i < samples.size(); ++i) {
        auto *button = new QToolButton(m_controlsBar);
        button->setText(samples[i].second);
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::TabFocus);
        button->setObjectName(QStringLiteral("previewSample_%1").arg(int(samples[i].first)));
        const BackgroundSample sampleValue = samples[i].first;
        connect(button, &QToolButton::clicked, this, [this, sampleValue]() {
            setBackgroundSample(sampleValue);
            setCursorNormalizedPosition(QPointF(0.5, 0.5));
        });
        if (sampleValue == CustomColor) {
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setIconSize(QSize(10, 10));
        }
        barLayout->addWidget(button);
        m_sampleButtons[i] = button;
    }

    m_pickColorButton = new QToolButton(m_controlsBar);
    m_pickColorButton->setObjectName(QStringLiteral("previewPickColorButton"));
    m_pickColorButton->setText(QStringLiteral("…"));
    m_pickColorButton->setAccessibleName(tr("Pick custom background color"));
    m_pickColorButton->setAutoRaise(true);
    m_pickColorButton->setFocusPolicy(Qt::TabFocus);
    m_pickColorButton->setToolTip(tr("Choose custom background hex color…"));
    connect(m_pickColorButton, &QToolButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(
            m_customBackgroundColor, this, tr("Select Preview Background Color"));
        if (chosen.isValid()) {
            setCustomBackgroundColor(chosen);
            setCursorNormalizedPosition(QPointF(0.5, 0.5));
        }
    });
    barLayout->addWidget(m_pickColorButton);

    barLayout->addStretch(1);
    m_centerButton = new QToolButton(m_controlsBar);
    m_centerButton->setText(tr("Center"));
    m_centerButton->setAutoRaise(true);
    m_centerButton->setToolTip(tr("Re-center the preview cursor"));
    m_centerButton->setFocusPolicy(Qt::TabFocus);
    connect(m_centerButton, &QToolButton::clicked, this, [this]() {
        setCursorNormalizedPosition(QPointF(0.5, 0.5));
    });
    barLayout->addWidget(m_centerButton);

    layout->addWidget(m_controlsBar);
    updateSampleButtons();
}

AdaptiveCursorPreview::ColorSampleEvaluation AdaptiveCursorPreview::evaluateGrayscaleSample(
    qreal srgbGray,
    int renderMode,
    int perimeterMode,
    qreal perimeterWidth,
    int decisionGranularity,
    qreal minimumContrast,
    qreal inversionStrength,
    qreal adaptiveThreshold,
    qreal adaptiveSoftness,
    qreal transitionSoftness)
{
    const qreal clamped = std::clamp(srgbGray, 0.0, 1.0);
    const Rgba bg{clamped, clamped, clamped};
    const PreviewParams params{
        renderMode,
        perimeterMode,
        perimeterWidth,
        decisionGranularity,
        minimumContrast,
        inversionStrength,
        adaptiveThreshold,
        adaptiveSoftness,
        transitionSoftness,
        false,
    };
    const EvaluatedColors eval = evaluateColors(bg, bg, params);

    ColorSampleEvaluation out;
    out.interior = QColor(rgbaToRgb(eval.interior));
    out.perimeter = QColor(rgbaToRgb(eval.perimeter));
    out.hasPerimeter = eval.hasPerimeter;
    out.dualPerimeter = eval.dualPerimeter;
    out.bgLuminance = luminance(bg);
    out.fillContrast = contrast(bg, eval.interior);
    if (eval.hasPerimeter) {
        if (eval.dualPerimeter) {
            out.edgeContrast = std::max(contrast(bg, {0.0, 0.0, 0.0}), contrast(bg, {1.0, 1.0, 1.0}));
        } else {
            out.edgeContrast = contrast(bg, eval.perimeter);
        }
    }
    return out;
}

AdaptiveCursorPreview::Telemetry AdaptiveCursorPreview::latestTelemetry() const
{
    return m_latestTelemetry;
}

AdaptiveCursorPreview::~AdaptiveCursorPreview() = default;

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

void AdaptiveCursorPreview::setAdvancedConfiguration(qreal regionalRadius,
                                                     qreal decisionHysteresis,
                                                     qreal adaptiveThreshold,
                                                     qreal adaptiveSoftness,
                                                     qreal transitionSoftness,
                                                     qreal automaticComplexityThreshold)
{
    m_regionalRadius = std::clamp(regionalRadius, 1.0, 24.0);
    m_decisionHysteresis = std::clamp(decisionHysteresis, 0.0, 0.10);
    m_adaptiveThreshold = std::clamp(adaptiveThreshold, 0.10, 0.90);
    m_adaptiveSoftness = std::clamp(adaptiveSoftness, 0.0, 0.40);
    m_transitionSoftness = std::clamp(transitionSoftness, 0.0, 1.0);
    m_automaticComplexityThreshold = std::clamp(automaticComplexityThreshold, 0.02, 0.50);
    update();
}

void AdaptiveCursorPreview::setBackgroundSample(BackgroundSample sample)
{
    if (m_backgroundSample == sample) {
        updateSampleButtons();
        return;
    }
    m_backgroundSample = sample;
    updateSampleButtons();
    update();
}

AdaptiveCursorPreview::BackgroundSample AdaptiveCursorPreview::backgroundSample() const
{
    return m_backgroundSample;
}

void AdaptiveCursorPreview::setCustomBackgroundColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    // The preview scene is opaque RGB32; drop any alpha rather than blending it.
    m_customBackgroundColor = QColor(color.rgb());
    m_backgroundSample = CustomColor;
    updateSampleButtons();
    update();
}

QColor AdaptiveCursorPreview::customBackgroundColor() const
{
    return m_customBackgroundColor;
}

void AdaptiveCursorPreview::setCursorNormalizedPosition(const QPointF &position)
{
    const QPointF clamped(std::clamp(position.x(), 0.06, 0.94),
                          std::clamp(position.y(), 0.12, 0.88));
    if (m_cursorNormalizedPos == clamped) {
        return;
    }
    m_cursorNormalizedPos = clamped;
    update();
}

QPointF AdaptiveCursorPreview::cursorNormalizedPosition() const
{
    return m_cursorNormalizedPos;
}

QRectF AdaptiveCursorPreview::canvasRect() const
{
    const int margin = 6;
    const int headerHeight = 26;
    const int inspectorHeight = 28;
    const int controlsHeight = m_controlsBar ? std::max(32, m_controlsBar->sizeHint().height() + 6) : 34;
    const qreal bottom = std::max<qreal>(headerHeight + 60,
                                         height() - controlsHeight - inspectorHeight - margin);
    return QRectF(margin, headerHeight,
                  std::max<qreal>(80, width() - 2 * margin),
                  bottom - headerHeight);
}

QString AdaptiveCursorPreview::inspectorSummary() const
{
    return m_inspectorSummary;
}

QSize AdaptiveCursorPreview::minimumSizeHint() const
{
    return QSize(360, 200);
}

QSize AdaptiveCursorPreview::sizeHint() const
{
    return QSize(460, 240);
}

void AdaptiveCursorPreview::updateSampleButtons()
{
    for (QToolButton *button : m_sampleButtons) {
        if (!button) {
            continue;
        }
        const bool isActive = button->objectName()
            == QStringLiteral("previewSample_%1").arg(int(m_backgroundSample));
        button->setChecked(isActive);
    }
    updateCustomColorButtonIcon();
}

void AdaptiveCursorPreview::updateCustomColorButtonIcon()
{
    QToolButton *button = m_sampleButtons[size_t(CustomColor)];
    if (!button) {
        return;
    }
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const int pixelExtent = qRound(10.0 * dpr);
    QPixmap swatch(pixelExtent, pixelExtent);
    swatch.setDevicePixelRatio(dpr);
    swatch.fill(m_customBackgroundColor);
    {
        QPainter painter(&swatch);
        QPen borderPen(palette().mid().color(), 0);
        borderPen.setCosmetic(true);
        painter.setPen(borderPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(0.0, 0.0, 10.0 - (1.0 / dpr), 10.0 - (1.0 / dpr)));
    }
    button->setIcon(QIcon(swatch));
    button->setToolTip(tr("Custom background color (%1)")
                           .arg(m_customBackgroundColor.name().toUpper()));
}

void AdaptiveCursorPreview::updateCursorFromWidgetPos(const QPointF &widgetPos)
{
    const QRectF canvas = canvasRect();
    if (canvas.width() <= 1.0 || canvas.height() <= 1.0) {
        return;
    }
    const qreal nx = (widgetPos.x() - canvas.left()) / canvas.width();
    const qreal ny = (widgetPos.y() - canvas.top()) / canvas.height();
    setCursorNormalizedPosition(QPointF(nx, ny));
}

void AdaptiveCursorPreview::ensureCachedScene(const QSize &size)
{
    if (m_cachedIntegral && m_cachedSize == size && m_cachedSample == m_backgroundSample
        && (m_backgroundSample != CustomColor || m_cachedCustomColor == m_customBackgroundColor)) {
        return;
    }
    m_cachedBackground = QImage(size, QImage::Format_RGB32);
    paintBackgroundSample(m_cachedBackground, m_backgroundSample, m_customBackgroundColor);
    m_cachedIntegral = std::make_unique<CachedIntegral>(m_cachedBackground);
    m_cachedSize = size;
    m_cachedSample = m_backgroundSample;
    m_cachedCustomColor = m_customBackgroundColor;
}

void AdaptiveCursorPreview::refreshInspectorForScene(const QRect &box,
                                                   const QPointF &tip,
                                                   qreal unit,
                                                   qreal previewScale,
                                                   bool automaticUsesWhole,
                                                   const QColor &wholeBgColor)
{
    const int sx = std::clamp(int(std::lround(tip.x() + unit * 0.16)),
                              0, m_cachedBackground.width() - 1);
    const int sy = std::clamp(int(std::lround(tip.y() + unit * 0.36)),
                              0, m_cachedBackground.height() - 1);
    const Rgba bg = rgbToRgba(m_cachedBackground.pixel(sx, sy));
    const int regionalRadiusPx = std::max(1, int(std::lround(m_regionalRadius * previewScale * 0.5)));

    Rgba decisionBg = bg;
    if (m_decisionGranularity == 1) {
        decisionBg = m_cachedIntegral->table.boxMean(sx, sy, regionalRadiusPx);
    } else if (m_decisionGranularity == 2
               || (m_decisionGranularity == 3 && automaticUsesWhole)) {
        decisionBg = rgbToRgba(wholeBgColor.rgb());
    }
    Q_UNUSED(box)

    const PreviewParams params{
        m_renderMode,
        m_perimeterMode,
        m_perimeterWidth,
        m_decisionGranularity,
        m_minimumContrast,
        m_inversionStrength,
        m_adaptiveThreshold,
        m_adaptiveSoftness,
        m_transitionSoftness,
        automaticUsesWhole,
    };
    const EvaluatedColors eval = evaluateColors(bg, decisionBg, params);

    m_inspectedBg = QColor(rgbaToRgb(bg));
    m_inspectedInterior = QColor(rgbaToRgb(eval.interior));
    m_inspectedHasPerimeter = eval.hasPerimeter;
    m_inspectedPerimeter = QColor(rgbaToRgb(eval.perimeter));

    m_latestTelemetry.bgColor = m_inspectedBg;
    m_latestTelemetry.interiorColor = m_inspectedInterior;
    m_latestTelemetry.perimeterColor = m_inspectedPerimeter;
    m_latestTelemetry.hasPerimeter = eval.hasPerimeter;
    m_latestTelemetry.dualPerimeter = eval.dualPerimeter;
    m_latestTelemetry.passthrough = (m_renderMode == 0);
    m_latestTelemetry.bgLuminance = luminance(bg);
    m_latestTelemetry.fillContrast = contrast(bg, eval.interior);
    if (eval.hasPerimeter) {
        m_latestTelemetry.edgeContrast = eval.dualPerimeter
            ? std::max(contrast(bg, {0.0, 0.0, 0.0}), contrast(bg, {1.0, 1.0, 1.0}))
            : contrast(bg, eval.perimeter);
    } else {
        m_latestTelemetry.edgeContrast = 1.0;
    }
    m_latestTelemetry.automaticUsesWhole = automaticUsesWhole;

    if (m_renderMode == 0) {
        m_inspectorSummary = tr("Native cursor pass-through — desktop pointer stays unmodified");
        return;
    }

    const qreal fillRatio = contrast(bg, eval.interior);
    const QString bgHex = m_inspectedBg.name().toUpper();
    const QString fillHex = m_inspectedInterior.name().toUpper();

    QString edgeText;
    if (!eval.hasPerimeter) {
        edgeText = tr("Edge None");
    } else if (eval.dualPerimeter) {
        edgeText = tr("Edge Dual B/W (%1 px)").arg(m_perimeterWidth, 0, 'f', 2);
    } else {
        const qreal edgeRatio = contrast(bg, eval.perimeter);
        edgeText = tr("Edge %1 (%2:1, %3 px)")
                       .arg(m_inspectedPerimeter.name().toUpper())
                       .arg(edgeRatio, 0, 'f', 1)
                       .arg(m_perimeterWidth, 0, 'f', 2);
    }

    const QString fillNote = (fillRatio < 3.0 && eval.hasPerimeter)
        ? tr("%1:1, edge-protected").arg(fillRatio, 0, 'f', 1)
        : tr("%1:1").arg(fillRatio, 0, 'f', 1);

    m_inspectorSummary = tr("Sample bg %1 → Fill %2 (%3) • %4")
                             .arg(bgHex, fillHex, fillNote, edgeText);
}

void AdaptiveCursorPreview::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && canvasRect().contains(event->position())) {
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
        updateCursorFromWidgetPos(event->position());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void AdaptiveCursorPreview::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        updateCursorFromWidgetPos(event->position());
        event->accept();
        return;
    }
    setCursor(canvasRect().contains(event->position()) ? Qt::OpenHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void AdaptiveCursorPreview::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && event->button() == Qt::LeftButton) {
        m_dragging = false;
        setCursor(canvasRect().contains(event->position()) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void AdaptiveCursorPreview::keyPressEvent(QKeyEvent *event)
{
    const qreal step = (event->modifiers() & Qt::ShiftModifier) ? 0.01 : 0.04;
    switch (event->key()) {
    case Qt::Key_Left:
        setCursorNormalizedPosition(m_cursorNormalizedPos + QPointF(-step, 0.0));
        event->accept();
        return;
    case Qt::Key_Right:
        setCursorNormalizedPosition(m_cursorNormalizedPos + QPointF(step, 0.0));
        event->accept();
        return;
    case Qt::Key_Up:
        setCursorNormalizedPosition(m_cursorNormalizedPos + QPointF(0.0, -step));
        event->accept();
        return;
    case Qt::Key_Down:
        setCursorNormalizedPosition(m_cursorNormalizedPos + QPointF(0.0, step));
        event->accept();
        return;
    case Qt::Key_Home:
    case Qt::Key_R:
    case Qt::Key_Space:
        setCursorNormalizedPosition(QPointF(0.5, 0.5));
        event->accept();
        return;
    case Qt::Key_PageDown:
    case Qt::Key_BracketRight: {
        const int next = (int(m_backgroundSample) + 1) % 9;
        setBackgroundSample(static_cast<BackgroundSample>(next));
        event->accept();
        return;
    }
    case Qt::Key_PageUp:
    case Qt::Key_BracketLeft: {
        const int prev = (int(m_backgroundSample) + 8) % 9;
        setBackgroundSample(static_cast<BackgroundSample>(prev));
        event->accept();
        return;
    }
    default:
        QWidget::keyPressEvent(event);
        return;
    }
}

void AdaptiveCursorPreview::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (!event) {
        return;
    }
    if (event->type() == QEvent::DevicePixelRatioChange
        || event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        updateCustomColorButtonIcon();
    }
}

void AdaptiveCursorPreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter widgetPainter(this);
    widgetPainter.setRenderHint(QPainter::Antialiasing, true);
    widgetPainter.fillRect(rect(), palette().window());

    const QRectF canvasF = canvasRect();
    const QRect canvasInt = canvasF.toAlignedRect();
    if (canvasInt.width() <= 2 || canvasInt.height() <= 2) {
        return;
    }

    QFont headerFont = widgetPainter.font();
    headerFont.setPointSizeF(std::max(8.5, headerFont.pointSizeF() - 0.5));
    widgetPainter.setFont(headerFont);
    QColor mutedText = palette().windowText().color();
    mutedText.setAlphaF(0.75f);
    widgetPainter.setPen(mutedText);
    const QString headerText = QFontMetricsF(headerFont).elidedText(
        tr("Drag cursor or use arrow keys (Shift = fine step)"),
        Qt::ElideRight,
        canvasF.width());
    widgetPainter.drawText(
        QRectF(canvasF.left(), 2.0, canvasF.width(), 22.0),
        Qt::AlignLeft | Qt::AlignVCenter,
        headerText);

    ensureCachedScene(canvasInt.size());
    QImage scene = m_cachedBackground;

    const qreal unit = std::clamp(std::min(canvasF.width() * 0.16, canvasF.height() * 0.62), 48.0, 96.0);
    const QPointF cursorCenter(canvasInt.width() * m_cursorNormalizedPos.x(),
                               canvasInt.height() * m_cursorNormalizedPos.y());
    // Center the arrow visually around cursorCenter while preserving its shape.
    const QPointF tip(cursorCenter.x() - unit * 0.30,
                      cursorCenter.y() - unit * 0.44);
    const QPainterPath path = cursorPath(m_geometryMode == 1, tip, unit);

    const qreal previewScale = std::max<qreal>(1.0, unit / 32.0);
    const qreal effectiveWidth = (m_renderMode == 0 && m_perimeterMode == 4)
        ? 1.0
        : m_perimeterWidth;
    const qreal stroke = effectiveWidth * previewScale;

    const QRect box = path.boundingRect()
                          .adjusted(-stroke - 3.0, -stroke - 3.0, stroke + 3.0, stroke + 3.0)
                          .toAlignedRect()
                          .intersected(scene.rect());

    bool automaticUsesWhole = false;
    Rgba wholeBg{0.5, 0.5, 0.5};

    if (!box.isEmpty()) {
        const QPainterPath localPath = path.translated(-box.topLeft());

        QImage fillMask(box.size(), QImage::Format_Alpha8);
        fillMask.fill(0);
        {
            QPainter maskPainter(&fillMask);
            maskPainter.setRenderHint(QPainter::Antialiasing, true);
            maskPainter.setPen(Qt::NoPen);
            maskPainter.setBrush(Qt::white);
            maskPainter.drawPath(localPath);
        }

        QImage outerStrokeMask(box.size(), QImage::Format_Alpha8);
        outerStrokeMask.fill(0);
        QImage innerStrokeMask(box.size(), QImage::Format_Alpha8);
        innerStrokeMask.fill(0);

        if (stroke > 0.0 && (m_perimeterMode != 4 || m_renderMode == 0)) {
            QPainter strokePainter(&outerStrokeMask);
            strokePainter.setRenderHint(QPainter::Antialiasing, true);
            strokePainter.setBrush(Qt::NoBrush);
            strokePainter.setPen(QPen(Qt::white, stroke * 2.0,
                                      Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
            strokePainter.drawPath(localPath);

            if (m_perimeterMode == 3 && m_renderMode != 0) {
                QPainter innerPainter(&innerStrokeMask);
                innerPainter.setRenderHint(QPainter::Antialiasing, true);
                innerPainter.setBrush(Qt::NoBrush);
                innerPainter.setPen(QPen(Qt::white, std::max<qreal>(0.75, stroke),
                                         Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
                innerPainter.drawPath(localPath);
            }
        }

        const IntegralRgb &integral = m_cachedIntegral->table;
        const int wholeRadius = std::max(box.width(), box.height()) / 2;
        wholeBg = integral.boxMean(box.center().x(), box.center().y(), wholeRadius);

        qreal minLum = 1.0;
        qreal maxLum = 0.0;
        for (int y = box.top(); y <= box.bottom(); ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(scene.constScanLine(y));
            for (int x = box.left(); x <= box.right(); ++x) {
                const qreal lum = luminance(rgbToRgba(line[x]));
                minLum = std::min(minLum, lum);
                maxLum = std::max(maxLum, lum);
            }
        }
        automaticUsesWhole = (maxLum - minLum) >= m_automaticComplexityThreshold;
        const int regionalRadiusPx = std::max(1, int(std::lround(m_regionalRadius * previewScale * 0.5)));

        const PreviewParams params{
            m_renderMode,
            m_perimeterMode,
            m_perimeterWidth,
            m_decisionGranularity,
            m_minimumContrast,
            m_inversionStrength,
            m_adaptiveThreshold,
            m_adaptiveSoftness,
            m_transitionSoftness,
            automaticUsesWhole,
        };

        for (int ly = 0; ly < box.height(); ++ly) {
            const int sy = box.top() + ly;
            QRgb *sceneLine = reinterpret_cast<QRgb *>(scene.scanLine(sy));
            const uchar *fillLine = fillMask.constScanLine(ly);
            const uchar *outerLine = outerStrokeMask.constScanLine(ly);
            const uchar *innerLine = innerStrokeMask.constScanLine(ly);

            for (int lx = 0; lx < box.width(); ++lx) {
                const qreal fillAlpha = fillLine[lx] / 255.0;
                const qreal outerAlpha = outerLine[lx] / 255.0;
                const qreal innerAlpha = innerLine[lx] / 255.0;
                if (fillAlpha <= 0.0 && outerAlpha <= 0.0 && innerAlpha <= 0.0) {
                    continue;
                }

                const int sx = box.left() + lx;
                const Rgba bg = rgbToRgba(sceneLine[sx]);
                Rgba decisionBg = bg;
                if (m_decisionGranularity == 1) {
                    decisionBg = integral.boxMean(sx, sy, regionalRadiusPx);
                } else if (m_decisionGranularity == 2
                           || (m_decisionGranularity == 3 && automaticUsesWhole)) {
                    decisionBg = wholeBg;
                }

                const EvaluatedColors eval = evaluateColors(bg, decisionBg, params);

                Rgba out = bg;
                if (eval.hasPerimeter && outerAlpha > 0.0) {
                    out = mix(out, eval.perimeter, outerAlpha);
                    if (eval.dualPerimeter && innerAlpha > 0.0) {
                        out = mix(out, {1.0, 1.0, 1.0}, innerAlpha);
                    }
                }
                if (fillAlpha > 0.0) {
                    out = mix(out, eval.interior, fillAlpha);
                }
                sceneLine[sx] = rgbaToRgb(out);
            }
        }
    }

    refreshInspectorForScene(box, tip, unit, previewScale, automaticUsesWhole,
                             QColor(rgbaToRgb(wholeBg)));

    constexpr int PatchSize = 25;
    constexpr int HalfPatch = PatchSize / 2;
    QImage patch(PatchSize, PatchSize, QImage::Format_RGB32);
    patch.fill(QColor("#14181e"));
    const QPoint tipPx = tip.toPoint();
    for (int dy = -HalfPatch; dy <= HalfPatch; ++dy) {
        const int py = std::clamp(tipPx.y() + dy, 0, scene.height() - 1);
        const QRgb *src = reinterpret_cast<const QRgb *>(scene.constScanLine(py));
        QRgb *dst = reinterpret_cast<QRgb *>(patch.scanLine(dy + HalfPatch));
        for (int dx = -HalfPatch; dx <= HalfPatch; ++dx) {
            const int px = std::clamp(tipPx.x() + dx, 0, scene.width() - 1);
            dst[dx + HalfPatch] = src[px];
        }
    }
    m_latestTelemetry.tipPatch = patch;
    m_latestTelemetry.hotspotInPatch = QPoint(HalfPatch, HalfPatch);
    Q_EMIT telemetryUpdated(m_latestTelemetry);

    QPainterPath canvasClip;
    canvasClip.addRoundedRect(QRectF(canvasInt), 4.0, 4.0);
    widgetPainter.save();
    widgetPainter.setClipPath(canvasClip);
    widgetPainter.drawImage(canvasInt.topLeft(), scene);

    if (m_backgroundSample == Panorama) {
        const std::array<QString, 7> labels = {
            tr("Dark"), tr("#808080"), tr("Gradient"), tr("Split"),
            tr("Checker"), tr("Dots"), tr("Light"),
        };
        QFont labelFont = widgetPainter.font();
        labelFont.setPointSizeF(std::max(8.0, labelFont.pointSizeF() - 1.5));
        widgetPainter.setFont(labelFont);
        for (int band = 0; band < 7; ++band) {
            const int x0 = canvasInt.left() + canvasInt.width() * band / 7;
            const int x1 = canvasInt.left() + canvasInt.width() * (band + 1) / 7;
            const QRect tagRect(x0, canvasInt.bottom() - 18, x1 - x0, 19);
            widgetPainter.fillRect(tagRect, QColor(0, 0, 0, 145));
            widgetPainter.setPen(Qt::white);
            widgetPainter.drawText(tagRect, Qt::AlignCenter, labels[size_t(band)]);
            if (band > 0) {
                widgetPainter.setPen(QColor(255, 255, 255, 45));
                widgetPainter.drawLine(x0, canvasInt.top(), x0, canvasInt.bottom());
            }
        }
    }
    widgetPainter.restore();

    QColor borderColor = palette().mid().color();
    borderColor.setAlphaF(0.65f);
    widgetPainter.setPen(QPen(borderColor, 1.0));
    widgetPainter.setBrush(Qt::NoBrush);
    widgetPainter.drawRoundedRect(QRectF(canvasInt).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);

    // Draw live under-cursor color & contrast readout directly below the canvas.
    const int inspectorY = canvasInt.bottom() + 6;
    const QRectF inspectorPill(canvasInt.left(), inspectorY, canvasInt.width(), 24.0);
    QColor pillBorder = palette().mid().color();
    pillBorder.setAlphaF(0.4f);
    widgetPainter.setPen(QPen(pillBorder, 1.0));
    widgetPainter.setBrush(palette().alternateBase());
    widgetPainter.drawRoundedRect(inspectorPill.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);

    int textLeft = canvasInt.left() + 8;
    if (m_renderMode != 0) {
        const std::array<QColor, 3> swatches = {
            m_inspectedBg,
            m_inspectedInterior,
            m_inspectedHasPerimeter ? m_inspectedPerimeter : palette().window().color(),
        };
        for (size_t idx = 0; idx < swatches.size(); ++idx) {
            if (idx == 2 && !m_inspectedHasPerimeter) {
                continue;
            }
            const QRectF swatchRect(textLeft, inspectorY + 6.0, 12.0, 12.0);
            widgetPainter.setPen(QPen(palette().mid().color(), 1.0));
            widgetPainter.setBrush(swatches[idx]);
            widgetPainter.drawRoundedRect(swatchRect, 2.0, 2.0);
            textLeft += 16;
        }
        textLeft += 4;
    }

    QFont infoFont = widgetPainter.font();
    infoFont.setPointSizeF(std::max(8.0, infoFont.pointSizeF() - 1.2));
    widgetPainter.setFont(infoFont);
    widgetPainter.setPen(palette().windowText().color());
    const int availInfoWidth = std::max(40, canvasInt.right() - textLeft - 6);
    const QString shownInfo = QFontMetrics(infoFont).elidedText(
        m_inspectorSummary, Qt::ElideRight, availInfoWidth);
    widgetPainter.drawText(
        QRect(textLeft, inspectorY, availInfoWidth, 24),
        Qt::AlignLeft | Qt::AlignVCenter,
        shownInfo);
}
