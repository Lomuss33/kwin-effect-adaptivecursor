/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cli_controller.h"

#include "user_profiles.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QStringList>

#include <array>
#include <string_view>

namespace AdaptiveCursorApp
{

namespace
{

struct BuiltinPresetEntry {
    QLatin1StringView alias;
    QLatin1StringView displayName;
    CursorSettingsState (*factory)();
};

CursorSettingsState makeSmartContrast()
{
    return *namedPresetState(SmartContrastPresetIndex);
}

CursorSettingsState makeExactInversion()
{
    return *namedPresetState(ExactInversionPresetIndex);
}

CursorSettingsState makeAdaptiveRecommended()
{
    return *namedPresetState(AdaptiveRecommendedPresetIndex);
}

CursorSettingsState makeMaximumContrast()
{
    return *namedPresetState(MaximumContrastPresetIndex);
}

CursorSettingsState makeMinimal()
{
    return *namedPresetState(MinimalPresetIndex);
}

CursorSettingsState makeUltimateAdaptive()
{
    return *namedPresetState(UltimateAdaptivePresetIndex);
}

constexpr std::array<BuiltinPresetEntry, 13> BuiltinPresetAliases = {{
    {QLatin1StringView("smart"), QLatin1StringView("Smart Contrast"), &makeSmartContrast},
    {QLatin1StringView("smart-contrast"), QLatin1StringView("Smart Contrast"), &makeSmartContrast},
    {QLatin1StringView("compact"), QLatin1StringView("Compact Bold"), &compactRecommendedState},
    {QLatin1StringView("compact-bold"), QLatin1StringView("Compact Bold"), &compactRecommendedState},
    {QLatin1StringView("exact"), QLatin1StringView("Windows Inverted"), &makeExactInversion},
    {QLatin1StringView("windows"), QLatin1StringView("Windows Inverted"), &makeExactInversion},
    {QLatin1StringView("native"), QLatin1StringView("Native"), &nativePassthroughState},
    {QLatin1StringView("off"), QLatin1StringView("Native"), &nativePassthroughState},
    {QLatin1StringView("adaptive"), QLatin1StringView("Adaptive Recommended"), &makeAdaptiveRecommended},
    {QLatin1StringView("default"), QLatin1StringView("Adaptive Recommended"), &makeAdaptiveRecommended},
    {QLatin1StringView("maximum"), QLatin1StringView("Maximum Contrast"), &makeMaximumContrast},
    {QLatin1StringView("minimal"), QLatin1StringView("Minimal"), &makeMinimal},
    {QLatin1StringView("ultimate"), QLatin1StringView("Ultimate Adaptive"), &makeUltimateAdaptive},
}};

void triggerKwinReconfigure()
{
    if (qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS") == QLatin1StringView("disabled:")) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("reconfigureEffect"));
    msg << QStringLiteral("adaptivecursor");
    bus.call(msg, QDBus::Block, 300);
}

void backupActiveStateIfSwitchingToNative(const CursorSettingsState &targetState)
{
    if (targetState.renderMode != 0) {
        return;
    }
    const CursorSettingsState current = readKwinEffectState();
    if (current.renderMode == 0) {
        return;
    }
    auto appConfig = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
    appConfig->reparseConfiguration();
    KConfigGroup backupGroup(appConfig, QStringLiteral("ToggleBackup"));
    writeCursorSettingsToGroup(backupGroup, current);
    appConfig->sync();
}

QString presetDisplayName(const CursorSettingsState &state)
{
    if (isNativePassthrough(state)) {
        return QStringLiteral("Native");
    }
    if (isCompactRecommended(state)) {
        return QStringLiteral("Compact Bold");
    }
    switch (state.preset) {
    case ExactInversionPresetIndex:
        return QStringLiteral("Windows Inverted");
    case MaximumContrastPresetIndex:
        return QStringLiteral("Maximum Contrast");
    case AdaptiveRecommendedPresetIndex:
        return QStringLiteral("Adaptive Recommended");
    case MinimalPresetIndex:
        return QStringLiteral("Minimal");
    case CustomPresetIndex:
        return QStringLiteral("Custom");
    case UltimateAdaptivePresetIndex:
        return QStringLiteral("Ultimate Adaptive");
    case SmartContrastPresetIndex:
        return QStringLiteral("Smart Contrast");
    default:
        return QStringLiteral("Unknown");
    }
}

QString renderModeName(int renderMode)
{
    switch (renderMode) {
    case 0:
        return QStringLiteral("Native");
    case 1:
        return QStringLiteral("Windows Inversion");
    case 2:
        return QStringLiteral("Adaptive Black/White");
    case 3:
        return QStringLiteral("Minimum Contrast Inversion");
    case 4:
        return QStringLiteral("Hybrid Adaptive Inversion");
    default:
        return QStringLiteral("Unknown");
    }
}

QString outlineStyleName(int outlineStyle)
{
    switch (outlineStyle) {
    case 0:
        return QStringLiteral("Adaptive B/W");
    case 1:
        return QStringLiteral("Black");
    case 2:
        return QStringLiteral("White");
    case 3:
        return QStringLiteral("Dual");
    case 4:
        return QStringLiteral("None");
    case 5:
        return QStringLiteral("Opposite");
    case 6:
        return QStringLiteral("RGB Complement");
    case 7:
        return QStringLiteral("Local Adaptive B/W");
    default:
        return QStringLiteral("Unknown");
    }
}

QString granularityName(int granularity)
{
    switch (granularity) {
    case 0:
        return QStringLiteral("Per Pixel");
    case 1:
        return QStringLiteral("Regional");
    case 2:
        return QStringLiteral("Whole Cursor");
    case 3:
        return QStringLiteral("Intelligent Automatic");
    default:
        return QStringLiteral("Unknown");
    }
}

QString geometryModeName(int geometryMode)
{
    return geometryMode == 1 ? QStringLiteral("Minimal Arrow") : QStringLiteral("Native");
}

QStringList builtinAliasList()
{
    QStringList aliases;
    aliases.reserve(static_cast<qsizetype>(BuiltinPresetAliases.size()));
    for (const BuiltinPresetEntry &entry : BuiltinPresetAliases) {
        aliases.append(QString::fromLatin1(entry.alias.data(), static_cast<qsizetype>(entry.alias.size())));
    }
    return aliases;
}

} // namespace

bool hasHeadlessCliFlags(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (argv[i] == nullptr) {
            continue;
        }
        const std::string_view arg(argv[i]);
        if (arg == "--") {
            break;
        }
        if (arg == "--toggle"
            || arg == "--preset"
            || arg.starts_with("--preset=")
            || arg == "--status"
            || arg == "--list-presets"
            || arg == "-h"
            || arg == "--help"
            || arg == "--help-all"
            || arg == "-v"
            || arg == "--version") {
            return true;
        }
    }
    return false;
}

void registerCliOptions(QCommandLineParser &parser)
{
    parser.addOption(QCommandLineOption(
        QStringLiteral("toggle"),
        QStringLiteral("Toggle between Native Pointer and the last active Adaptive Cursor profile.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("preset"),
        QStringLiteral("Apply a built-in preset or saved user profile."),
        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("status"),
        QStringLiteral("Print the active Adaptive Cursor configuration.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("list-presets"),
        QStringLiteral("List built-in preset aliases and saved user profiles.")));
}

std::optional<CliResult> dispatchCliCommand(const QCommandLineParser &parser)
{
    const bool toggleSet = parser.isSet(QStringLiteral("toggle"));
    const bool presetSet = parser.isSet(QStringLiteral("preset"));
    const bool statusSet = parser.isSet(QStringLiteral("status"));
    const bool listSet = parser.isSet(QStringLiteral("list-presets"));

    const int activeCount = int(toggleSet) + int(presetSet) + int(statusSet) + int(listSet);
    if (activeCount == 0) {
        return std::nullopt;
    }
    if (activeCount > 1) {
        return CliResult{
            2,
            QString(),
            QStringLiteral("Specify only one of --toggle, --preset, --status, or --list-presets.\n")};
    }

    if (toggleSet) {
        return runToggleCommand();
    }
    if (presetSet) {
        return runPresetCommand(parser.value(QStringLiteral("preset")));
    }
    if (statusSet) {
        return runStatusCommand();
    }
    return runListPresetsCommand();
}

CursorSettingsState readKwinEffectState()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    config->reparseConfiguration();
    const KConfigGroup group(config, QStringLiteral("Effect-adaptivecursor"));
    return readCursorSettingsFromGroup(group);
}

bool writeKwinEffectState(const CursorSettingsState &state)
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    config->reparseConfiguration();
    KConfigGroup group(config, QStringLiteral("Effect-adaptivecursor"));
    writeCursorSettingsToGroup(group, state);
    if (!config->sync()) {
        return false;
    }
    triggerKwinReconfigure();
    return true;
}

CliResult runToggleCommand()
{
    const CursorSettingsState current = readKwinEffectState();
    auto appConfig = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
    appConfig->reparseConfiguration();

    if (current.renderMode != 0) {
        KConfigGroup backupGroup(appConfig, QStringLiteral("ToggleBackup"));
        writeCursorSettingsToGroup(backupGroup, current);
        if (!appConfig->sync()) {
            return CliResult{1, QString(), QStringLiteral("Failed to write ToggleBackup in adaptivecursorrc.\n")};
        }
        if (!writeKwinEffectState(nativePassthroughState())) {
            return CliResult{1, QString(), QStringLiteral("Failed to write Native Pointer state to kwinrc.\n")};
        }
        return CliResult{0, QStringLiteral("Native Pointer active (saved previous profile)\n"), QString()};
    }

    CursorSettingsState restored = *namedPresetState(SmartContrastPresetIndex);
    if (appConfig->hasGroup(QStringLiteral("ToggleBackup"))) {
        const KConfigGroup backupGroup(appConfig, QStringLiteral("ToggleBackup"));
        const CursorSettingsState backupState = readCursorSettingsFromGroup(backupGroup);
        if (backupState.renderMode != 0) {
            restored = backupState;
        }
    }

    if (!writeKwinEffectState(restored)) {
        return CliResult{1, QString(), QStringLiteral("Failed to restore Adaptive Cursor state to kwinrc.\n")};
    }
    return CliResult{0, QStringLiteral("Restored Adaptive Cursor\n"), QString()};
}

CliResult runPresetCommand(const QString &presetArg)
{
    const QString trimmed = presetArg.trimmed();
    if (!trimmed.isEmpty()) {
        for (const BuiltinPresetEntry &entry : BuiltinPresetAliases) {
            if (trimmed.compare(entry.alias, Qt::CaseInsensitive) == 0) {
                const CursorSettingsState targetState = entry.factory();
                backupActiveStateIfSwitchingToNative(targetState);
                if (!writeKwinEffectState(targetState)) {
                    return CliResult{1, QString(), QStringLiteral("Failed to write kwinrc.\n")};
                }
                const QString display = QString::fromLatin1(
                    entry.displayName.data(), static_cast<qsizetype>(entry.displayName.size()));
                return CliResult{0, QStringLiteral("Applied preset: %1\n").arg(display), QString()};
            }
        }

        if (const std::optional<NamedUserProfile> profile = findUserProfile(trimmed)) {
            backupActiveStateIfSwitchingToNative(profile->state);
            if (!writeKwinEffectState(profile->state)) {
                return CliResult{1, QString(), QStringLiteral("Failed to write kwinrc.\n")};
            }
            return CliResult{0, QStringLiteral("Applied user profile: %1\n").arg(profile->name), QString()};
        }
    }

    QStringList validNames = builtinAliasList();
    const QVector<NamedUserProfile> userProfiles = loadUserProfiles();
    for (const NamedUserProfile &profile : userProfiles) {
        validNames.append(profile.name);
    }

    const QString err = QStringLiteral("Unknown preset '%1'.\nValid presets: %2\n")
                            .arg(sanitizeDisplayToken(trimmed), validNames.join(QStringLiteral(", ")));
    return CliResult{2, QString(), err};
}

CliResult runStatusCommand()
{
    const CursorSettingsState state = readKwinEffectState();
    const QString out = QStringLiteral(
        "Preset: %1 (%2)\n"
        "RenderMode: %3 (%4)\n"
        "OutlineStyle: %5 (%6)\n"
        "OutlineWidth: %7 px\n"
        "DecisionGranularity: %8 (%9)\n"
        "GeometryMode: %10 (%11)\n")
        .arg(presetDisplayName(state))
        .arg(state.preset)
        .arg(state.renderMode)
        .arg(renderModeName(state.renderMode))
        .arg(state.outlineStyle)
        .arg(outlineStyleName(state.outlineStyle))
        .arg(state.outlineWidth, 0, 'f', 2)
        .arg(state.decisionGranularity)
        .arg(granularityName(state.decisionGranularity))
        .arg(state.geometryMode)
        .arg(geometryModeName(state.geometryMode));
    return CliResult{0, out, QString()};
}

CliResult runListPresetsCommand()
{
    QString out = QStringLiteral(
        "Built-in presets:\n"
        "  smart, smart-contrast\n"
        "  compact, compact-bold\n"
        "  exact, windows\n"
        "  native, off\n"
        "  adaptive, default\n"
        "  maximum\n"
        "  minimal\n"
        "  ultimate\n"
        "\n"
        "User profiles:\n");

    const QVector<NamedUserProfile> profiles = loadUserProfiles();
    if (profiles.isEmpty()) {
        out += QStringLiteral("  (none)\n");
    } else {
        for (const NamedUserProfile &profile : profiles) {
            out += QStringLiteral("  %1\n").arg(profile.name);
        }
    }
    return CliResult{0, out, QString()};
}

} // namespace AdaptiveCursorApp
