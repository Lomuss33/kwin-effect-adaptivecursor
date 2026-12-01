#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

stage=${1:?usage: check-staged.sh STAGE-DIR}
effect="$stage/usr/lib64/qt6/plugins/kwin/effects/plugins/adaptivecursor.so"
kcm="$stage/usr/lib64/qt6/plugins/kwin/effects/configs/kwin_adaptivecursor_config.so"
if [[ ! -f "$effect" || ! -f "$kcm" ]]; then
    # cmake --install --prefix /tmp/foo produces /tmp/foo/lib64, while an RPM
    # DESTDIR install produces DESTDIR/usr/lib64.
    effect="$stage/lib64/qt6/plugins/kwin/effects/plugins/adaptivecursor.so"
    kcm="$stage/lib64/qt6/plugins/kwin/effects/configs/kwin_adaptivecursor_config.so"
fi
if [[ ! -f "$effect" || ! -f "$kcm" ]]; then
    echo "error: expected staged KWin modules are missing" >&2
    find "$stage" -type f -print >&2 || true
    exit 1
fi
mapfile -t files < <(find "$stage" -type f | sort)
[[ "${#files[@]}" -eq 2 ]] || {
    printf 'error: expected exactly two staged files, found %s\n' "${#files[@]}" >&2
    printf '%s\n' "${files[@]}" >&2
    exit 1
}
for module in "$effect" "$kcm"; do
    if readelf -d "$module" | grep -Eq 'RPATH|RUNPATH'; then
        echo "error: module contains RPATH/RUNPATH: $module" >&2
        exit 1
    fi
    file "$module"
done
printf 'staged installation checks passed: %s\n' "$stage"
