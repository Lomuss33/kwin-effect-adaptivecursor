/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <KCModule>
#include <KConfig>
#include <KConfigGroup>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <KSharedConfig>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <memory>

class KcmTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void quickPresetsAndSliderAndAdvancedToggleWork();
    void saveOverwritesExternalEditInKwinrc();

private:
    QTemporaryDir m_tempConfigDir;
};

void KcmTest::initTestCase()
{
    QVERIFY(m_tempConfigDir.isValid());
    qputenv("XDG_CONFIG_HOME", m_tempConfigDir.path().toUtf8());
    qputenv("XDG_RUNTIME_DIR", m_tempConfigDir.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
}

void KcmTest::quickPresetsAndSliderAndAdvancedToggleWork()
{
    const QString pluginPath = QStringLiteral(ADAPTIVECURSOR_KCM_PLUGIN_PATH);
    QVERIFY2(QFile::exists(pluginPath), qPrintable(pluginPath));

    const KPluginMetaData metaData(pluginPath);
    QVERIFY(metaData.isValid());
    const auto result = KPluginFactory::instantiatePlugin<KCModule>(metaData, this);
    QVERIFY2(result.plugin != nullptr, qPrintable(result.errorText));

    std::unique_ptr<KCModule> kcm(result.plugin);
    kcm->load();
    QWidget *root = kcm->widget();
    QVERIFY(root != nullptr);
    root->show();

    auto *preset = root->findChild<QComboBox *>(QStringLiteral("kcfg_Preset"));
    auto *geometry = root->findChild<QComboBox *>(QStringLiteral("kcfg_GeometryMode"));
    auto *render = root->findChild<QComboBox *>(QStringLiteral("kcfg_RenderMode"));
    auto *outlineStyle = root->findChild<QComboBox *>(QStringLiteral("kcfg_OutlineStyle"));
    auto *outlineWidth = root->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_OutlineWidth"));
    auto *outlineSlider = root->findChild<QSlider *>(QStringLiteral("outlineWidthSlider"));
    auto *granularity = root->findChild<QComboBox *>(QStringLiteral("kcfg_DecisionGranularity"));
    auto *regionalRadius = root->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_RegionalRadius"));
    auto *hysteresis = root->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_DecisionHysteresis"));

    auto *smartButton = root->findChild<QPushButton *>(QStringLiteral("smartContrastButton"));
    auto *compactButton = root->findChild<QPushButton *>(QStringLiteral("compactRecommendedButton"));
    auto *exactButton = root->findChild<QPushButton *>(QStringLiteral("exactInversionButton"));
    auto *nativeButton = root->findChild<QPushButton *>(QStringLiteral("restoreNativeButton"));
    auto *advancedToggle = root->findChild<QToolButton *>(QStringLiteral("advancedToggleButton"));
    auto *advancedContainer = root->findChild<QWidget *>(QStringLiteral("advancedContainer"));
    auto *cursorThemeButton = root->findChild<QPushButton *>(QStringLiteral("configureCursorThemeButton"));
    auto *modeStatus = root->findChild<QLabel *>(QStringLiteral("modeStatusLabel"));
    auto *effectDisabledFrame = root->findChild<QWidget *>(QStringLiteral("effectDisabledFrame"));
    auto *enableEffectButton = root->findChild<QPushButton *>(QStringLiteral("enableEffectButton"));

    QVERIFY(preset && geometry && render && outlineStyle && outlineWidth && outlineSlider);
    QVERIFY(granularity && regionalRadius && hysteresis);
    QVERIFY(smartButton && compactButton && exactButton && nativeButton);
    QVERIFY(advancedToggle && advancedContainer && cursorThemeButton && modeStatus);
    QVERIFY(effectDisabledFrame && enableEffectButton);

    // Advanced section starts collapsed.
    QVERIFY(!advancedToggle->isChecked());
    QVERIFY(advancedContainer->isHidden());

    QTest::mouseClick(advancedToggle, Qt::LeftButton);
    QVERIFY(advancedToggle->isChecked());
    QVERIFY(!advancedContainer->isHidden());

    QTest::mouseClick(advancedToggle, Qt::LeftButton);
    QVERIFY(!advancedToggle->isChecked());
    QVERIFY(advancedContainer->isHidden());

    // Compact Recommended populates the compact profile and keeps Preset=Custom (4).
    QTest::mouseClick(compactButton, Qt::LeftButton);
    QCOMPARE(preset->currentIndex(), 4);
    QCOMPARE(geometry->currentIndex(), 1);
    QCOMPARE(render->currentIndex(), 1);
    QCOMPARE(outlineStyle->currentIndex(), 7);
    QCOMPARE(outlineWidth->value(), 2.0);
    QCOMPARE(outlineSlider->value(), 8);
    QCOMPARE(granularity->currentIndex(), 1);
    QCOMPARE(regionalRadius->value(), 3.0);
    QCOMPARE(hysteresis->value(), 0.02);
    QVERIFY(compactButton->isChecked());

    // Smart Contrast selects persisted preset 6.
    QTest::mouseClick(smartButton, Qt::LeftButton);
    QCOMPARE(preset->currentIndex(), 6);
    QCOMPARE(outlineWidth->value(), 1.0);
    QCOMPARE(outlineSlider->value(), 4);
    QVERIFY(smartButton->isChecked());

    // Exact Inversion selects persisted preset 0.
    QTest::mouseClick(exactButton, Qt::LeftButton);
    QCOMPARE(preset->currentIndex(), 0);
    QCOMPARE(render->currentIndex(), 1);
    QCOMPARE(outlineStyle->currentIndex(), 4);
    QCOMPARE(outlineWidth->value(), 0.0);
    QCOMPARE(outlineSlider->value(), 0);
    QVERIFY(exactButton->isChecked());

    // Thickness slider and spinbox stay synced in 0.25 logical px steps.
    outlineSlider->setValue(12);
    QCOMPARE(outlineWidth->value(), 3.0);
    QCOMPARE(preset->currentIndex(), 4);

    outlineWidth->setValue(1.5);
    QCOMPARE(outlineSlider->value(), 6);

    // Restore Native Cursor sets RenderMode=0 (Native) and Custom preset.
    QTest::mouseClick(nativeButton, Qt::LeftButton);
    QCOMPARE(render->currentIndex(), 0);
    QCOMPARE(outlineStyle->currentIndex(), 4);
    QCOMPARE(outlineWidth->value(), 0.0);
    QCOMPARE(preset->currentIndex(), 4);
    QVERIFY(nativeButton->isChecked());
    QVERIFY(modeStatus->text().contains(QStringLiteral("Native cursor")));

    // Persistence round-trip: save Compact Recommended into isolated XDG_CONFIG_HOME
    // and verify a fresh KCModule instance reloads the exact values from kwinrc.
    QTest::mouseClick(compactButton, Qt::LeftButton);
    QVERIFY(modeStatus->text().contains(QStringLiteral("Compact Recommended")));
    kcm->save();
    kcm.reset();
    QVERIFY(QFile::exists(m_tempConfigDir.filePath(QStringLiteral("kwinrc"))));

    const auto reloadedResult = KPluginFactory::instantiatePlugin<KCModule>(metaData, this);
    QVERIFY2(reloadedResult.plugin != nullptr, qPrintable(reloadedResult.errorText));
    std::unique_ptr<KCModule> reloaded(reloadedResult.plugin);
    reloaded->load();
    QWidget *reloadedRoot = reloaded->widget();
    QVERIFY(reloadedRoot != nullptr);

    QCOMPARE(reloadedRoot->findChild<QComboBox *>(QStringLiteral("kcfg_Preset"))->currentIndex(), 4);
    QCOMPARE(reloadedRoot->findChild<QComboBox *>(QStringLiteral("kcfg_GeometryMode"))->currentIndex(), 1);
    QCOMPARE(reloadedRoot->findChild<QComboBox *>(QStringLiteral("kcfg_RenderMode"))->currentIndex(), 1);
    QCOMPARE(reloadedRoot->findChild<QComboBox *>(QStringLiteral("kcfg_OutlineStyle"))->currentIndex(), 7);
    QCOMPARE(reloadedRoot->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_OutlineWidth"))->value(), 2.0);
    QCOMPARE(reloadedRoot->findChild<QSlider *>(QStringLiteral("outlineWidthSlider"))->value(), 8);
    QCOMPARE(reloadedRoot->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_RegionalRadius"))->value(), 3.0);
    QCOMPARE(reloadedRoot->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_DecisionHysteresis"))->value(), 0.02);
    QVERIFY(reloadedRoot->findChild<QPushButton *>(QStringLiteral("compactRecommendedButton"))->isChecked());

    // Defaults restores Adaptive — Recommended (preset 2, 1.00 px).
    reloaded->defaults();
    QCOMPARE(reloadedRoot->findChild<QComboBox *>(QStringLiteral("kcfg_Preset"))->currentIndex(), 2);
    QCOMPARE(reloadedRoot->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_OutlineWidth"))->value(), 1.0);
    QCOMPARE(reloadedRoot->findChild<QSlider *>(QStringLiteral("outlineWidthSlider"))->value(), 4);

    // Simulate an external edit to kwinrc while the singleton is already alive
    // in-process, then verify a fresh KCModule::load() picks up the new value.
    reloaded.reset();
    {
        auto cfg = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
        KConfigGroup group(cfg, QStringLiteral("Effect-adaptivecursor"));
        group.writeEntry(QStringLiteral("OutlineWidth"), 3.25);
        group.writeEntry(QStringLiteral("Preset"), 4);
        cfg->sync();
    }

    const auto externalResult = KPluginFactory::instantiatePlugin<KCModule>(metaData, this);
    QVERIFY2(externalResult.plugin != nullptr, qPrintable(externalResult.errorText));
    std::unique_ptr<KCModule> external(externalResult.plugin);
    external->load();
    QWidget *externalRoot = external->widget();
    QVERIFY(externalRoot != nullptr);
    QCOMPARE(externalRoot->findChild<QDoubleSpinBox *>(QStringLiteral("kcfg_OutlineWidth"))->value(), 3.25);
    QCOMPARE(externalRoot->findChild<QSlider *>(QStringLiteral("outlineWidthSlider"))->value(), 13);
}

void KcmTest::saveOverwritesExternalEditInKwinrc()
{
    const QString pluginPath = QStringLiteral(ADAPTIVECURSOR_KCM_PLUGIN_PATH);
    const KPluginMetaData metaData(pluginPath);
    QVERIFY(metaData.isValid());

    const auto result = KPluginFactory::instantiatePlugin<KCModule>(metaData, this);
    QVERIFY2(result.plugin != nullptr, qPrintable(result.errorText));
    std::unique_ptr<KCModule> kcm(result.plugin);
    kcm->load();

    QWidget *root = kcm->widget();
    QVERIFY(root != nullptr);
    auto *smartButton = root->findChild<QPushButton *>(QStringLiteral("smartContrastButton"));
    auto *render = root->findChild<QComboBox *>(QStringLiteral("kcfg_RenderMode"));
    QVERIFY(smartButton && render);

    QTest::mouseClick(smartButton, Qt::LeftButton);
    QCOMPARE(render->currentIndex(), 1);
    kcm->save();

    // Simulate an external-process edit to kwinrc (e.g. headless CLI toggle to Native)
    // and unrelated groups while the KCM still holds its visible Smart Contrast state.
    {
        KConfig extCfg(m_tempConfigDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
        KConfigGroup group(&extCfg, QStringLiteral("Effect-adaptivecursor"));
        group.writeEntry(QStringLiteral("RenderMode"), 0);
        KConfigGroup plugins(&extCfg, QStringLiteral("Plugins"));
        plugins.writeEntry(QStringLiteral("adaptivecursorEnabled"), true);
        QVERIFY(extCfg.sync());
    }

    QCOMPARE(render->currentIndex(), 1);
    kcm->save();

    KConfig verifyCfg(m_tempConfigDir.filePath(QStringLiteral("kwinrc")), KConfig::SimpleConfig);
    const KConfigGroup verifyEffect(&verifyCfg, QStringLiteral("Effect-adaptivecursor"));
    QCOMPARE(verifyEffect.readEntry(QStringLiteral("RenderMode"), -1), 1);
    const KConfigGroup verifyPlugins(&verifyCfg, QStringLiteral("Plugins"));
    QCOMPARE(verifyPlugins.readEntry(QStringLiteral("adaptivecursorEnabled"), false), true);
}

QTEST_MAIN(KcmTest)

#include "test_kcm.moc"
