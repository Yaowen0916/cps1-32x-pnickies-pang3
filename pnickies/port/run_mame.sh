#!/bin/bash
# usage: BOT=attract|play|play2p run_mame.sh [SECONDS] [LOG] [WAV] [SNAPDIR] [ENDFRAME]
set -u
cd "$(dirname "$0")"
SECS=${1:-65}; LOG=${2:-m3_run.log}; WAV=${3:-m3_run.wav}; SNAP=${4:-snap_m3}; ENDF=${5:-3600}
mkdir -p "$SNAP" runtime/cfg runtime/nvram
MAME=${MAME_BIN:-/usr/games/mame}
if [ ! -x "$MAME" ]; then
  MAME="$HOME/workspace/tools/mame-root/usr/games/mame"
  export LD_LIBRARY_PATH="$HOME/workspace/tools/mame-root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
PN_LOG="$PWD/$LOG" PN_SYMS="$PWD/build/syms.txt" PN_BOT="${BOT:-attract}" PN_END="$ENDF" \
SDL_AUDIODRIVER=dummy timeout $(( SECS * 12 + 180 )) xvfb-run -a "$MAME" 32x \
  -rompath "$HOME/workspace/rusty-port/kotr-32x/work/m8emu/roms" \
  -cart "${CART:-../pnickj32x_m3.32x}" \
  -video soft -sound sdl -nothrottle -skip_gameinfo \
  -cfg_directory runtime/cfg -nvram_directory runtime/nvram \
  -snapshot_directory "$SNAP" -autoboot_script probe_m3.lua \
  -wavwrite "$WAV" \
  -seconds_to_run "$SECS" 2>&1 | tail -5
echo "mame_exit=$?"
cat "$LOG"
ls -l "$WAV" "$SNAP" 2>/dev/null
