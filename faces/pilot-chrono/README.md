# Pilot Chrono (Pebble Round 2 watch face)

An original pilot-chronograph style face: matte black dial and bezel, white numerals and
batons, teal minute track, triangle-and-dots at 12, three subdials (12, 9, 6) and a
teal day/date window at 3. No brand names, logos or trademarks are drawn.

## Pebble Round 2 at a glance

| | |
|---|---|
| SDK platform | `gabbro` |
| Display | 1.3" round colour e-paper touchscreen, 260 x 260 px, 64 colours |
| Sensors | accelerometer, microphone; **no heart rate sensor** |
| Health | steps and sleep |
| Buttons | 4 |
| Battery | about 8 days today, 10 to 14 days with touch off and a low-refresh face |
| Case | 41.5 mm, 8.1 mm thick |

The face also builds for chalk (Time Round), emery (Time 2), basalt, diorite and flint.

## Battery modes

* **Passive (default):** redraws once a minute, no seconds hand. Health and battery
  events only update cached numbers and never trigger a redraw.
* **Active:** flick your wrist and the face ticks every second with a central seconds
  hand and the running-seconds subdial, for 5 to 60 seconds (default 15), then drops
  back to passive.
* Settings: flick (default), always active, or never. Optional "stay passive at 20%
  battery or lower".

## Light and dark

**Light, Dark or Auto** (settings, under Look; Dark by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. Light is a white dial with black numerals
and hands and the same accent colour.

## Subdials

Each of the three subdials can show the notification indicator, running seconds, steps
today (with a progress arc to your step goal), heart rate, battery, or nothing.
Defaults: notifications at 12, heart rate at 9, seconds at 6.

**Notification indicator.** PebbleOS has no notification-count API for watch faces yet
(it is proposed in coredevices/PebbleOS PR #2444, still in review). Until then the face
counts how many times a system pop-up (notification, incoming call, alarm) covered it,
keeps the count across restarts, and clears it when you flick your wrist at least 3
seconds after a pop-up closes. It shows "NO PHONE" when the phone is disconnected. It
can't tell which app a pop-up came from. To count only WhatsApp, email and calls, turn
off the other apps in the Pebble phone app's notification settings.

On the Round 2 the heart-rate dial shows `--` because the watch has no heart rate
sensor. It works on Pebble 2 and Pebble Time 2.

## Download

Every push to `main` is built by GitHub Actions. The latest `.pbw` and emulator
screenshots are on the `build-output` branch. Tag a commit `v1.0.0` (etc.) to get a
GitHub release with the `.pbw` attached.

## Build

```bash
uv tool install pebble-tool --python 3.13
pebble sdk install latest
pebble build                     # writes build/pilot-chrono.pbw
pebble install --emulator gabbro # preview
pebble emu-tap                   # simulate a wrist flick for active mode
```

Settings use `@rebble/clay` (the original `pebble-clay` does not support gabbro).
Or open the project in CloudPebble (https://cloudpebble.repebble.com/).

## Install on your watch

1. Install the Pebble app on your phone and enable Dev Connection.
2. `pebble login`
3. `pebble install --cloudpebble`

## Publish

1. Sign in at https://developer.repebble.com/dashboard
2. Run `pebble publish` (or submit at https://developer.repebble.com/dashboard/submit
   with the .pbw, screenshots, an icon and a description).
3. The face then appears in the Pebble appstore at https://apps.repebble.com/
