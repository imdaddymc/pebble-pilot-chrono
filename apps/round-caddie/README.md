# Round Caddie

Golf GPS app for Pebble Round 2. Pick a nearby course, then the watch shows the distance to the
front, centre and back of the green for the hole you are on, counts your strokes and measures
each shot with GPS.

Get it free on the [Pebble store](https://apps.repebble.com/c9ef57cafae2496b950b9797). If it helps your game, you can [tip the developer on Ko-fi](https://ko-fi.com/roundcaddie).

## Buttons on the hole screen

| Button | Press | Hold |
| --- | --- | --- |
| Up | Previous hole | Undo last stroke |
| Select | Mark a shot here (counts a stroke and saves the GPS spot) | Add a putt (counts a stroke and a putt) |
| Down | Next hole | Scorecard |
| Back | Course list | |

Hints sit next to each button on every screen: arrows by Up and Down (with the neighbouring
hole numbers on the hole screen), a dot by Select, and a back arrow on the left. The first time
you open a hole, a card shows the hold actions. The dot by "GPS" shows fix quality: green is
within 8 m, amber within 20 m, red worse.
"SO FAR" is how far you have walked from your last marked shot, so you can read how far the
ball went before you hit the next one. "LAST" is the length of your previous marked shot.

In the course list, hold Select to search again.

## Scorecard

Hold Down on the hole screen. The card shows nine holes a page, like a paper card: hole, par,
your score and putts, with a circle round a birdie and a square round a bogey (doubled for
eagle or double bogey and worse). The title gives the page total (Out, In) against par.

- Up and Down move the green cursor hole by hole; the next nine slide in when you pass the end.
- Select edits the hole under the cursor: Up and Down set the strokes, Select moves to putts,
  Select again saves. An unplayed hole starts at par with two putts. Back leaves it as it was.
  Use this for penalties, or to fill in holes you didn't track on the watch.
- After the last hole comes the summary: total against par, Out and In, putts, and how many
  birdies, pars, bogeys and worse. Hold Select there to end the round.

## Where the data comes from

- **Location** comes from your phone's GPS, through the Pebble app. The watch has no GPS.
  Allow the Pebble app to use location (on Android, "Allow all the time" keeps it working with
  the phone screen off).
- **Courses, holes and greens** come from OpenStreetMap (golf=hole lines, golf=green outlines,
  golf=pin points) through the free Overpass API. Coverage varies: if a course has greens but
  no hole lines, use "Nearest green". Anyone can add a course at openstreetmap.org.
- A loaded course is cached on the phone, so it works with weak signal on later rounds.
- The round lives on the phone and resumes for 14 hours if you leave the app.

## Battery

The watch only redraws when a new distance arrives (about once a second while GPS is moving).
The GPS cost is on the phone.

## Building

CI builds it with `pebble build`. `DEMO=1 pebble build` makes a screenshot build with sample
data where a tap cycles hole, scorecard and course list.
`node tools/test_geometry.js` checks the distance maths offline, and
`node tools/test_overpass.js <lat> <lon>` checks live course data.

## Light and dark

Settings, under Look: Light, Dark or Auto (Light by default). Auto is dark between two
hours you choose, 7 PM to 7 AM to start with. The colours are at the top of `src/c/round_caddie.c`
and the switching is in `src/c/theme.h`.
