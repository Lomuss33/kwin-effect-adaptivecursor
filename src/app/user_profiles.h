/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "cursor_presets.h"

#include <QString>
#include <QVector>

#include <optional>

class KConfigGroup;

namespace AdaptiveCursorApp
{

inline constexpr int MaxUserProfiles = 12;
inline constexpr int MaxUserProfileNameLength = 40;
inline constexpr qsizetype MaxIniSnippetChars = 16384;

struct NamedUserProfile {
    QString name;
    CursorSettingsState state;
};

[[nodiscard]] CursorSettingsState kcfgDefaultCursorSettingsState();
[[nodiscard]] CursorSettingsState clampCursorSettingsState(const CursorSettingsState &state);
[[nodiscard]] CursorSettingsState readCursorSettingsFromGroup(const KConfigGroup &group);
void writeCursorSettingsToGroup(KConfigGroup &group, const CursorSettingsState &state);

[[nodiscard]] bool isReservedUserProfileName(const QString &name);
[[nodiscard]] bool validateUserProfileName(const QString &name, QString *error = nullptr);
[[nodiscard]] QString sanitizeDisplayToken(const QString &raw, qsizetype maxLength = 64);

[[nodiscard]] QVector<NamedUserProfile> loadUserProfiles();
bool saveUserProfile(const QString &name, const CursorSettingsState &state, QString *error = nullptr);
bool deleteUserProfile(const QString &name);
[[nodiscard]] std::optional<NamedUserProfile> findUserProfile(const QString &name);

[[nodiscard]] QString formatIniSnippet(const CursorSettingsState &state);
bool parseIniSnippet(const QString &text, CursorSettingsState &out, QString *error = nullptr);

} // namespace AdaptiveCursorApp
