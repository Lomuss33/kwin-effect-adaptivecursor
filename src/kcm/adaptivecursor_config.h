/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KCModule>

#include <memory>

namespace Ui
{
class AdaptiveCursorConfigForm;
}

class AdaptiveCursorConfigModule final : public KCModule
{
    Q_OBJECT

public:
    AdaptiveCursorConfigModule(QObject *parent, const KPluginMetaData &data);
    ~AdaptiveCursorConfigModule() override;

    void load() override;
    void save() override;
    void defaults() override;

private:
    struct ProfileValues {
        int geometryMode;
        int renderMode;
        int outlineStyle;
        double outlineWidth;
        int decisionGranularity;
        double minimumContrast;
        double transitionSoftness;
        double inversionStrength;
        double adaptiveThreshold;
        double adaptiveSoftness;
        double regionalRadius;
        double decisionHysteresis;
        double automaticComplexityThreshold;
    };

    void applyPreset(int preset);
    void applyCustomProfile(const ProfileValues &profile);
    void applyCompactRecommended();
    void restoreNativeCursor();
    void markCustom();
    void syncThicknessSlider();
    void syncQuickPresetButtons();
    void setAdvancedExpanded(bool expanded);
    void openCursorThemeSettings();
    void enableEffectInKwin();
    void refreshSupportStatus();
    void updatePreview();

    std::unique_ptr<Ui::AdaptiveCursorConfigForm> m_ui;
    bool m_applyingPreset = false;
};
