/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor.h"

#include "effect/effect.h"

KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED(
    KWin::AdaptiveCursorEffect,
    "metadata.json",
    return KWin::AdaptiveCursorEffect::supported();,
    return false;)

#include "plugin.moc"
