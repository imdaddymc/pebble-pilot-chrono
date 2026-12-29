#!/bin/bash
# Uses the real app with the buttons, in real time: parks for 5 minutes, adds and removes time, sets a
# level, closes the app and checks that the watch opens it again when the time is up.
set -u
b() { pebble emu-button --emulator gabbro --vnc click "$@"; sleep 1; }
shot() { pebble screenshot --emulator gabbro --vnc --no-open "screenshots/real-$1.png" || true; }
mkdir -p screenshots
shot 01-open
for i in 1 2 3 4 5 6 7; do b down; done; shot 02-set-5-min
b select; T=$(date +%s); shot 03-parked
b up; b up; shot 04-add-45
b select; shot 05-added
b up; for i in 1 2 3 4 5 6; do b down; done; shot 06-less
b back; shot 07-back-unchanged
b down; b down; shot 08-level-p1; b select
b up; b up; b select; b up; b up; b select; shot 08b-spot-b1; b select; shot 08c-back-to-parked
b select; sleep 2; shot 09-find
b back; b --duration 1200 select; shot 10-end-asks
b select; shot 11-ended
b select; T=$(date +%s); shot 12-parked-again
sleep 32; b back; sleep 1; b back; sleep 2; shot 13-app-closed
sleep $((T + 302 - $(date +%s))); shot 14-woken-time-up
sleep 58; shot 15-one-minute-over
b select; shot 16-find; b back
b --duration 1200 select; b select; shot 17-ended
