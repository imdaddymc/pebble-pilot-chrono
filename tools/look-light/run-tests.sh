#!/bin/sh
# Host tests for look_light.h, and a check that every face has the same copy.
set -e
cd "$(dirname "$0")/../.."
for f in look.h look_light.h LOOK-LICENSE.txt; do
  for face in aviator-classic lunar-chrono quadrant; do
    cmp "faces/pilot-chrono/src/c/$f" "faces/$face/src/c/$f"
  done
done
out="$(mktemp -d)"
cc -std=c11 -Wall -Wextra -Werror -Itools/look-light/stub -Ifaces/pilot-chrono/src/c \
  tools/look-light/test_look_light.c -o "$out/test"
"$out/test"
