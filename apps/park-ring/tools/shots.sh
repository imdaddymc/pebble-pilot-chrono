#!/bin/bash
# Pictures of every screen from the DEMO build already running in the emulator: shots.sh <prefix>
# The order matches demo_show().
set -u
names=(set-1h30 set-45 set-no-limit parked parked-1h28 warning last-minutes over add level find find-far find-no-compass
       here no-spot end parked-9h38 no-limit-saving find-old finding
       spot-empty spot-entry spot-wide find-spot here-spot finding-spot no-gps-spot here-wide)
mkdir -p screenshots
for name in "${names[@]}"; do
  sleep 0.8
  pebble screenshot --emulator gabbro --vnc --no-open "screenshots/$1-$name.png" || true
  pebble emu-tap --emulator gabbro --vnc || true
  sleep 0.5
done
