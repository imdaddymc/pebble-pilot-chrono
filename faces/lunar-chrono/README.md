# Lunar Chrono (Pebble Round 2 watch face)

An original 1960s manual-wind chronograph style face: matte black dial, black bezel
with a white tachymeter scale, white baton hour markers (double at 12), steel baton
hands with white lume, a fine minute track and three recessed subdials at 3, 6 and 9.
No brand names or logos; the only print is "TACHYMETER" and "CHRONOGRAPH".

Defaults: notifications at 3, running seconds at 9 (shown in active mode), battery
at 6. Every subdial can show notifications, seconds, steps, battery or nothing. An
optional date window sits under 12. Battery modes, the notification indicator and
install/publish steps work as in [Pilot Chrono](../pilot-chrono/README.md).

Round 2 (`gabbro`) only. `.github/workflows/lunar-chrono.yml` builds it and puts the
`.pbw` and emulator screenshots in `lunar-chrono/` on the `build-output` branch.

**Light, Dark or Auto** (settings, under Look; Dark by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. Light is a white dial with black hands
inside the same black bezel.

Edit `tools/render_dials.py` and rerun it to change the static dial art
(`--preview DIR` also writes rough mock-ups with hands).
