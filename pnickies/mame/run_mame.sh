#!/bin/bash
# Usage: run_mame.sh <seconds> [trace-cmd-file]
# Env: PNICK_SCENARIO, PNICK_LOG, PNICK_SNAP_EVERY, PNICK_SNAPDIR, PNICK_VIDEO (soft|none)
set -u
SECS="${1:?seconds}"; TRACE_CMD="${2:-}"
K="$HOME/workspace/rusty-port/pnickj-32x"
# roms_extra holds 260-byte zero placeholder for ioc1.ic7 (PLD absent from
# the reference set; MAME refuses without file, PLD not simulated). pkb10b.1a is
# NO GOOD DUMP KNOWN in MAME, not required.
ROMPATH="$K/mame/roms"; ROMEXTRA="$K/mame/roms_extra"
MAME="${MAME:-$(command -v mame || echo /usr/games/mame)}"
SNAPDIR="${PNICK_SNAPDIR:-$K/mame/snapshots/default}"
RUNTIME="${PNICK_RUNTIME:-$K/mame/runtime}"
mkdir -p "$SNAPDIR" "$RUNTIME/cfg" "$RUNTIME/nvram" "$RUNTIME/state" "$RUNTIME/comments"
if [ -z "${DISPLAY:-}" ] && command -v Xvfb >/dev/null 2>&1; then
  DISP_NUM="${PNICK_DISPLAY_NUM:-98}"
  Xvfb ":$DISP_NUM" -screen 0 1280x800x24 >"/tmp/xvfb-pnick-$DISP_NUM.log" 2>&1 &
  XVFB_PID=$!; export DISPLAY=":$DISP_NUM"
  trap 'kill $XVFB_PID 2>/dev/null' EXIT
fi
args=(pnickj -rompath "$ROMPATH;$ROMEXTRA"
  -video "${PNICK_VIDEO:-soft}" -window -resolution 768x448
  -sound none -nothrottle -seconds_to_run "$SECS"
  -autoboot_script "$K/mame/coverage.lua"
  -snapshot_directory "$SNAPDIR" -snapname "frame%i"
  -cfg_directory "$RUNTIME/cfg" -nvram_directory "$RUNTIME/nvram"
  -state_directory "$RUNTIME/state" -comment_directory "$RUNTIME/comments")
if [ -n "$TRACE_CMD" ]; then args+=( -debug -debugscript "$TRACE_CMD" ); fi
exec "$MAME" "${args[@]}"
