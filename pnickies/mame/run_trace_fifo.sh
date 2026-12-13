#!/bin/bash
# Usage: run_trace_fifo.sh <seconds> <scenario> <out_prefix>
# Streams MAME loop-condensed trace (noloop smoke kept separately for idle/hot) through FIFO into parse_trace.py (no GB raw file).
set -u
SECS="${1:?}"; SCEN="${2:?}"; PREFIX="${3:?}"
K="$HOME/workspace/rusty-port/pnickj-32x"
FIFO="$K/mame/traces/trace_fifo"
mkdir -p "$K/mame/traces"
rm -f "$FIFO"; mkfifo "$FIFO"
CMD="$K/mame/traces/trace_cmd.txt"
printf 'trace %s\ngo\n' "$FIFO" > "$CMD"
python3 "$K/mame/parse_trace.py" "$FIFO" "$PREFIX" > "${PREFIX}_parse.log" 2>&1 &
PARSER=$!
PNICK_SCENARIO="$SCEN" PNICK_LOG="${PREFIX}_lua.log" PNICK_VIDEO=none \
  bash "$K/mame/run_mame.sh" "$SECS" "$CMD" > "${PREFIX}_mame.log" 2>&1
MAME_RC=$?
wait $PARSER; PARSER_RC=$?
rm -f "$FIFO"
echo "mame_rc=$MAME_RC parser_rc=$PARSER_RC"
cat "${PREFIX}_parse.log"
tail -2 "${PREFIX}_mame.log"
