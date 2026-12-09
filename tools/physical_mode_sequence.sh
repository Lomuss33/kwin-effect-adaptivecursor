#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

# Manual live-session mode sequencer. It never moves the pointer, changes
# outputs, restarts KWin, or installs software. Run only during an explicitly
# approved physical test and keep this terminal open so the restore trap runs.
set -euo pipefail

acknowledged=0
evidence=""
auto_advance=0
while [[ $# -gt 0 ]]; do
    case $1 in
        --live-session-ok) acknowledged=1 ;;
        --evidence-dir)
            shift
            [[ $# -gt 0 ]] || { echo "--evidence-dir requires a path" >&2; exit 2; }
            evidence=$1
            ;;
        --auto-advance) auto_advance=1 ;;
        -h|--help)
            cat <<'EOF'
Usage: physical_mode_sequence.sh --live-session-ok [--evidence-dir DIR] [--auto-advance]

Steps through disabled, Native (mode 0), modes 1-4 without outlines, then
Hybrid with a 1-logical-pixel adaptive outline. Press Enter between states
unless --auto-advance is given. Original kwinrc and loaded state are restored
on EXIT, INT, or TERM. No input is injected and KWin is never restarted.
EOF
            exit 0
            ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

[[ $acknowledged -eq 1 ]] || {
    echo "refusing live KWin changes without --live-session-ok" >&2
    exit 2
}
[[ ${XDG_SESSION_TYPE:-} == wayland ]] || {
    echo "this helper requires XDG_SESSION_TYPE=wayland" >&2
    exit 2
}
busctl --user status org.kde.KWin >/dev/null 2>&1 || {
    echo "org.kde.KWin is not available on the user D-Bus" >&2
    exit 2
}
command -v kwriteconfig6 >/dev/null

if [[ -z $evidence ]]; then
    evidence="$HOME/adaptivecursor-physical-$(date +%Y%m%d-%H%M%S)"
fi
mkdir -m 700 -p "$evidence"
chmod 700 "$evidence"
config="$HOME/.config/kwinrc"
backup="$evidence/kwinrc.before"
had_original_config=0
if [[ -f "$config" ]]; then
    had_original_config=1
    cp -a "$config" "$backup"
fi

property() {
    busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects "$1"
}
contains_effect() {
    property "$1" | grep -qw adaptivecursor
}
original_loaded=0
original_active=0
contains_effect loadedEffects && original_loaded=1
contains_effect activeEffects && original_active=1
restored=0

restore_original() {
    local status=$?
    trap - EXIT INT TERM
    if [[ $restored -eq 0 ]]; then
        if [[ $had_original_config -eq 1 ]]; then
            cp -a "$backup" "$config"
        else
            rm -f "$config"
        fi
        busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
            reconfigureEffect s adaptivecursor >/dev/null 2>&1 || true
        if [[ $original_loaded -eq 1 ]]; then
            busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
                loadEffect s adaptivecursor >/dev/null 2>&1 || true
        else
            busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
                unloadEffect s adaptivecursor >/dev/null 2>&1 || true
        fi
        restored=1
        {
            echo "restored_at=$(date --iso-8601=seconds)"
            echo "original_loaded=$original_loaded"
            echo "original_active=$original_active"
            property loadedEffects || true
            property activeEffects || true
        } >>"$evidence/restore.log"
        echo "Original KWin configuration/load state restored." >&2
    fi
    exit "$status"
}
trap restore_original EXIT INT TERM

{
    echo "started_at=$(date --iso-8601=seconds)"
    echo "evidence=$evidence"
    echo "kwin_pid=$(pgrep -x kwin_wayland | head -n1 || true)"
    echo "original_loaded=$original_loaded"
    echo "original_active=$original_active"
    rpm -q kwin kwin-common kwin-libs kwin-effect-adaptivecursor || true
    property loadedEffects
    property activeEffects
} >"$evidence/run.txt"
kscreen-doctor -o >"$evidence/outputs.txt" 2>&1 || true

wait_for_state() {
    local loaded=$1 active=$2
    for _ in $(seq 1 50); do
        local has_loaded=0 has_active=0
        contains_effect loadedEffects && has_loaded=1
        contains_effect activeEffects && has_active=1
        if [[ $has_loaded -eq $loaded && $has_active -eq $active ]]; then
            return 0
        fi
        sleep .1
    done
    echo "state assertion failed: loaded=$loaded active=$active" >&2
    property loadedEffects >&2 || true
    property activeEffects >&2 || true
    return 1
}

record_state() {
    local label=$1
    {
        echo "--- $(date --iso-8601=seconds) $label ---"
        sed -n '/^\[Effect-adaptivecursor\]$/,/^\[/p' "$config"
        property loadedEffects
        property activeEffects
    } | tee -a "$evidence/states.log"
}

pause_for_operator() {
    local message=$1
    if [[ $auto_advance -eq 1 ]]; then
        sleep 2
    else
        printf '\n%s\nPress Enter for the next state, or Ctrl-C to restore and stop: ' "$message" >&2
        read -r _
    fi
}

apply_mode() {
    local mode=$1 style=$2 width=$3 label=$4 expected_active=$5
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key RenderMode "$mode"
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineStyle "$style"
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key OutlineWidth "$width"
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key AdaptiveThreshold 0.18
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key AdaptiveSoftness 0.08
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key MinimumContrast 4.5
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key TransitionSoftness 0.15
    kwriteconfig6 --file kwinrc --group Effect-adaptivecursor --key InversionStrength 1.0
    busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
        loadEffect s adaptivecursor >/dev/null
    busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
        reconfigureEffect s adaptivecursor >/dev/null
    wait_for_state 1 "$expected_active"
    record_state "$label"
    pause_for_operator "$label"
}

busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects \
    unloadEffect s adaptivecursor >/dev/null
wait_for_state 0 0
record_state "disabled / unloaded baseline"
pause_for_operator "Disabled baseline: verify the native Bibata cursor."

apply_mode 0 4 0 "mode 0 Native: loaded but inactive" 0
apply_mode 1 4 0 "mode 1 Windows complement: outline none" 1
apply_mode 2 4 0 "mode 2 Adaptive black/white: outline none" 1
apply_mode 3 4 0 "mode 3 Minimum-contrast inversion: outline none" 1
apply_mode 4 4 0 "mode 4 Hybrid interior isolation: outline none" 1
apply_mode 4 0 1 "mode 4 Hybrid recommended: adaptive outline width 1" 1

printf '\nSequence complete. The EXIT trap will now restore the original state.\n' >&2
