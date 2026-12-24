# Quadrant (Pebble Round 2 watch face)

An original hybrid face: a clean white dial split into four quadrants by a fine X,
black stick hands with a white halo, and an accent (orange by default) centre cap
and seconds hand.

- **Top:** current temperature and a weather icon (from the
  Pebble app's weather plugin, for its first weather location; needs Pebble app 2.0.0
  or later; Celsius or Fahrenheit). Shows the month when weather is off.
- **Left:** day of the month and weekday.
- **Right:** digital hour, with the minutes in the accent colour; seconds appear in
  active mode.
- **Bottom:** notification count (pop-ups since you last looked, cleared by a wrist
  flick; set WhatsApp and the apps you care about in the Pebble app) and battery.

Battery modes: passive (one redraw a minute, no seconds) by default; a wrist flick
turns on active mode (seconds hand and digits) for 5 to 60 seconds, or set it to
always or never. Optionally stays passive at 20% battery or lower. No heart rate.
No brand names or logos.

Round 2 (`gabbro`) only. `.github/workflows/quadrant.yml` builds it and puts the
`.pbw` and emulator screenshots in `quadrant/` on the `build-output` branch.

**Light, Dark or Auto** (settings, under Look; Light by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. Dark is a black dial with white numbers and
hands and the same accent colour.

`node tools/test_weather.js` checks how weather readings are turned into the number
and icon.

Edit `tools/render_dials.py` and rerun it to change the static dial art
(`--preview DIR` also writes rough mock-ups with readings and hands).
