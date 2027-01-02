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
| 2026-11-30 | Glen Abbey | Oakville, ON | Canada | OK | par 73, all 18 pars match |
| 2026-11-30 | Hamilton G&CC (East, West, South) | Ancaster, ON | Canada | MAP | 27 holes, but only West+South mapped (as one 18, pars match those nines); East nine not mapped |
| 2026-11-30 | Fairmont Banff Springs (Stanley Thompson 18, Tunnel 9) | Banff, AB | Canada | MAP | almost no pars on the map, so holes show no par and the loops split oddly |
| 2026-11-30 | Fairmont Jasper Park Lodge | Jasper, AB | Canada | OK | par 71, all 18 pars match |
| 2026-11-30 | Cape Breton Highlands Links | Ingonish, NS | Canada | MAP | hole 10 not mapped; hole 16 mapped par 4, card par 5 |
| 2026-11-30 | Chambers Bay | University Place, WA | US | OK | par 72, all 18 pars match |
| 2026-11-30 | Whistling Straits (Straits, Irish) | Haven, WI | US | APP | every hole has its own name, so the picker listed 36 "courses"; fixed in ef87a27 (now 2 courses, East = Straits, West = Irish, all 36 pars match the cards). Bug is in published 1.0.0 |
| 2026-11-30 | Kiawah Island Ocean Course | Kiawah Island, SC | US | MAP | holes 4-6 not mapped; other pars match |
| 2026-11-30 | TPC Harding Park (Harding, Fleming 9) | San Francisco, CA | US | OK | Harding all 18 pars match; Fleming 9 offered in picker. Harding shows as "South" (map gives no course name) |
| 2026-11-30 | Bandon Dunes resort (Bandon Dunes, Pacific Dunes, Old Macdonald) | Bandon, OR | US | MAP | picker names all 3 from the map; Bandon Dunes all 18 pars match; Pacific Dunes hole 14 not mapped (others match); Old Macdonald only 7 holes mapped |
| 2026-12-01 | Cabot Links | Inverness, NS | Canada | OK | par 70, all 18 pars match |
| 2026-12-01 | Cabot Cliffs | Inverness, NS | Canada | OK | par 72, all 18 pars match; hole 2 maps ~110 yd short of the back-tee card (map tee placement) |
| 2026-12-01 | Royal Montreal (Blue, Red, Dixie) | Île-Bizard, QC | Canada | MAP | only 33 holes mapped, no course names: Blue hole 7, Red 13-16 and Dixie 2-8 missing, so picker shows North (Blue, pars match), East (Red 1-12, pars match) and a 4-hole West scrap |
| 2026-12-01 | Capilano | West Vancouver, BC | Canada | OK | par 70, all 18 pars match the card row; hole 17 has no green outline (pin still mapped) |
| 2026-12-01 | Muskoka Bay Club | Gravenhurst, ON | Canada | MAP | no course outline found near the point used; recheck with a wider search |
| 2026-12-01 | Augusta National (+ Par 3) | Augusta, GA | US | OK | par 72, all 18 pars match; picker also offers the 9-hole Par 3 course |
| 2026-12-01 | Oakmont CC | Oakmont, PA | US | OK | par 71, all 18 pars match |
| 2026-12-01 | Merion East | Ardmore, PA | US | OK | par 70, all 18 pars match |
| 2026-12-01 | Shinnecock Hills | Southampton, NY | US | MAP | hole 12 mapped par 5, card par 4 (map total 71 vs 70); others match |
| 2026-12-01 | Erin Hills | Erin, WI | US | MAP | no course outline found near the point used; recheck with a wider search |
| 2026-12-02 | Muskoka Bay Club (recheck) | Gravenhurst, ON | Canada | MAP | found once searched by name (12-01 point was 4 km off); holes 14 and 18 pars swapped in the map (14 mapped 4, card 5; 18 mapped 5, card 4); others match |
| 2026-12-02 | Erin Hills (recheck) | Erin, WI | US | OK | found once searched by name (12-01 point was 5 km off); par 72, all 18 pars match |
| 2026-12-02 | Toronto Golf Club (Colt, Watson 9) | Mississauga, ON | Canada | NONE | no course outline near the point and none found by name, so it would not appear in the app |
| 2026-12-02 | Fox Harb'r Resort | Wallace, NS | Canada | MAP | only 9 holes mapped, under a "Hybrid Course" outline; those 9 match the championship front nine |
| 2026-12-02 | Predator Ridge (Predator, Ridge) | Vernon, BC | Canada | OK | each course has its own outline; Predator par 71, all 18 pars match (hole 14 maps ~120 yd short of the back tee). Ridge not compared hole by hole |
| 2026-12-02 | Stewart Creek | Canmore, AB | Canada | NONE | no course outline near the point and none found by name |
| 2026-12-02 | Winged Foot (West, East) | Mamaroneck, NY | US | MAP | only West mapped and holes 4-7 missing (14 holes, pars match); East not mapped, so no picker |
| 2026-12-02 | Riviera CC | Pacific Palisades, CA | US | MAP | holes 6 and 16 not mapped; other 16 pars match |
| 2026-12-02 | Medinah CC (No. 1, 2, 3) | Medinah, IL | US | MAP | picker names all 3 from the map. No. 1 all 18 pars match. No. 2 has no pars mapped. No. 3 par 72 but holes 8, 9 and 11-18 differ from the GolfPass card; No. 3 was redesigned recently, so the card may be the stale one (unverified) |
| 2026-12-02 | Southern Hills CC | Tulsa, OK | US | OK | main course all 18 pars match; picker also offers the 9-hole course. Map has no course names, so they show as East (main) and West (9-hole) |
| 2026-12-03 | Westmount G&CC | Kitchener, ON | Canada | NONE | no course outline near the point and none found by name |
| 2026-12-03 | Beacon Hall | Aurora, ON | Canada | MAP | found by name; holes 12 and 18 pars swapped in the map (12 mapped 4, card 5; 18 mapped 5, card 4); others match |
| 2026-12-03 | Shaughnessy G&CC | Vancouver, BC | Canada | OK | par 73, all 18 pars match |
| 2026-12-03 | Kananaskis Country (Mt. Kidd, Mt. Lorette) | Kananaskis, AB | Canada | MAP | outline mapped but no holes, so the app offers Nearest green only |
| 2026-12-03 | Laval-sur-le-Lac (Blue, Green) | Laval, QC | Canada | MAP | picker shows both (as East = Blue, West = Green; map has no course names). Green all 18 pars match; Blue holes 10 and 18 mapped par 5, card par 4 |
| 2026-12-03 | Pine Valley (+ Short Course) | Pine Valley, NJ | US | OK | main course all 18 pars match; picker also offers the 10-hole short course (as East/West, no names in the map) |
| 2026-12-03 | Baltusrol (Lower, Upper) | Springfield, NJ | US | MAP | only Lower mapped (all 18 pars match); Upper not mapped, so no picker |
| 2026-12-03 | Olympic Club Lake (Ocean separate) | San Francisco, CA | US | OK | Lake has its own outline; pars match except 17 mapped par 4 (championship setup, par 70) vs member card par 5. Ocean not compared |
| 2026-12-03 | Oakland Hills (South, North) | Bloomfield Hills, MI | US | NONE | no Oakland Hills outline near the point; the checker wrongly took Lincoln Hills by a shared word (checker fixed). Recheck by name |
| 2026-12-03 | Quail Hollow Club | Charlotte, NC | US | MAP | holes 4 and 13-17 not mapped; other 12 pars match the 2025 PGA card |
| 2026-12-04 | Oakland Hills (South, North) (recheck) | Bloomfield Hills, MI | US | OK | found by name. South par 72, pars match the member card (8 and 18 par 5; 4 in championship setup). North has its own outline, so it shows as a separate course |
| 2026-12-04 | Mississaugua G&CC | Mississauga, ON | Canada | MAP | holes 2-7 not mapped; other 12 pars match |
| 2026-12-04 | Victoria Golf Club | Oak Bay, BC | Canada | OK | par 70, all 18 pars match |
| 2026-12-04 | Royal Colwood | Victoria, BC | Canada | MAP | outline mapped but no holes, so Nearest green only |
| 2026-12-04 | Bear Mountain (Mountain, Valley) | Langford, BC | Canada | MAP | each course has its own outline. Mountain hole 12 mapped par 4, card par 5; others match. Valley not compared |
| 2026-12-04 | Ashburn Golf Club (Old) | Halifax, NS | Canada | MAP | only 3 holes mapped |
| 2026-12-04 | Valhalla | Louisville, KY | US | MAP | holes 11 and 14-17 not mapped; other 13 pars match |
| 2026-12-04 | Congressional (Blue, Gold) | Bethesda, MD | US | MAP | picker shows "Blue at Congressional" and "Gold". Blue mapped at the par-70 championship setup (11 and 17 par 4; older member card has them par 5). Gold only 8 holes, no pars |
| 2026-12-04 | East Lake | Atlanta, GA | US | OK | mapped at Tour Championship par 70 (1 and 14 par 4); member card has them par 5 |
| 2026-12-04 | Bay Hill (Championship; Charger 9 not mapped) | Orlando, FL | US | OK | par 72, all 18 pars match; hole 6 line ~230 yd short (drawn across the water) |
| 2026-12-05 | London Hunt & CC | London, ON | Canada | MAP | found by name; hole 10 mapped par 4, card par 5; others match |
| 2026-12-05 | Credit Valley G&CC | Mississauga, ON | Canada | NONE | no course outline near the point and none found by name |
| 2026-12-05 | Lambton G&CC | Toronto, ON | Canada | MAP | all 18 holes mapped but no pars |
| 2026-12-05 | Royal Ottawa (Main, Royal Nine) | Gatineau, QC | Canada | MAP | 27 holes with no course names: picker shows an 18 made of the Royal Nine + Main back nine (back nine pars match) and the Main front nine on its own (holes 5 and 9 pars differ from the card) |
| 2026-12-05 | Marine Drive GC | Vancouver, BC | Canada | MAP | holes 4-7 not mapped; hole 13 mapped par 4, card par 5; others match |
| 2026-12-05 | Harbour Town Golf Links | Hilton Head Island, SC | US | OK | par 71, all 18 pars match |
| 2026-12-05 | Colonial CC | Fort Worth, TX | US | MAP | holes 3, 4, 5 and 8 not mapped; other 14 pars match |
| 2026-12-05 | Muirfield Village | Dublin, OH | US | OK | par 72, all 18 pars match |
| 2026-12-06 | Torrey Pines North | La Jolla, CA | US | OK | par 72, all 18 pars match (checker now picks the outline by name) |
| 2026-12-06 | Sea Island Seaside | St. Simons Island, GA | US | MAP | holes 5, 6 and 11-15 not mapped; other 11 pars match |
| 2026-12-06 | Sea Island Plantation | St. Simons Island, GA | US | MAP | all 18 holes mapped but no pars |
| 2026-12-06 | Ottawa Hunt (South, West, North nines) | Ottawa, ON | Canada | OK | picker offers the three nines; all 27 pars match. Map has no nine names, so South shows as "East" |
| 2026-12-06 | Weston G&CC | Toronto, ON | Canada | OK | found by name; par 72, all 18 pars match |
| 2026-12-06 | Rosedale GC | Toronto, ON | Canada | MAP | only 2 holes mapped |
| 2026-12-06 | Point Grey G&CC | Vancouver, BC | Canada | MAP | outline mapped but no holes, so Nearest green only |
| 2026-12-06 | TPC Scottsdale Stadium | Scottsdale, AZ | US | OK | par 71, all 18 pars match; Champions course has its own outline |
| 2026-12-06 | Pasatiempo | Santa Cruz, CA | US | MAP | only holes 1-10 mapped (pars match) |
| 2026-12-06 | Kapalua Plantation | Lahaina, HI | US | MAP | hole 7 mapped par 5 (card 4), hole 12 mapped par 3 (card 4); others match |
| 2026-12-07 | Northview (Ridge, Canal) | Surrey, BC | Canada | NONE | no outline near the point and none found by name |
| 2026-12-07 | Sagebrush G&SC | Quilchena, BC | Canada | NONE | not in the map (GolfPass says the club closed in 2014) |
| 2026-12-07 | Silvertip | Canmore, AB | Canada | MAP | only 2 holes mapped |
| 2026-12-07 | Le Géant | Mont-Tremblant, QC | Canada | MAP | found by name; hole 10 not mapped; other 17 pars match |
| 2026-12-07 | Le Diable | Mont-Tremblant, QC | Canada | MAP | only 8 holes of the back nine mapped |
| 2026-12-07 | Seminole | Juno Beach, FL | US | MAP | holes 7-9 not mapped; hole 15 mapped par 5 (card 4); others match |
| 2026-12-07 | Cypress Point | Pebble Beach, CA | US | OK | par 72, all 18 pars match |
| 2026-12-07 | Spyglass Hill | Pebble Beach, CA | US | OK | par 72, all 18 pars match |
| 2026-12-07 | Inverness Club | Toledo, OH | US | APP | hole 12 tagged par=18 in the map, which the watch showed as-is; app now treats par outside 3-6 as unknown (fixed, see next commit). Other 17 pars match |
| 2026-12-07 | Los Angeles CC (North, South) | Los Angeles, CA | US | MAP | picker shows North and South from the map. North hole 6 missing; hole 13 mapped par 4 (card 5), hole 14 par 5 (card 4); others match. South missing 4 and 7 |
| 2026-12-08 | Nicklaus North | Whistler, BC | Canada | OK | par 71, all 18 pars match, yardages within 20 yd of the back tees |
| 2026-12-08 | Taboo Muskoka | Gravenhurst, ON | Canada | MAP | all 18 pars match (71), but every hole line is drawn about 20% short of the card (5,569 vs 7,340 yd); GPS-to-green unaffected |
| 2026-12-08 | Eagles Nest | Maple, ON | Canada | MAP | holes 11 and 13 not mapped; 10 and 16 have no green outline; the 16 mapped pars match |
| 2026-12-08 | Wolf Creek (Links) | Ponoka, AB | Canada | NONE | outline found only by name (point was off), no holes mapped |
| 2026-12-08 | Bigwin Island | Lake of Bays, ON | Canada | NONE | no course outline in the map, so it does not appear in the list |
| 2026-12-08 | Medalist | Hobe Sound, FL | US | MAP | checker first picked the neighbouring Medalist Village outline (checker fixed, dad32c0). Map par 72 but 8 pars differ from the GolfPass card (3/4, 7/8/9, 15/16/17 swapped around); card may predate the redesign |
| 2026-12-08 | Streamsong Red | Bowling Green, FL | US | MAP | Red and Blue share one outline; picker shows "Streamsong Red" and "North" (Blue has no course name). Red holes 2-4 not mapped, hole 15 mapped par 5 (card 4); other 14 match |
| 2026-12-08 | Sand Valley | Nekoosa, WI | US | NONE | no course outline in the map |
| 2026-12-08 | Prairie Dunes | Hutchinson, KS | US | OK | found by name (point was off). Par 70, all 18 pars match |
| 2026-12-08 | Shadow Creek | North Las Vegas, NV | US | OK | found by name. Par 72, all 18 pars match; hole 4 line 83 yd short of the back tee |
| 2026-12-12 | Furry Creek | Furry Creek, BC | Canada | OK | par 71, all 18 pars match; hole 7 line 68 yd long, 16 75 yd short |
| 2026-12-12 | Devil's Paintbrush | Caledon, ON | Canada | OK | found by name (point was off). Par 72, all 18 pars match; hole 11 77 yd short |
| 2026-12-12 | Algonquin | St. Andrews, NB | Canada | OK | par 72, all 18 pars match |
| 2026-12-12 | Fairmont Chateau Whistler | Whistler, BC | Canada | NONE | outline mapped, no holes; Nearest green only |
| 2026-12-12 | TPC Toronto at Osprey Valley | Caledon, ON | Canada | MAP | only one 18 mapped (par 72, not Heathlands' par 71 card), no names, so no picker for the club's three courses |
| 2026-12-12 | Bandon Trails | Bandon, OR | US | OK | par 71, all 18 pars match |
| 2026-12-12 | Blackwolf Run (River, Meadow Valleys, par-3) | Kohler, WI | US | MAP | holes carry no course names, so picker shows Course A-D. A = River, all 18 pars match. B = Meadow Valleys 1-16 (pars match); its 17-18 split off into a 3-hole D. C = 10-hole par-3 course |
| 2026-12-12 | Harbor Shores | Benton Harbor, MI | US | APP | holes 7 and 10-14 unmapped; the app showed the course as two ("West", "East"). Fixed (ea18d95): a course split by a gap in its hole numbers stays one course. 12 mapped pars match |
| 2026-12-12 | Pinehurst No. 4 | Pinehurst, NC | US | MAP | checker first picked No. 2 (checker fixed, ea18d95). Holes 11, 12, 15 missing; 5 holes no par; 2 mapped par 4 (card 5), 5 par 5 (card 4); 17 line 587 yd vs card 321 |
| 2026-12-12 | Wolf Creek | Mesquite, NV | US | MAP | all 18 holes mapped but none has a par, so the watch shows "par ?" |
| 2026-12-13 | Whistle Bear | Cambridge, ON | Canada | OK | found by name. Par 72, all 18 pars match |
| 2026-12-13 | Cobble Beach | Kemble, ON | Canada | OK | found by name. Par 72, all 18 pars match |
| 2026-12-13 | Fairmont Le Chateau Montebello | Montebello, QC | Canada | MAP | hole 17 not mapped (17 of 18 holes); no scorecard found to compare pars |
| 2026-12-13 | Redtail | Port Stanley, ON | Canada | NONE | no course outline in the map |
| 2026-12-13 | Glencoe (Forest, Meadows) | Calgary, AB | Canada | NONE | no outline found by point or by name |
| 2026-12-13 | Arcadia Bluffs (Bluffs) | Arcadia, MI | US | OK | found by name. Par 72, all 18 pars match. South Course is its own outline (not checked) |
| 2026-12-13 | We-Ko-Pa (Cholla, Saguaro) | Fort McDowell, AZ | US | OK | picker shows Cholla and Saguaro; all 36 pars match (72, 71) |
| 2026-12-13 | Ballyneal | Holyoke, CO | US | OK | found by name. 18 holes, par 71 matches the published total (no hole-by-hole card found) |
| 2026-12-13 | Crystal Downs | Frankfort, MI | US | NONE | no course outline in the map |
| 2026-12-13 | Forest Dunes | Roscommon, MI | US | NONE | no course outline in the map |
| 2027-01-01 | Humber Valley | Toronto, ON | Canada | NO-HOLES | found by name; no holes mapped, Nearest green only |
| 2027-01-01 | Dentonia Park | Toronto, ON | Canada | OK | 18 holes, par 54, all pars match |
| 2027-01-01 | Toronto Hunt | Toronto, ON | Canada | OK | 9 holes, par 35, all pars match |
| 2027-01-01 | Scarboro G&CC | Toronto, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Donalda Club | Toronto, ON | Canada | OK | found by name. Par 71, all 18 pars match |
| 2027-01-01 | Cedar Brae | Toronto, ON | Canada | UNVERIFIED | 18 holes, par 71; no hole-by-hole card found |
| 2027-01-01 | Markland Wood | Toronto, ON | Canada | OK | par 71, all 18 pars match |
| 2027-01-01 | Oakdale G&CC | Toronto, ON | Canada | MAP | picker East/West/North, but no par tags and 7 holes missing |
| 2027-01-01 | Bayview G&CC | Thornhill, ON | Canada | NO-HOLES | no holes mapped, Nearest green only |
| 2027-01-01 | Thornhill Club | Thornhill, ON | Canada | MAP | 16 of 18 holes (11, 14 unmapped); hole 5 mapped par 4 at 185 yd, now corrected to 3 by the app |
| 2027-01-01 | York Downs | Markham, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Maple Downs | Vaughan, ON | Canada | MAP | found by name; only 1 hole mapped |
| 2027-01-01 | Board of Trade | Woodbridge, ON | Canada | MAP | 3 courses, hole numbers mixed between them in the map; picker loops scrambled |
| 2027-01-01 | Richmond Hill G&CC | Richmond Hill, ON | Canada | UNVERIFIED | 18 holes, par 70; no card found |
| 2027-01-01 | Summit G&CC | Richmond Hill, ON | Canada | UNVERIFIED | 18 holes, par 71; published cards disagree (70 vs 71) |
| 2027-01-01 | Station Creek | Gormley, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Bushwood | Stouffville, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Lakeview | Mississauga, ON | Canada | FIXED | hole 17 mapped as a 99 yd par 5; app now reads par 3. Par 71, all 18 match |
| 2027-01-01 | BraeBen | Mississauga, ON | Canada | MAP | 17 of 18 holes (10 unmapped); the 17 pars match |
| 2027-01-01 | Streetsville Glen | Mississauga, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Peel Village | Brampton, ON | Canada | MAP | only 3 holes mapped |
| 2027-01-01 | Brampton GC | Brampton, ON | Canada | OK | found by name. Par 71, all 18 pars match |
| 2027-01-01 | Lionhead (Masters) | Brampton, ON | Canada | MAP | only 1 hole mapped; Legends not mapped |
| 2027-01-01 | Deerfield | Oakville, ON | Canada | FIXED | holes 7, 8 mapped as 400+ yd par 3s; app now reads par 4. Par 71, all 18 match |
| 2027-01-01 | Whitevale | Pickering, ON | Canada | UNVERIFIED | 18 holes, par 72; no card found |
| 2027-01-01 | Deer Creek (South) | Ajax, ON | Canada | UNVERIFIED | 18 holes, par 71; no card found |
| 2027-01-01 | Annandale | Ajax, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Magna GC | Aurora, ON | Canada | MAP | 17 of 18 holes (5 unmapped); the 17 pars match |
| 2027-01-01 | St Andrew's Valley | Aurora, ON | Canada | NONE | no outline of its own; checker first took King Valley's (checker fixed) |
| 2027-01-01 | Carrying Place | King City, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | King's Riding | King City, ON | Canada | UNVERIFIED | found by name. 18 holes, par 71; no card found |
| 2027-01-01 | Emerald Hills | Stouffville, ON | Canada | MAP | picker Forest/Parkland/Valley; 3 holes have no par |
| 2027-01-01 | Ballantrae | Stouffville, ON | Canada | MAP | only 4 holes mapped |
| 2027-01-01 | Glenway | Newmarket, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Glen Eagle | Bolton, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Caledon G&CC | Caledon, ON | Canada | OK | found by name. Par 72, all 18 pars match |
| 2027-01-01 | Georgetown GC | Georgetown, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Eagle Ridge | Georgetown, ON | Canada | NO-HOLES | no holes mapped, Nearest green only |
| 2027-01-01 | Piper's Heath | Milton, ON | Canada | NO-HOLES | no holes mapped, Nearest green only |
| 2027-01-01 | Royal Ontario | Milton, ON | Canada | OK | found by name. Par 72, all 18 pars match |
| 2027-01-01 | Granite Ridge | Milton, ON | Canada | NO-HOLES | no holes mapped, Nearest green only |
| 2027-01-01 | Rattlesnake Point | Milton, ON | Canada | NONE | no course outline in the map |
| 2027-01-01 | Burlington G&CC | Burlington, ON | Canada | OK | found by name (first try took Burlington Springs). Par 70, all 18 pars match |
| 2027-01-01 | Tyandaga | Burlington, ON | Canada | NO-HOLES | no holes mapped, Nearest green only |
| 2027-01-01 | Hidden Lake | Burlington, ON | Canada | MAP | only 2 holes mapped |
| 2027-01-01 | Chedoke (West, East) | Hamilton, ON | Canada | UNVERIFIED | picker West (par 70) and East (17 holes, hole 11 no par); published card garbled |
| 2027-01-01 | Dundas Valley | Dundas, ON | Canada | MAP | 18 holes; hole 2 has no par, the other 17 match (par 71) |
| 2027-01-01 | Oshawa G&CC | Oshawa, ON | Canada | OK | par 72, all 18 pars match |
| 2027-01-01 | Royal Ashburn | Whitby, ON | Canada | UNVERIFIED | found by name. 18 holes, par 72; no card found |
| 2027-01-01 | Wooden Sticks | Uxbridge, ON | Canada | OK | found by name. Par 72, all 18 pars match |
