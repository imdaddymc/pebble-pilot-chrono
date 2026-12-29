# Park Ring

A parking timer for Pebble Round 2, made to be read without glasses. Set the time you paid for. The
watch counts it down in digits about half the height of the screen, warns you before it runs out, and
points you back to the car.

## Screens and buttons

| Screen | Up / Down | Select | Hold Select | Back |
| --- | --- | --- | --- | --- |
| Set the time | More / less (down to "No limit") | Park | | Exit |
| Parked | Add time / garage level | Find the car | End | Exit, timer keeps going |
| Add time | More / less, below zero takes time off | Save | | Cancel |
| Level | P5 to P1, G, 1 to 9 | Save, then the spot number | | Cancel |
| Spot number | Change the letter or digit | Next place, or done on an empty one | Save now | A place back |
| Find the car | | End, once you're there | End | Parked |

- The whole screen turns amber at 15 minutes left and red once time is up, with a different buzz for
  each. The ring empties as the paid time goes.
- The watch opens the app by itself at each warning, buzzes up to three times until you press a button,
  and closes again after 90 seconds.
- During a warning the bottom line shows how long the walk back takes, if the phone can tell.
- The spot number takes up to four letters or digits, such as B142. Leave it empty if there isn't one. It
  shows with the level under the arrow, and in large type when there's no GPS to point the way.
- Time left is always rounded down.
- "Saving spot" takes a few seconds after you press Park. Pressing Back closes the app once it's done;
  pressing it again closes straight away without the spot.
- The arrow uses the watch's compass, corrected for the difference between compass north and true north
  where you are. After charging, the compass needs a few turns of the wrist first.

The timer and the warnings work without the phone. Saving the spot and finding the car need the phone
and its location. The spot is kept on the phone only. In an underground garage there's no GPS, so the
spot is only as good as the phone's last guess; set the level and spot number too.

On an iPhone, set Location to "Always" for the Pebble app, or the arrow stops updating while the phone is
in your pocket. The watch marks a position older than 30 seconds.

## Settings

First and second warning, metres or feet, and light, dark or auto colours (dark by default).

## Build and tests

```
gcc -Wall -I src/c tools/test_park.c -o /tmp/test_park && /tmp/test_park
node tools/test_phone.js
pebble build
```

`tools/render_digits.py` redraws the large digits, which are too big for a Pebble font.
`tools/make_declination.py` rebuilds the compass correction table from the World Magnetic Model.

CI (`.github/workflows/park-ring.yml`) runs the tests, photographs every screen in both looks from a demo
build (`DEMO=1 pebble build`), runs the real app with its buttons (`tools/real_run.sh`), and puts the .pbw
and pictures on the `build-output` branch under `park-ring/`.
