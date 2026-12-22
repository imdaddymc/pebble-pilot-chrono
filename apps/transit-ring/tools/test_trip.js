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
console.log(ok && ok2 ? 'Trip mode checks passed' : 'Trip mode checks FAILED ' + JSON.stringify(got) + ' ' + JSON.stringify(got2));
process.exit(ok && ok2 ? 0 : 1);
