# Pebble watch faces

Original watch faces for the Pebble Round 2 (`gabbro`), also built for chalk, emery,
basalt, diorite and flint. No brand names, logos or trademarks are drawn.

| Face | Look | Folder |
|---|---|---|
| Aviator Classic | White 1940s aviator chronograph: tachymeter ring, bold numerals, roundel subdial | [faces/aviator-classic](faces/aviator-classic) |
| Pilot Chrono | Black pilot chronograph with teal accents | [faces/pilot-chrono](faces/pilot-chrono) |
| Quadrant | White hybrid face: weather, date, digital time and notifications in four quadrants (Round 2 only) | [faces/quadrant](faces/quadrant) |
| Lunar Chrono | Black 1960s chronograph: tachymeter bezel, baton hands, subdials at 3, 6, 9 | [faces/lunar-chrono](faces/lunar-chrono) |

## Apps

| App | What it does | Folder |
|---|---|---|
| Round Caddie | Golf GPS: distance to front, centre and back of the green, shot tracking, scorecard | [apps/round-caddie](apps/round-caddie) |

Both faces share the same features: a minute-only passive mode, a flick-to-activate
seconds mode, and three subdials you can set to notifications, seconds, steps,
heart rate, battery or off (Clay settings page).

GitHub Actions builds every face on each push. The latest `.pbw` files and emulator
screenshots are on the `build-output` branch, one folder per face. See each face's
README for build, install and publishing steps.

Static dial art is pre-rendered, anti-aliased, by each face's `tools/render_dials.py`.
Fonts: Barlow (SIL Open Font License, see `resources/fonts/OFL-LICENSE.txt`).
