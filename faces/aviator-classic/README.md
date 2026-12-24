# Aviator Classic (Pebble Round 2 watch face)

An original 1940s aviator-chronograph style face: white dial, steel bezel with a
tachymeter ring, bold black numerals, black minute track, date window with arrow at
3, a small generic aeroplane, and three subdials (plain at 12, a yellow-ringed
subdial with a navy centre at 9, plain with a blue/red arc at 6). No brand names or logos.

Defaults: notifications at 12, running seconds on the yellow subdial at 9 (red hand),
battery at 6. Every subdial can show notifications, seconds, steps,
battery or nothing. Battery modes, the notification indicator and install/publish
steps work exactly as in [Pilot Chrono](../pilot-chrono/README.md).

**Light, Dark or Auto** (settings, under Look; Light by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. Dark is a black dial with white numerals and
hands; the yellow subdial stays yellow.

Edit `tools/render_dials.py` and rerun it to change the static dial art.
