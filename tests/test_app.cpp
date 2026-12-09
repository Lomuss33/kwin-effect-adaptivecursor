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
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QtTest>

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

private:
    QTemporaryDir m_configDir;
};

QTEST_MAIN(TestAdaptiveCursorApp)

#include "test_app.moc"
