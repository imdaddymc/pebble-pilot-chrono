// Simulates a rider following a planned trip, to check trip mode's alerts.
// Walk to King & Spadina, ride the 510 three stops to Queen, walk to the destination.
// Run: node tools/test_trip.js
var T = require('../src/pkjs/transit');
var now = 1800000000;
var A = { lat: 43.64567, lon: -79.39517 };   // board
var B = { lat: 43.64838, lon: -79.39650 };   // stop before
var C = { lat: 43.65020, lon: -79.39720 };   // get off
var D = { lat: 43.65080, lon: -79.39500 };   // destination
var steps = [
  { kind: T.KIND.WALK, title: 'Walk 3 min', sub: 'to Spadina / King', at: A, epoch: now },
  { kind: 1, board: true, route: '510', stopName: 'Spadina Ave at King St West', at: A, epoch: now + 300, live: true },
  { kind: 1, alight: true, route: '510', stopName: 'Spadina Ave at Queen St West', at: C, before: B, epoch: now + 600 },
  { kind: T.KIND.WALK, title: 'Walk 2 min', sub: 'to your destination', at: D, epoch: now + 600 },
  { kind: T.KIND.ARRIVE, title: 'Arrive', at: D, epoch: now + 720 }
];
function lerp(a, b, f) { return { lat: a.lat + (b.lat - a.lat) * f, lon: a.lon + (b.lon - a.lon) * f }; }
var start = { lat: 43.64400, lon: -79.39400 };
var path = [];
for (var i = 0; i <= 6; i++) { path.push([now + i * 30, lerp(start, A, i / 6), 1.3]); }
for (i = 0; i < 4; i++) { path.push([now + 200 + i * 30, A, 0]); }            // wait at the stop
for (i = 1; i <= 10; i++) { path.push([now + 320 + i * 25, lerp(A, C, i / 10), 7]); }  // ride
for (i = 1; i <= 6; i++) { path.push([now + 620 + i * 20, lerp(C, D, i / 6), 1.3]); }  // walk
var tr = T.newTracker(steps), got = [];
path.forEach(function (p) {
  var fix = { lat: p[1].lat, lon: p[1].lon, speed: p[2] };
  var ev = T.update(tr, fix, p[0]);
  if (ev) { got.push(ev.alert); console.log('t+' + (p[0] - now) + 's step ' + ev.step + ' alert ' + ev.alert + ': ' + ev.text); }
});
var want = [T.ALERT.AT_STOP, T.ALERT.ON_BOARD, T.ALERT.GET_OFF_NEXT, T.ALERT.OFF, T.ALERT.ARRIVED];
var ok = JSON.stringify(got) === JSON.stringify(want);

// Underground: no fixes after boarding, so the clock does the work.
var tr2 = T.newTracker(steps.slice(1)), got2 = [];
var fix0 = { lat: A.lat, lon: A.lon, speed: 0 };
[[now + 250, fix0], [now + 420, null], [now + 500, null], [now + 680, null]].forEach(function (p) {
  var ev = T.update(tr2, p[1], p[0]);
  if (ev) { got2.push(ev.alert); console.log('underground t+' + (p[0] - now) + 's step ' + ev.step + ' alert ' + ev.alert + ': ' + ev.text); }
});
var want2 = [T.ALERT.ON_BOARD, T.ALERT.GET_OFF_NEXT, T.ALERT.OFF];
var ok2 = JSON.stringify(got2) === JSON.stringify(want2);
// Platforms on boarding steps (GO): shown when known, kept when the line is cut, absent otherwise.
var subs = [
  [T.stepSub({ sub: 'Board at Union Stn', platform: '5' }, 48), 'Board at Union Stn · Platform 5'],
  [T.stepSub({ sub: 'Board at Union Stn' }, 48), 'Board at Union Stn'],
  [T.stepSub({ sub: 'Board at Exhibition GO Station Bus Loop East Side', platform: '12' }, 40).slice(-14), ' · Platform 12']
];
var ok3 = subs.every(function (p) { return p[0] === p[1]; });
if (!ok3) { console.log('stepSub FAILED ' + JSON.stringify(subs)); }
var picked = T.matchRide({ route: 'LW', planned: 1000 }, [{ route: 'LW', epoch: 1060, live: false, platform: '7' }]);
ok3 = ok3 && picked && picked.platform === '7';
ok = ok && ok3;

// Big station: GPS never gets within the stop circle, so the clock moves the walk step on.
var far = { lat: A.lat + 0.0013, lon: A.lon };    // ~145 m from the stop point
var tr4 = T.newTracker(steps), got4 = [];
[[now + 60, far], [now + 190, far], [now + 400, lerp(A, C, 0.5)]].forEach(function (p) {
  var ev = T.update(tr4, { lat: p[1].lat, lon: p[1].lon, speed: 0, acc: 20 }, p[0]);
  if (ev) { got4.push(ev.alert); console.log('big station t+' + (p[0] - now) + 's step ' + ev.step + ' alert ' + ev.alert + ': ' + ev.text); }
});
var ok4 = JSON.stringify(got4) === JSON.stringify([T.ALERT.AT_STOP, T.ALERT.ON_BOARD]);
if (!ok4) { console.log('big station FAILED ' + JSON.stringify(got4)); }

// Stops left: three stops on the ride (two on the way, then Queen).
var S1 = lerp(A, C, 0.33), S2 = B;
var rideSteps = steps.map(function (x) { return Object.assign({}, x); });
rideSteps[2].stops = [{ lat: S1.lat, lon: S1.lon, t: now + 400 }, { lat: S2.lat, lon: S2.lon, t: now + 500 }, { lat: C.lat, lon: C.lon, t: now + 600 }];
var tr5 = T.newTracker(rideSteps); tr5.cur = 2;
var lefts = [];
[[now + 320, A, false], [now + 400, S1, false], [now + 450, lerp(S1, S2, 0.5), false], [now + 500, S2, false],
 [now + 560, null, true], [now + 380, A, false]].forEach(function (p) {
  var fx = p[1] ? { lat: p[1].lat, lon: p[1].lon, speed: 7, acc: 10, stale: p[2] } : null;
  lefts.push(T.stopsLeft(tr5, fx, p[0]));
});
console.log('stops left ' + JSON.stringify(lefts));
// at boarding stop 3, at S1 2, between 2, at S2 1, underground after S2 1, never goes back up: 1
var ok5 = JSON.stringify(lefts) === JSON.stringify([3, 2, 2, 1, 1, 1]);
var tr6 = T.newTracker(rideSteps); tr6.cur = 2;
var ok6 = T.stopsLeft(tr6, null, now + 540) === 1;   // no GPS at all: by the clock
if (!ok5 || !ok6) { console.log('stops left FAILED'); }
ok = ok && ok4 && ok5 && ok6;
console.log(ok && ok2 ? 'Trip mode checks passed' : 'Trip mode checks FAILED ' + JSON.stringify(got) + ' ' + JSON.stringify(got2));
process.exit(ok && ok2 ? 0 : 1);
