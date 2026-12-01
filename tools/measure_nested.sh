#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

# Coarse, isolated comparison for the nested compositor. It measures KWin's
# process CPU time/RSS while an identical animated Wayland client is running.
# It does not measure physical GPU time, hardware cursor planes, direct scanout,
# or compositor damage area; those require host-specific instrumentation.
set -euo pipefail

stage=${1:-/tmp/adaptivecursor-stage}
duration=${2:-8}
project=$(cd "$(dirname "$0")/.." && pwd)

run_case() {
    local label=$1 enabled=$2
    local root
    root=$(mktemp -d "/tmp/adaptivecursor-measure-${label}.XXXXXX")
    trap 'rm -rf "$root" 2>/dev/null || true' RETURN
    mkdir -p "$root/config" "$root/cache" "$root/data"
    cat >"$root/config/kwinrc" <<EOF
[Plugins]
adaptivecursorEnabled=$([[ "$enabled" == 1 ]] && echo true || echo false)
[Effect-adaptivecursor]
RenderMode=4
OutlineStyle=0
OutlineWidth=2
MinimumContrast=4.5
TransitionSoftness=0.15
InversionStrength=1.0
EOF
    env ADAPTIVE_CASE="$label" \
        XDG_CONFIG_HOME="$root/config" \
        XDG_CACHE_HOME="$root/cache" \
        XDG_DATA_HOME="$root/data" \
        QT_PLUGIN_PATH="$stage/lib64/qt6/plugins" \
        dbus-run-session -- bash -c '
        set -euo pipefail
        kwin_wayland --virtual --no-lockscreen --no-global-shortcuts \
            --socket=adaptivecursor-measure --width=1280 --height=800 \
            >"'"$root"'/kwin.log" 2>&1 &
        kwin=$!
        trap "kill $kwin 2>/dev/null || true; wait $kwin 2>/dev/null || true" EXIT
        for i in $(seq 1 100); do
            test -S "$XDG_RUNTIME_DIR/adaptivecursor-measure" && break
            sleep .05
        done
        test -S "$XDG_RUNTIME_DIR/adaptivecursor-measure"
        WAYLAND_DISPLAY=adaptivecursor-measure QT_QPA_PLATFORM=wayland \
            python3 "'"$project"'/tools/wayland_test_canvas.py" --animate --seconds '"$duration"' \
            >"'"$root"'/client.log" 2>&1 &
        client=$!
        # Wait for the KWin D-Bus service and the client to enter its steady
        # animated state before sampling process accounting.
        for i in $(seq 1 100); do
            busctl --user status org.kde.KWin >/dev/null 2>&1 && break
            sleep .05
        done
        sleep 1
        python3 - "$kwin" '"$duration"' '"$label"' <<'PY'
import os, sys, time
pid = int(sys.argv[1])
seconds = max(1.0, float(sys.argv[2]) - 1.0)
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
print("case={} cpu_seconds={:.3f} wall_seconds={:.3f} cpu_percent={:.2f} rss_start_kib={} rss_end_kib={}".format(label, end_cpu-start_cpu, wall, (end_cpu-start_cpu)/wall*100, start_rss, end_rss))
PY
        wait "$client"
        '
}

run_case disabled 0
run_case enabled 1
