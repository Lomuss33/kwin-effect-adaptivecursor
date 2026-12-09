#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

# Safe nested KWin discovery/activation/render smoke test. Never uses the live
# D-Bus session, live Wayland socket, or the system plugin directory.
set -euo pipefail

stage=${1:-/tmp/adaptivecursor-stage}
evidence=${2:-${ADAPTIVECURSOR_EVIDENCE_DIR:-}}
project=$(cd "$(dirname "$0")/.." && pwd)

plugin=$(find "$stage" -type f -path '*/qt6/plugins/kwin/effects/plugins/adaptivecursor.so' | head -n 1 || true)
kcm=$(find "$stage" -type f -path '*/qt6/plugins/kwin/effects/configs/kwin_adaptivecursor_config.so' | head -n 1 || true)
if [[ -z "$plugin" || ! -f "$plugin" ]]; then
    printf 'adaptivecursor.so not found under %s\n' "$stage" >&2
    exit 1
fi
if [[ -z "$kcm" || ! -f "$kcm" ]]; then
    printf 'kwin_adaptivecursor_config.so not found under %s\n' "$stage" >&2
    exit 1
fi

root=$(mktemp -d /tmp/adaptivecursor-smoke.XXXXXX)
succeeded=0
cleanup() {
    local status=$?
    if [[ -n "$evidence" ]]; then
        mkdir -p "$evidence"
        cp -a "$root"/. "$evidence"/ 2>/dev/null || true
        printf 'nested evidence: %s\n' "$evidence" >&2
        rm -rf "$root" 2>/dev/null || true
    elif [[ $succeeded -eq 1 && $status -eq 0 ]]; then
        rm -rf "$root" 2>/dev/null || true
    else
        printf 'nested smoke failed; evidence retained at %s\n' "$root" >&2
    fi
}
trap cleanup EXIT

qt_plugin_root=${plugin%/kwin/effects/plugins/adaptivecursor.so}
mkdir -p "$root/config" "$root/cache" "$root/data" "$root/runtime" "$root/helper"
chmod 700 "$root/runtime"
socket="adaptivecursor-private-$$"

# Build the deliberately guarded private-socket-only input helper. Generated
# protocol code stays inside the disposable nested-test directory.
wayland-scanner client-header "$project/tools/protocols/fake-input.xml" \
    "$root/helper/fake-input-client-protocol.h"
wayland-scanner private-code "$project/tools/protocols/fake-input.xml" \
    "$root/helper/fake-input-protocol.c"
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$root/helper" \
    "$project/tools/private_fake_input.c" "$root/helper/fake-input-protocol.c" \
    $(pkg-config --cflags --libs wayland-client) \
    -o "$root/helper/private-fake-input"

cat >"$root/config/kwinrc" <<'EOF'
[Plugins]
adaptivecursorEnabled=true

[Effect-adaptivecursor]
RenderMode=0
Preset=4
GeometryMode=0
OutlineStyle=4
OutlineWidth=0
DecisionGranularity=0
RegionalRadius=6.0
DecisionHysteresis=0.0
AutomaticComplexityThreshold=0.18
AdaptiveThreshold=0.18
AdaptiveSoftness=0.08
MinimumContrast=4.5
TransitionSoftness=0.15
InversionStrength=1.0
EOF
sha256sum "$plugin" "$kcm" "$root/helper/private-fake-input" \
    "$project/tools/protocols/fake-input.xml" >"$root/artifact-sha256.txt"
printf 'stage=%s\nproject=%s\nsocket=%s\n' "$stage" "$project" "$socket" >"$root/run.txt"

set +e
env XDG_CONFIG_HOME="$root/config" \
    XDG_CACHE_HOME="$root/cache" \
    XDG_DATA_HOME="$root/data" \
    XDG_RUNTIME_DIR="$root/runtime" \
    QT_PLUGIN_PATH="$qt_plugin_root" \
    dbus-run-session -- bash -c '
    set -euo pipefail
    root=$1
    project=$2
    socket=$3

    contains_effect() {
        local property=$1
        busctl --user get-property org.kde.KWin /Effects \
            org.kde.kwin.Effects "$property" 2>/dev/null | grep -qw adaptivecursor
    }

    wait_for_state() {
        local expected_active=$1
        for _ in $(seq 1 100); do
            if contains_effect loadedEffects; then
                if [[ "$expected_active" == yes ]] && contains_effect activeEffects; then
                    return 0
                fi
                if [[ "$expected_active" == no ]] && ! contains_effect activeEffects; then
                    return 0
                fi
            fi
            sleep .05
        done
        echo "timed out waiting for loaded=true active=$expected_active" >&2
        busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects loadedEffects >&2 || true
        busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects activeEffects >&2 || true
        return 1
    }

    QT_FORCE_STDERR_LOGGING=1 ADAPTIVECURSOR_TRACE=1 \
    KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 \
    kwin_wayland --virtual --no-lockscreen --no-global-shortcuts \
        --socket="$socket" --width=1280 --height=800 \
        >"$root/kwin.log" 2>&1 &
    kwin=$!
    input=
    cleanup_nested() {
        if [[ -n "$input" ]]; then
            kill "$input" 2>/dev/null || true
            wait "$input" 2>/dev/null || true
        fi
        kill "$kwin" 2>/dev/null || true
        wait "$kwin" 2>/dev/null || true
    }
    trap cleanup_nested EXIT

    for _ in $(seq 1 100); do
        test -S "$XDG_RUNTIME_DIR/$socket" && break
        sleep .05
    done
    test -S "$XDG_RUNTIME_DIR/$socket"
    wait_for_state no

    ADAPTIVECURSOR_PRIVATE_TEST=1 WAYLAND_DISPLAY="$socket" \
        "$root/helper/private-fake-input" --socket "$socket" \
        --x 640 --y 400 --repeat-ms 50 \
        >"$root/private-input.log" 2>&1 &
    input=$!
    for _ in $(seq 1 100); do
        grep -q "private fake input ready" "$root/private-input.log" 2>/dev/null && break
        kill -0 "$input" 2>/dev/null || break
        sleep .05
    done
    grep -q "private fake input ready" "$root/private-input.log"
    kill -0 "$input"

    : >"$root/states.log"
    for mode in 0 1 2 3 4; do
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RenderMode "$mode"
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineStyle 4
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineWidth 0
        busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
            reconfigureEffect s adaptivecursor >>"$root/states.log"
        if [[ "$mode" == 0 ]]; then
            wait_for_state no
        else
            wait_for_state yes
        fi
        {
            printf "mode=%s outline=none\n" "$mode"
            busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects loadedEffects
            busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects activeEffects
        } >>"$root/states.log"
        WAYLAND_DISPLAY="$socket" QT_QPA_PLATFORM=wayland \
            python3 "$project/tools/wayland_test_canvas.py" --animate --seconds 1 \
            --shape arrow >>"$root/client-mode-${mode}.log" 2>&1
    done

    # Exercise the Hybrid explicit adaptive-outline path separately from its
    # interior-only state.
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RenderMode 4
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineStyle 0
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineWidth 1
    busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
        reconfigureEffect s adaptivecursor >>"$root/states.log"
    wait_for_state yes
    printf "mode=4 outline=adaptive width=1\n" >>"$root/states.log"
    WAYLAND_DISPLAY="$socket" QT_QPA_PLATFORM=wayland \
        python3 "$project/tools/wayland_test_canvas.py" --animate --seconds 1 \
        --shape busy >>"$root/client-mode-4-outline.log" 2>&1

    # Exercise every decision granularity with Minimal + Hybrid + Opposite and
    # the zero, fractional, preferred and maximum perimeter widths.
    for entry in "0 0" "1 0.25" "2 1" "3 8"; do
        read -r granularity width <<<"$entry"
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key Preset 5
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key GeometryMode 1
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RenderMode 4
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineStyle 5
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineWidth "$width"
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key DecisionGranularity "$granularity"
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key DecisionHysteresis 0.02
        kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key AutomaticComplexityThreshold 0.18
        busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
            reconfigureEffect s adaptivecursor >>"$root/states.log"
        wait_for_state yes
        printf "ultimate granularity=%s width=%s\n" "$granularity" "$width" >>"$root/states.log"
        WAYLAND_DISPLAY="$socket" QT_QPA_PLATFORM=wayland \
            python3 "$project/tools/wayland_test_canvas.py" --animate --seconds 1 \
            --page stripes --expected-mode 4 --shape arrow \
            >>"$root/client-ultimate-${granularity}-${width}.log" 2>&1
    done

    # Preferred v0.2.3 path: exact RGB inversion in the body plus a stabilized,
    # nearest-filtered Regional black/white decision for each local edge area.
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key Preset 6
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key GeometryMode 1
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RenderMode 1
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineStyle 7
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineWidth 1
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key DecisionGranularity 1
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RegionalRadius 3.0
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key DecisionHysteresis 0.02
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key InversionStrength 1.0
    busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
        reconfigureEffect s adaptivecursor >>"$root/states.log"
    wait_for_state yes
    printf "smart-contrast mode=1 perimeter=7 width=1 regional=3\n" >>"$root/states.log"
    WAYLAND_DISPLAY="$socket" QT_QPA_PLATFORM=wayland \
        python3 "$project/tools/wayland_test_canvas.py" --animate --seconds 1 \
        --page stripes --expected-mode 1 --shape arrow \
        >>"$root/client-smart-contrast.log" 2>&1

    cp "$XDG_CONFIG_HOME/kwinrc" "$root/kwinrc.effective"
    kill -0 "$kwin"
    kill -0 "$input"
    grep -F "adaptivecursor paint copy-and-analysis-path-reached" "$root/kwin.log" >/dev/null
    grep -F "adaptivecursor copy " "$root/kwin.log" >/dev/null
    grep -F "adaptivecursor analysis resources " "$root/kwin.log" >/dev/null
    grep -F "adaptivecursor analysis pass " "$root/kwin.log" >/dev/null
    if grep -Fq "cursor-already-hidden-externally" "$root/kwin.log"; then
        echo "private pointer did not release KWin external cursor-hidden state" >&2
        exit 1
    fi
    if grep -Eqi "shader.*(failed|error)|failed to (compile|link)" "$root/kwin.log"; then
        echo "shader failure found in nested KWin log" >&2
        exit 1
    fi
    if [[ -n "${ADAPTIVECURSOR_TEST_FAIL_ONCE:-}" ]]; then
        failure="adaptivecursor injected one-shot failure ${ADAPTIVECURSOR_TEST_FAIL_ONCE}"
        count=$(grep -Fc "$failure" "$root/kwin.log" || true)
        if [[ "$count" -ne 1 ]]; then
            echo "expected exactly one injected failure log, found $count" >&2
            exit 1
        fi
        line=$(grep -Fn "$failure" "$root/kwin.log" | cut -d: -f1)
        tail -n "+$((line + 1))" "$root/kwin.log" \
            | grep -F "adaptivecursor analysis pass " >/dev/null
    fi
    ' bash "$root" "$project" "$socket"
status=$?
set -e
if [[ $status -ne 0 ]]; then
    exit "$status"
fi

succeeded=1
printf 'nested adaptivecursor modes 0-4 smoke test passed\n'
