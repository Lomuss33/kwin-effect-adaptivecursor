#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

# Coarse, isolated comparison for the nested compositor. It measures KWin's
# process CPU time/RSS while an identical animated Wayland client and virtual
# pointer workload are active. It does not measure physical GPU time, hardware
# cursor planes, direct scanout, or compositor damage area; those require
# host-specific instrumentation.
set -euo pipefail

stage=${1:-/tmp/adaptivecursor-stage}
duration=${2:-8}
project=$(cd "$(dirname "$0")/.." && pwd)

plugin=$(find "$stage" -type f -path '*/qt6/plugins/kwin/effects/plugins/adaptivecursor.so' | head -n 1 || true)
if [[ -z "$plugin" || ! -f "$plugin" ]]; then
    printf 'adaptivecursor.so not found under %s\n' "$stage" >&2
    exit 1
fi
qt_plugin_root=${plugin%/kwin/effects/plugins/adaptivecursor.so}

helper_root=$(mktemp -d /tmp/ac-hlp.XXXXXX)
tmp_roots=("$helper_root")
cleanup() {
    local dir
    for dir in "${tmp_roots[@]}"; do
        rm -rf "$dir" 2>/dev/null || true
    done
}
trap cleanup EXIT

wayland-scanner client-header "$project/tools/protocols/fake-input.xml" \
    "$helper_root/fake-input-client-protocol.h"
wayland-scanner private-code "$project/tools/protocols/fake-input.xml" \
    "$helper_root/fake-input-protocol.c"
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$helper_root" \
    "$project/tools/private_fake_input.c" "$helper_root/fake-input-protocol.c" \
    $(pkg-config --cflags --libs wayland-client) \
    -o "$helper_root/private-fake-input"

run_case() {
    local label=$1 enabled=$2 effect_config=${3:-}
    local root socket status
    # Keep paths compact so $XDG_RUNTIME_DIR/$socket stays well below UNIX_PATH_MAX (108 bytes),
    # while matching private_fake_input's required /tmp/adaptivecursor-smoke.* and
    # adaptivecursor-private-* isolated socket contract.
    root=$(mktemp -d /tmp/adaptivecursor-smoke.XXXXXX)
    tmp_roots+=("$root")
    socket="adaptivecursor-private-$$"

    mkdir -p "$root/c" "$root/x" "$root/d" "$root/r"
    chmod 700 "$root/r"
    {
        printf '[Plugins]\n'
        printf 'adaptivecursorEnabled=%s\n' "$([[ "$enabled" == 1 ]] && echo true || echo false)"
        if [[ -n "$effect_config" ]]; then
            printf '\n[Effect-adaptivecursor]\n%s\n' "$effect_config"
        fi
    } >"$root/c/kwinrc"

    set +e
    env XDG_CONFIG_HOME="$root/c" \
        XDG_CACHE_HOME="$root/x" \
        XDG_DATA_HOME="$root/d" \
        XDG_RUNTIME_DIR="$root/r" \
        QT_PLUGIN_PATH="$qt_plugin_root" \
        QT_QPA_PLATFORMTHEME="" \
        dbus-run-session -- bash -c '
        set -euo pipefail
        root=$1
        project=$2
        duration=$3
        label=$4
        socket=$5
        enabled=$6
        fake_input=$7

        kwin=
        input=
        client=
        cleanup_nested() {
            if [[ -n "$client" ]]; then
                kill "$client" 2>/dev/null || true
                wait "$client" 2>/dev/null || true
            fi
            if [[ -n "$input" ]]; then
                kill "$input" 2>/dev/null || true
                wait "$input" 2>/dev/null || true
            fi
            if [[ -n "$kwin" ]]; then
                kill "$kwin" 2>/dev/null || true
                wait "$kwin" 2>/dev/null || true
            fi
        }
        trap cleanup_nested EXIT

        KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 \
        kwin_wayland --virtual --no-lockscreen --no-global-shortcuts \
            --socket="$socket" --width=1280 --height=800 \
            >"$root/kwin.log" 2>&1 &
        kwin=$!

        for _ in $(seq 1 100); do
            test -S "$XDG_RUNTIME_DIR/$socket" && break
            sleep .05
        done
        test -S "$XDG_RUNTIME_DIR/$socket"

        ADAPTIVECURSOR_PRIVATE_TEST=1 WAYLAND_DISPLAY="$socket" \
            "$fake_input" --socket "$socket" \
            --x 640 --y 400 --repeat-ms 50 \
            >"$root/input.log" 2>&1 &
        input=$!
        for _ in $(seq 1 100); do
            grep -q "private fake input ready" "$root/input.log" 2>/dev/null && break
            kill -0 "$input" 2>/dev/null || break
            sleep .05
        done
        grep -q "private fake input ready" "$root/input.log"
        kill -0 "$input"

        for _ in $(seq 1 100); do
            busctl --user status org.kde.KWin >/dev/null 2>&1 && break
            sleep .05
        done
        busctl --user status org.kde.KWin >/dev/null 2>&1

        if [[ "$enabled" == 1 ]]; then
            active_ok=0
            for _ in $(seq 1 100); do
                if busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects activeEffects 2>/dev/null | grep -qw adaptivecursor; then
                    active_ok=1
                    break
                fi
                sleep .05
            done
            if [[ "$active_ok" -ne 1 ]]; then
                echo "adaptivecursor did not become active in nested KWin for case=$label" >&2
                busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects loadedEffects >&2 || true
                busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects activeEffects >&2 || true
                exit 1
            fi
        fi

        WAYLAND_DISPLAY="$socket" QT_QPA_PLATFORM=wayland QT_QPA_PLATFORMTHEME="" \
            python3 "$project/tools/wayland_test_canvas.py" --animate --seconds "$((duration + 2))" \
            >"$root/client.log" 2>&1 &
        client=$!

        sleep 1
        kill -0 "$kwin"

        python3 - "$kwin" "$duration" "$label" <<\PY
import os, sys, time
pid = int(sys.argv[1])
seconds = max(1.0, float(sys.argv[2]))
label = sys.argv[3]
def sample():
    with open(f"/proc/{pid}/stat", encoding="ascii") as f:
        fields = f.read().split()
    cpu = (int(fields[13]) + int(fields[14])) / os.sysconf("SC_CLK_TCK")
    with open(f"/proc/{pid}/status", encoding="ascii") as f:
        rss = next((int(line.split()[1]) for line in f if line.startswith("VmRSS:")), 0)
    return cpu, rss
start_cpu, start_rss = sample()
start = time.monotonic()
while time.monotonic() - start < seconds:
    time.sleep(0.5)
end_cpu, end_rss = sample()
wall = time.monotonic() - start
print("case={} cpu_seconds={:.3f} wall_seconds={:.3f} cpu_percent={:.2f} rss_start_kib={} rss_end_kib={}".format(
    label, end_cpu - start_cpu, wall, (end_cpu - start_cpu) / wall * 100, start_rss, end_rss))
PY
        kill -0 "$kwin"
        kill -0 "$input"
        wait "$client"
        client=
        ' bash "$root" "$project" "$duration" "$label" "$socket" "$enabled" "$helper_root/private-fake-input"
    status=$?
    set -e

    if [[ $status -ne 0 ]]; then
        echo "=== measure_nested failed for case=$label (status=$status) ===" >&2
        echo "--- kwin.log ---" >&2
        cat "$root/kwin.log" >&2 || true
        echo "--- input.log ---" >&2
        cat "$root/input.log" >&2 || true
        rm -rf "$root" 2>/dev/null || true
        exit "$status"
    fi

    rm -rf "$root" 2>/dev/null || true
}

run_case disabled 0 ""
run_case enabled-hybrid 1 $'RenderMode=4\nOutlineStyle=0\nOutlineWidth=2\nDecisionGranularity=3\nMinimumContrast=4.5\nTransitionSoftness=0.15\nInversionStrength=1.0'
run_case enabled-smart-contrast 1 $'Preset=6\nGeometryMode=1\nRenderMode=1\nOutlineStyle=7\nOutlineWidth=1\nDecisionGranularity=1\nRegionalRadius=3.0\nDecisionHysteresis=0.02\nInversionStrength=1.0'
