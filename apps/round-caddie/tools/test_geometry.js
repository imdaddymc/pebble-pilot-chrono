// Offline checks of the distance maths with a synthetic green.
var g = require('../src/pkjs/golf');
var assert = require('assert');
var lat0 = 51.5, lon0 = -0.1, mLat = 1 / 111195, mLon = 1 / (111195 * Math.cos(lat0 * Math.PI / 180));
function pt(x, y) { return { lat: lat0 + y * mLat, lon: lon0 + x * mLon }; }
// 30 m x 20 m green centred 150 m north of the player.
var poly = [pt(-10, 135), pt(10, 135), pt(10, 165), pt(-10, 165)];
var green = { poly: poly, center: g.centroid(poly), pin: null };
var d = g.greenDistances(pt(0, 0), green);
console.log('front/center/back m', d.front.toFixed(1), d.center.toFixed(1), d.back.toFixed(1));
assert(Math.abs(d.front - 135) < 0.5 && Math.abs(d.center - 150) < 0.5 && Math.abs(d.back - 165) < 0.5);
assert(g.pointInPoly(pt(0, 150), poly) && !g.pointInPoly(pt(0, 100), poly));
// Hole drawn green -> tee must be flipped.
var json = { elements: [
  { type: 'way', tags: { golf: 'green' }, geometry: poly.concat([poly[0]]) },
  { type: 'way', tags: { golf: 'hole', ref: '1', par: '4' }, geometry: [pt(0, 150), pt(0, -200)] },
  { type: 'node', tags: { golf: 'pin' }, lat: pt(3, 155).lat, lon: pt(3, 155).lon }
] };
var c = g.parseCourse(json, pt(0, 0));
assert.equal(c.holes.length, 1);
assert(g.distance(c.holes[0].tee, pt(0, -200)) < 1, 'tee end');
assert(c.holes[0].green.pin, 'pin attached');
console.log('pin distance m', g.greenDistances(pt(0, 0), c.holes[0].green).center.toFixed(1));
console.log('yards', g.convert(150, 'yd'));
// Two courses in one outline reusing hole numbers 1-2: split into loops, pick by tee.
function hole(ref, tx, ty, gx, gy) {
  return [{ type: 'way', tags: { golf: 'hole', ref: String(ref), par: '4' }, geometry: [pt(tx, ty), pt(gx, gy)] },
          { type: 'way', tags: { golf: 'green' }, geometry: [pt(gx - 8, gy - 8), pt(gx + 8, gy - 8), pt(gx + 8, gy + 8), pt(gx - 8, gy + 8), pt(gx - 8, gy - 8)] }];
}
var two = { elements: [].concat(hole(1, 0, 0, 0, 300), hole(2, 20, 310, 20, 600),
                                hole(1, 1000, 0, 1000, 300), hole(2, 1020, 310, 1020, 600)) };
var parsed = g.parseCourse(two, pt(500, 300));
assert.equal(parsed.loops.length, 2);
parsed.loops.forEach(function (l) { assert.equal(l.length, 2); assert(Math.abs(l[0].tee.lon - l[1].tee.lon) < 0.001, 'loop mixes courses'); });
var pick = g.pickLoop(parsed.loops, pt(1000, -10));
assert(Math.abs(parsed.loops[pick][0].tee.lon - pt(1000, 0).lon) < 1e-9, 'picked loop by nearest tee');
console.log('loops OK');
console.log('geometry OK');

// Clubs whose holes say which course they are on: "Black - 1" refs with golf:course:name
// (Bethpage), or names like "Stadium 1" next to untagged holes (TPC Sawgrass).
function tagged(tags, tx, ty, gx, gy) {
  var h = hole(1, tx, ty, gx, gy);
  h[0].tags = Object.assign({ golf: 'hole', par: '4' }, tags);
  return h;
}
var club = { elements: [].concat(
  tagged({ ref: 'Black - 1', 'golf:course:name': 'Black' }, 0, 0, 0, 300),
  tagged({ ref: 'Black - 2', 'golf:course:name': 'Black' }, 30, 300, 30, 600),
  // Red's first tee sits right next to Black's first green: chaining alone would mix them.
  tagged({ ref: 'Red - 1', 'golf:course:name': 'Red' }, 10, 310, 300, 310),
  tagged({ ref: 'Red - 2', 'golf:course:name': 'Red' }, 300, 320, 600, 320)) };
var cp = g.parseCourse(club, pt(0, 0));
assert.equal(cp.loops.length, 2);
assert.deepEqual(cp.loopNames.slice().sort(), ['Black', 'Red']);
cp.loops.forEach(function (l, i) { assert.deepEqual(l.map(function (h) { return h.ref; }), [1, 2]); });
var tpc = { elements: [].concat(
  tagged({ ref: '1', name: 'Stadium 1' }, 0, 0, 0, 300), tagged({ ref: '2', name: 'Stadium 2' }, 20, 310, 20, 600),
  tagged({ ref: '1' }, 1000, 0, 1000, 300), tagged({ ref: '2' }, 1020, 310, 1020, 600)) };
var tp = g.parseCourse(tpc, pt(0, 0));
assert.equal(tp.loops.length, 2);
assert(tp.loopNames.indexOf('Stadium') >= 0 && tp.loopNames.length === 2, 'named Stadium: ' + tp.loopNames);
console.log('course names from map tags OK');

// Holes with their own names ("Outward Bound") are one course, not one course per hole.
var named = { elements: [].concat(
  tagged({ ref: '1', name: 'Outward Bound' }, 0, 0, 0, 300), tagged({ ref: '2', name: 'Cross Country' }, 20, 310, 20, 600),
  tagged({ ref: '1', name: 'High Ground' }, 1000, 0, 1000, 300), tagged({ ref: '2', name: 'Giants Leap' }, 1020, 310, 1020, 600)) };
var np = g.parseCourse(named, pt(0, 0));
assert.equal(np.loops.length, 2, 'hole names split courses: ' + np.loopNames);
np.loops.forEach(function (l) { assert.equal(l.length, 2); });
console.log('hole names are not course names OK');

// A mistyped par in the map (Inverness 12 has par=18) is treated as unknown.
var typo = { elements: [].concat(tagged({ ref: '1', par: '18' }, 0, 0, 0, 300), tagged({ ref: '2', par: '4' }, 20, 310, 20, 600)) };
var tq = g.parseCourse(typo, pt(0, 0));
assert.deepEqual(tq.holes.map(function (h) { return h.par; }), [0, 4]);
console.log('out-of-range par ignored OK');

// Par tags the hole's length contradicts: a 90 m "par 5", a 400 m "par 3", a 160 m "par 4".
var slips = { elements: [].concat(tagged({ ref: '1', par: '5' }, 0, 0, 0, 90), tagged({ ref: '2', par: '3' }, 20, 100, 20, 500),
  tagged({ ref: '3', par: '4' }, 40, 510, 40, 670), tagged({ ref: '4', par: '4' }, 60, 680, 60, 1000), tagged({ ref: '5', par: '3' }, 80, 1010, 80, 1190)) };
assert.deepEqual(g.parseCourse(slips, pt(0, 0)).holes.map(function (h) { return h.par; }), [3, 4, 3, 4, 3]);
console.log('par tags that contradict hole length corrected OK');

// Harbor Shores: holes 7 and 10-14 unmapped, the back nine 3 km away. One course, no picker.
var gappy = { elements: [].concat(
  tagged({ ref: '1' }, 0, 0, 0, 300), tagged({ ref: '2' }, 20, 310, 20, 600),
  tagged({ ref: '15' }, 3000, 0, 3000, 300), tagged({ ref: '16' }, 3020, 310, 3020, 600)) };
var gq = g.parseCourse(gappy, pt(0, 0));
assert.equal(gq.loops.length, 1);
assert.deepEqual(gq.holes.map(function (h) { return h.ref; }), [1, 2, 15, 16]);
// Two separate nines numbered on from each other (1-2 and 3-4) still split when far apart.
var nines = { elements: [].concat(
  tagged({ ref: '1' }, 0, 0, 0, 300), tagged({ ref: '2' }, 20, 310, 20, 600),
  tagged({ ref: '3' }, 3000, 0, 3000, 300), tagged({ ref: '4' }, 3020, 310, 3020, 600)) };
assert.equal(g.parseCourse(nines, pt(0, 0)).loops.length, 2);
console.log('gap in hole numbers joins one course OK');
