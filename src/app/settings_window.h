/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "cursor_presets.h"
#include "user_profiles.h"

#include <QByteArray>
#include <QMainWindow>
#include <QPalette>
#include <QVector>

class QButtonGroup;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QFileSystemWatcher;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTimer;
class AdaptiveCursorPreview;

namespace AdaptiveCursorApp
{

class ContrastScopeWidget;
class PixelLoupeWidget;
class ProfileCard;

class SettingsWindow final : public QMainWindow
{
    Q_OBJECT

public:
    enum ThemeMode {
        SystemTheme = 0,
        StudioDarkTheme = 1,
        DaylightTheme = 2,
    };

    explicit SettingsWindow(QWidget *parent = nullptr);
    ~SettingsWindow() override;

    [[nodiscard]] CursorSettingsState currentState() const;
    [[nodiscard]] bool isLiveApplyEnabled() const;
    [[nodiscard]] bool hasUnsavedChanges() const;
    [[nodiscard]] ThemeMode themeMode() const;

public Q_SLOTS:
    void loadFromDisk();
    bool saveAndApply();
    void revertChanges();
    void restoreDefaults();
    void refreshCompositorStatus();
    void setThemeMode(ThemeMode mode);
    void refreshUserProfilesCombo();
    bool applyUserProfileByName(const QString &name);
    bool importIniText(const QString &iniText, QString *error = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void setupShortcuts();
    QWidget *buildHeaderBar();
    QWidget *buildPreviewStageColumn();
    QWidget *buildControlsColumn();
    QWidget *buildPresetsPage();
    QWidget *buildTuningPage();
    QWidget *buildSystemPage();
    void applyPaletteStyling();

    void applyStateToWidgets(const CursorSettingsState &state);
    void applyNamedPreset(int presetIndex);
    void onIndividualControlChanged();
    void commitPendingChange();
    void syncDerivedUi();
    void updateStageBadge();
    void updateActionButtons();
    void updateContextualEnablement();
    void updatePipelineAndIniExport();
    void syncUserProfileSelection();
    void saveCurrentAsUserProfile();
    void deleteSelectedUserProfile();
    void openImportIniDialog();
    void copyIniSnippet();
    void setupConfigWatcher();
    void ensureKwinrcWatched();
    void onExternalConfigSignal();
    void flushPendingExternalReload();
    void openCursorThemeSettings();
    void enableEffectInKwin();
    void triggerKwinReconfigure();

    CursorSettingsState m_state;
    CursorSettingsState m_savedState;
    QVector<NamedUserProfile> m_userProfiles;
    bool m_updatingWidgets = false;
    bool m_liveApply = true;
    bool m_effectLoaded = false;
    bool m_effectSupported = true;
    bool m_kwinAvailable = false;
    bool m_modalDialogOpen = false;
    bool m_pendingExternalReload = false;
    ThemeMode m_themeMode = SystemTheme;
    QPalette m_systemPalette;

    QTimer *m_liveApplyTimer = nullptr;
    QFileSystemWatcher *m_configWatcher = nullptr;
    QTimer *m_externalReloadTimer = nullptr;
    QByteArray m_lastKwinrcBytes;
    QString m_watchedConfigDir;
    QString m_watchedKwinrcPath;

    // Header bar
    QLabel *m_headerLogoLabel = nullptr;
    QLabel *m_kwinStatusPill = nullptr;
    QPushButton *m_enableEffectButton = nullptr;
    QPushButton *m_themeModeButton = nullptr;
    QPushButton *m_liveApplyButton = nullptr;
    QPushButton *m_revertButton = nullptr;
    QPushButton *m_defaultsButton = nullptr;
    QPushButton *m_applyButton = nullptr;

    // Left sticky stage + telemetry
    QLabel *m_stageModeBadge = nullptr;
    AdaptiveCursorPreview *m_preview = nullptr;
    PixelLoupeWidget *m_pixelLoupe = nullptr;
    ContrastScopeWidget *m_contrastScope = nullptr;

    // Navigation & pages
    QFrame *m_tabContainer = nullptr;
    QButtonGroup *m_tabGroup = nullptr;
    QPushButton *m_tabPresetsButton = nullptr;
    QPushButton *m_tabTuningButton = nullptr;
    QPushButton *m_tabSystemButton = nullptr;
    QStackedWidget *m_pagesStack = nullptr;

    // Page 0: Presets & Style
    ProfileCard *m_smartCard = nullptr;
    ProfileCard *m_compactCard = nullptr;
    ProfileCard *m_exactCard = nullptr;
    ProfileCard *m_nativeCard = nullptr;
    QComboBox *m_presetCombo = nullptr;
    QComboBox *m_userProfileCombo = nullptr;
    QPushButton *m_saveProfileButton = nullptr;
    QPushButton *m_deleteProfileButton = nullptr;
    QButtonGroup *m_shapeGroup = nullptr;
    QPushButton *m_shapeNativeButton = nullptr;
    QPushButton *m_shapeMinimalButton = nullptr;
    QComboBox *m_renderModeCombo = nullptr;
    QComboBox *m_outlineStyleCombo = nullptr;
    QSlider *m_outlineWidthSlider = nullptr;
    QDoubleSpinBox *m_outlineWidthSpin = nullptr;

    // Page 1: Fine Tuning
    QButtonGroup *m_granularityGroup = nullptr;
    QPushButton *m_granularityPerPixelBtn = nullptr;
    QPushButton *m_granularityRegionalBtn = nullptr;
    QPushButton *m_granularityWholeBtn = nullptr;
    QPushButton *m_granularityAutoBtn = nullptr;
    QSlider *m_regionalRadiusSlider = nullptr;
    QDoubleSpinBox *m_regionalRadiusSpin = nullptr;
    QDoubleSpinBox *m_hysteresisSpin = nullptr;
    QSlider *m_minContrastSlider = nullptr;
    QDoubleSpinBox *m_minContrastSpin = nullptr;
    QSlider *m_inversionStrengthSlider = nullptr;
    QDoubleSpinBox *m_inversionStrengthSpin = nullptr;
    QDoubleSpinBox *m_transitionSoftnessSpin = nullptr;
    QDoubleSpinBox *m_adaptiveThresholdSpin = nullptr;
    QDoubleSpinBox *m_adaptiveSoftnessSpin = nullptr;
    QDoubleSpinBox *m_autoComplexitySpin = nullptr;

    // Page 2: Compositor & System
    QLabel *m_sysSupportValue = nullptr;
    QLabel *m_sysLoadedValue = nullptr;
    QLabel *m_sysConfigPathValue = nullptr;
    QPushButton *m_sysEnableButton = nullptr;
    QPushButton *m_sysReconfigureButton = nullptr;
    QPushButton *m_sysReloadButton = nullptr;
    QLabel *m_pipelineFlowLabel = nullptr;
    QPlainTextEdit *m_iniExportEdit = nullptr;
    QPushButton *m_importIniButton = nullptr;
    QPushButton *m_copyIniButton = nullptr;
    QPushButton *m_sysThemeButton = nullptr;
    QLabel *m_sysThemeStatusLabel = nullptr;
};

} // namespace AdaptiveCursorApp
