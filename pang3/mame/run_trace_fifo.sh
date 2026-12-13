#!/bin/bash
set -u
SECS="${1:?}"; SCEN="${2:?}"; PREFIX="${3:?}"
K="$HOME/workspace/rusty-port/pang3-32x"
FIFO="$K/mame/traces/trace_fifo"; mkdir -p "$K/mame/traces"
rm -f "$FIFO"; mkfifo "$FIFO"
CMD="$K/mame/traces/trace_cmd.txt"; printf 'trace %s\ngo\n' "$FIFO" > "$CMD"
python3 "$K/mame/parse_trace_fast.py" "$FIFO" "$PREFIX" > "${PREFIX}_parse.log" 2>&1 &
PARSER=$!
PANG3_SCENARIO="$SCEN" PANG3_LOG="${PREFIX}_lua.log" PANG3_VIDEO=none bash "$K/mame/run_mame.sh" "$SECS" "$CMD" > "${PREFIX}_mame.log" 2>&1
MAME_RC=$?; wait $PARSER; PARSER_RC=$?; rm -f "$FIFO"
echo "mame_rc=$MAME_RC parser_rc=$PARSER_RC"; cat "${PREFIX}_parse.log"; tail -3 "${PREFIX}_mame.log"
