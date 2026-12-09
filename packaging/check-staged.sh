#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

stage=${1:?usage: check-staged.sh STAGE-DIR}
prefix="$stage/usr"
if [[ ! -d "$stage/usr/lib64" && -d "$stage/lib64" ]]; then
    prefix="$stage"
fi

effect="$prefix/lib64/qt6/plugins/kwin/effects/plugins/adaptivecursor.so"
kcm="$prefix/lib64/qt6/plugins/kwin/effects/configs/kwin_adaptivecursor_config.so"
appbin="$prefix/bin/adaptivecursor-settings"
desktop="$prefix/share/applications/org.kde.adaptivecursor.desktop"
metainfo="$prefix/share/metainfo/org.kde.adaptivecursor.metainfo.xml"
icon="$prefix/share/icons/hicolor/scalable/apps/org.kde.adaptivecursor.svg"

for required in "$effect" "$kcm" "$appbin" "$desktop" "$metainfo" "$icon"; do
    if [[ ! -f "$required" ]]; then
        echo "error: expected staged file missing: $required" >&2
        find "$stage" -type f -print >&2 || true
        exit 1
    fi
done

mapfile -t files < <(find "$stage" -type f | sort)
[[ "${#files[@]}" -eq 6 ]] || {
    printf 'error: expected exactly six staged files, found %s\n' "${#files[@]}" >&2
    printf '%s\n' "${files[@]}" >&2
    exit 1
}

for module in "$effect" "$kcm" "$appbin"; do
    if readelf -d "$module" | grep -Eq 'RPATH|RUNPATH'; then
        echo "error: module contains RPATH/RUNPATH: $module" >&2
        exit 1
    fi
    if ! readelf -h "$module" | grep -Eq 'Type:[[:space:]]+DYN'; then
        echo "error: module is not PIE/shared ELF (Type: DYN): $module" >&2
        exit 1
    fi
    if ! readelf -lW "$module" | grep -q 'GNU_RELRO'; then
        echo "error: module missing GNU_RELRO: $module" >&2
        exit 1
    fi
    if ! readelf -d "$module" | grep -Eq '(^|[^A-Za-z0-9_])(BIND_NOW|NOW)([^A-Za-z0-9_]|$)'; then
        echo "error: module missing full RELRO (BIND_NOW): $module" >&2
        exit 1
    fi
    if readelf -lW "$module" | grep -Eq 'GNU_STACK.*RWE'; then
        echo "error: module has executable stack (RWE): $module" >&2
        exit 1
    fi
    file "$module"
done

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net "$metainfo"
fi

printf 'staged installation checks passed: %s\n' "$stage"
