/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"
#include "adaptivecursorconfig.h"
#include "profile_card.h"
#include "settings_window.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QDoubleSpinBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QtTest>

#include "telemetry_widgets.h"

class TestAdaptiveCursorApp final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_configDir.isValid());
        qputenv("XDG_CONFIG_HOME", m_configDir.path().toUtf8());
        qputenv("QT_QPA_PLATFORM", "offscreen");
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
    }

private:
    QTemporaryDir m_configDir;
};

QTEST_MAIN(TestAdaptiveCursorApp)

#include "test_app.moc"
