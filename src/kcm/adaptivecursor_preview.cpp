/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QColorDialog>
#include <QComboBox>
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
#include <QResizeEvent>
#include <QSignalBlocker>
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

void fillCheckerboard(QPainter &painter,
                      const QRect &rect,
                      int tile,
                      const QColor &darkColor = Qt::black,
                      const QColor &lightColor = Qt::white)
{
    for (int y = rect.top(); y <= rect.bottom(); y += tile) {
        for (int x = rect.left(); x <= rect.right(); x += tile) {
            const bool isLight = (((x - rect.left()) / tile) + ((y - rect.top()) / tile)) % 2 != 0;
            painter.fillRect(QRect(x, y, tile, tile).intersected(rect),
                             isLight ? lightColor : darkColor);
        }
    }
}

void fillDots(QPainter &painter,
              const QRect &rect,
              int step,
              int dotSize,
              const QColor &bgColor = QColor("#1f2329"),
              const QColor &primaryDot = QColor("#f5f5f5"),
              const QColor &secondaryDot = QColor("#808080"))
{
    painter.fillRect(rect, bgColor);
    for (int y = rect.top(); y <= rect.bottom(); y += step) {
        for (int x = rect.left(); x <= rect.right(); x += step) {
            const bool alt = (((x - rect.left()) / step) + ((y - rect.top()) / step)) % 2 == 0;
            painter.fillRect(QRect(x, y, dotSize, dotSize).intersected(rect),
                             alt ? primaryDot : secondaryDot);
        }
    }
}

QColor invertRgb(const QColor &color)
{
    return QColor(255 - color.red(), 255 - color.green(), 255 - color.blue());
}

QColor blendMidpoint(const QColor &first, const QColor &second)
{
    return QColor((first.red() + second.red()) / 2,
                  (first.green() + second.green()) / 2,
                  (first.blue() + second.blue()) / 2);
}

void paintBackgroundSample(QImage &canvas,
                           AdaptiveCursorPreview::BackgroundSample sample,
                           const QColor &primary,
                           const QColor &secondary,
                           bool customized,
                           bool inverted)
{
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRect full = canvas.rect();

    switch (sample) {
    case AdaptiveCursorPreview::CustomColor:
    case AdaptiveCursorPreview::Dark:
    case AdaptiveCursorPreview::MediumGray:
    case AdaptiveCursorPreview::Light:
        painter.fillRect(full, primary);
        break;
    case AdaptiveCursorPreview::Gradient: {
        QLinearGradient gradient(full.topLeft(), full.topRight());
        if (!customized && !inverted) {
            gradient.setColorAt(0.0, QColor("#14181f"));
            gradient.setColorAt(0.5, QColor("#808080"));
            gradient.setColorAt(1.0, QColor("#f5f5f5"));
        } else {
            gradient.setColorAt(0.0, primary);
            gradient.setColorAt(1.0, secondary);
        }
        painter.fillRect(full, gradient);
        break;
    }
    case AdaptiveCursorPreview::Checkerboard:
        fillCheckerboard(painter, full, 4, primary, secondary);
        break;
    case AdaptiveCursorPreview::Dots: {
        const QColor secDot = (!customized && !inverted)
            ? QColor("#808080")
            : blendMidpoint(primary, secondary);
        fillDots(painter, full, 6, 3, primary, secondary, secDot);
        break;
    }
    case AdaptiveCursorPreview::SplitField: {
        const int mid = full.width() / 2;
        painter.fillRect(QRect(0, 0, mid, full.height()), primary);
        painter.fillRect(QRect(mid, 0, full.width() - mid, full.height()), secondary);
        break;
    }
    case AdaptiveCursorPreview::Panorama:
    default: {
        constexpr int BandCount = 7;
        const int topH = full.height() / 2;
        const int botY = topH;
        const int botH = full.height() - topH;
        const QColor midCol = blendMidpoint(primary, secondary);
        for (int band = 0; band < BandCount; ++band) {
            const int x0 = full.width() * band / BandCount;
            const int x1 = full.width() * (band + 1) / BandCount;
            const QRect topRect(x0, 0, x1 - x0, topH);
            const QRect botRect(x0, botY, x1 - x0, botH);
            switch (band) {
            case 0:
                painter.fillRect(topRect, QColor("#20242a"));
                painter.fillRect(botRect, customized ? primary : QColor("#1d4ed8"));
                break;
            case 1:
                painter.fillRect(topRect, QColor("#808080"));
                painter.fillRect(botRect, customized ? midCol : QColor("#dc2626"));
                break;
            case 2: {
                QLinearGradient monoGradient(topRect.topLeft(), topRect.topRight());
                monoGradient.setColorAt(0.0, QColor("#1a1e24"));
                monoGradient.setColorAt(1.0, QColor("#efefef"));
                painter.fillRect(topRect, monoGradient);

                QLinearGradient colorGradient(botRect.topLeft(), botRect.topRight());
                if (customized) {
                    colorGradient.setColorAt(0.0, primary);
                    colorGradient.setColorAt(1.0, secondary);
                } else {
                    colorGradient.setColorAt(0.0, QColor("#ef4444"));
                    colorGradient.setColorAt(0.20, QColor("#f59e0b"));
                    colorGradient.setColorAt(0.40, QColor("#eab308"));
                    colorGradient.setColorAt(0.58, QColor("#22c55e"));
                    colorGradient.setColorAt(0.78, QColor("#06b6d4"));
                    colorGradient.setColorAt(0.90, QColor("#3b82f6"));
                    colorGradient.setColorAt(1.0, QColor("#a855f7"));
                }
                painter.fillRect(botRect, colorGradient);
                break;
            }
            case 3: {
                const int mid = topRect.left() + topRect.width() / 2;
                const int leftW = mid - topRect.left();
                const int rightW = topRect.right() - mid + 1;
                painter.fillRect(QRect(topRect.left(), 0, leftW, topH), Qt::black);
                painter.fillRect(QRect(mid, 0, rightW, topH), Qt::white);
                painter.fillRect(QRect(botRect.left(), botY, leftW, botH),
                                 customized ? primary : QColor("#2e1065"));
                painter.fillRect(QRect(mid, botY, rightW, botH),
                                 customized ? secondary : QColor("#facc15"));
                break;
            }
            case 4:
                fillCheckerboard(painter, topRect, 4);
                fillCheckerboard(painter, botRect, 4,
                                 customized ? primary : QColor("#312e81"),
                                 customized ? secondary : QColor("#2dd4bf"));
                break;
            case 5:
                fillDots(painter, topRect, 6, 3);
                fillDots(painter, botRect, 6, 3,
                         customized ? primary : QColor("#1e1b4b"),
                         customized ? secondary : QColor("#fb7185"),
                         customized ? midCol : QColor("#38bdf8"));
                break;
            case 6:
            default:
                painter.fillRect(topRect, QColor("#f5f5f5"));
                painter.fillRect(botRect, customized ? secondary : QColor("#22c55e"));
                break;
            }
        }
        break;
    }
    }

    painter.end();
    if (inverted) {
        canvas.invertPixels(QImage::InvertRgb);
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

AdaptiveCursorPreview::ModePalette AdaptiveCursorPreview::defaultModePalette(BackgroundSample sample)
{
    switch (sample) {
    case Panorama:
        return {QColor("#2e1065"), QColor("#facc15"), true, false, false};
    case Dark:
        return {QColor("#20242a"), QColor("#20242a"), false, false, false};
    case MediumGray:
        return {QColor("#808080"), QColor("#808080"), false, false, false};
    case Light:
        return {QColor("#f5f5f5"), QColor("#f5f5f5"), false, false, false};
    case Gradient:
        return {QColor("#14181f"), QColor("#f5f5f5"), true, false, false};
    case Checkerboard:
        return {QColor("#000000"), QColor("#ffffff"), true, false, false};
    case Dots:
        return {QColor("#1f2329"), QColor("#f5f5f5"), true, false, false};
    case SplitField:
        return {QColor("#000000"), QColor("#ffffff"), true, false, false};
    case CustomColor:
    default:
        return {QColor("#2d3748"), QColor("#2d3748"), false, false, false};
    }
}

AdaptiveCursorPreview::AdaptiveCursorPreview(QWidget *parent)
    : QWidget(parent)
{
    for (int i = 0; i < 9; ++i) {
        m_modePalettes[size_t(i)] = defaultModePalette(static_cast<BackgroundSample>(i));
    }

    setAccessibleName(tr("Interactive adaptive cursor preview"));
    setToolTip(tr("Drag cursor or use arrow keys (Shift = fine step, Space = center, [ / ] = sample)."));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);

    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addStretch(1);

    m_controlsBar = new QWidget(this);
    m_controlsBar->setObjectName(QStringLiteral("previewControlsBar"));
    // Plain QWidgets only paint style-sheet backgrounds/borders with this attribute.
    m_controlsBar->setAttribute(Qt::WA_StyledBackground, true);
    m_controlsBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_controlsBar->setCursor(Qt::ArrowCursor);
    auto *barLayout = new QHBoxLayout(m_controlsBar);
    barLayout->setContentsMargins(0, 0, 0, 0);
    barLayout->setSpacing(0);

    m_sampleCombo = new QComboBox(m_controlsBar);
    m_sampleCombo->setObjectName(QStringLiteral("previewSampleCombo"));
    m_sampleCombo->setAccessibleName(tr("Preview background sample"));
    m_sampleCombo->setToolTip(tr("Choose preview background sample (PageUp/PageDown or [ / ])"));
    m_sampleCombo->setCursor(Qt::PointingHandCursor);
    m_sampleCombo->setFocusPolicy(Qt::TabFocus);
    m_sampleCombo->setIconSize(QSize(18, 12));
    m_sampleCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_sampleCombo->setMinimumHeight(26);
    QFont comboFont = m_sampleCombo->font();
    comboFont.setPointSizeF(8.6);
    comboFont.setWeight(QFont::Medium);
    m_sampleCombo->setFont(comboFont);

    const std::array<std::pair<BackgroundSample, QString>, 8> samples = {{
        {Panorama, tr("All")},
        {Dark, tr("Dark")},
        {MediumGray, tr("#808080")},
        {Gradient, tr("Gradient")},
        {SplitField, tr("Split")},
        {Checkerboard, tr("Checker")},
        {Dots, tr("Dots")},
        {Light, tr("Light")},
    }};
    for (const auto &entry : samples) {
        m_sampleCombo->addItem(entry.second, int(entry.first));
    }
    refreshSampleComboIcons();
    connect(m_sampleCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (idx < 0 || idx >= m_sampleCombo->count()) {
            return;
        }
        const int sampleInt = m_sampleCombo->itemData(idx).toInt();
        setBackgroundSample(static_cast<BackgroundSample>(sampleInt));
        setCursorNormalizedPosition(QPointF(0.5, 0.5));
    });
    // The custom-color sample has no combo entry, so the combo keeps showing the
    // previous item. Re-picking that same item emits no index change; handle it here.
    connect(m_sampleCombo, &QComboBox::activated, this, [this](int idx) {
        if (idx < 0 || idx >= m_sampleCombo->count()) {
            return;
        }
        const auto sample = static_cast<BackgroundSample>(m_sampleCombo->itemData(idx).toInt());
        if (sample != m_backgroundSample) {
            setBackgroundSample(sample);
            setCursorNormalizedPosition(QPointF(0.5, 0.5));
        }
    });
    barLayout->addWidget(m_sampleCombo);

    m_pickColorButton = new QToolButton(m_controlsBar);
    m_pickColorButton->setObjectName(QStringLiteral("previewPickColorButton"));
    m_pickColorButton->setAccessibleName(tr("Pick primary background color for active mode"));
    m_pickColorButton->setAutoRaise(false);
    m_pickColorButton->setFocusPolicy(Qt::TabFocus);
    m_pickColorButton->setCursor(Qt::PointingHandCursor);
    m_pickColorButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_pickColorButton->setIconSize(QSize(12, 12));
    m_pickColorButton->setMinimumHeight(26);
    m_pickColorButton->setProperty("stageActionButton", true);
    m_pickColorButton->setProperty("joinedEdge", QStringLiteral("right"));
    connect(m_pickColorButton, &QToolButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(
            modePrimaryColor(), this, tr("Select Primary Mode Color"));
        if (chosen.isValid()) {
            setModePrimaryColor(chosen);
        }
    });
    barLayout->addWidget(m_pickColorButton);

    m_pickSecondaryColorButton = new QToolButton(m_controlsBar);
    m_pickSecondaryColorButton->setObjectName(QStringLiteral("previewPickSecondaryColorButton"));
    m_pickSecondaryColorButton->setAccessibleName(tr("Pick secondary background color for active mode"));
    m_pickSecondaryColorButton->setAutoRaise(false);
    m_pickSecondaryColorButton->setFocusPolicy(Qt::TabFocus);
    m_pickSecondaryColorButton->setCursor(Qt::PointingHandCursor);
    m_pickSecondaryColorButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_pickSecondaryColorButton->setIconSize(QSize(12, 12));
    m_pickSecondaryColorButton->setMinimumHeight(26);
    m_pickSecondaryColorButton->setProperty("stageActionButton", true);
    m_pickSecondaryColorButton->setProperty("joinedEdge", QStringLiteral("right"));
    connect(m_pickSecondaryColorButton, &QToolButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(
            modeSecondaryColor(), this, tr("Select Secondary Mode Color"));
        if (chosen.isValid()) {
            setModeSecondaryColor(chosen);
        }
    });
    barLayout->addWidget(m_pickSecondaryColorButton);

    m_invertColorsButton = new QToolButton(m_controlsBar);
    m_invertColorsButton->setObjectName(QStringLiteral("previewInvertColorsButton"));
    m_invertColorsButton->setText(tr("Invert"));
    m_invertColorsButton->setAutoRaise(false);
    m_invertColorsButton->setFocusPolicy(Qt::TabFocus);
    m_invertColorsButton->setCursor(Qt::PointingHandCursor);
    m_invertColorsButton->setMinimumHeight(26);
    m_invertColorsButton->setProperty("stageActionButton", true);
    m_invertColorsButton->setProperty("joinedEdge", QStringLiteral("right"));
    m_invertColorsButton->setToolTip(tr("Invert the current mode's background colors"));
    connect(m_invertColorsButton, &QToolButton::clicked, this, &AdaptiveCursorPreview::invertModeColors);
    barLayout->addWidget(m_invertColorsButton);

    m_resetColorsButton = new QToolButton(m_controlsBar);
    m_resetColorsButton->setObjectName(QStringLiteral("previewResetColorsButton"));
    m_resetColorsButton->setText(tr("Reset"));
    m_resetColorsButton->setAutoRaise(false);
    m_resetColorsButton->setFocusPolicy(Qt::TabFocus);
    m_resetColorsButton->setCursor(Qt::PointingHandCursor);
    m_resetColorsButton->setMinimumHeight(26);
    m_resetColorsButton->setProperty("stageActionButton", true);
    m_resetColorsButton->setProperty("joinedEdge", QStringLiteral("right"));
    m_resetColorsButton->setToolTip(tr("Restore this mode's default colors"));
    connect(m_resetColorsButton, &QToolButton::clicked, this, &AdaptiveCursorPreview::resetModeColors);
    barLayout->addWidget(m_resetColorsButton);

    barLayout->addStretch(1);

    m_centerButton = new QToolButton(m_controlsBar);
    m_centerButton->setObjectName(QStringLiteral("previewCenterButton"));
    m_centerButton->setText(tr("Center"));
    m_centerButton->setAutoRaise(false);
    m_centerButton->setCursor(Qt::PointingHandCursor);
    m_centerButton->setMinimumHeight(26);
    m_centerButton->setProperty("stageActionButton", true);
    m_centerButton->setProperty("joinedEdge", QStringLiteral("left"));
    m_centerButton->setToolTip(tr("Re-center the preview cursor (Space / R)"));
    m_centerButton->setFocusPolicy(Qt::TabFocus);
    connect(m_centerButton, &QToolButton::clicked, this, [this]() {
        setCursorNormalizedPosition(QPointF(0.5, 0.5));
    });
    barLayout->addWidget(m_centerButton);

    layout->addWidget(m_controlsBar);
    applyControlsBarStyle();
    updateSampleControls();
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
        updateSampleControls();
        return;
    }
    m_backgroundSample = sample;
    updateSampleControls();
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
    const QColor opaque(color.rgb());
    m_customBackgroundColor = opaque;
    ModePalette &pal = m_modePalettes[size_t(CustomColor)];
    pal.primary = opaque;
    pal.secondary = opaque;
    pal.customized = (opaque != defaultModePalette(CustomColor).primary);
    pal.inverted = false;
    m_backgroundSample = CustomColor;
    updateSampleControls();
    update();
}

QColor AdaptiveCursorPreview::customBackgroundColor() const
{
    return m_customBackgroundColor;
}

void AdaptiveCursorPreview::setModePrimaryColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    const QColor opaque(color.rgb());
    ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    pal.primary = (m_backgroundSample == Panorama && pal.inverted) ? invertRgb(opaque) : opaque;
    pal.customized = true;
    if (m_backgroundSample == CustomColor) {
        m_customBackgroundColor = opaque;
    }
    refreshSampleComboIcons();
    updateColorControlButtons();
    update();
}

QColor AdaptiveCursorPreview::modePrimaryColor() const
{
    const ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    return (m_backgroundSample == Panorama && pal.inverted) ? invertRgb(pal.primary) : pal.primary;
}

void AdaptiveCursorPreview::setModeSecondaryColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    if (!pal.twoColor) {
        return;
    }
    const QColor opaque(color.rgb());
    pal.secondary = (m_backgroundSample == Panorama && pal.inverted) ? invertRgb(opaque) : opaque;
    pal.customized = true;
    refreshSampleComboIcons();
    updateColorControlButtons();
    update();
}

QColor AdaptiveCursorPreview::modeSecondaryColor() const
{
    const ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    return (m_backgroundSample == Panorama && pal.inverted) ? invertRgb(pal.secondary) : pal.secondary;
}

bool AdaptiveCursorPreview::currentModeSupportsSecondaryColor() const
{
    return m_modePalettes[size_t(m_backgroundSample)].twoColor;
}

void AdaptiveCursorPreview::invertModeColors()
{
    ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    if (m_backgroundSample == Panorama) {
        pal.inverted = !pal.inverted;
    } else {
        const ModePalette def = defaultModePalette(m_backgroundSample);
        pal.primary = invertRgb(pal.primary);
        if (pal.twoColor) {
            pal.secondary = invertRgb(pal.secondary);
        }
        pal.customized = (pal.primary != def.primary
                          || (pal.twoColor && pal.secondary != def.secondary));
        if (m_backgroundSample == CustomColor) {
            m_customBackgroundColor = pal.primary;
        }
    }
    refreshSampleComboIcons();
    updateColorControlButtons();
    update();
}

void AdaptiveCursorPreview::resetModeColors()
{
    m_modePalettes[size_t(m_backgroundSample)] = defaultModePalette(m_backgroundSample);
    if (m_backgroundSample == CustomColor) {
        m_customBackgroundColor = m_modePalettes[size_t(CustomColor)].primary;
    }
    refreshSampleComboIcons();
    updateColorControlButtons();
    update();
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

void AdaptiveCursorPreview::setShowInspectorBar(bool show)
{
    if (m_showInspectorBar == show) {
        return;
    }
    m_showInspectorBar = show;
    updateGeometry();
    update();
}

bool AdaptiveCursorPreview::showInspectorBar() const
{
    return m_showInspectorBar;
}

QRectF AdaptiveCursorPreview::canvasRect() const
{
    const int inspectorBlock = m_showInspectorBar ? 24 : 0;
    const int controlsHeight = m_controlsBar
        ? std::max(26, std::max(m_controlsBar->height(), m_controlsBar->sizeHint().height()))
        : 28;
    const qreal bottom = std::max<qreal>(60, height() - controlsHeight - inspectorBlock);
    return QRectF(0, 0, std::max<qreal>(80, width()), bottom);
}

QString AdaptiveCursorPreview::inspectorSummary() const
{
    return m_inspectorSummary;
}

QSize AdaptiveCursorPreview::minimumSizeHint() const
{
    return QSize(320, 210);
}

QSize AdaptiveCursorPreview::sizeHint() const
{
    return QSize(480, 280);
}

QIcon AdaptiveCursorPreview::makeColorSwatchIcon(const QColor &color) const
{
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const int pixelExtent = qRound(12.0 * dpr);
    QPixmap swatch(pixelExtent, pixelExtent);
    swatch.setDevicePixelRatio(dpr);
    swatch.fill(Qt::transparent);
    {
        QPainter painter(&swatch);
        QPen borderPen(palette().mid().color(), 1.0);
        borderPen.setCosmetic(true);
        painter.setPen(borderPen);
        painter.setBrush(color);
        const qreal inset = 0.5 / dpr;
        painter.drawRect(QRectF(inset, inset, 12.0 - 2.0 * inset, 12.0 - 2.0 * inset));
    }
    return QIcon(swatch);
}

QIcon AdaptiveCursorPreview::makeSamplePreviewIcon(BackgroundSample sample) const
{
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const int w = std::max(18, qRound(18.0 * dpr));
    const int h = std::max(12, qRound(12.0 * dpr));
    QImage sampleImg(w, h, QImage::Format_RGB32);
    const ModePalette &pal = m_modePalettes[size_t(sample)];
    paintBackgroundSample(sampleImg, sample, pal.primary, pal.secondary,
                          pal.customized, pal.inverted);

    QPixmap pix(w, h);
    pix.setDevicePixelRatio(dpr);
    pix.fill(Qt::transparent);
    {
        QPainter painter(&pix);
        const QRectF bounds(0.0, 0.0, 18.0, 12.0);
        painter.drawImage(bounds, sampleImg);
        QPen borderPen(palette().mid().color(), 1.0);
        borderPen.setCosmetic(true);
        painter.setPen(borderPen);
        painter.setBrush(Qt::NoBrush);
        const qreal inset = 0.5 / dpr;
        painter.drawRect(bounds.adjusted(inset, inset, -inset, -inset));
    }
    return QIcon(pix);
}

void AdaptiveCursorPreview::refreshSampleComboIcons()
{
    if (!m_sampleCombo) {
        return;
    }
    for (int i = 0; i < m_sampleCombo->count(); ++i) {
        const auto sample = static_cast<BackgroundSample>(m_sampleCombo->itemData(i).toInt());
        m_sampleCombo->setItemIcon(i, makeSamplePreviewIcon(sample));
    }
}

void AdaptiveCursorPreview::updateSampleControls()
{
    if (m_sampleCombo && m_backgroundSample != CustomColor) {
        const QSignalBlocker blocker(m_sampleCombo);
        for (int i = 0; i < m_sampleCombo->count(); ++i) {
            if (m_sampleCombo->itemData(i).toInt() == int(m_backgroundSample)) {
                m_sampleCombo->setCurrentIndex(i);
                break;
            }
        }
    }
    updateColorControlButtons();
}

void AdaptiveCursorPreview::updateColorControlButtons()
{
    const ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    const QColor shownPrimary = (m_backgroundSample == Panorama && pal.inverted)
        ? invertRgb(pal.primary)
        : pal.primary;
    const QColor shownSecondary = (m_backgroundSample == Panorama && pal.inverted)
        ? invertRgb(pal.secondary)
        : pal.secondary;

    if (m_pickColorButton) {
        const QString hex = shownPrimary.name().toUpper();
        m_pickColorButton->setIcon(makeColorSwatchIcon(shownPrimary));
        m_pickColorButton->setToolButtonStyle(
            m_compactColorButtons ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
        m_pickColorButton->setText(m_compactColorButtons ? QString() : hex);
        m_pickColorButton->setToolTip(
            pal.twoColor ? tr("Primary color (%1) — click to pick").arg(hex)
                         : tr("Background color (%1) — click to pick").arg(hex));
    }
    if (m_pickSecondaryColorButton) {
        m_pickSecondaryColorButton->setVisible(pal.twoColor);
        if (pal.twoColor) {
            const QString hex2 = shownSecondary.name().toUpper();
            m_pickSecondaryColorButton->setIcon(makeColorSwatchIcon(shownSecondary));
            m_pickSecondaryColorButton->setToolButtonStyle(
                m_compactColorButtons ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
            m_pickSecondaryColorButton->setText(m_compactColorButtons ? QString() : hex2);
            m_pickSecondaryColorButton->setToolTip(
                tr("Secondary color (%1) — click to pick").arg(hex2));
        }
    }
    if (m_invertColorsButton) {
        m_invertColorsButton->setCheckable(m_backgroundSample == Panorama);
        m_invertColorsButton->setChecked(m_backgroundSample == Panorama && pal.inverted);
    }
    if (m_resetColorsButton) {
        m_resetColorsButton->setVisible(pal.customized || pal.inverted);
    }
}

void AdaptiveCursorPreview::applyControlsBarStyle()
{
    if (!m_controlsBar) {
        return;
    }
    m_controlsBar->setStyleSheet(QStringLiteral(
        "QWidget#previewControlsBar {"
        "  background-color: palette(button);"
        "  border-top: 1px solid palette(mid);"
        "  border-bottom: 1px solid palette(mid);"
        "}"
        "QComboBox#previewSampleCombo {"
        "  border: none;"
        "  border-right: 1px solid palette(mid);"
        "  border-radius: 0px;"
        "  padding: 2px 6px;"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "}"
        "QComboBox#previewSampleCombo:hover {"
        "  background-color: palette(alternate-base);"
        "}"
        "QToolButton[stageActionButton=\"true\"] {"
        "  border: none;"
        "  border-radius: 0px;"
        "  padding: 3px 8px;"
        "  font-size: 8.6pt;"
        "  font-weight: 500;"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "}"
        "QToolButton[stageActionButton=\"true\"][joinedEdge=\"right\"] {"
        "  border-right: 1px solid palette(mid);"
        "}"
        "QToolButton[stageActionButton=\"true\"][joinedEdge=\"left\"] {"
        "  border-left: 1px solid palette(mid);"
        "}"
        "QToolButton[stageActionButton=\"true\"]:hover {"
        "  background-color: palette(alternate-base);"
        "}"
        "QToolButton[stageActionButton=\"true\"]:checked {"
        "  background-color: palette(highlight);"
        "  color: palette(highlighted-text);"
        "  font-weight: 600;"
        "}"));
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
    const ModePalette &pal = m_modePalettes[size_t(m_backgroundSample)];
    if (m_cachedIntegral && m_cachedSize == size && m_cachedSample == m_backgroundSample
        && m_cachedPrimaryColor == pal.primary
        && m_cachedSecondaryColor == pal.secondary
        && m_cachedCustomized == pal.customized
        && m_cachedInverted == pal.inverted) {
        return;
    }
    m_cachedBackground = QImage(size, QImage::Format_RGB32);
    paintBackgroundSample(m_cachedBackground, m_backgroundSample,
                          pal.primary, pal.secondary, pal.customized, pal.inverted);
    m_cachedIntegral = std::make_unique<CachedIntegral>(m_cachedBackground);
    m_cachedSize = size;
    m_cachedSample = m_backgroundSample;
    m_cachedPrimaryColor = pal.primary;
    m_cachedSecondaryColor = pal.secondary;
    m_cachedCustomized = pal.customized;
    m_cachedInverted = pal.inverted;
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
        const int next = (int(m_backgroundSample) + 1) % 8;
        setBackgroundSample(static_cast<BackgroundSample>(next));
        event->accept();
        return;
    }
    case Qt::Key_PageUp:
    case Qt::Key_BracketLeft: {
        const int prev = (int(m_backgroundSample) + 7) % 8;
        setBackgroundSample(static_cast<BackgroundSample>(prev));
        event->accept();
        return;
    }
    default:
        QWidget::keyPressEvent(event);
        return;
    }
}

void AdaptiveCursorPreview::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const bool compact = width() < 430;
    if (compact != m_compactColorButtons) {
        m_compactColorButtons = compact;
        updateColorControlButtons();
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
        applyControlsBarStyle();
        refreshSampleComboIcons();
        updateColorControlButtons();
    }
}

void AdaptiveCursorPreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter widgetPainter(this);
    widgetPainter.setRenderHint(QPainter::Antialiasing, true);
    widgetPainter.fillRect(rect(), palette().color(backgroundRole()));

    const QRectF canvasF = canvasRect();
    const QRect canvasInt = canvasF.toAlignedRect();
    if (canvasInt.width() <= 2 || canvasInt.height() <= 2) {
        return;
    }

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

    widgetPainter.save();
    widgetPainter.setClipRect(canvasInt);
    widgetPainter.drawImage(canvasInt.topLeft(), scene);

    if (m_backgroundSample == Panorama) {
        const ModePalette &panoPal = m_modePalettes[size_t(Panorama)];
        const std::array<QString, 7> topLabels = {
            tr("Dark"), tr("#808080"), tr("Gradient"), tr("Split"),
            tr("Checker"), tr("Dots"), tr("Light"),
        };
        const std::array<QString, 7> defaultBotLabels = {
            tr("Cobalt"), tr("Crimson"), tr("Spectrum"), tr("Hue Split"),
            tr("Chroma"), tr("Dots"), tr("Emerald"),
        };
        const std::array<QString, 7> customBotLabels = {
            tr("Color 1"), tr("Blend"), tr("Grad 1→2"), tr("Split 1|2"),
            tr("Checker"), tr("Dots"), tr("Color 2"),
        };
        const auto &botLabels = panoPal.customized ? customBotLabels : defaultBotLabels;
        QFont labelFont = widgetPainter.font();
        labelFont.setPointSizeF(std::max(7.5, labelFont.pointSizeF() - 1.5));
        widgetPainter.setFont(labelFont);
        const QFontMetrics labelFm(labelFont);

        const int midY = canvasInt.top() + canvasInt.height() / 2;
        widgetPainter.setPen(QColor(0, 0, 0, 70));
        widgetPainter.drawLine(canvasInt.left(), midY - 1, canvasInt.right(), midY - 1);
        widgetPainter.setPen(QColor(255, 255, 255, 115));
        widgetPainter.drawLine(canvasInt.left(), midY, canvasInt.right(), midY);

        for (int band = 0; band < 7; ++band) {
            const int x0 = canvasInt.left() + canvasInt.width() * band / 7;
            const int x1 = canvasInt.left() + canvasInt.width() * (band + 1) / 7;
            const int bandW = x1 - x0;
            const QRect topTagRect(x0, canvasInt.top(), bandW, 17);
            const QRect botTagRect(x0, canvasInt.bottom() - 16, bandW, 17);
            widgetPainter.fillRect(topTagRect, QColor(10, 14, 20, 185));
            widgetPainter.fillRect(botTagRect, QColor(10, 14, 20, 185));
            widgetPainter.setPen(Qt::white);
            const int textAvail = std::max(8, bandW - 4);
            widgetPainter.drawText(topTagRect, Qt::AlignCenter,
                                   labelFm.elidedText(topLabels[size_t(band)], Qt::ElideRight, textAvail));
            widgetPainter.drawText(botTagRect, Qt::AlignCenter,
                                   labelFm.elidedText(botLabels[size_t(band)], Qt::ElideRight, textAvail));
            if (band > 0) {
                widgetPainter.setPen(QColor(255, 255, 255, 45));
                widgetPainter.drawLine(x0, canvasInt.top(), x0, canvasInt.bottom());
            }
        }
    }
    widgetPainter.restore();

    if (m_showInspectorBar) {
        QColor borderColor = palette().mid().color();
        borderColor.setAlphaF(0.65f);
        widgetPainter.setPen(QPen(borderColor, 1.0));
        widgetPainter.setBrush(Qt::NoBrush);
        widgetPainter.drawRect(QRectF(canvasInt).adjusted(0.5, 0.5, -0.5, -0.5));

        // Draw flat, borderless live color & contrast readout below the canvas (KCM view).
        const int inspectorY = canvasInt.bottom() + 3;
        int textLeft = canvasInt.left() + 4;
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
                const QRectF swatchRect(textLeft, inspectorY + 4.0, 11.0, 11.0);
                widgetPainter.setPen(QPen(palette().mid().color(), 1.0));
                widgetPainter.setBrush(swatches[idx]);
                widgetPainter.drawRect(swatchRect);
                textLeft += 15;
            }
            textLeft += 4;
        }

        QFont infoFont = widgetPainter.font();
        infoFont.setPointSizeF(std::max(8.0, infoFont.pointSizeF() - 1.2));
        widgetPainter.setFont(infoFont);
        widgetPainter.setPen(palette().windowText().color());
        const int availInfoWidth = std::max(40, canvasInt.right() - textLeft - 2);
        const QString shownInfo = QFontMetrics(infoFont).elidedText(
            m_inspectorSummary, Qt::ElideRight, availInfoWidth);
        widgetPainter.drawText(
            QRect(textLeft, inspectorY, availInfoWidth, 20),
            Qt::AlignLeft | Qt::AlignVCenter,
            shownInfo);
    }
}
