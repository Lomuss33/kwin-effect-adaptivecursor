/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"
#include "adaptivecursorconfig.h"
#include "profile_card.h"
#include "settings_window.h"
#include "telemetry_widgets.h"
#include "user_profiles.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

#include <cstdlib>

class TestAdaptiveCursorApp final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_configDir.isValid());
        qputenv("XDG_CONFIG_HOME", m_configDir.path().toUtf8());
        qputenv("XDG_RUNTIME_DIR", m_configDir.path().toUtf8());
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    }

    void studioWorkflowAndPersistence()
    {
        AdaptiveCursorApp::SettingsWindow window;
        QCOMPARE(window.currentState().preset, 2);
        QVERIFY(window.isLiveApplyEnabled());

        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("pagesStack"));
        auto *tabPresets = window.findChild<QPushButton *>(QStringLiteral("tabPresetsButton"));
        auto *tabTuning = window.findChild<QPushButton *>(QStringLiteral("tabTuningButton"));
        auto *tabSystem = window.findChild<QPushButton *>(QStringLiteral("tabSystemButton"));
        auto *smartCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("smartProfileCard"));
        auto *compactCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("compactProfileCard"));
        auto *nativeCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("nativeProfileCard"));
        auto *liveApplyBtn = window.findChild<QPushButton *>(QStringLiteral("liveApplyButton"));
        auto *revertBtn = window.findChild<QPushButton *>(QStringLiteral("revertButton"));
        auto *applyBtn = window.findChild<QPushButton *>(QStringLiteral("applyButton"));
        auto *defaultsBtn = window.findChild<QPushButton *>(QStringLiteral("defaultsButton"));
        auto *radiusSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("regionalRadiusSpin"));
        auto *widthSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("outlineWidthSpin"));
        auto *widthSlider = window.findChild<QSlider *>(QStringLiteral("outlineWidthSlider"));
        auto *preview = window.findChild<AdaptiveCursorPreview *>(QStringLiteral("appearancePreview"));
        auto *loupe = window.findChild<AdaptiveCursorApp::PixelLoupeWidget *>(QStringLiteral("pixelLoupeWidget"));
        auto *scope = window.findChild<AdaptiveCursorApp::ContrastScopeWidget *>(QStringLiteral("contrastScopeWidget"));
        auto *pipelineLabel = window.findChild<QLabel *>(QStringLiteral("pipelineFlowLabel"));
        auto *iniEdit = window.findChild<QPlainTextEdit *>(QStringLiteral("iniExportEdit"));
        auto *themeBtn = window.findChild<QPushButton *>(QStringLiteral("themeModeButton"));

        QVERIFY(stack && tabPresets && tabTuning && tabSystem);
        QVERIFY(smartCard && compactCard && nativeCard && liveApplyBtn && revertBtn && applyBtn && defaultsBtn);
        QVERIFY(radiusSpin && widthSpin && widthSlider && preview && loupe && scope && pipelineLabel && iniEdit && themeBtn);

        // Live Apply persists Compact Bold automatically after debounce
        compactCard->click();
        QCOMPARE(window.currentState().preset, 4);
        QCOMPARE(window.currentState().outlineWidth, 2.0);
        QVERIFY(compactCard->isChecked());
        QVERIFY(!smartCard->isChecked());

        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);
        {
            auto cfg = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
            cfg->reparseConfiguration();
            const KConfigGroup group(cfg, QStringLiteral("Effect-adaptivecursor"));
            QCOMPARE(group.readEntry("Preset", -1), 4);
            QCOMPARE(group.readEntry("OutlineWidth", -1.0), 2.0);
        }

        // Disable Live Apply, edit Smart Contrast, verify dirty + Revert + manual Apply
        liveApplyBtn->click();
        QVERIFY(!window.isLiveApplyEnabled());
        smartCard->click();
        QCOMPARE(window.currentState().preset, 6);
        QVERIFY(window.hasUnsavedChanges());
        QVERIFY(revertBtn->isEnabled());

        revertBtn->click();
        QCOMPARE(window.currentState().preset, 4);
        QCOMPARE(window.currentState().outlineWidth, 2.0);
        QVERIFY(!window.hasUnsavedChanges());

        smartCard->click();
        QVERIFY(applyBtn->isEnabled());
        applyBtn->click();
        QVERIFY(!window.hasUnsavedChanges());
        {
            auto cfg = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
            cfg->reparseConfiguration();
            const KConfigGroup group(cfg, QStringLiteral("Effect-adaptivecursor"));
            QCOMPARE(group.readEntry("Preset", -1), 6);
            QCOMPARE(group.readEntry("OutlineWidth", 1.0), 1.0);
        }

        // Tab switching, spinbox-to-slider sync & fine tuning
        widthSpin->setValue(2.75);
        QCOMPARE(window.currentState().preset, 4);
        QCOMPARE(widthSlider->value(), 11);

        tabTuning->click();
        QCOMPARE(stack->currentIndex(), 1);
        radiusSpin->setValue(8.0);
        QCOMPARE(window.currentState().preset, 4);
        QCOMPARE(window.currentState().regionalRadius, 8.0);

        tabSystem->click();
        QCOMPARE(stack->currentIndex(), 2);
        QVERIFY(pipelineLabel->text().contains(QStringLiteral("Regional Stats")));
        QVERIFY(iniEdit->toPlainText().contains(QStringLiteral("[Effect-adaptivecursor]")));

        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::SystemTheme);
        themeBtn->click();
        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        themeBtn->click();
        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::DaylightTheme);
        themeBtn->click();
        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::SystemTheme);
        themeBtn->click();
        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);

        // Theme preference persists independently in adaptivecursorrc.
        {
            AdaptiveCursorApp::SettingsWindow reopened;
            QCOMPARE(reopened.themeMode(), AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        }
        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::SystemTheme);

        tabPresets->click();
        QCOMPARE(stack->currentIndex(), 0);

        // External kwinrc edits (from KCM or kwriteconfig6) must bypass KSharedConfig cache on Reload
        {
            KConfig extCfg(m_configDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
            KConfigGroup extGroup(&extCfg, QStringLiteral("Effect-adaptivecursor"));
            extGroup.writeEntry("Preset", 4);
            extGroup.writeEntry("OutlineWidth", 3.5);
            QVERIFY(extCfg.sync());
        }
        auto *sysReloadBtn = window.findChild<QPushButton *>(QStringLiteral("sysReloadButton"));
        QVERIFY(sysReloadBtn);
        sysReloadBtn->click();
        QCOMPARE(window.currentState().preset, 4);
        QCOMPARE(window.currentState().outlineWidth, 3.5);

        // Restore Native & Defaults
        nativeCard->click();
        QCOMPARE(window.currentState().renderMode, 0);
        defaultsBtn->click();
        QCOMPARE(window.currentState().preset, 2);
        QCOMPARE(window.currentState().renderMode, 4);

        auto *stageModeBadge = window.findChild<QLabel *>(QStringLiteral("stageModeBadge"));
        QVERIFY(stageModeBadge);
        QCOMPARE(stageModeBadge->textFormat(), Qt::PlainText);
    }

    void customProfilesIniImportAndLiveWatcher()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));

        AdaptiveCursorApp::SettingsWindow window;
        auto *iniEdit = window.findChild<QPlainTextEdit *>(QStringLiteral("iniExportEdit"));
        auto *userProfileCombo = window.findChild<QComboBox *>(QStringLiteral("userProfileCombo"));
        auto *saveProfileBtn = window.findChild<QPushButton *>(QStringLiteral("saveProfileButton"));
        auto *deleteProfileBtn = window.findChild<QPushButton *>(QStringLiteral("deleteProfileButton"));
        auto *importIniBtn = window.findChild<QPushButton *>(QStringLiteral("importIniButton"));
        auto *nativeCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("nativeProfileCard"));
        QVERIFY(iniEdit && userProfileCombo && saveProfileBtn && deleteProfileBtn && importIniBtn && nativeCard);

        // Invalid INI snippet leaves current state unchanged and returns descriptive error
        const AdaptiveCursorApp::CursorSettingsState beforeBadIni = window.currentState();
        QString iniError;
        QVERIFY(!window.importIniText(QStringLiteral("[OtherGroup]\nRenderMode=1\n"), &iniError));
        QVERIFY(!iniError.isEmpty());
        QVERIFY(window.currentState().equals(beforeBadIni));

        // Valid INI snippet applies and updates INI export
        iniError.clear();
        const QString snippet = QStringLiteral(
            "[Effect-adaptivecursor]\n"
            "RenderMode=1\n"
            "OutlineStyle=7\n"
            "OutlineWidth=2.50\n"
            "RegionalRadius=9.0\n");
        QVERIFY2(window.importIniText(snippet, &iniError), qPrintable(iniError));
        QVERIFY(iniError.isEmpty());
        QCOMPARE(window.currentState().renderMode, 1);
        QCOMPARE(window.currentState().outlineStyle, 7);
        QCOMPARE(window.currentState().outlineWidth, 2.5);
        QCOMPARE(window.currentState().regionalRadius, 9.0);
        QVERIFY(iniEdit->toPlainText().contains(QStringLiteral("OutlineWidth=2.50")));
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);

        // Saved custom user profiles: list, select, auto-clear on divergence, and delete
        AdaptiveCursorApp::CursorSettingsState gamingState = AdaptiveCursorApp::compactRecommendedState();
        gamingState.outlineWidth = 3.75;
        QString saveErr;
        QVERIFY2(AdaptiveCursorApp::saveUserProfile(QStringLiteral("Gaming"), gamingState, &saveErr), qPrintable(saveErr));
        window.refreshUserProfilesCombo();
        QCOMPARE(userProfileCombo->count(), 2);
        QCOMPARE(userProfileCombo->itemText(1), QStringLiteral("Gaming"));
        QVERIFY(!deleteProfileBtn->isEnabled());

        userProfileCombo->setCurrentIndex(1);
        QCOMPARE(window.currentState().outlineWidth, 3.75);
        QCOMPARE(userProfileCombo->currentIndex(), 1);
        QVERIFY(deleteProfileBtn->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);

        // Diverging back to Native clears user profile selection & disables Delete
        nativeCard->click();
        QCOMPARE(window.currentState().renderMode, 0);
        QCOMPARE(userProfileCombo->currentIndex(), 0);
        QVERIFY(!deleteProfileBtn->isEnabled());

        // Selecting and deleting custom profile removes it from adaptivecursorrc
        userProfileCombo->setCurrentIndex(1);
        QCOMPARE(window.currentState().outlineWidth, 3.75);
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);
        deleteProfileBtn->click();
        QCOMPARE(userProfileCombo->count(), 1);
        QVERIFY(!deleteProfileBtn->isEnabled());
        QVERIFY(!AdaptiveCursorApp::findUserProfile(QStringLiteral("Gaming")).has_value());

        // External write to kwinrc triggers automatic QFileSystemWatcher reload when clean
        AdaptiveCursorApp::SettingsWindow watcherWindow;
        QCoreApplication::processEvents();
        QVERIFY(!watcherWindow.hasUnsavedChanges());
        {
            KConfig extCfg(m_configDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
            KConfigGroup extGroup(&extCfg, QStringLiteral("Effect-adaptivecursor"));
            extGroup.writeEntry("Preset", 4);
            extGroup.writeEntry("OutlineWidth", 4.25);
            QVERIFY(extCfg.sync());
        }
        QTRY_COMPARE_WITH_TIMEOUT(watcherWindow.currentState().outlineWidth, 4.25, 2500);
        QVERIFY(!watcherWindow.hasUnsavedChanges());

        // External [ToggleBackup] in adaptivecursorrc survives setThemeMode() cleanly
        {
            KConfig extAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            KConfigGroup backupGroup(&extAppCfg, QStringLiteral("ToggleBackup"));
            backupGroup.writeEntry("Preset", 6);
            backupGroup.writeEntry("OutlineWidth", 2.75);
            QVERIFY(extAppCfg.sync());
        }
        watcherWindow.setThemeMode(AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        {
            KConfig checkAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            const KConfigGroup backupGroup(&checkAppCfg, QStringLiteral("ToggleBackup"));
            QCOMPARE(backupGroup.readEntry("Preset", -1), 6);
            QCOMPARE(backupGroup.readEntry("OutlineWidth", -1.0), 2.75);
        }
    }

    void applyOverwritesExternalEditAfterDirtyState()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));

        AdaptiveCursorApp::SettingsWindow window;
        auto *smartCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("smartProfileCard"));
        auto *liveApplyBtn = window.findChild<QPushButton *>(QStringLiteral("liveApplyButton"));
        auto *applyBtn = window.findChild<QPushButton *>(QStringLiteral("applyButton"));
        auto *widthSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("outlineWidthSpin"));
        QVERIFY(smartCard && liveApplyBtn && applyBtn && widthSpin);

        smartCard->click();
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);
        QCOMPARE(window.currentState().renderMode, 1);

        liveApplyBtn->click();
        QVERIFY(!window.isLiveApplyEnabled());

        // Make an unsaved local edit so m_dirty blocks external auto-reload,
        // then simulate an external kwinrc change to a different key + [Plugins] / [ToggleBackup].
        widthSpin->setValue(3.5);
        QVERIFY(window.hasUnsavedChanges());
        {
            KConfig extCfg(m_configDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
            KConfigGroup extEffect(&extCfg, QStringLiteral("Effect-adaptivecursor"));
            extEffect.writeEntry("RenderMode", 0);
            KConfigGroup extPlugins(&extCfg, QStringLiteral("Plugins"));
            extPlugins.writeEntry("adaptivecursorEnabled", true);
            QVERIFY(extCfg.sync());

            KConfig extAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            KConfigGroup backupGroup(&extAppCfg, QStringLiteral("ToggleBackup"));
            backupGroup.writeEntry("Preset", 6);
            QVERIFY(extAppCfg.sync());
        }

        // Let any queued QFileSystemWatcher delivery settle without clobbering dirty state.
        QCoreApplication::processEvents();
        QVERIFY(window.hasUnsavedChanges());

        applyBtn->click();
        QVERIFY(!window.hasUnsavedChanges());

        {
            KConfig checkCfg(m_configDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
            const KConfigGroup checkEffect(&checkCfg, QStringLiteral("Effect-adaptivecursor"));
            QCOMPARE(checkEffect.readEntry("RenderMode", -1), 1);
            QCOMPARE(checkEffect.readEntry("OutlineWidth", -1.0), 3.5);
            const KConfigGroup checkPlugins(&checkCfg, QStringLiteral("Plugins"));
            QCOMPARE(checkPlugins.readEntry("adaptivecursorEnabled", false), true);

            KConfig checkAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            const KConfigGroup backupGroup(&checkAppCfg, QStringLiteral("ToggleBackup"));
            QCOMPARE(backupGroup.readEntry("Preset", -1), 6);
        }
    }

    void nativeSwitchUpdatesToggleBackupAndEnablementMatchesShader()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));

        AdaptiveCursorApp::SettingsWindow window;
        auto *compactCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("compactProfileCard"));
        auto *exactCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("exactProfileCard"));
        auto *nativeCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("nativeProfileCard"));
        auto *presetCombo = window.findChild<QComboBox *>(QStringLiteral("presetCombo"));
        auto *applyBtn = window.findChild<QPushButton *>(QStringLiteral("applyButton"));
        auto *regionalRadiusSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("regionalRadiusSpin"));
        auto *hysteresisSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("hysteresisSpin"));
        auto *autoComplexitySpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("autoComplexitySpin"));
        auto *adaptiveThresholdSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("adaptiveThresholdSpin"));
        auto *adaptiveSoftnessSpin = window.findChild<QDoubleSpinBox *>(QStringLiteral("adaptiveSoftnessSpin"));

        QVERIFY(compactCard && exactCard && nativeCard && presetCombo && applyBtn);
        QVERIFY(regionalRadiusSpin && hysteresisSpin && autoComplexitySpin);
        QVERIFY(adaptiveThresholdSpin && adaptiveSoftnessSpin);

        // Switching from an active profile to Native persists [ToggleBackup] for --toggle.
        compactCard->click();
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);
        nativeCard->click();
        QTRY_VERIFY_WITH_TIMEOUT(!window.hasUnsavedChanges(), 1000);
        {
            KConfig checkAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            const KConfigGroup backupGroup(&checkAppCfg, QStringLiteral("ToggleBackup"));
            QCOMPARE(backupGroup.readEntry("RenderMode", -1), 1);
            QCOMPARE(backupGroup.readEntry("OutlineWidth", -1.0), 2.0);
        }

        // Saving again while already in Native must not overwrite [ToggleBackup].
        QString err;
        QVERIFY2(window.importIniText(QStringLiteral("[Effect-adaptivecursor]\nRenderMode=0\nOutlineWidth=4.0\n"), &err),
                 qPrintable(err));
        applyBtn->click();
        QVERIFY(!window.hasUnsavedChanges());
        {
            KConfig checkAppCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            const KConfigGroup backupGroup(&checkAppCfg, QStringLiteral("ToggleBackup"));
            QCOMPARE(backupGroup.readEntry("RenderMode", -1), 1);
            QCOMPARE(backupGroup.readEntry("OutlineWidth", -1.0), 2.0);
        }

        // Contextual Fine Tuning enablement matches active GPU shader paths:
        // Windows Inverted (renderMode=1, outlineStyle=4): no analysis or adaptive edge.
        exactCard->click();
        QVERIFY(!regionalRadiusSpin->isEnabled());
        QVERIFY(!hysteresisSpin->isEnabled());
        QVERIFY(!autoComplexitySpin->isEnabled());
        QVERIFY(!adaptiveThresholdSpin->isEnabled());
        QVERIFY(!adaptiveSoftnessSpin->isEnabled());

        // Maximum Contrast (renderMode=2, outlineStyle=3, Per Pixel granularity=0):
        // analysis hysteresis and threshold apply per-pixel; regional/softness do not.
        presetCombo->setCurrentIndex(1);
        QVERIFY(!regionalRadiusSpin->isEnabled());
        QVERIFY(hysteresisSpin->isEnabled());
        QVERIFY(!autoComplexitySpin->isEnabled());
        QVERIFY(adaptiveThresholdSpin->isEnabled());
        QVERIFY(!adaptiveSoftnessSpin->isEnabled());

        // Adaptive Recommended (renderMode=4, outlineStyle=0, Automatic granularity=3):
        // full analysis + adaptive edge controls are active.
        presetCombo->setCurrentIndex(2);
        QVERIFY(regionalRadiusSpin->isEnabled());
        QVERIFY(hysteresisSpin->isEnabled());
        QVERIFY(autoComplexitySpin->isEnabled());
        QVERIFY(adaptiveThresholdSpin->isEnabled());
        QVERIFY(adaptiveSoftnessSpin->isEnabled());
    }

    void initialWindowLayoutFitsWithoutVerticalScrollbarAndWideStage()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));

        AdaptiveCursorApp::SettingsWindow window;
        window.show();
        QCoreApplication::processEvents();

        auto *splitter = window.findChild<QSplitter *>(QStringLiteral("studioBodySplitter"));
        auto *preview = window.findChild<AdaptiveCursorPreview *>(QStringLiteral("appearancePreview"));
        auto *stageCard = window.findChild<QFrame *>(QStringLiteral("stageCard"));
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("pagesStack"));
        auto *tabPresets = window.findChild<QPushButton *>(QStringLiteral("tabPresetsButton"));
        auto *tabTuning = window.findChild<QPushButton *>(QStringLiteral("tabTuningButton"));
        auto *tabSystem = window.findChild<QPushButton *>(QStringLiteral("tabSystemButton"));
        auto *presetsScroll = window.findChild<QScrollArea *>(QStringLiteral("presetsScrollArea"));
        auto *tuningScroll = window.findChild<QScrollArea *>(QStringLiteral("tuningScrollArea"));
        auto *systemScroll = window.findChild<QScrollArea *>(QStringLiteral("systemScrollArea"));
        auto *desktopCard = window.findChild<QFrame *>(QStringLiteral("desktopPointerCard"));
        auto *threshCard = window.findChild<QFrame *>(QStringLiteral("threshCard"));
        auto *iniCard = window.findChild<QFrame *>(QStringLiteral("iniExportCard"));
        auto *chip2px = window.findChild<QPushButton *>(QStringLiteral("thicknessChip_3"));

        QVERIFY(splitter && preview && stageCard && stack && tabPresets && tabTuning && tabSystem);
        QVERIFY(presetsScroll && tuningScroll && systemScroll);
        QVERIFY(desktopCard && threshCard && iniCard && chip2px);

        QVERIFY2(window.width() >= 1040,
                 qPrintable(QStringLiteral("window.width=%1").arg(window.width())));
        QVERIFY2(preview->width() >= 480,
                 qPrintable(QStringLiteral("preview.width=%1").arg(preview->width())));
        QVERIFY2(stack->width() >= 480,
                 qPrintable(QStringLiteral("stack.width=%1").arg(stack->width())));

        auto *headerLogo = window.findChild<QLabel *>(QStringLiteral("headerLogoLabel"));
        auto *applyBtn = window.findChild<QPushButton *>(QStringLiteral("applyButton"));
        auto *copyCliBtn = window.findChild<QPushButton *>(QStringLiteral("copyCliButton"));
        auto *cliBar = window.findChild<QFrame *>(QStringLiteral("cliShortcutBar"));
        auto *iniEdit = window.findChild<QPlainTextEdit *>(QStringLiteral("iniExportEdit"));
        auto *styleForm = window.findChild<QFormLayout *>(QStringLiteral("styleFormLayout"));
        QVERIFY(headerLogo && applyBtn && copyCliBtn && cliBar && iniEdit && styleForm);
        QVERIFY2(headerLogo->mapTo(&window, QPoint(0, 0)).x() > applyBtn->mapTo(&window, QPoint(0, 0)).x(),
                 "Expected header logo on the far right end past action buttons");
        QVERIFY(!preview->showInspectorBar());
        QCOMPARE(styleForm->rowWrapPolicy(), QFormLayout::DontWrapRows);
        std::array<QFrame *, 4> pipelineStages{};
        for (size_t i = 0; i < 4; ++i) {
            pipelineStages[i] = window.findChild<QFrame *>(QStringLiteral("pipelineStage_%1").arg(int(i)));
            QVERIFY(pipelineStages[i] != nullptr);
        }

        const auto windowBottom = [&](QWidget *w) {
            return w->mapTo(&window, QPoint(0, w->height() - 1)).y();
        };

        const auto verifyZeroScrollAndParity = [&](const char *label) {
            tabPresets->click();
            QCoreApplication::processEvents();
            QCOMPARE(presetsScroll->verticalScrollBar()->maximum(), 0);
            QVERIFY2(std::abs(windowBottom(stageCard) - windowBottom(desktopCard)) <= 4,
                     qPrintable(QStringLiteral("%1 Tab0 parity stage=%2 right=%3")
                                    .arg(QString::fromLatin1(label))
                                    .arg(windowBottom(stageCard))
                                    .arg(windowBottom(desktopCard))));

            tabTuning->click();
            QCoreApplication::processEvents();
            QCOMPARE(tuningScroll->verticalScrollBar()->maximum(), 0);
            QVERIFY2(std::abs(windowBottom(stageCard) - windowBottom(threshCard)) <= 4,
                     qPrintable(QStringLiteral("%1 Tab1 parity stage=%2 right=%3")
                                    .arg(QString::fromLatin1(label))
                                    .arg(windowBottom(stageCard))
                                    .arg(windowBottom(threshCard))));

            tabSystem->click();
            QCoreApplication::processEvents();
            QCOMPARE(systemScroll->verticalScrollBar()->maximum(), 0);
            QVERIFY2(cliBar->mapTo(&window, QPoint(0, 0)).y() < iniEdit->mapTo(&window, QPoint(0, 0)).y(),
                     "Expected Copy CLI strip above Config Snippet");
            QVERIFY2(iniEdit->height() <= 120,
                     qPrintable(QStringLiteral("iniEdit->height()=%1").arg(iniEdit->height())));
            QVERIFY2(std::abs(windowBottom(stageCard) - windowBottom(iniCard)) <= 4,
                     qPrintable(QStringLiteral("%1 Tab2 parity stage=%2 right=%3")
                                    .arg(QString::fromLatin1(label))
                                    .arg(windowBottom(stageCard))
                                    .arg(windowBottom(iniCard))));
        };

        verifyZeroScrollAndParity("Default");

        tabPresets->click();
        QCoreApplication::processEvents();
        chip2px->click();
        QCOMPARE(window.currentState().outlineWidth, 2.0);
        QVERIFY(chip2px->isChecked());

        // Compact half-screen / small-laptop size stacks form labels cleanly and keeps pipeline in bounds.
        tabSystem->click();
        QCoreApplication::processEvents();
        window.resize(800, 600);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), QSize(800, 600));
        QCOMPARE(styleForm->rowWrapPolicy(), QFormLayout::WrapAllRows);
        QVERIFY2(pipelineStages[2]->mapTo(&window, QPoint(0, 0)).y()
                     > pipelineStages[0]->mapTo(&window, QPoint(0, 0)).y(),
                 "Expected 2x2 pipeline grid in compact mode");
        for (QFrame *stage : pipelineStages) {
            QVERIFY(stage->isVisible());
            const QRect stageRect(stage->mapTo(&window, QPoint(0, 0)), stage->size());
            QVERIFY2(window.rect().contains(stageRect),
                     qPrintable(QStringLiteral("%1 (%2,%3 %4x%5) outside window %6x%7")
                                    .arg(stage->objectName())
                                    .arg(stageRect.x())
                                    .arg(stageRect.y())
                                    .arg(stageRect.width())
                                    .arg(stageRect.height())
                                    .arg(window.width())
                                    .arg(window.height())));
        }
        auto *sampleCombo = preview->findChild<QComboBox *>(QStringLiteral("previewSampleCombo"));
        auto *pickBtn = preview->findChild<QToolButton *>(QStringLiteral("previewPickColorButton"));
        auto *invertBtn = preview->findChild<QToolButton *>(QStringLiteral("previewInvertColorsButton"));
        auto *centerBtn = preview->findChild<QToolButton *>(QStringLiteral("previewCenterButton"));
        QVERIFY(sampleCombo && pickBtn && invertBtn && centerBtn);
        for (QWidget *w : {static_cast<QWidget *>(sampleCombo),
                           static_cast<QWidget *>(pickBtn),
                           static_cast<QWidget *>(invertBtn),
                           static_cast<QWidget *>(centerBtn)}) {
            QVERIFY(preview->rect().contains(QRect(w->mapTo(preview, QPoint(0, 0)), w->size())));
        }

        // Large desktop size returns labels beside controls with zero scrollbars and flush bottom parity.
        window.resize(1440, 860);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        QCOMPARE(styleForm->rowWrapPolicy(), QFormLayout::DontWrapRows);
        verifyZeroScrollAndParity("Large");
    }

    void responsiveStackingFullBleedAndSharpCorners()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));

        AdaptiveCursorApp::SettingsWindow window;
        window.show();
        QCoreApplication::processEvents();

        auto *splitter = window.findChild<QSplitter *>(QStringLiteral("studioBodySplitter"));
        auto *stageCard = window.findChild<QFrame *>(QStringLiteral("stageCard"));
        auto *preview = window.findChild<AdaptiveCursorPreview *>(QStringLiteral("appearancePreview"));
        auto *dock = window.findChild<QFrame *>(QStringLiteral("telemetryDock"));
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("pagesStack"));
        auto *profileGrid = window.findChild<QFrame *>(QStringLiteral("profileGrid"));
        auto *granStrip = window.findChild<QFrame *>(QStringLiteral("granularitySegmentedBox"));
        auto *smartCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("smartProfileCard"));
        auto *compactCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("compactProfileCard"));
        auto *applyBtn = window.findChild<QPushButton *>(QStringLiteral("applyButton"));
        auto *headerTitle = window.findChild<QLabel *>(QStringLiteral("headerTitleLabel"));
        auto *tabTuning = window.findChild<QPushButton *>(QStringLiteral("tabTuningButton"));
        QVERIFY(splitter && stageCard && preview && dock && stack && profileGrid && granStrip);
        QVERIFY(smartCard && compactCard && applyBtn && headerTitle && tabTuning);
        // Missing KI18n arguments expand into long diagnostic markers on some
        // versions and can force the entire scroll page wider than its viewport.
        for (int i = 0; i < 6; ++i) {
            auto *chip = window.findChild<QPushButton *>(QStringLiteral("thicknessChip_%1").arg(i));
            QVERIFY(chip);
            QVERIFY2(!chip->text().contains(QStringLiteral("I18N_ARGUMENT_MISSING")), qPrintable(chip->text()));
            QVERIFY(chip->text().endsWith(QStringLiteral(" px")));
        }


        const auto topLeftIn = [](QWidget *w, QWidget *ancestor) { return w->mapTo(ancestor, QPoint(0, 0)); };

        // Wide: side-by-side columns, single-row header, full-bleed stage and strips.
        QCOMPARE(splitter->orientation(), Qt::Horizontal);
        QCOMPARE(topLeftIn(preview, stageCard).x(), 0);
        QCOMPARE(preview->width(), stageCard->width());
        QCOMPARE(dock->width(), stageCard->width());
        QCOMPARE(topLeftIn(profileGrid, stack).x(), 0);
        QVERIFY2(std::abs(applyBtn->mapTo(&window, QPoint(0, 0)).y() - headerTitle->mapTo(&window, QPoint(0, 0)).y()) < 20,
                 "Expected actions in the title row on wide windows");

        // Every style-sheet rule uses sharp 90-degree corners.
        const QRegularExpression roundedRule(QStringLiteral("border-radius:\\s*[1-9]"));
        QVERIFY(!window.styleSheet().contains(roundedRule));
        auto *controlsBar = preview->findChild<QWidget *>(QStringLiteral("previewControlsBar"));
        QVERIFY(controlsBar && !controlsBar->styleSheet().contains(roundedRule));
        QVERIFY(controlsBar->testAttribute(Qt::WA_StyledBackground));

        // Narrow: stage stacks above controls, header actions wrap below the title,
        // grids reflow to one column, and nothing overflows horizontally.
        window.resize(380, 720);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        QCOMPARE(window.width(), 380);
        QCOMPARE(splitter->orientation(), Qt::Vertical);
        QVERIFY(stack->mapTo(&window, QPoint(0, 0)).y() > stageCard->mapTo(&window, QPoint(0, 0)).y());
        QCOMPARE(stageCard->width(), window.width());
        QCOMPARE(stack->width(), window.width());
        QVERIFY2(applyBtn->mapTo(&window, QPoint(0, 0)).y() > headerTitle->mapTo(&window, QPoint(0, 0)).y() + 20,
                 "Expected header actions on their own row in narrow windows");
        QCOMPARE(compactCard->mapTo(&window, QPoint(0, 0)).x(), smartCard->mapTo(&window, QPoint(0, 0)).x());
        QVERIFY(compactCard->mapTo(&window, QPoint(0, 0)).y() > smartCard->mapTo(&window, QPoint(0, 0)).y());
        QVERIFY(!tabTuning->text().contains(QLatin1Char(' ')));

        for (int page = 0; page < stack->count(); ++page) {
            stack->setCurrentIndex(page);
            QCoreApplication::processEvents();
            auto *scroll = qobject_cast<QScrollArea *>(stack->currentWidget());
            QVERIFY(scroll && scroll->widget());
            const int viewportW = scroll->viewport()->width();
            const auto controls = scroll->widget()->findChildren<QWidget *>();
            for (QWidget *w : controls) {
                if (!w->isVisible() || !(qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w)
                                         || qobject_cast<QDoubleSpinBox *>(w) || qobject_cast<QSlider *>(w))) {
                    continue;
                }
                const int right = w->mapTo(scroll->viewport(), QPoint(w->width(), 0)).x();
                QVERIFY2(right <= viewportW,
                         qPrintable(QStringLiteral("page %1: %2 right=%3 exceeds viewport %4")
                                        .arg(page)
                                        .arg(w->objectName())
                                        .arg(right)
                                        .arg(viewportW)));
            }
        }
        stack->setCurrentIndex(1);
        QCoreApplication::processEvents();
        auto *tuningScroll = qobject_cast<QScrollArea *>(stack->currentWidget());
        QVERIFY(tuningScroll && tuningScroll->widget());
        QCOMPARE(granStrip->width(), tuningScroll->widget()->width());
        stack->setCurrentIndex(0);

        // Back to wide restores the side-by-side split.
        window.resize(1200, 760);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        QCOMPARE(splitter->orientation(), Qt::Horizontal);
        QVERIFY(stack->mapTo(&window, QPoint(0, 0)).x() > stageCard->mapTo(&window, QPoint(0, 0)).x());
    }

    void reclickingActiveChoiceKeepsNamedPreset()
    {
        AdaptiveCursorApp::SettingsWindow window;
        auto *smartCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("smartProfileCard"));
        QVERIFY(smartCard);
        smartCard->click();
        QCOMPARE(window.currentState().preset, AdaptiveCursorApp::SmartContrastPresetIndex);

        // Checkable thickness chips: re-clicking the active one keeps it selected.
        QPushButton *activeChip = nullptr;
        const auto buttons = window.findChildren<QPushButton *>();
        for (QPushButton *chip : buttons) {
            if (chip->objectName().startsWith(QLatin1String("thicknessChip_")) && chip->isChecked()) {
                activeChip = chip;
            }
        }
        QVERIFY(activeChip);
        activeChip->click();
        QVERIFY(activeChip->isChecked());
        QCOMPARE(window.currentState().preset, AdaptiveCursorApp::SmartContrastPresetIndex);

        // Exclusive segmented choices: re-clicking the active option is a no-op.
        for (const char *name : {"shapeNativeButton", "shapeMinimalButton", "granPerPixelBtn",
                                 "granRegionalBtn", "granWholeBtn", "granAutoBtn"}) {
            auto *btn = window.findChild<QPushButton *>(QLatin1String(name));
            QVERIFY2(btn, name);
            if (btn->isChecked()) {
                btn->click();
                QVERIFY2(btn->isChecked(), name);
                QCOMPARE(window.currentState().preset, AdaptiveCursorApp::SmartContrastPresetIndex);
            }
        }

        // Picking a different value is still an individual edit.
        for (QPushButton *chip : buttons) {
            if (chip->objectName().startsWith(QLatin1String("thicknessChip_")) && !chip->isChecked()) {
                chip->click();
                QVERIFY(chip->isChecked());
                QVERIFY(!activeChip->isChecked());
                QCOMPARE(window.currentState().preset, AdaptiveCursorApp::CustomPresetIndex);
                break;
            }
        }
    }

    void colorRolesSeparateActionsTogglesAndOptions()
    {
        AdaptiveCursorApp::SettingsWindow window;
        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        window.show();
        QCoreApplication::processEvents();

        // Interior pixel away from text: the button's own background.
        const auto fillOf = [](QWidget *w) {
            return w->grab().toImage().pixelColor(3, 3);
        };
        const auto isPurple = [](const QColor &c) {
            return c.red() > c.green() + 40 && c.blue() > c.green() + 60;
        };
        const auto isBlue = [](const QColor &c) {
            return c.blue() > c.red() + 40 && c.blue() > c.green() + 20 && !(c.red() > c.green() + 40);
        };

        auto *liveToggle = window.findChild<QPushButton *>(QStringLiteral("liveApplyButton"));
        auto *themeAction = window.findChild<QPushButton *>(QStringLiteral("themeModeButton"));
        auto *resetAction = window.findChild<QPushButton *>(QStringLiteral("defaultsButton"));
        auto *nativeShape = window.findChild<QPushButton *>(QStringLiteral("shapeNativeButton"));
        auto *minimalShape = window.findChild<QPushButton *>(QStringLiteral("shapeMinimalButton"));
        auto *stageLabel = window.findChild<QLabel *>(QStringLiteral("stageModeBadge"));
        auto *stageBand = window.findChild<QFrame *>(QStringLiteral("stageBand"));
        QVERIFY(liveToggle && themeAction && resetAction && nativeShape && minimalShape && stageLabel && stageBand);

        // Toggle on = solid blue accent; actions = blue tint; chosen option = purple.
        QVERIFY(liveToggle->isChecked());
        QCOMPARE(fillOf(liveToggle), window.palette().color(QPalette::Highlight));
        QVERIFY2(isBlue(fillOf(themeAction)), qPrintable(fillOf(themeAction).name()));
        QVERIFY2(isBlue(fillOf(resetAction)), qPrintable(fillOf(resetAction).name()));
        QPushButton *chosenShape = nativeShape->isChecked() ? nativeShape : minimalShape;
        QPushButton *otherShape = chosenShape == nativeShape ? minimalShape : nativeShape;
        QVERIFY2(isPurple(fillOf(chosenShape)), qPrintable(fillOf(chosenShape).name()));
        QVERIFY2(!isPurple(fillOf(otherShape)) && !isBlue(fillOf(otherShape)),
                 qPrintable(fillOf(otherShape).name()));

        // The stage's preset note is quiet text on the band, not a filled accent block.
        QVERIFY(stageLabel->text().startsWith(QStringLiteral("Preset: ")));
        const QImage band = stageBand->grab().toImage();
        const QPoint labelProbe = stageLabel->mapTo(stageBand, QPoint(stageLabel->width() - 2, 2));
        QCOMPARE(band.pixelColor(labelProbe), band.pixelColor(2, 2));
        liveToggle->click();
        QVERIFY(!liveToggle->isChecked());
        QVERIFY2(!isBlue(fillOf(liveToggle)), qPrintable(fillOf(liveToggle).name()));

        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::SystemTheme);
    }

    void themeSwitchFromSavedStudioRepaintsEverything()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));
        {
            KConfig appCfg(m_configDir.filePath(QStringLiteral("adaptivecursorrc")), KConfig::SimpleConfig);
            KConfigGroup winGroup(&appCfg, QStringLiteral("Window"));
            winGroup.writeEntry("ThemeMode", int(AdaptiveCursorApp::SettingsWindow::StudioDarkTheme));
            QVERIFY(appCfg.sync());
        }

        // Starting in Studio and switching away must not leave the previous
        // theme's palette stuck on the window or its custom-painted children.
        AdaptiveCursorApp::SettingsWindow window;
        QCOMPARE(window.themeMode(), AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        auto *smartCard = window.findChild<AdaptiveCursorApp::ProfileCard *>(QStringLiteral("smartProfileCard"));
        auto *loupe = window.findChild<AdaptiveCursorApp::PixelLoupeWidget *>(QStringLiteral("pixelLoupeWidget"));
        QVERIFY(smartCard && loupe);
        QCOMPARE(window.palette().color(QPalette::Window), QColor(QStringLiteral("#13171e")));

        auto *bandBar = window.findChild<QFrame *>(QStringLiteral("stageBand"));
        QVERIFY(bandBar);
        QVERIFY2(bandBar->palette().color(QPalette::Window).lightness() < 128,
                 qPrintable(bandBar->palette().color(QPalette::Window).name()));

        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::DaylightTheme);
        QCOMPARE(window.palette().color(QPalette::Window), QColor(QStringLiteral("#f5f7fa")));
        QVERIFY2(bandBar->palette().color(QPalette::Window).lightness() >= 128,
                 qPrintable(bandBar->palette().color(QPalette::Window).name()));
        QCOMPARE(smartCard->palette().color(QPalette::AlternateBase), QColor(QStringLiteral("#edf1f6")));
        QCOMPARE(loupe->palette().color(QPalette::Window), QColor(QStringLiteral("#f5f7fa")));

        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::StudioDarkTheme);
        QCOMPARE(window.palette().color(QPalette::Window), QColor(QStringLiteral("#13171e")));
        QCOMPARE(smartCard->palette().color(QPalette::AlternateBase), QColor(QStringLiteral("#181e27")));
        // Computed band colours must follow the new theme, not the previous one.
        QVERIFY2(bandBar->palette().color(QPalette::Window).lightness() < 128,
                 qPrintable(bandBar->palette().color(QPalette::Window).name()));
        window.setThemeMode(AdaptiveCursorApp::SettingsWindow::SystemTheme);
    }

private:
    QTemporaryDir m_configDir;
};

QTEST_MAIN(TestAdaptiveCursorApp)

#include "test_app.moc"
