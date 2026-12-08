/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_config.h"
#include "ui_adaptivecursor_config.h"

#include "adaptivecursorconfig.h"

#include <KConfigGroup>
#include <KPluginFactory>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QProcess>
#include <QSignalBlocker>
#include <QStandardPaths>

#include <cmath>

namespace
{

constexpr int CustomPreset = 4;
constexpr int ExactInversionPreset = 0;
constexpr int SmartContrastPreset = 6;

bool approxEqual(double first, double second)
{
    return std::abs(first - second) < 0.001;
}

} // namespace

AdaptiveCursorConfigModule::AdaptiveCursorConfigModule(QObject *parent,
                                                       const KPluginMetaData &data)
    : KCModule(parent, data)
    , m_ui(std::make_unique<Ui::AdaptiveCursorConfigForm>())
{
    KWin::AdaptiveCursorConfig::instance(KSharedConfig::openConfig(QStringLiteral("kwinrc")));
    m_ui->setupUi(widget());
    addConfig(KWin::AdaptiveCursorConfig::self(), widget());

    const QIcon logoIcon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg"));
    if (!logoIcon.isNull()) {
        m_ui->headerIconLabel->setPixmap(logoIcon.pixmap(42, 42));
    }
    QFont titleFont = m_ui->headerTitleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2.5);
    m_ui->headerTitleLabel->setFont(titleFont);

    QFont advancedFont = m_ui->advancedToggleButton->font();
    advancedFont.setBold(true);
    m_ui->advancedToggleButton->setFont(advancedFont);

    QFont footerFont = m_ui->compatibilityLabel->font();
    footerFont.setPointSizeF(std::max(8.0, footerFont.pointSizeF() - 0.5));
    m_ui->compatibilityLabel->setFont(footerFont);

    const auto applyMutedRole = [](QLabel *label) {
        QPalette pal = label->palette();
        QColor muted = pal.color(QPalette::WindowText);
        muted.setAlphaF(0.75f);
        pal.setColor(QPalette::WindowText, muted);
        label->setPalette(pal);
    };
    applyMutedRole(m_ui->descriptionLabel);
    applyMutedRole(m_ui->compatibilityLabel);

    m_ui->quickProfilesGroup->setStyleSheet(QStringLiteral(
        "QGroupBox#quickProfilesGroup QPushButton {"
        "  padding: 6px 10px;"
        "  border-radius: 6px;"
        "  border: 1px solid palette(mid);"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "}"
        "QGroupBox#quickProfilesGroup QPushButton:hover {"
        "  border-color: palette(highlight);"
        "  background-color: palette(alternate-base);"
        "}"
        "QGroupBox#quickProfilesGroup QPushButton:checked {"
        "  border: 2px solid palette(highlight);"
        "  background-color: palette(alternate-base);"
        "}"
        "QFrame#modeStatusFrame {"
        "  border-radius: 5px;"
        "  border: 1px solid palette(mid);"
        "  background-color: palette(base);"
        "}"));

    setAdvancedExpanded(false);
    m_ui->supportWarningFrame->setVisible(false);
    m_ui->effectDisabledFrame->setVisible(false);
    m_ui->nativeCursorStatusLabel->setVisible(false);

    connect(m_ui->kcfg_Preset, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::applyPreset);

    connect(m_ui->smartContrastButton, &QPushButton::clicked, this, [this]() {
        m_ui->kcfg_Preset->setCurrentIndex(SmartContrastPreset);
        syncQuickPresetButtons();
    });
    connect(m_ui->compactRecommendedButton, &QPushButton::clicked,
            this, &AdaptiveCursorConfigModule::applyCompactRecommended);
    connect(m_ui->exactInversionButton, &QPushButton::clicked, this, [this]() {
        m_ui->kcfg_Preset->setCurrentIndex(ExactInversionPreset);
        syncQuickPresetButtons();
    });
    connect(m_ui->restoreNativeButton, &QPushButton::clicked,
            this, &AdaptiveCursorConfigModule::restoreNativeCursor);

    connect(m_ui->advancedToggleButton, &QToolButton::toggled,
            this, &AdaptiveCursorConfigModule::setAdvancedExpanded);
    connect(m_ui->configureCursorThemeButton, &QPushButton::clicked,
            this, &AdaptiveCursorConfigModule::openCursorThemeSettings);
    connect(m_ui->enableEffectButton, &QPushButton::clicked,
            this, &AdaptiveCursorConfigModule::enableEffectInKwin);

    connect(m_ui->outlineWidthSlider, &QSlider::valueChanged, this, [this](int steps) {
        QDoubleSpinBox *const widthSpinBox = m_ui->kcfg_OutlineWidth;
        widthSpinBox->setValue(steps * 0.25);
    });
    connect(m_ui->kcfg_OutlineWidth, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::syncThicknessSlider);

    // Once a user edits an individual control, the selection is no longer a
    // named preset. Custom intentionally remains persisted index 4; Ultimate
    // and Smart Contrast are appended at 5 and 6 to preserve persisted values.
    connect(m_ui->kcfg_GeometryMode, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_RenderMode, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_OutlineStyle, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_OutlineWidth, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_DecisionGranularity, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_MinimumContrast, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_TransitionSoftness, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_InversionStrength, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_AdaptiveThreshold, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_AdaptiveSoftness, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_RegionalRadius, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_DecisionHysteresis, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);
    connect(m_ui->kcfg_AutomaticComplexityThreshold, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &AdaptiveCursorConfigModule::markCustom);

    const auto refreshUi = [this]() {
        syncQuickPresetButtons();
        updatePreview();
    };
    connect(m_ui->kcfg_Preset, &QComboBox::currentIndexChanged, this, refreshUi);
    connect(m_ui->kcfg_GeometryMode, &QComboBox::currentIndexChanged, this, refreshUi);
    connect(m_ui->kcfg_RenderMode, &QComboBox::currentIndexChanged, this, refreshUi);
    connect(m_ui->kcfg_OutlineStyle, &QComboBox::currentIndexChanged, this, refreshUi);
    connect(m_ui->kcfg_OutlineWidth, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_DecisionGranularity, &QComboBox::currentIndexChanged, this, refreshUi);
    connect(m_ui->kcfg_MinimumContrast, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_TransitionSoftness, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_InversionStrength, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_AdaptiveThreshold, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_AdaptiveSoftness, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_RegionalRadius, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_DecisionHysteresis, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);
    connect(m_ui->kcfg_AutomaticComplexityThreshold, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshUi);

    syncThicknessSlider();
    syncQuickPresetButtons();
    updatePreview();
    refreshSupportStatus();
}

AdaptiveCursorConfigModule::~AdaptiveCursorConfigModule() = default;

void AdaptiveCursorConfigModule::load()
{
    // Reparse shared kwinrc from disk so reopening or reloading the KCM
    // always reflects external edits from the Studio app or kwriteconfig6.
    auto *cfg = KWin::AdaptiveCursorConfig::self();
    if (const auto shared = cfg->sharedConfig()) {
        shared->reparseConfiguration();
    }
    cfg->read();
    m_applyingPreset = true;
    KCModule::load();
    m_applyingPreset = false;
    syncThicknessSlider();
    syncQuickPresetButtons();
    updatePreview();
    refreshSupportStatus();
}

void AdaptiveCursorConfigModule::defaults()
{
    m_applyingPreset = true;
    KCModule::defaults();
    m_applyingPreset = false;
    applyPreset(m_ui->kcfg_Preset->currentIndex());
}

void AdaptiveCursorConfigModule::applyPreset(int preset)
{
    constexpr int CustomPreset = 4;
    if (m_applyingPreset || preset == CustomPreset) {
        return;
    }

    m_applyingPreset = true;
    // Every named preset assigns every output-affecting field. This prevents a
    // stale Custom value from surviving behind a named preset label.
    switch (preset) {
    case 0: // Windows Inverted — exact legacy RGB complement.
        m_ui->kcfg_GeometryMode->setCurrentIndex(0);
        m_ui->kcfg_RenderMode->setCurrentIndex(1);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(4);
        m_ui->kcfg_OutlineWidth->setValue(0);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(0);
        m_ui->kcfg_MinimumContrast->setValue(3.0);
        m_ui->kcfg_TransitionSoftness->setValue(0.08);
        m_ui->kcfg_InversionStrength->setValue(1.0);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.08);
        m_ui->kcfg_RegionalRadius->setValue(6.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.0);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    case 1: // Maximum Contrast
        m_ui->kcfg_GeometryMode->setCurrentIndex(0);
        m_ui->kcfg_RenderMode->setCurrentIndex(2);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(3);
        m_ui->kcfg_OutlineWidth->setValue(2);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(0);
        m_ui->kcfg_MinimumContrast->setValue(7.0);
        m_ui->kcfg_TransitionSoftness->setValue(0.15);
        m_ui->kcfg_InversionStrength->setValue(1.0);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.06);
        m_ui->kcfg_RegionalRadius->setValue(6.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.02);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    case 2: // Adaptive — Recommended
        m_ui->kcfg_GeometryMode->setCurrentIndex(0);
        m_ui->kcfg_RenderMode->setCurrentIndex(4);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(0);
        m_ui->kcfg_OutlineWidth->setValue(1);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(3);
        m_ui->kcfg_MinimumContrast->setValue(4.5);
        m_ui->kcfg_TransitionSoftness->setValue(0.15);
        m_ui->kcfg_InversionStrength->setValue(1.0);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.08);
        m_ui->kcfg_RegionalRadius->setValue(6.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.02);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    case 3: // Minimal
        m_ui->kcfg_GeometryMode->setCurrentIndex(1);
        m_ui->kcfg_RenderMode->setCurrentIndex(3);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(0);
        m_ui->kcfg_OutlineWidth->setValue(1);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(1);
        m_ui->kcfg_MinimumContrast->setValue(3.0);
        m_ui->kcfg_TransitionSoftness->setValue(0.12);
        m_ui->kcfg_InversionStrength->setValue(0.90);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.10);
        m_ui->kcfg_RegionalRadius->setValue(5.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.02);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    case 5: // Ultimate Adaptive — coherent high-contrast fallback.
        m_ui->kcfg_GeometryMode->setCurrentIndex(1);
        m_ui->kcfg_RenderMode->setCurrentIndex(4);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(5);
        m_ui->kcfg_OutlineWidth->setValue(1);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(3);
        m_ui->kcfg_MinimumContrast->setValue(4.5);
        m_ui->kcfg_TransitionSoftness->setValue(0.0);
        m_ui->kcfg_InversionStrength->setValue(1.0);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.0);
        m_ui->kcfg_RegionalRadius->setValue(6.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.02);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    case 6: // Smart Contrast — inverted fill plus locally split binary edge.
        m_ui->kcfg_GeometryMode->setCurrentIndex(1);
        m_ui->kcfg_RenderMode->setCurrentIndex(1);
        m_ui->kcfg_OutlineStyle->setCurrentIndex(7);
        m_ui->kcfg_OutlineWidth->setValue(1);
        m_ui->kcfg_DecisionGranularity->setCurrentIndex(1);
        m_ui->kcfg_MinimumContrast->setValue(4.5);
        m_ui->kcfg_TransitionSoftness->setValue(0.0);
        m_ui->kcfg_InversionStrength->setValue(1.0);
        m_ui->kcfg_AdaptiveThreshold->setValue(0.18);
        m_ui->kcfg_AdaptiveSoftness->setValue(0.0);
        m_ui->kcfg_RegionalRadius->setValue(3.0);
        m_ui->kcfg_DecisionHysteresis->setValue(0.02);
        m_ui->kcfg_AutomaticComplexityThreshold->setValue(0.18);
        break;
    default:
        break;
    }
    m_applyingPreset = false;
    syncThicknessSlider();
    syncQuickPresetButtons();
    updatePreview();
}

void AdaptiveCursorConfigModule::applyCustomProfile(const ProfileValues &profile)
{
    m_applyingPreset = true;
    QComboBox *const geometry = m_ui->kcfg_GeometryMode;
    QComboBox *const render = m_ui->kcfg_RenderMode;
    QComboBox *const outline = m_ui->kcfg_OutlineStyle;
    QDoubleSpinBox *const width = m_ui->kcfg_OutlineWidth;
    QComboBox *const granularity = m_ui->kcfg_DecisionGranularity;
    QDoubleSpinBox *const minContrast = m_ui->kcfg_MinimumContrast;
    QDoubleSpinBox *const transition = m_ui->kcfg_TransitionSoftness;
    QDoubleSpinBox *const inversion = m_ui->kcfg_InversionStrength;
    QDoubleSpinBox *const threshold = m_ui->kcfg_AdaptiveThreshold;
    QDoubleSpinBox *const softness = m_ui->kcfg_AdaptiveSoftness;
    QDoubleSpinBox *const radius = m_ui->kcfg_RegionalRadius;
    QDoubleSpinBox *const hysteresis = m_ui->kcfg_DecisionHysteresis;
    QDoubleSpinBox *const complexity = m_ui->kcfg_AutomaticComplexityThreshold;

    geometry->setCurrentIndex(profile.geometryMode);
    render->setCurrentIndex(profile.renderMode);
    outline->setCurrentIndex(profile.outlineStyle);
    width->setValue(profile.outlineWidth);
    granularity->setCurrentIndex(profile.decisionGranularity);
    minContrast->setValue(profile.minimumContrast);
    transition->setValue(profile.transitionSoftness);
    inversion->setValue(profile.inversionStrength);
    threshold->setValue(profile.adaptiveThreshold);
    softness->setValue(profile.adaptiveSoftness);
    radius->setValue(profile.regionalRadius);
    hysteresis->setValue(profile.decisionHysteresis);
    complexity->setValue(profile.automaticComplexityThreshold);
    m_applyingPreset = false;

    m_ui->kcfg_Preset->setCurrentIndex(::CustomPreset);
    syncThicknessSlider();
    syncQuickPresetButtons();
    updatePreview();
}

void AdaptiveCursorConfigModule::applyCompactRecommended()
{
    applyCustomProfile({
        1,    // Minimal geometry
        1,    // Exact RGB inversion
        7,    // Local Adaptive B/W
        2.0,  // 2 logical px
        1,    // Regional
        4.5,  // Minimum contrast
        0.0,  // Transition softness
        1.0,  // Inversion strength
        0.18, // Adaptive threshold
        0.0,  // Adaptive softness
        3.0,  // Regional radius
        0.02, // Decision hysteresis
        0.18, // Automatic complexity threshold
    });
}

void AdaptiveCursorConfigModule::restoreNativeCursor()
{
    applyCustomProfile({
        0,    // Native geometry
        0,    // Native cursor
        4,    // No perimeter
        0.0,  // 0 logical px
        0,    // Per pixel
        4.5,  // Minimum contrast
        0.15, // Transition softness
        1.0,  // Inversion strength
        0.18, // Adaptive threshold
        0.08, // Adaptive softness
        6.0,  // Regional radius
        0.0,  // Decision hysteresis
        0.18, // Automatic complexity threshold
    });
}

void AdaptiveCursorConfigModule::syncThicknessSlider()
{
    const QSignalBlocker blocker(m_ui->outlineWidthSlider);
    m_ui->outlineWidthSlider->setValue(qRound(m_ui->kcfg_OutlineWidth->value() * 4.0));
}

void AdaptiveCursorConfigModule::syncQuickPresetButtons()
{
    const int preset = m_ui->kcfg_Preset->currentIndex();
    const bool isCompact = preset == ::CustomPreset
        && m_ui->kcfg_GeometryMode->currentIndex() == 1
        && m_ui->kcfg_RenderMode->currentIndex() == 1
        && m_ui->kcfg_OutlineStyle->currentIndex() == 7
        && approxEqual(m_ui->kcfg_OutlineWidth->value(), 2.0)
        && m_ui->kcfg_DecisionGranularity->currentIndex() == 1
        && approxEqual(m_ui->kcfg_RegionalRadius->value(), 3.0)
        && approxEqual(m_ui->kcfg_DecisionHysteresis->value(), 0.02)
        && approxEqual(m_ui->kcfg_InversionStrength->value(), 1.0);
    const bool isNative = m_ui->kcfg_RenderMode->currentIndex() == 0;

    const QSignalBlocker b1(m_ui->smartContrastButton);
    const QSignalBlocker b2(m_ui->compactRecommendedButton);
    const QSignalBlocker b3(m_ui->exactInversionButton);
    const QSignalBlocker b4(m_ui->restoreNativeButton);

    m_ui->smartContrastButton->setChecked(preset == ::SmartContrastPreset);
    m_ui->compactRecommendedButton->setChecked(isCompact);
    m_ui->exactInversionButton->setChecked(preset == ::ExactInversionPreset);
    m_ui->restoreNativeButton->setChecked(isNative);

    if (isNative) {
        m_ui->modeStatusLabel->setText(
            tr("Active profile: Native cursor pass-through — click Apply to restore the standard desktop pointer."));
    } else if (isCompact) {
        m_ui->modeStatusLabel->setText(
            tr("Active profile: Compact Recommended (Custom) — Minimal arrow, exact RGB inversion, 2.00 px split B/W edge."));
    } else if (preset == ::SmartContrastPreset) {
        m_ui->modeStatusLabel->setText(
            tr("Active profile: Smart Contrast — Minimal arrow, exact RGB inversion, 1.00 px split B/W edge."));
    } else if (preset == ::ExactInversionPreset) {
        m_ui->modeStatusLabel->setText(
            tr("Active profile: Exact Inversion — Windows-style RGB complement with no perimeter."));
    } else {
        m_ui->modeStatusLabel->setText(
            tr("Active profile: %1 • %2 px perimeter.")
                .arg(m_ui->kcfg_Preset->currentText())
                .arg(m_ui->kcfg_OutlineWidth->value(), 0, 'f', 2));
    }
}

void AdaptiveCursorConfigModule::setAdvancedExpanded(bool expanded)
{
    m_ui->advancedContainer->setVisible(expanded);
    m_ui->advancedToggleButton->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    if (m_ui->advancedToggleButton->isChecked() != expanded) {
        const QSignalBlocker blocker(m_ui->advancedToggleButton);
        m_ui->advancedToggleButton->setChecked(expanded);
    }
}

void AdaptiveCursorConfigModule::openCursorThemeSettings()
{
    m_ui->nativeCursorStatusLabel->setVisible(false);

    const QString kcmshell = QStandardPaths::findExecutable(QStringLiteral("kcmshell6"));
    if (!kcmshell.isEmpty()
        && QProcess::startDetached(kcmshell, {QStringLiteral("kcm_cursortheme")})) {
        return;
    }

    const QString systemsettings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
    if (!systemsettings.isEmpty()
        && QProcess::startDetached(systemsettings, {QStringLiteral("kcm_cursortheme")})) {
        return;
    }

    m_ui->nativeCursorStatusLabel->setText(
        tr("Could not launch KDE Cursor Theme settings automatically. Open System Settings → Colors & Themes → Cursors, or run plasma-apply-cursortheme."));
    m_ui->nativeCursorStatusLabel->setVisible(true);
}

void AdaptiveCursorConfigModule::enableEffectInKwin()
{
    auto kwinConfig = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    KConfigGroup plugins(kwinConfig, QStringLiteral("Plugins"));
    plugins.writeEntry(QStringLiteral("adaptivecursorEnabled"), true);
    kwinConfig->sync();

    QDBusInterface effects(QStringLiteral("org.kde.KWin"),
                           QStringLiteral("/Effects"),
                           QStringLiteral("org.kde.kwin.Effects"),
                           QDBusConnection::sessionBus());
    if (effects.isValid()) {
        effects.setTimeout(500);
        const QDBusReply<bool> loaded = effects.call(
            QStringLiteral("loadEffect"), QStringLiteral("adaptivecursor"));
        if (loaded.isValid() && loaded.value()) {
            effects.call(QStringLiteral("reconfigureEffect"), QStringLiteral("adaptivecursor"));
        } else {
            m_ui->effectDisabledLabel->setText(
                tr("<b>Effect is currently disabled:</b> KWin could not load Adaptive Cursor automatically. Enable it in Desktop Effects and click Apply."));
        }
    }
    refreshSupportStatus();
}

void AdaptiveCursorConfigModule::refreshSupportStatus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_ui->supportWarningFrame->setVisible(false);
        m_ui->effectDisabledFrame->setVisible(false);
        return;
    }

    QDBusInterface effects(QStringLiteral("org.kde.KWin"),
                           QStringLiteral("/Effects"),
                           QStringLiteral("org.kde.kwin.Effects"),
                           bus);
    if (!effects.isValid()) {
        m_ui->supportWarningFrame->setVisible(false);
        m_ui->effectDisabledFrame->setVisible(false);
        return;
    }

    effects.setTimeout(300);
    const QDBusReply<bool> supportedReply = effects.call(
        QStringLiteral("isEffectSupported"), QStringLiteral("adaptivecursor"));
    const bool unsupported = supportedReply.isValid() && !supportedReply.value();
    m_ui->supportWarningFrame->setVisible(unsupported);

    if (unsupported) {
        m_ui->effectDisabledFrame->setVisible(false);
        return;
    }

    const QDBusReply<bool> loadedReply = effects.call(
        QStringLiteral("isEffectLoaded"), QStringLiteral("adaptivecursor"));
    m_ui->effectDisabledFrame->setVisible(loadedReply.isValid() && !loadedReply.value());
}

void AdaptiveCursorConfigModule::updatePreview()
{
    m_ui->appearancePreview->setConfiguration(
        m_ui->kcfg_GeometryMode->currentIndex(),
        m_ui->kcfg_RenderMode->currentIndex(),
        m_ui->kcfg_OutlineStyle->currentIndex(),
        m_ui->kcfg_OutlineWidth->value(),
        m_ui->kcfg_DecisionGranularity->currentIndex(),
        m_ui->kcfg_MinimumContrast->value(),
        m_ui->kcfg_InversionStrength->value());
    m_ui->appearancePreview->setAdvancedConfiguration(
        m_ui->kcfg_RegionalRadius->value(),
        m_ui->kcfg_DecisionHysteresis->value(),
        m_ui->kcfg_AdaptiveThreshold->value(),
        m_ui->kcfg_AdaptiveSoftness->value(),
        m_ui->kcfg_TransitionSoftness->value(),
        m_ui->kcfg_AutomaticComplexityThreshold->value());
}

void AdaptiveCursorConfigModule::markCustom()
{
    constexpr int CustomPreset = 4;
    if (!m_applyingPreset && m_ui->kcfg_Preset->currentIndex() != CustomPreset) {
        // Do not block the combo-box signal: KConfigDialogManager must also
        // persist Preset=Custom, not only update the visible widget.
        m_ui->kcfg_Preset->setCurrentIndex(CustomPreset);
    }
    syncQuickPresetButtons();
}

void AdaptiveCursorConfigModule::save()
{
    KCModule::save();

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        // KWin watches its effect configuration, but explicitly requesting the
        // effect reconfigure makes changes take effect immediately on Plasma 6.8.
        QDBusInterface effects(QStringLiteral("org.kde.KWin"),
                               QStringLiteral("/Effects"),
                               QStringLiteral("org.kde.kwin.Effects"),
                               bus);
        if (effects.isValid()) {
            effects.setTimeout(300);
            effects.call(QStringLiteral("reconfigureEffect"), QStringLiteral("adaptivecursor"));
        }
    }
    refreshSupportStatus();
}

K_PLUGIN_CLASS_WITH_JSON(AdaptiveCursorConfigModule, "metadata.json")

#include "adaptivecursor_config.moc"
