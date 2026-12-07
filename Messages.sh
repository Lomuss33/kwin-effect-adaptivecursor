#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later
$EXTRACTRC src/kcm/*.ui src/*.kcfg >> rc.cpp
$XGETTEXT src/*.cpp src/kcm/*.cpp rc.cpp -o "$podir/kwin_effect_adaptivecursor.pot"
rm -f rc.cpp
