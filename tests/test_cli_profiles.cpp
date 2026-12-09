/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cli_controller.h"
#include "cursor_presets.h"
#include "user_profiles.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <array>

using namespace AdaptiveCursorApp;

class TestCliProfiles final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_configDir.isValid());
        qputenv("XDG_CONFIG_HOME", m_configDir.path().toUtf8());
        qputenv("XDG_RUNTIME_DIR", m_configDir.path().toUtf8());
        qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    }

    void init()
    {
        QFile::remove(m_configDir.filePath(QStringLiteral("kwinrc")));
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));
    }

    void iniSnippetRoundTripAndFormatting()
    {
        const CursorSettingsState smart = *namedPresetState(SmartContrastPresetIndex);
        const QString snippet = formatIniSnippet(smart);

        const QString expected = QStringLiteral(
            "[Effect-adaptivecursor]\n"
            "Preset=6\n"
            "GeometryMode=1\n"
            "RenderMode=1\n"
            "OutlineStyle=7\n"
            "OutlineWidth=1.00\n"
            "DecisionGranularity=1\n"
            "MinimumContrast=4.50\n"
            "InversionStrength=1.00\n"
            "RegionalRadius=3.0\n"
            "DecisionHysteresis=0.020\n"
            "AdaptiveThreshold=0.180\n"
            "AdaptiveSoftness=0.00\n"
            "TransitionSoftness=0.00\n"
            "AutomaticComplexityThreshold=0.18");
        QCOMPARE(snippet, expected);

        CursorSettingsState parsed = kcfgDefaultCursorSettingsState();
        QString error;
        QVERIFY2(parseIniSnippet(snippet, parsed, &error), qPrintable(error));
        QVERIFY(parsed.equals(smart));
    }

    void iniSnippetParsingEdgeCases()
    {
        // Comments, blank lines, CRLF, missing header, and clamping
        const QString raw = QStringLiteral(
            "# Header comment\r\n"
            "; Semicolon comment\r\n"
            "\r\n"
            "RenderMode=99\r\n"
            "GeometryMode=-3\r\n"
            "OutlineStyle=42\r\n"
            "OutlineWidth=12.5\r\n"
            "DecisionGranularity=-1\r\n"
            "MinimumContrast=0.25\r\n"
            "TransitionSoftness=2.5\r\n"
            "InversionStrength=-0.5\r\n"
            "AdaptiveThreshold=0.99\r\n"
            "AdaptiveSoftness=0.80\r\n"
            "RegionalRadius=50.0\r\n"
            "DecisionHysteresis=0.50\r\n"
            "AutomaticComplexityThreshold=0.001\r\n");

        CursorSettingsState parsed = *namedPresetState(SmartContrastPresetIndex);
        QString error;
        QVERIFY2(parseIniSnippet(raw, parsed, &error), qPrintable(error));
        // Non-Preset keys without explicit Preset= switch Preset to CustomPresetIndex
        QCOMPARE(parsed.preset, CustomPresetIndex);
        QCOMPARE(parsed.renderMode, 4);
        QCOMPARE(parsed.geometryMode, 0);
        QCOMPARE(parsed.outlineStyle, 7);
        QCOMPARE(parsed.outlineWidth, 8.0);
        QCOMPARE(parsed.decisionGranularity, 0);
        QCOMPARE(parsed.minimumContrast, 1.0);
        QCOMPARE(parsed.transitionSoftness, 1.0);
        QCOMPARE(parsed.inversionStrength, 0.0);
        QCOMPARE(parsed.adaptiveThreshold, 0.90);
        QCOMPARE(parsed.adaptiveSoftness, 0.40);
        QCOMPARE(parsed.regionalRadius, 24.0);
        QCOMPARE(parsed.decisionHysteresis, 0.10);
        QCOMPARE(parsed.automaticComplexityThreshold, 0.02);

        // Explicit Preset= with non-Preset keys uses kcfg defaults for omitted keys
        CursorSettingsState withPreset = *namedPresetState(SmartContrastPresetIndex);
        QVERIFY(parseIniSnippet(QStringLiteral("[Effect-adaptivecursor]\nPreset=5\nOutlineWidth=2.5\n"), withPreset, &error));
        QCOMPARE(withPreset.preset, 5);
        QCOMPARE(withPreset.outlineWidth, 2.5);
        QCOMPARE(withPreset.renderMode, kcfgDefaultCursorSettingsState().renderMode);
        QCOMPARE(withPreset.regionalRadius, kcfgDefaultCursorSettingsState().regionalRadius);

        // Preset-only snippet expands all parameters of that named preset
        CursorSettingsState expandedPreset = kcfgDefaultCursorSettingsState();
        QVERIFY2(parseIniSnippet(QStringLiteral("[Effect-adaptivecursor]\nPreset=1\n"), expandedPreset, &error), qPrintable(error));
        QVERIFY(expandedPreset.equals(*namedPresetState(MaximumContrastPresetIndex)));

        // Rejections leave output unchanged
        const CursorSettingsState sentinel = *namedPresetState(MaximumContrastPresetIndex);
        const std::array<QString, 9> invalidSnippets = {{
            QStringLiteral("[OtherSection]\nPreset=1\n"),
            QStringLiteral("[Effect-adaptivecursor\nPreset=1\n"),
            QStringLiteral("OutlineWidth 2.0\n"),
            QStringLiteral("OutlineWidth=\n"),
            QStringLiteral("UnknownSetting=1\n"),
            QStringLiteral("RenderMode=1.5\n"),
            QStringLiteral("OutlineWidth=notanumber\n"),
            QStringLiteral("OutlineWidth=nan\n"),
            QStringLiteral("# only comments\n[Effect-adaptivecursor]\n\n"),
        }};
        for (const QString &bad : invalidSnippets) {
            CursorSettingsState copy = sentinel;
            QString badErr;
            QVERIFY2(!parseIniSnippet(bad, copy, &badErr), qPrintable(bad));
            QVERIFY(!badErr.isEmpty());
            QVERIFY(copy.equals(sentinel));
        }
    }

    void userProfilesCrudValidationAndCap()
    {
        QString err;
        const CursorSettingsState compact = compactRecommendedState();

        // Invalid names
        QVERIFY(!saveUserProfile(QString(), compact, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!saveUserProfile(QStringLiteral("   "), compact, &err));
        QVERIFY(!saveUserProfile(QString(41, QLatin1Char('a')), compact, &err));
        QVERIFY(!saveUserProfile(QStringLiteral("line1\nline2"), compact, &err));
        QVERIFY(!saveUserProfile(QStringLiteral("tab\tname"), compact, &err));
        QVERIFY(!saveUserProfile(QStringLiteral("ctrl\x07name"), compact, &err));

        // Reserved built-in CLI aliases (case-insensitive)
        const std::array<QString, 14> reserved = {{
            QStringLiteral("smart"),
            QStringLiteral("SMART-CONTRAST"),
            QStringLiteral("compact"),
            QStringLiteral("Compact-Bold"),
            QStringLiteral("exact"),
            QStringLiteral("windows"),
            QStringLiteral("native"),
            QStringLiteral("off"),
            QStringLiteral("default"),
            QStringLiteral("adaptive"),
            QStringLiteral("maximum"),
            QStringLiteral("minimal"),
            QStringLiteral("ultimate"),
            QStringLiteral("CUSTOM"),
        }};
        for (const QString &alias : reserved) {
            QVERIFY2(!saveUserProfile(alias, compact, &err), qPrintable(alias));
        }

        // Trimming + special characters safe for KConfig group encoding
        const QString specialName = QStringLiteral("  Dark [IDE] / 4K = Test  ");
        QVERIFY2(saveUserProfile(specialName, compact, &err), qPrintable(err));

        const std::optional<NamedUserProfile> found = findUserProfile(QStringLiteral("dark [ide] / 4k = test"));
        QVERIFY(found.has_value());
        QCOMPARE(found->name, QStringLiteral("Dark [IDE] / 4K = Test"));
        QVERIFY(found->state.equals(compact));

        // Case-insensitive overwrite replaces cleanly without duplicating
        CursorSettingsState modified = compact;
        modified.outlineWidth = 4.25;
        QVERIFY2(saveUserProfile(QStringLiteral("DARK [IDE] / 4K = TEST"), modified, &err), qPrintable(err));

        const QVector<NamedUserProfile> afterOverwrite = loadUserProfiles();
        QCOMPARE(afterOverwrite.size(), 1);
        QCOMPARE(afterOverwrite.first().name, QStringLiteral("DARK [IDE] / 4K = TEST"));
        QCOMPARE(afterOverwrite.first().state.outlineWidth, 4.25);

        // Delete
        QVERIFY(deleteUserProfile(QStringLiteral("dark [ide] / 4k = test")));
        QVERIFY(!deleteUserProfile(QStringLiteral("dark [ide] / 4k = test")));
        QVERIFY(loadUserProfiles().isEmpty());

        // 12-profile cap + overwrite allowed at cap
        for (int i = 1; i <= MaxUserProfiles; ++i) {
            QVERIFY2(saveUserProfile(QStringLiteral("Profile %1").arg(i), compact, &err), qPrintable(err));
        }
        QCOMPARE(loadUserProfiles().size(), MaxUserProfiles);
        QVERIFY(!saveUserProfile(QStringLiteral("Profile 13"), compact, &err));
        QVERIFY(!err.isEmpty());

        // Overwrite existing profile at cap succeeds
        QVERIFY2(saveUserProfile(QStringLiteral("profile 1"), modified, &err), qPrintable(err));
        QCOMPARE(loadUserProfiles().size(), MaxUserProfiles);
        const std::optional<NamedUserProfile> p1 = findUserProfile(QStringLiteral("Profile 1"));
        QVERIFY(p1.has_value());
        QCOMPARE(p1->name, QStringLiteral("profile 1"));
        QCOMPARE(p1->state.outlineWidth, 4.25);

        // Hand-edited adaptivecursorrc with bad names / case-insensitive duplicates / extra entries is filtered
        {
            auto rawCfg = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
            rawCfg->reparseConfiguration();
            KConfigGroup idxGroup(rawCfg, QStringLiteral("UserProfiles"));
            const QStringList dirtyNames = {
                QStringLiteral("Good One"),
                QStringLiteral("good one"),
                QStringLiteral("bad\nctrl"),
                QStringLiteral("smart"),
            };
            for (const QString &n : dirtyNames) {
                KConfigGroup g(rawCfg, QStringLiteral("UserProfile-") + QString::fromLatin1(n.toUtf8().toHex()));
                writeCursorSettingsToGroup(g, compact);
            }
            idxGroup.writeEntry("Names", QStringList() << dirtyNames << idxGroup.readEntry("Names", QStringList{}));
            QVERIFY(rawCfg->sync());

            const QVector<NamedUserProfile> sanitized = loadUserProfiles();
            QCOMPARE(sanitized.size(), MaxUserProfiles);
            QCOMPARE(sanitized.first().name, QStringLiteral("Good One"));
            int goodCount = 0;
            for (const NamedUserProfile &prof : sanitized) {
                QVERIFY(validateUserProfileName(prof.name));
                if (prof.name.compare(QStringLiteral("good one"), Qt::CaseInsensitive) == 0) {
                    ++goodCount;
                }
            }
            QCOMPARE(goodCount, 1);
        }
    }

    void cliHeadlessFlagsDetection()
    {
        auto check = [](std::initializer_list<const char *> args, bool expected) {
            QVector<QByteArray> storage;
            QVector<char *> argv;
            storage.reserve(static_cast<qsizetype>(args.size()));
            argv.reserve(static_cast<qsizetype>(args.size()));
            for (const char *arg : args) {
                storage.push_back(QByteArray(arg));
                argv.push_back(storage.last().data());
            }
            QCOMPARE(hasHeadlessCliFlags(static_cast<int>(argv.size()), argv.data()), expected);
        };

        check({"adaptivecursor-settings"}, false);
        check({"adaptivecursor-settings", "--style", "breeze"}, false);
        check({"adaptivecursor-settings", "--", "--toggle"}, false);
        check({"adaptivecursor-settings", "--toggle"}, true);
        check({"adaptivecursor-settings", "--preset", "smart"}, true);
        check({"adaptivecursor-settings", "--preset=compact"}, true);
        check({"adaptivecursor-settings", "--status"}, true);
        check({"adaptivecursor-settings", "--list-presets"}, true);
        check({"adaptivecursor-settings", "-h"}, true);
        check({"adaptivecursor-settings", "--help"}, true);
        check({"adaptivecursor-settings", "--help-all"}, true);
        check({"adaptivecursor-settings", "-v"}, true);
        check({"adaptivecursor-settings", "--version"}, true);
    }

    void cliToggleRoundTripAndFallback()
    {
        // Missing kwinrc returns exact AdaptiveCursorConfig defaults
        const CursorSettingsState defaults = readKwinEffectState();
        QCOMPARE(defaults.preset, 2);
        QCOMPARE(defaults.geometryMode, 0);
        QCOMPARE(defaults.renderMode, 4);
        QCOMPARE(defaults.outlineStyle, 0);
        QCOMPARE(defaults.outlineWidth, 1.0);
        QCOMPARE(defaults.decisionGranularity, 0);
        QCOMPARE(defaults.regionalRadius, 6.0);
        QCOMPARE(defaults.decisionHysteresis, 0.0);
        QCOMPARE(defaults.automaticComplexityThreshold, 0.18);
        QCOMPARE(defaults.adaptiveThreshold, 0.18);
        QCOMPARE(defaults.adaptiveSoftness, 0.08);
        QCOMPARE(defaults.minimumContrast, 4.5);
        QCOMPARE(defaults.transitionSoftness, 0.15);
        QCOMPARE(defaults.inversionStrength, 1.0);

        // Set a distinct non-native state, then toggle -> Native, then toggle -> restored
        CursorSettingsState custom = compactRecommendedState();
        custom.outlineWidth = 3.25;
        QVERIFY(writeKwinEffectState(custom));

        const CliResult toNative = runToggleCommand();
        QCOMPARE(toNative.exitCode, 0);
        QCOMPARE(toNative.stdoutText, QStringLiteral("Native Pointer active (saved previous profile)\n"));
        QVERIFY(toNative.stderrText.isEmpty());
        QCOMPARE(readKwinEffectState().renderMode, 0);

        const CliResult restored = runToggleCommand();
        QCOMPARE(restored.exitCode, 0);
        QCOMPARE(restored.stdoutText, QStringLiteral("Restored Adaptive Cursor\n"));
        QVERIFY(restored.stderrText.isEmpty());
        QVERIFY(readKwinEffectState().equals(custom));

        // Fallback when currently Native and no ToggleBackup exists -> Smart Contrast
        QFile::remove(m_configDir.filePath(QStringLiteral("adaptivecursorrc")));
        QVERIFY(writeKwinEffectState(nativePassthroughState()));
        const CliResult fallback = runToggleCommand();
        QCOMPARE(fallback.exitCode, 0);
        QCOMPARE(fallback.stdoutText, QStringLiteral("Restored Adaptive Cursor\n"));
        QVERIFY(readKwinEffectState().equals(*namedPresetState(SmartContrastPresetIndex)));

        // Applying --preset native while active saves ToggleBackup so --toggle restores previous profile
        QVERIFY(writeKwinEffectState(custom));
        QCOMPARE(runPresetCommand(QStringLiteral("native")).exitCode, 0);
        QCOMPARE(readKwinEffectState().renderMode, 0);
        QCOMPARE(runToggleCommand().exitCode, 0);
        QVERIFY(readKwinEffectState().equals(custom));
    }

    void cliPresetStatusListAndDispatch()
    {
        struct AliasExpectation {
            QString alias;
            CursorSettingsState expected;
        };
        const QVector<AliasExpectation> aliases = {
            {QStringLiteral("smart"), *namedPresetState(SmartContrastPresetIndex)},
            {QStringLiteral("SMART-CONTRAST"), *namedPresetState(SmartContrastPresetIndex)},
            {QStringLiteral("compact"), compactRecommendedState()},
            {QStringLiteral("compact-bold"), compactRecommendedState()},
            {QStringLiteral("exact"), *namedPresetState(ExactInversionPresetIndex)},
            {QStringLiteral("windows"), *namedPresetState(ExactInversionPresetIndex)},
            {QStringLiteral("native"), nativePassthroughState()},
            {QStringLiteral("off"), nativePassthroughState()},
            {QStringLiteral("adaptive"), *namedPresetState(AdaptiveRecommendedPresetIndex)},
            {QStringLiteral("default"), *namedPresetState(AdaptiveRecommendedPresetIndex)},
            {QStringLiteral("maximum"), *namedPresetState(MaximumContrastPresetIndex)},
            {QStringLiteral("minimal"), *namedPresetState(MinimalPresetIndex)},
            {QStringLiteral("ultimate"), *namedPresetState(UltimateAdaptivePresetIndex)},
        };
        for (const AliasExpectation &item : aliases) {
            const CliResult res = runPresetCommand(item.alias);
            QCOMPARE(res.exitCode, 0);
            QVERIFY(res.stderrText.isEmpty());
            QVERIFY2(readKwinEffectState().equals(item.expected), qPrintable(item.alias));
        }

        // User profile lookup via --preset (case-insensitive)
        CursorSettingsState userState = *namedPresetState(UltimateAdaptivePresetIndex);
        userState.preset = CustomPresetIndex;
        userState.outlineWidth = 5.5;
        QString err;
        QVERIFY2(saveUserProfile(QStringLiteral("Night Owl"), userState, &err), qPrintable(err));

        const CliResult userRes = runPresetCommand(QStringLiteral("night owl"));
        QCOMPARE(userRes.exitCode, 0);
        QVERIFY(userRes.stdoutText.contains(QStringLiteral("Night Owl")));
        QVERIFY(readKwinEffectState().equals(userState));

        // Unknown preset -> exit 2 with valid names in stderr
        const CliResult unknownRes = runPresetCommand(QStringLiteral("nonexistent"));
        QCOMPARE(unknownRes.exitCode, 2);
        QVERIFY(unknownRes.stderrText.contains(QStringLiteral("smart")));
        QVERIFY(unknownRes.stderrText.contains(QStringLiteral("Night Owl")));

        // Status output
        const CliResult statusRes = runStatusCommand();
        QCOMPARE(statusRes.exitCode, 0);
        QVERIFY(statusRes.stdoutText.contains(QStringLiteral("Preset:")));
        QVERIFY(statusRes.stdoutText.contains(QStringLiteral("RenderMode:")));
        QVERIFY(statusRes.stdoutText.contains(QStringLiteral("OutlineStyle:")));
        QVERIFY(statusRes.stdoutText.contains(QStringLiteral("5.50 px")));
        QVERIFY(statusRes.stdoutText.contains(QStringLiteral("DecisionGranularity:")));

        // List presets output
        const CliResult listRes = runListPresetsCommand();
        QCOMPARE(listRes.exitCode, 0);
        QVERIFY(listRes.stdoutText.contains(QStringLiteral("smart-contrast")));
        QVERIFY(listRes.stdoutText.contains(QStringLiteral("compact-bold")));
        QVERIFY(listRes.stdoutText.contains(QStringLiteral("Night Owl")));

        // Parser dispatch: none, single, and conflicting flags
        {
            QCommandLineParser parser;
            registerCliOptions(parser);
            QVERIFY(parser.parse({QStringLiteral("adaptivecursor-settings")}));
            QVERIFY(!dispatchCliCommand(parser).has_value());
        }
        {
            QCommandLineParser parser;
            registerCliOptions(parser);
            QVERIFY(parser.parse({QStringLiteral("adaptivecursor-settings"), QStringLiteral("--preset"), QStringLiteral("smart")}));
            const std::optional<CliResult> dispatched = dispatchCliCommand(parser);
            QVERIFY(dispatched.has_value());
            QCOMPARE(dispatched->exitCode, 0);
            QVERIFY(readKwinEffectState().equals(*namedPresetState(SmartContrastPresetIndex)));
        }
        {
            QCommandLineParser parser;
            registerCliOptions(parser);
            QVERIFY(parser.parse({QStringLiteral("adaptivecursor-settings"), QStringLiteral("--toggle"), QStringLiteral("--status")}));
            const std::optional<CliResult> conflict = dispatchCliCommand(parser);
            QVERIFY(conflict.has_value());
            QCOMPARE(conflict->exitCode, 2);
            QVERIFY(!conflict->stderrText.isEmpty());
        }
    }

    void securitySanitizationAndLimits()
    {
        QString err;
        const CursorSettingsState compact = compactRecommendedState();

        // Invisible Unicode / BiDi / Tag smuggling is rejected, while printable UTF-8 is accepted.
        QVERIFY(!validateUserProfileName(QStringLiteral("bad\u202Ertl"), &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!validateUserProfileName(QStringLiteral("bad\u200Bzwsp"), &err));
        QVERIFY(!validateUserProfileName(QStringLiteral("bad\U000E0041tag"), &err));
        QVERIFY(validateUserProfileName(QStringLiteral("Caf\u00E9 Dark"), &err));
        QVERIFY2(saveUserProfile(QStringLiteral("Caf\u00E9 Dark"), compact, &err), qPrintable(err));
        QVERIFY(deleteUserProfile(QStringLiteral("Caf\u00E9 Dark")));

        // Oversized INI snippets are rejected quickly cleanly.
        CursorSettingsState parsed = compact;
        QString huge(MaxIniSnippetChars + 64, QLatin1Char('#'));
        QVERIFY(!parseIniSnippet(huge, parsed, &err));
        QVERIFY(err.contains(QString::number(MaxIniSnippetChars)));

        // Escapes and BiDi controls are stripped from INI and CLI unknown-preset errors.
        const QString dirtyIni = QStringLiteral("[Effect-adaptivecursor]\nBad\x1b[31m\u202EKey=1\n");
        QVERIFY(!parseIniSnippet(dirtyIni, parsed, &err));
        QVERIFY(!err.contains(QLatin1Char('\x1b')));
        QVERIFY(!err.contains(QChar(0x202E)));

        const CliResult dirtyCli = runPresetCommand(QStringLiteral("bad\x1b[31m\u202Epreset"));
        QCOMPARE(dirtyCli.exitCode, 2);
        QVERIFY(!dirtyCli.stderrText.contains(QLatin1Char('\x1b')));
        QVERIFY(!dirtyCli.stderrText.contains(QChar(0x202E)));
    }

private:
    QTemporaryDir m_configDir;
};

QTEST_GUILESS_MAIN(TestCliProfiles)

#include "test_cli_profiles.moc"
