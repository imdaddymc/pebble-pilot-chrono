# Gate Ring

Your Toronto Pearson (YYZ) flights on Pebble Round 2: gate, time, security wait or bag carousel,
and a countdown to boarding that also fills the ring round the bezel.

## Screens and buttons

| Screen | Up / Down | Select | Hold Select | Back |
| --- | --- | --- | --- | --- |
| Flight card (opens first) | Previous / next of your flights | Menu | Stop following this flight | Exit |
| Menu | Scroll | Departures, Arrivals, Security lines, Refresh | | Flight card |
| Departures / Arrivals | Scroll | Open that flight | Change terminal (all, T1, T3) | Menu |
| A flight from a board | | Follow it (adds it to the flight card) | | Board |
| Security lines | Scroll | | | Menu |

The flight card shows:

- The flight number, where it's going or coming from, and a coloured status pill
  (green on time or early, amber delayed, red cancelled or diverted, blue departed or landed).
- Gate, the time on the board (the estimate when there is one), and the security wait for the
  flight's terminal and zone (Canada, USA or international). For arrivals: gate, landing time and
  bag carousel.
- A countdown: to boarding, then to the gate closing (15 minutes before departure), then to
  departure. Arrivals count down to landing. The bezel ring fills with the same countdown
  (a full ring is three hours) in the status colour.
- The check-in aisle or counters along the bottom.

## Your flights

- Type flight numbers in the phone settings (`AC 856, WS 1234`). Codeshare numbers work. A number
  you fly often is picked up again every day it's on the board.
- Or pick a flight from the Departures or Arrivals board on the watch and press Select to follow it.
  Followed flights drop off three hours after they leave or land.

## Alerts

While Gate Ring is open, the phone checks Pearson every 2 minutes when one of your flights is within
four hours (every 10 minutes otherwise; each check downloads only the boards your flights need, about 270 KB each) and buzzes for: a gate change, a cancellation, the time
moving 10 minutes or more, boarding time, the bag carousel being posted, and landing or departure.

When you close the app, the watch sets a reminder that opens Gate Ring about 15 minutes before
boarding of your next departure (or 20 minutes before your next arrival lands, for pick-ups).

## Data

Everything comes from the public flight board on torontopearson.com
(`/api/flightsapidata/getflightlist` and `/api/waittimeapidata/getcheckpoints`), fetched by the
phone. No key, no account. Pearson doesn't publish boarding times, so boarding is estimated
from the departure time: 30 minutes before for Canada, 35 for the USA, 45 for international,
or a fixed lead set in settings. Not affiliated with Toronto Pearson or the GTAA.

## Tests

```
node tools/test_phone.js           # saved Pearson samples in tools/fixtures
LIVE=1 node tools/test_phone.js    # the live feed
```

CI (`.github/workflows/gate-ring.yml`) runs both, takes emulator screenshots from a demo build
(`DEMO=1 pebble build`, tap cycles the screens) and puts the .pbw, screenshots and test output on
the `build-output` branch under `gate-ring/`.

## When the board doesn't load

The watch says why: "Allow Gate Ring to use the internet in the Pebble app" means the phone app is
holding back the request until you allow Gate Ring's internet access (to torontopearson.com) in the
Pebble app. Other messages name a timeout, no connection, or the HTTP code Pearson answered with.
A dropped request is tried once more after 3 seconds.

## Light and dark

Settings, under Look: Light, Dark or Auto (Dark by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. The colours are at the top of `src/c/gate_ring.c`
and the switching is in `src/c/theme.h`.
