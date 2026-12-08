/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "cursor_presets.h"

#include <QString>

#include <optional>

class QCommandLineParser;

namespace AdaptiveCursorApp
{

struct CliResult {
    int exitCode = 0;
    QString stdoutText;
    QString stderrText;
};

[[nodiscard]] bool hasHeadlessCliFlags(int argc, char *argv[]);

void registerCliOptions(QCommandLineParser &parser);
[[nodiscard]] std::optional<CliResult> dispatchCliCommand(const QCommandLineParser &parser);

[[nodiscard]] CursorSettingsState readKwinEffectState();
bool writeKwinEffectState(const CursorSettingsState &state);

[[nodiscard]] CliResult runToggleCommand();
[[nodiscard]] CliResult runPresetCommand(const QString &presetArg);
[[nodiscard]] CliResult runStatusCommand();
[[nodiscard]] CliResult runListPresetsCommand();

} // namespace AdaptiveCursorApp
