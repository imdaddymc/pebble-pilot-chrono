#!/bin/bash
# Pictures of every screen from the DEMO build already running in the emulator.
# demo_shots.sh <prefix> [names...]: with names, only those are kept. The order matches demo_show().
set -u
prefix=$1; shift
names=(home home-scrolled roast)
for m in v60 chemex aeropress french clever espresso moka cold; do
  for r in light medium dark; do names+=("recipe-$m-$r"); done
done
steps() { for i in $(seq 1 "$2"); do names+=("$1-$i"); done; names+=("$1-done"); }
steps v60 5; steps chemex 9; steps aeropress 5; steps french 5; steps clever 6; steps espresso 1; steps moka 2; steps cold 2
names+=(paused espresso-window home-brewing)
mkdir -p screenshots
for name in "${names[@]}"; do
  if [ $# -eq 0 ] || [[ " $* " == *" $name "* ]]; then
    sleep 1
    pebble screenshot --emulator gabbro --vnc --no-open "screenshots/$prefix-$name.png" || true
  fi
  pebble emu-tap --emulator gabbro --vnc || true
  sleep 0.7
done
