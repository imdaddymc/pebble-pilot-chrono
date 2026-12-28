// Dumps what OpenStreetMap holds for golf clubs matching a name, to see how
// multi-course clubs are mapped. Usage: node tools/inspect_clubs.js "Oakville|Cardinal"
var g = require('../src/pkjs/golf');
var SERVERS = ['https://maps.mail.ru/osm/tools/overpass/api/interpreter',
               'https://overpass.private.coffee/api/interpreter',
               'https://overpass.kumi.systems/api/interpreter',
               'https://overpass-api.de/api/interpreter'];
async function q(query) {
  for (var round = 0; round < 3; round++) {
    for (var s of SERVERS) {
      try {
        var r = await fetch(s, { method: 'POST', signal: AbortSignal.timeout(60000),
          body: 'data=' + encodeURIComponent(query),
          headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'User-Agent': 'round-caddie-ci' } });
        if (r.ok) { return r.json(); }
        console.log('  [' + s.split('/')[2] + ' HTTP ' + r.status + ']');
      } catch (e) { console.log('  [' + s.split('/')[2] + ' ' + (e.cause ? e.cause.code : e.name) + ']'); }
    }
  }
  throw new Error('all servers failed');
}
(async function () {
  var re = process.argv[2];
  var bbox = '(43.30,-80.10,44.20,-79.10)';
  var found = await q('[out:json][timeout:60];(way["leisure"="golf_course"]["name"~"' + re + '",i]' + bbox +
                      ';relation["leisure"="golf_course"]["name"~"' + re + '",i]' + bbox + ';);out tags center;');
  for (var e of found.elements) {
    var c = { id: e.type + '/' + e.id, name: e.tags.name, lat: e.center.lat, lon: e.center.lon };
    console.log('\n== ' + c.name + ' ' + c.id + ' ' + c.lat.toFixed(4) + ',' + c.lon.toFixed(4));
    console.log('   tags: ' + JSON.stringify(e.tags));
    var near = await q(g.coursesQuery(c.lat, c.lon, 2500));
    console.log('   outlines within 2.5 km: ' + near.elements.map(function (x) { return (x.tags.name || '?') + ' ' + x.type + '/' + x.id; }).join(' | '));
    var raw = await q(g.courseFeaturesQuery(c, false));
    var holes = raw.elements.filter(function (x) { return x.tags && x.tags.golf === 'hole'; });
    console.log('   hole ways in outline: ' + holes.length);
    holes.forEach(function (h) {
      var t = Object.assign({}, h.tags); delete t.golf;
      console.log('     ' + JSON.stringify(t));
    });
    var p = g.parseCourse(raw, c);
    if (!p.holes.length) { p = g.parseCourse(await q(g.courseFeaturesQuery(c, true)), c); console.log('   (wide search)'); }
    console.log('   loops: ' + p.loops.length + (p.loopNames ? ' named ' + p.loopNames.join(', ') : ''));
    p.loops.forEach(function (l, i) {
      console.log('     loop ' + (i + 1) + ': ' + l.length + ' holes, par ' + l.reduce(function (a, h) { return a + h.par; }, 0) +
                  ' :: ' + l.map(function (h) { return h.ref + ':p' + h.par + ':' + g.convert(h.length, 'yd'); }).join(' '));
    });
  }
})().catch(function (e) { console.log('FAILED ' + e.message); });
