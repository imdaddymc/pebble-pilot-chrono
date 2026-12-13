// Loads real courses the same way the app does and prints par and tee-to-green yards
// per hole, for comparing with the official scorecards.
// Usage: node tools/check_courses.js "Name|way/123|lat|lon" ...
var g = require('../src/pkjs/golf');
var SERVERS = ['https://overpass-api.de/api/interpreter',
               'https://overpass.private.coffee/api/interpreter',
               'https://maps.mail.ru/osm/tools/overpass/api/interpreter',
               'https://overpass.kumi.systems/api/interpreter'];

async function q(query) {
  for (var round = 0; round < 2; round++) {
    for (var i = 0; i < SERVERS.length; i++) {
      var t = Date.now();
      try {
        var r = await fetch(SERVERS[i], { method: 'POST', signal: AbortSignal.timeout(40000),
          body: 'data=' + encodeURIComponent(query),
          headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'User-Agent': 'round-caddie-ci' } });
        if (r.ok) { var j = await r.json(); console.log('  [' + SERVERS[i].split('/')[2] + ' ' + (Date.now() - t) + ' ms]'); return j; }
        console.log('  [' + SERVERS[i].split('/')[2] + ' HTTP ' + r.status + ' ' + (Date.now() - t) + ' ms]');
      } catch (e) { console.log('  [' + SERVERS[i].split('/')[2] + ' ' + (e.cause ? e.cause.code : e.name) + ' ' + (Date.now() - t) + ' ms]'); }
    }
  }
  throw new Error('all servers failed');
}

(async function () {
  for (var arg of process.argv.slice(2)) {
    var p = arg.split('|');
    var c = { name: p[0], id: p[1], lat: +p[2], lon: +p[3] };
    console.log('\n== ' + c.name + ' (' + c.id + ')');
    try {
      var loose = false;
      var parsed = g.parseCourse(await q(g.courseFeaturesQuery(c, false)), c);
      if (!parsed.holes.length) { loose = true; parsed = g.parseCourse(await q(g.courseFeaturesQuery(c, true)), c); }
      console.log(parsed.loops.length + ' loop(s): ' + parsed.loops.map(function (l) { return l.length + ' holes, par ' + l.reduce(function (a, h) { return a + h.par; }, 0); }).join('; '));
      var par = 0, yd = 0;
      console.log(parsed.holes.length + ' holes' + (loose ? ' (wide search)' : '') + ', ' + parsed.greens.length + ' greens, ' +
                  parsed.greens.filter(function (x) { return x.pin; }).length + ' pins');
      parsed.holes.forEach(function (h) {
        var d = g.greenDistances(h.tee, h.green);
        par += h.par; yd += g.convert(d.center, 'yd');
        console.log('  hole ' + h.ref + '  par ' + (h.par || '?') + '  ' + g.convert(d.center, 'yd') + ' yd to centre, ' + g.convert(h.length, 'yd') + ' yd along the hole line' +
                    (h.green.poly ? '' : '  (no green outline: hole line end used)'));
      });
      console.log('  total par ' + par + ', ' + yd + ' yd');
      parsed.loops.slice(1).forEach(function (l, li) {
        console.log('  loop ' + (li + 2) + ': ' + l.map(function (h) { return h.ref + ':p' + h.par + ' ' + g.convert(h.length, 'yd'); }).join('  '));
      });
    } catch (e) { console.log('FAILED: ' + e.message); }
  }
})();
