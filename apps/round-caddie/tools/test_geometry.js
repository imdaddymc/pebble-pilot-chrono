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
console.log('geometry OK');
