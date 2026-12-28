// Checks live GO times from the Metrolinx Open Data API with the key in the
// METROLINX_KEY secret, and that the app's parser reads them. Never prints the key.
// Run: METROLINX_KEY=... TZ=America/Toronto node tools/probe_go_live.js
var T = require('../src/pkjs/transit.js');
var KEY = process.env.METROLINX_KEY || '';
var BASE = 'https://api.openmetrolinx.com/OpenDataAPI/api/V1/Stop/NextService/';
(async function () {
  if (!KEY) { console.log('No METROLINX_KEY secret set; skipping live GO check.'); return; }
  var bad = 0;
  for (var code of ['UN', 'OA', 'MI', 'BR']) {
    var r, body;
    try { r = await fetch(BASE + code + '?key=' + encodeURIComponent(KEY)); body = await r.text(); }
    catch (e) { console.log(code + ': request failed ' + String(e).split(KEY).join('***')); bad++; continue; }
    body = body.split(KEY).join('***');
    console.log('\n### ' + code + ' -> HTTP ' + r.status);
    var json; try { json = JSON.parse(body); } catch (e) { console.log('not JSON: ' + body.slice(0, 300)); bad++; continue; }
    console.log('Metadata: ' + JSON.stringify(json.Metadata || null));
    var lines = (json.NextService && json.NextService.Lines) || [];
    console.log('raw lines: ' + lines.length + (lines[0] ? '; fields: ' + Object.keys(lines[0]).join(',') : ''));
    lines.slice(0, 3).forEach(function (l) { console.log('raw ' + JSON.stringify(l)); });
    var deps = T.parseGoNext(json, Math.floor(Date.now() / 1000), 'ca-on-Metrolinx-gotransit_' + code);
    console.log('parsed ' + deps.length + ' (live ' + deps.filter(function (d) { return d.live; }).length + ')');
    deps.slice(0, 6).forEach(function (d) {
      console.log('  ' + [d.route, d.to, new Date(d.epoch * 1000).toTimeString().slice(0, 5), d.live ? 'LIVE' : 'sched', d.delay ? d.delay + ' min late' : '', d.sub].join(' | '));
    });
    if (r.status !== 200) { bad++; }
  }
  console.log(bad ? '\nGO live check had problems: ' + bad : '\nGO live check OK');
})();
