/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "user_profiles.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>

namespace AdaptiveCursorApp
{

namespace
{

constexpr std::array<QLatin1StringView, 14> ReservedCliAliases = {
    QLatin1StringView("smart"),
    QLatin1StringView("smart-contrast"),
    QLatin1StringView("compact"),
    QLatin1StringView("compact-bold"),
    QLatin1StringView("exact"),
    QLatin1StringView("windows"),
    QLatin1StringView("native"),
    QLatin1StringView("off"),
    QLatin1StringView("default"),
    QLatin1StringView("adaptive"),
    QLatin1StringView("maximum"),
    QLatin1StringView("minimal"),
    QLatin1StringView("ultimate"),
    QLatin1StringView("custom"),
};

double finiteOr(double value, double fallback)
{
    return std::isfinite(value) ? value : fallback;
}

QString profileGroupName(const QString &trimmedName)
{
    return QStringLiteral("UserProfile-") + QString::fromLatin1(trimmedName.toUtf8().toHex());
}

void setError(QString *error, const QString &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

bool isDisallowedCodePoint(char32_t cp)
{
    const QChar::Category cat = QChar::category(cp);
    return cat == QChar::Other_Control
        || cat == QChar::Other_Format
        || cat == QChar::Separator_Line
        || cat == QChar::Separator_Paragraph
        || (cp >= 0xE0000U && cp <= 0xE007FU)
        || (cp >= 0xE0100U && cp <= 0xE01EFU)
        || cp == 0xFEFFU;
}

bool containsDisallowedChars(const QString &name)
{
    const QList<uint> codePoints = name.toUcs4();
    for (const uint rawCp : codePoints) {
        if (isDisallowedCodePoint(static_cast<char32_t>(rawCp))) {
            return true;
        }
    }
    return false;
}

int findNameIndexCaseInsensitive(const QStringList &names, const QString &trimmedTarget)
{
    for (int i = 0; i < names.size(); ++i) {
        if (names.at(i).trimmed().compare(trimmedTarget, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

} // namespace

CursorSettingsState kcfgDefaultCursorSettingsState()
{
    return CursorSettingsState{
        AdaptiveRecommendedPresetIndex, // preset = 2
        0,                              // geometryMode = 0
        4,                              // renderMode = 4
        0,                              // outlineStyle = 0
        1.0,                            // outlineWidth = 1.00
        0,                              // decisionGranularity = 0
        4.5,                            // minimumContrast = 4.50
        0.15,                           // transitionSoftness = 0.15
        1.0,                            // inversionStrength = 1.00
        0.18,                           // adaptiveThreshold = 0.18
        0.08,                           // adaptiveSoftness = 0.08
        6.0,                            // regionalRadius = 6.00
        0.0,                            // decisionHysteresis = 0.00
        0.18                            // automaticComplexityThreshold = 0.18
    };
}

CursorSettingsState clampCursorSettingsState(const CursorSettingsState &state)
{
    const CursorSettingsState defaults = kcfgDefaultCursorSettingsState();
    CursorSettingsState clamped;
    clamped.preset = std::clamp(state.preset, 0, 6);
    clamped.geometryMode = std::clamp(state.geometryMode, 0, 1);
    clamped.renderMode = std::clamp(state.renderMode, 0, 4);
    clamped.outlineStyle = std::clamp(state.outlineStyle, 0, 7);
    clamped.outlineWidth = std::clamp(finiteOr(state.outlineWidth, defaults.outlineWidth), 0.0, 8.0);
    clamped.decisionGranularity = std::clamp(state.decisionGranularity, 0, 3);
    clamped.minimumContrast = std::clamp(finiteOr(state.minimumContrast, defaults.minimumContrast), 1.0, 21.0);
    clamped.transitionSoftness = std::clamp(finiteOr(state.transitionSoftness, defaults.transitionSoftness), 0.0, 1.0);
    clamped.inversionStrength = std::clamp(finiteOr(state.inversionStrength, defaults.inversionStrength), 0.0, 1.0);
    clamped.adaptiveThreshold = std::clamp(finiteOr(state.adaptiveThreshold, defaults.adaptiveThreshold), 0.10, 0.90);
    clamped.adaptiveSoftness = std::clamp(finiteOr(state.adaptiveSoftness, defaults.adaptiveSoftness), 0.0, 0.40);
    clamped.regionalRadius = std::clamp(finiteOr(state.regionalRadius, defaults.regionalRadius), 1.0, 24.0);
    clamped.decisionHysteresis = std::clamp(finiteOr(state.decisionHysteresis, defaults.decisionHysteresis), 0.0, 0.10);
    clamped.automaticComplexityThreshold = std::clamp(
        finiteOr(state.automaticComplexityThreshold, defaults.automaticComplexityThreshold), 0.02, 0.50);
    return clamped;
}

CursorSettingsState readCursorSettingsFromGroup(const KConfigGroup &group)
{
    const CursorSettingsState defaults = kcfgDefaultCursorSettingsState();
    CursorSettingsState state;
    state.preset = group.readEntry("Preset", defaults.preset);
    state.geometryMode = group.readEntry("GeometryMode", defaults.geometryMode);
    state.renderMode = group.readEntry("RenderMode", defaults.renderMode);
    state.outlineStyle = group.readEntry("OutlineStyle", defaults.outlineStyle);
    state.outlineWidth = group.readEntry("OutlineWidth", defaults.outlineWidth);
    state.decisionGranularity = group.readEntry("DecisionGranularity", defaults.decisionGranularity);
    state.minimumContrast = group.readEntry("MinimumContrast", defaults.minimumContrast);
    state.transitionSoftness = group.readEntry("TransitionSoftness", defaults.transitionSoftness);
    state.inversionStrength = group.readEntry("InversionStrength", defaults.inversionStrength);
    state.adaptiveThreshold = group.readEntry("AdaptiveThreshold", defaults.adaptiveThreshold);
    state.adaptiveSoftness = group.readEntry("AdaptiveSoftness", defaults.adaptiveSoftness);
    state.regionalRadius = group.readEntry("RegionalRadius", defaults.regionalRadius);
    state.decisionHysteresis = group.readEntry("DecisionHysteresis", defaults.decisionHysteresis);
    state.automaticComplexityThreshold = group.readEntry(
        "AutomaticComplexityThreshold", defaults.automaticComplexityThreshold);
    return clampCursorSettingsState(state);
}

void writeCursorSettingsToGroup(KConfigGroup &group, const CursorSettingsState &state)
{
    const CursorSettingsState clamped = clampCursorSettingsState(state);
    group.writeEntry("Preset", clamped.preset);
    group.writeEntry("GeometryMode", clamped.geometryMode);
    group.writeEntry("RenderMode", clamped.renderMode);
    group.writeEntry("OutlineStyle", clamped.outlineStyle);
    group.writeEntry("OutlineWidth", clamped.outlineWidth);
    group.writeEntry("DecisionGranularity", clamped.decisionGranularity);
    group.writeEntry("MinimumContrast", clamped.minimumContrast);
    group.writeEntry("TransitionSoftness", clamped.transitionSoftness);
    group.writeEntry("InversionStrength", clamped.inversionStrength);
    group.writeEntry("AdaptiveThreshold", clamped.adaptiveThreshold);
    group.writeEntry("AdaptiveSoftness", clamped.adaptiveSoftness);
    group.writeEntry("RegionalRadius", clamped.regionalRadius);
    group.writeEntry("DecisionHysteresis", clamped.decisionHysteresis);
    group.writeEntry("AutomaticComplexityThreshold", clamped.automaticComplexityThreshold);
}

bool isReservedUserProfileName(const QString &name)
{
    const QString trimmed = name.trimmed();
    for (const QLatin1StringView alias : ReservedCliAliases) {
        if (trimmed.compare(alias, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool validateUserProfileName(const QString &name, QString *error)
{
    if (containsDisallowedChars(name)) {
        setError(error, QStringLiteral("Profile name must not contain control, invisible, or formatting characters."));
        return false;
    }

    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        setError(error, QStringLiteral("Profile name must not be empty."));
        return false;
    }
    if (trimmed.size() > MaxUserProfileNameLength) {
        setError(error, QStringLiteral("Profile name must be at most %1 characters.").arg(MaxUserProfileNameLength));
        return false;
    }
    if (isReservedUserProfileName(trimmed)) {
        setError(error, QStringLiteral("Profile name '%1' is reserved by a built-in CLI alias.").arg(sanitizeDisplayToken(trimmed)));
        return false;
    }
    return true;
}

QString sanitizeDisplayToken(const QString &raw, qsizetype maxLength)
{
    const qsizetype limit = std::max<qsizetype>(1, maxLength);
    QString cleaned;
    cleaned.reserve(std::min(raw.size(), limit + 4));
    const QList<uint> codePoints = raw.toUcs4();
    qsizetype keptCount = 0;
    bool truncated = false;
    for (const uint rawCp : codePoints) {
        const char32_t cp = static_cast<char32_t>(rawCp);
        if (isDisallowedCodePoint(cp)) {
            continue;
        }
        if (keptCount >= limit) {
            truncated = true;
            break;
        }
        cleaned.append(QChar::fromUcs4(cp));
        ++keptCount;
    }
    if (truncated) {
        cleaned.append(QStringLiteral("..."));
    }
    return cleaned;
}

QVector<NamedUserProfile> loadUserProfiles()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
    config->reparseConfiguration();

    const KConfigGroup indexGroup(config, QStringLiteral("UserProfiles"));
    const QStringList names = indexGroup.readEntry("Names", QStringList{});

    QVector<NamedUserProfile> profiles;
    profiles.reserve(std::min<qsizetype>(names.size(), MaxUserProfiles));
    QStringList seenNames;
    for (const QString &rawName : names) {
        const QString trimmed = rawName.trimmed();
        if (!validateUserProfileName(trimmed)) {
            continue;
        }
        if (findNameIndexCaseInsensitive(seenNames, trimmed) >= 0) {
            continue;
        }
        const QString groupName = profileGroupName(trimmed);
        if (!config->hasGroup(groupName)) {
            continue;
        }
        seenNames.append(trimmed);
        const KConfigGroup profileGroup(config, groupName);
        profiles.push_back(NamedUserProfile{trimmed, readCursorSettingsFromGroup(profileGroup)});
        if (profiles.size() >= MaxUserProfiles) {
            break;
        }
    }
    return profiles;
}

bool saveUserProfile(const QString &name, const CursorSettingsState &state, QString *error)
{
    if (!validateUserProfileName(name, error)) {
        return false;
    }

    const QString trimmed = name.trimmed();
    auto config = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
    config->reparseConfiguration();

    KConfigGroup indexGroup(config, QStringLiteral("UserProfiles"));
    QStringList names = indexGroup.readEntry("Names", QStringList{});

    const int existingIndex = findNameIndexCaseInsensitive(names, trimmed);
    if (existingIndex >= 0) {
        const QString previousName = names.at(existingIndex).trimmed();
        if (previousName != trimmed) {
            config->deleteGroup(profileGroupName(previousName));
        }
        names[existingIndex] = trimmed;
    } else {
        int activeCount = 0;
        for (const QString &entry : std::as_const(names)) {
            const QString candidate = entry.trimmed();
            if (!candidate.isEmpty() && config->hasGroup(profileGroupName(candidate))) {
                ++activeCount;
            }
        }
        if (activeCount >= MaxUserProfiles) {
            setError(error, QStringLiteral("Cannot save more than %1 user profiles.").arg(MaxUserProfiles));
            return false;
        }
        names.append(trimmed);
    }

    KConfigGroup profileGroup(config, profileGroupName(trimmed));
    writeCursorSettingsToGroup(profileGroup, state);
    indexGroup.writeEntry("Names", names);

    if (!config->sync()) {
        setError(error, QStringLiteral("Failed to write adaptivecursorrc."));
        return false;
    }
    return true;
}

bool deleteUserProfile(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    auto config = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
    config->reparseConfiguration();

    KConfigGroup indexGroup(config, QStringLiteral("UserProfiles"));
    QStringList names = indexGroup.readEntry("Names", QStringList{});

    const int existingIndex = findNameIndexCaseInsensitive(names, trimmed);
    if (existingIndex < 0) {
        return false;
    }

    const QString storedName = names.at(existingIndex).trimmed();
    config->deleteGroup(profileGroupName(storedName));
    names.removeAt(existingIndex);
    indexGroup.writeEntry("Names", names);
    return config->sync();
}

std::optional<NamedUserProfile> findUserProfile(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }

    const QVector<NamedUserProfile> profiles = loadUserProfiles();
    for (const NamedUserProfile &profile : profiles) {
        if (profile.name.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return profile;
        }
    }
    return std::nullopt;
}

QString formatIniSnippet(const CursorSettingsState &state)
{
    const CursorSettingsState s = clampCursorSettingsState(state);
    return QStringLiteral(
        "[Effect-adaptivecursor]\n"
        "Preset=%1\n"
        "GeometryMode=%2\n"
        "RenderMode=%3\n"
        "OutlineStyle=%4\n"
        "OutlineWidth=%5\n"
        "DecisionGranularity=%6\n"
        "MinimumContrast=%7\n"
        "InversionStrength=%8\n"
        "RegionalRadius=%9\n"
        "DecisionHysteresis=%10\n"
        "AdaptiveThreshold=%11\n"
        "AdaptiveSoftness=%12\n"
        "TransitionSoftness=%13\n"
        "AutomaticComplexityThreshold=%14")
        .arg(s.preset)
        .arg(s.geometryMode)
        .arg(s.renderMode)
        .arg(s.outlineStyle)
        .arg(s.outlineWidth, 0, 'f', 2)
        .arg(s.decisionGranularity)
        .arg(s.minimumContrast, 0, 'f', 2)
        .arg(s.inversionStrength, 0, 'f', 2)
        .arg(s.regionalRadius, 0, 'f', 1)
        .arg(s.decisionHysteresis, 0, 'f', 3)
        .arg(s.adaptiveThreshold, 0, 'f', 3)
        .arg(s.adaptiveSoftness, 0, 'f', 2)
        .arg(s.transitionSoftness, 0, 'f', 2)
        .arg(s.automaticComplexityThreshold, 0, 'f', 2);
}

bool parseIniSnippet(const QString &text, CursorSettingsState &out, QString *error)
{
    struct IntFieldSpec {
        QLatin1StringView key;
        int CursorSettingsState::*member;
        int minValue;
        int maxValue;
        bool isPreset;
    };
    struct DoubleFieldSpec {
        QLatin1StringView key;
        double CursorSettingsState::*member;
        double minValue;
        double maxValue;
    };

    static constexpr std::array<IntFieldSpec, 5> IntFields = {{
        {QLatin1StringView("Preset"), &CursorSettingsState::preset, 0, 6, true},
        {QLatin1StringView("GeometryMode"), &CursorSettingsState::geometryMode, 0, 1, false},
        {QLatin1StringView("RenderMode"), &CursorSettingsState::renderMode, 0, 4, false},
        {QLatin1StringView("OutlineStyle"), &CursorSettingsState::outlineStyle, 0, 7, false},
        {QLatin1StringView("DecisionGranularity"), &CursorSettingsState::decisionGranularity, 0, 3, false},
    }};

    static constexpr std::array<DoubleFieldSpec, 9> DoubleFields = {{
        {QLatin1StringView("OutlineWidth"), &CursorSettingsState::outlineWidth, 0.0, 8.0},
        {QLatin1StringView("MinimumContrast"), &CursorSettingsState::minimumContrast, 1.0, 21.0},
        {QLatin1StringView("TransitionSoftness"), &CursorSettingsState::transitionSoftness, 0.0, 1.0},
        {QLatin1StringView("InversionStrength"), &CursorSettingsState::inversionStrength, 0.0, 1.0},
        {QLatin1StringView("AdaptiveThreshold"), &CursorSettingsState::adaptiveThreshold, 0.10, 0.90},
        {QLatin1StringView("AdaptiveSoftness"), &CursorSettingsState::adaptiveSoftness, 0.0, 0.40},
        {QLatin1StringView("RegionalRadius"), &CursorSettingsState::regionalRadius, 1.0, 24.0},
        {QLatin1StringView("DecisionHysteresis"), &CursorSettingsState::decisionHysteresis, 0.0, 0.10},
        {QLatin1StringView("AutomaticComplexityThreshold"), &CursorSettingsState::automaticComplexityThreshold, 0.02, 0.50},
    }};

    if (text.size() > MaxIniSnippetChars) {
        setError(error, QStringLiteral("INI snippet exceeds %1 characters.").arg(MaxIniSnippetChars));
        return false;
    }

    CursorSettingsState parsed = kcfgDefaultCursorSettingsState();
    bool hasPresetKey = false;
    bool hasNonPresetKey = false;
    int recognizedCount = 0;

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('['))) {
            if (!line.endsWith(QLatin1Char(']'))) {
                setError(error, QStringLiteral("Malformed section header: %1").arg(sanitizeDisplayToken(line)));
                return false;
            }
            if (line != QStringLiteral("[Effect-adaptivecursor]")) {
                setError(error, QStringLiteral("Unsupported section '%1' (expected [Effect-adaptivecursor]).").arg(sanitizeDisplayToken(line)));
                return false;
            }
            continue;
        }

        const qsizetype eqIndex = line.indexOf(QLatin1Char('='));
        if (eqIndex <= 0) {
            setError(error, QStringLiteral("Malformed line (expected Key=Value): %1").arg(sanitizeDisplayToken(line)));
            return false;
        }

        const QString key = line.left(eqIndex).trimmed();
        const QString valueStr = line.mid(eqIndex + 1).trimmed();
        if (key.isEmpty() || valueStr.isEmpty()) {
            setError(error, QStringLiteral("Malformed Key=Value entry: %1").arg(sanitizeDisplayToken(line)));
            return false;
        }

        bool matched = false;
        for (const IntFieldSpec &spec : IntFields) {
            if (key == spec.key) {
                bool ok = false;
                const int val = valueStr.toInt(&ok, 10);
                if (!ok) {
                    setError(error, QStringLiteral("Invalid integer value '%1' for key '%2'.")
                                        .arg(sanitizeDisplayToken(valueStr), sanitizeDisplayToken(key)));
                    return false;
                }
                parsed.*(spec.member) = std::clamp(val, spec.minValue, spec.maxValue);
                hasPresetKey = hasPresetKey || spec.isPreset;
                hasNonPresetKey = hasNonPresetKey || !spec.isPreset;
                ++recognizedCount;
                matched = true;
                break;
            }
        }
        if (matched) {
            continue;
        }

        for (const DoubleFieldSpec &spec : DoubleFields) {
            if (key == spec.key) {
                bool ok = false;
                const double val = valueStr.toDouble(&ok);
                if (!ok || !std::isfinite(val)) {
                    setError(error, QStringLiteral("Invalid numeric value '%1' for key '%2'.")
                                        .arg(sanitizeDisplayToken(valueStr), sanitizeDisplayToken(key)));
                    return false;
                }
                parsed.*(spec.member) = std::clamp(val, spec.minValue, spec.maxValue);
                hasNonPresetKey = true;
                ++recognizedCount;
                matched = true;
                break;
            }
        }
        if (!matched) {
            setError(error, QStringLiteral("Unknown Adaptive Cursor key: %1").arg(sanitizeDisplayToken(key)));
            return false;
        }
    }

    if (recognizedCount == 0) {
        setError(error, QStringLiteral("INI snippet contains no recognized Adaptive Cursor settings."));
        return false;
    }

    if (hasPresetKey && !hasNonPresetKey) {
        if (const auto named = namedPresetState(parsed.preset)) {
            parsed = *named;
        }
    } else if (hasNonPresetKey && !hasPresetKey) {
        parsed.preset = CustomPresetIndex;
    }

    out = parsed;
    return true;
}

} // namespace AdaptiveCursorApp
