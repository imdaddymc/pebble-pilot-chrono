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
| 2026-11-29 | St George's G&CC | Toronto, ON | Canada | OK | par 71, all 18 pars match; yardages within ~40 yd of Black tees |
| 2026-11-29 | Islington GC | Toronto, ON | Canada | MAP | all 18 pars match; hole 10 shows 56 yd (card 212): its map line or green is wrong |
| 2026-11-29 | Copper Creek GC | Kleinburg, ON | Canada | MAP | all 18 pars match; hole 17 shows 539 yd (card 463), 13 shows 450 (card 550) |
| 2026-11-29 | The National GC of Canada | Woodbridge, ON | Canada | OK | par 71, all 18 pars match |
| 2026-11-29 | King Valley GC | King City, ON | Canada | OK | par 72, all 18 pars match; hole 8 straight-line 399 yd vs 517 card (dogleg) |
| 2026-11-29 | Bethpage State Park (Black, Red, Blue, Green, Yellow) | Farmingdale, NY | US | APP+MAP | refs like "Black - 1" were dropped, so no holes at all; fixed in 125ddec, picker now lists the 5 courses by name. Map missing Black 7-9, Blue 4-6, Green 9-10. Black pars match card on mapped holes; other cards not compared |
| 2026-11-29 | TPC Sawgrass (Stadium, Dye's Valley) | Ponte Vedra Beach, FL | US | APP+MAP | picker named them East/West; now Stadium/Valley from the map's hole names (125ddec). Stadium all 18 pars match; Valley hole 15 not mapped |
| 2026-11-29 | Torrey Pines South | La Jolla, CA | US | OK | par 72, all 18 pars match; North is its own list item (not compared) |
| 2026-11-29 | Pinehurst No. 2 | Pinehurst, NC | US | OK | par 72, all 18 pars match the resort card |
| 2026-11-29 | Pebble Beach Golf Links | Pebble Beach, CA | US | MAP | no outline named Pebble Beach; it is probably the outline mapped as "Us open", so it would show under that name (not confirmed) |
