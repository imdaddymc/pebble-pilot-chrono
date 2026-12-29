#!/bin/bash
# Plays made-up wrist movements into the Round 2 emulator and counts how often
# the face asks for the light. Run from a face's folder after a LOOK_TEST=1
# build is installed. Writes look-log.txt there.
emu() { local cmd=$1; shift; pebble "$cmd" --emulator gabbro --vnc "$@"; }
tmp="$(mktemp -d)"
pose() { for ((i = 0; i < $4; i++)); do echo "$(($1 + i % 2 * 8)),$2,$3"; done; }

pose 0 300 -950 100 > "$tmp/typing"
{ pose 0 300 -950 100; pose 0 -300 -950 100; } > "$tmp/look"
{ pose -1000 0 50 100; pose 0 -300 -950 100; } > "$tmp/arm-up"
pose 0 -300 -950 200 > "$tmp/still-reading"

emu logs > look-log.txt 2>&1 &
logger=$!
sleep 5
failed=0
play() {  # name, lights expected
  local before after
  before=$(grep -c 'LOOK light' look-log.txt)
  emu emu-accel custom "$tmp/$1"
  sleep 25
  after=$(grep -c 'LOOK light' look-log.txt)
  echo "$1: $((after - before)) light(s), expected $2" | tee -a look-result.txt
  [ $((after - before)) = "$2" ] || failed=1
}
rm -f look-result.txt
play typing 0
play look 1
play still-reading 0
play arm-up 1
play typing 0
kill $logger
exit $failed
