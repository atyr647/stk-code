#!/bin/bash
# Seeded 4-kart race in ares, then report the frame rate the ROM logs.
#
#   n64/tools/race_bench.sh BUILD ASSETS [TRACK] [SECONDS] [OUTDIR]
#
# BUILD must be configured with -DSTK_N64_LOG_HEAP=ON (the heartbeat line).
# Writes OUTDIR/race_TRACK.z64, .log and .png. SECONDS is how long to keep
# racing after the first heartbeat. Accelerate is held down if xdotool is
# there and ares maps the keyboard key "x" to the controller's A button.
set -u
BUILD="$1"; ASSETS="$2"; T="${3:-snowtuxpeak}"; SECS="${4:-40}"
OUT="${5:-/tmp/stk-bench}"
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
printf -- '--track=%s\n--kart=tux\n--numkarts=4\n--laps=1\n--race-now\n--seed=1\n' \
    "$T" > "$OUT/args_$T.txt"
STK_N64_TRACKS="$T" STK_N64_KARTS=tux,gnu \
    "$HERE/../make_rom.sh" "$BUILD" "$ASSETS" "$OUT/race_$T.z64" "$OUT/args_$T.txt" \
    > "$OUT/rom_$T.log" 2>&1 || { tail "$OUT/rom_$T.log"; exit 1; }
LOG="$OUT/race_$T.log"
rm -f "$LOG"
LOG_UNTIL='NEVERMATCH' "$HERE/ares_run.sh" "$OUT/race_$T.z64" "$OUT/race_$T.png" 900 \
    > /dev/null 2>&1 &
RUN=$!
BAD='out of memory|CPU EXCEPTION|ASSERTION|CPU frozen'
for _ in $(seq 200); do
    grep -aqE "frames in 10 s|$BAD" "$LOG" 2>/dev/null && break
    kill -0 $RUN 2>/dev/null || break
    sleep 3
done
# the emulator this run started: the child of ares_run.sh
APID=$(pgrep -P $RUN -f 'bin/ares' | head -1)
if [ -n "$APID" ]; then
    D=$(tr '\0' '\n' < /proc/$APID/environ | grep '^DISPLAY=' | cut -d= -f2)
    command -v xdotool > /dev/null && DISPLAY=$D xdotool keydown x
    sleep "$SECS"
    DISPLAY=$D import -window root "$OUT/race_$T.png" 2>/dev/null
    command -v xdotool > /dev/null && DISPLAY=$D xdotool keyup x
    # ares_run.sh cleans up its X server when ares goes away
    kill $APID 2>/dev/null
fi
wait $RUN 2>/dev/null
echo "== $T"
sed 's/\x1b\[[0-9;]*m//g' "$LOG" | grep -a 'MainLoop' | tail -n 4 | grep -o 'MainLoop.*'
sed 's/\x1b\[[0-9;]*m//g' "$LOG" | grep -aE "$BAD" | head -n 3
