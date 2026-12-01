/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_config.h"
#include "ui_adaptivecursor_config.h"

#include "adaptivecursorconfig.h"

#include <KPluginFactory>
#include <QDBusConnection>
#include <QDBusInterface>

AdaptiveCursorConfigModule::AdaptiveCursorConfigModule(QObject *parent,
                                                       const KPluginMetaData &data)
    : KCModule(parent, data)
    , m_ui(std::make_unique<Ui::AdaptiveCursorConfigForm>())
{
    KWin::AdaptiveCursorConfig::instance(KSharedConfig::openConfig());
    m_ui->setupUi(widget());
    addConfig(KWin::AdaptiveCursorConfig::self(), widget());

    connect(m_ui->kcfg_Preset, &QComboBox::currentIndexChanged,
            this, &AdaptiveCursorConfigModule::applyPreset);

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

    const auto refreshPreview = [this]() {
        updatePreview();
    };
    connect(m_ui->kcfg_GeometryMode, &QComboBox::currentIndexChanged,
            this, refreshPreview);
    connect(m_ui->kcfg_RenderMode, &QComboBox::currentIndexChanged,
            this, refreshPreview);
    connect(m_ui->kcfg_OutlineStyle, &QComboBox::currentIndexChanged,
            this, refreshPreview);
    connect(m_ui->kcfg_OutlineWidth, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshPreview);
    connect(m_ui->kcfg_DecisionGranularity, &QComboBox::currentIndexChanged,
            this, refreshPreview);
    connect(m_ui->kcfg_MinimumContrast, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshPreview);
    connect(m_ui->kcfg_InversionStrength, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, refreshPreview);
    updatePreview();
}

AdaptiveCursorConfigModule::~AdaptiveCursorConfigModule() = default;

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
}

void AdaptiveCursorConfigModule::markCustom()
{
    constexpr int CustomPreset = 4;
    if (!m_applyingPreset && m_ui->kcfg_Preset->currentIndex() != CustomPreset) {
        // Do not block the combo-box signal: KConfigDialogManager must also
        // persist Preset=Custom, not only update the visible widget.
        m_ui->kcfg_Preset->setCurrentIndex(CustomPreset);
    }
}

void AdaptiveCursorConfigModule::save()
{
    KCModule::save();

    // KWin watches its effect configuration, but explicitly requesting the
    // effect reconfigure makes changes take effect immediately on Plasma 6.8.
    QDBusInterface effects(QStringLiteral("org.kde.KWin"),
                           QStringLiteral("/Effects"),
                           QStringLiteral("org.kde.kwin.Effects"),
                           QDBusConnection::sessionBus());
    effects.call(QStringLiteral("reconfigureEffect"), QStringLiteral("adaptivecursor"));
}

K_PLUGIN_CLASS_WITH_JSON(AdaptiveCursorConfigModule, "metadata.json")

#include "adaptivecursor_config.moc"
