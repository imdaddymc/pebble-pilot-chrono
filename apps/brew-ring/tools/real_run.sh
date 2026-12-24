#!/bin/bash
# Uses the real app with the buttons, in real time: starts a V60, watches it cross a step, pauses,
# skips, leaves the app and checks that the watch opens it again for the next step.
set -u
b() { pebble emu-button --emulator gabbro --vnc click "$@"; sleep 1; }
shot() { pebble screenshot --emulator gabbro --vnc --no-open "screenshots/real-$1.png" || true; }
mkdir -p screenshots
shot 01-open
b select; shot 02-roast
b select; b up; shot 03-recipe-31g
b --duration 1200 select; shot 03b-stronger
b select; shot 04-started
sleep 45; shot 05-second-step
b select; shot 06-paused
sleep 5; shot 07-still-paused
b select; b down; shot 08-skipped-to-pour-3
b back; shot 09-home-with-brew
b down; b select; b select; b select; shot 09b-asks-before-replacing
b back; b back; b back; sleep 2; shot 10-app-closed
sleep 35; shot 11-woken-for-a-step
b down; b down; b down; shot 12-done
b select; shot 13-home-after
b select; b select; b select; b --duration 1200 select; shot 14-ended-by-holding
