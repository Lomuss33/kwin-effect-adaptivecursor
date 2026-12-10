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

#include <array>

class QBoxLayout;
class QButtonGroup;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFileSystemWatcher;
class QFormLayout;
class QFrame;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QSlider;
class QSplitter;
class QStackedWidget;
class QTimer;
class QVBoxLayout;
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
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void buildUi();
    void applyInitialWindowSize();
    void updateResponsiveLayout();
    void updateFormWrapping(bool stacked);
    void setBodyStacked(bool stacked);
    void updateHeaderLayout(int windowWidth);
    bool updatePanelLayout(int panelWidth);
    void relayoutScrollPages(bool forceInvalidate);
    void harmonizeFieldMetrics();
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

    // Header bar (single row when wide, title row + full-width action strip when narrow)
    QWidget *m_headerBar = nullptr;
    QVBoxLayout *m_headerRootLayout = nullptr;
    QHBoxLayout *m_headerTopLayout = nullptr;
    QFrame *m_headerActionStrip = nullptr;
    QGridLayout *m_headerActionGrid = nullptr;
    QVector<QPushButton *> m_headerActions;
    bool m_headerTwoRow = false;
    bool m_headerInitialized = false;
    QLabel *m_headerTitleLabel = nullptr;
    QLabel *m_headerLogoLabel = nullptr;
    QLabel *m_headerSubtitleLabel = nullptr;
    QLabel *m_kwinStatusPill = nullptr;
    QPushButton *m_enableEffectButton = nullptr;
    QPushButton *m_themeModeButton = nullptr;
    QPushButton *m_liveApplyButton = nullptr;
    QPushButton *m_revertButton = nullptr;
    QPushButton *m_defaultsButton = nullptr;
    QPushButton *m_applyButton = nullptr;

    // Split workspace & Left sticky stage + telemetry
    QSplitter *m_bodySplitter = nullptr;
    QWidget *m_stageColumn = nullptr;
    QWidget *m_controlsColumn = nullptr;
    bool m_bodyStacked = false;
    bool m_bodyInitialized = false;
    QFrame *m_stageBand = nullptr;
    QFrame *m_telemetryDock = nullptr;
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
    QScrollArea *m_presetsScroll = nullptr;
    QScrollArea *m_tuningScroll = nullptr;
    QScrollArea *m_systemScroll = nullptr;

    // Page 0: Presets & Style
    ProfileCard *m_smartCard = nullptr;
    ProfileCard *m_compactCard = nullptr;
    ProfileCard *m_exactCard = nullptr;
    ProfileCard *m_nativeCard = nullptr;
    QGridLayout *m_profileGrid = nullptr;
    QGridLayout *m_shapeGrid = nullptr;
    QComboBox *m_presetCombo = nullptr;
    QComboBox *m_userProfileCombo = nullptr;
    QPushButton *m_saveProfileButton = nullptr;
    QPushButton *m_deleteProfileButton = nullptr;
    QLabel *m_styleSummaryPill = nullptr;
    QButtonGroup *m_shapeGroup = nullptr;
    QPushButton *m_shapeNativeButton = nullptr;
    QPushButton *m_shapeMinimalButton = nullptr;
    QComboBox *m_renderModeCombo = nullptr;
    QComboBox *m_outlineStyleCombo = nullptr;
    QSlider *m_outlineWidthSlider = nullptr;
    QDoubleSpinBox *m_outlineWidthSpin = nullptr;
    QVector<QPushButton *> m_thicknessChips;
    QGridLayout *m_thicknessChipGrid = nullptr;
    QPushButton *m_presetsThemeButton = nullptr;

    // Page 1: Fine Tuning
    QLabel *m_spatialStatusPill = nullptr;
    QLabel *m_solverStatusPill = nullptr;
    QLabel *m_threshStatusPill = nullptr;
    QButtonGroup *m_granularityGroup = nullptr;
    QPushButton *m_granularityPerPixelBtn = nullptr;
    QPushButton *m_granularityRegionalBtn = nullptr;
    QPushButton *m_granularityWholeBtn = nullptr;
    QPushButton *m_granularityAutoBtn = nullptr;
    QGridLayout *m_granularityGrid = nullptr;
    QSlider *m_regionalRadiusSlider = nullptr;
    QDoubleSpinBox *m_regionalRadiusSpin = nullptr;
    QSlider *m_hysteresisSlider = nullptr;
    QDoubleSpinBox *m_hysteresisSpin = nullptr;
    QSlider *m_minContrastSlider = nullptr;
    QDoubleSpinBox *m_minContrastSpin = nullptr;
    QSlider *m_inversionStrengthSlider = nullptr;
    QDoubleSpinBox *m_inversionStrengthSpin = nullptr;
    QSlider *m_transitionSoftnessSlider = nullptr;
    QDoubleSpinBox *m_transitionSoftnessSpin = nullptr;
    QSlider *m_adaptiveThresholdSlider = nullptr;
    QDoubleSpinBox *m_adaptiveThresholdSpin = nullptr;
    QSlider *m_adaptiveSoftnessSlider = nullptr;
    QDoubleSpinBox *m_adaptiveSoftnessSpin = nullptr;
    QSlider *m_autoComplexitySlider = nullptr;
    QDoubleSpinBox *m_autoComplexitySpin = nullptr;

    // Page 2: Compositor & System
    QLabel *m_sysStateBadge = nullptr;
    QLabel *m_sysSupportValue = nullptr;
    QLabel *m_sysLoadedValue = nullptr;
    QLabel *m_sysConfigPathValue = nullptr;
    QPushButton *m_sysEnableButton = nullptr;
    QPushButton *m_sysReconfigureButton = nullptr;
    QPushButton *m_sysReloadButton = nullptr;
    QBoxLayout *m_sysButtonStrip = nullptr;
    QLabel *m_pipelinePassPill = nullptr;
    QGridLayout *m_pipelineStageGrid = nullptr;
    std::array<QFrame *, 4> m_pipelineStageCards{};
    std::array<QLabel *, 4> m_pipelineStageValues{};
    bool m_formsStacked = false;
    bool m_formsInitialized = false;
    bool m_inResponsiveUpdate = false;
    QVector<QFormLayout *> m_adaptiveForms;
    QLabel *m_pipelineFlowLabel = nullptr;
    QPlainTextEdit *m_iniExportEdit = nullptr;
    QPushButton *m_importIniButton = nullptr;
    QPushButton *m_copyIniButton = nullptr;
    QLabel *m_cliHintLabel = nullptr;
    QPushButton *m_copyCliButton = nullptr;
    QPushButton *m_sysThemeButton = nullptr;
    QLabel *m_sysThemeStatusLabel = nullptr;
};

} // namespace AdaptiveCursorApp
