# Course check ledger

Every course Round Caddie has been checked against, so no course is checked twice.
A daily run takes up to 10 unchecked courses (Canada and the US first, then the rest of
the world), loads each through the app's own parser (`tools/check_queue.js`, run in CI),
compares holes, pars and yardages with the official scorecard, and checks whether
multi-course clubs get the course picker.

Result key: OK = every par matches the card and yardages are plausible. MAP = the app works
but the map data is wrong or missing somewhere. APP = an app bug (fixed in the commit noted).
NONE = no holes mapped, so the app only offers Nearest green.

| Date | Course | Place | Region | Result | Notes |
|---|---|---|---|---|---|
| 2026-11-29 | St Andrews Old Course | St Andrews, Scotland | Europe | OK | 18 holes, yardages close to card |
| 2026-11-29 | Don Valley | Toronto, ON | Canada | OK | par 72 |
| 2026-11-29 | Tam O'Shanter | Toronto, ON | Canada | OK | par 72 |
| 2026-11-29 | Scarlett Woods | Toronto, ON | Canada | OK | par 61 |
| 2026-11-29 | Royal Woodbine | Toronto, ON | Canada | OK | par 71; map lines from forward tees on long holes |
| 2026-11-29 | Angus Glen (North, South) | Markham, ON | Canada | APP | mixed courses; fixed with the course picker |
| 2026-11-29 | Cardinal (East, West, RedCrest, Kettle Creek) | King City, ON | Canada | MAP | picker works; West nines swapped in OSM; Kettle Creek unmapped; RedCrest 10 no par |
| 2026-11-29 | Oakville Executive (Angel's View, Mystic Ridge) | Oakville, ON | Canada | NONE | outline only |
| 2026-11-29 | Oakville Golf Club | Oakville, ON | Canada | APP | picked up Glen Abbey holes; fixed |
