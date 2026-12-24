// Live check against OpenStreetMap: find courses near a point and load the nearest.
// Usage: node tools/test_overpass.js <lat> <lon>
var g = require('../src/pkjs/golf');
var here = { lat: +process.argv[2], lon: +process.argv[3] };
var URL = process.env.OVERPASS_URL || "https://overpass-api.de/api/interpreter";

async function q(query) {
  for (var i = 0; i < 3; i++) {
    var r = await fetch(URL, { method: 'POST', body: 'data=' + encodeURIComponent(query),
      headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'User-Agent': 'round-caddie-ci' } });
    if (r.ok) { return r.json(); }
    console.log('overpass HTTP ' + r.status + ', retrying');
    await new Promise(function (res) { setTimeout(res, 5000 * (i + 1)); });
  }
  throw new Error('overpass failed');
}

(async function () {
  var courses = g.parseCourses(await q(g.coursesQuery(here.lat, here.lon, 15000)), here);
  console.log(courses.length + ' courses near ' + here.lat + ',' + here.lon);
  courses.slice(0, 5).forEach(function (c) { console.log('  ' + c.name + ' (' + (c.dist / 1000).toFixed(1) + ' km) ' + c.id); });
  if (!courses.length) { process.exit(1); }
  var c = courses[0];
  var parsed = g.parseCourse(await q(g.courseFeaturesQuery(c)), c);
  console.log(c.name + ': ' + parsed.holes.length + ' holes, ' + parsed.greens.length + ' greens');
  parsed.holes.forEach(function (h) {
    var d = g.greenDistances(h.tee, h.green);
    function yd(m) { return m === null ? '--' : g.convert(m, 'yd'); }
    console.log('  hole ' + h.ref + ' par ' + (h.par || '?') + ' from tee: front ' + yd(d.front) +
                ' centre ' + yd(d.center) + ' back ' + yd(d.back) + ' yd' + (h.green.poly ? '' : ' (no green outline)'));
  });
  console.log('stored size ' + JSON.stringify(g.slimCourse(c, parsed)).length + ' bytes');
})().catch(function (e) { console.error(e); process.exit(1); });
