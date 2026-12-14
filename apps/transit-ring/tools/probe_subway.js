// Looks at the TTC subway live feed next to the stop ids Transitous uses. Run: node tools/probe_subway.js
var UA = 'TransitRing/0.1 (+https://github.com/imdaddymc/pebble-pilot-chrono)';
async function get(url) {
  var r = await fetch(url, { headers: { 'User-Agent': UA } });
  var t = await r.text();
  console.log('\n### ' + url + ' -> ' + r.status + ' ' + t.length + ' bytes');
  return t;
}
(async function () {
  var t = await get('https://gtfsrt.ttc.ca/trips/subway?format=text');
  console.log(t.slice(0, 2500));
  var ids = {}, routes = {};
  (t.match(/stop_id: "[^"]+"/g) || []).forEach(function (m) { ids[m] = (ids[m] || 0) + 1; });
  (t.match(/route_id: "[^"]+"/g) || []).forEach(function (m) { routes[m] = (routes[m] || 0) + 1; });
  console.log(Object.keys(ids).length + ' stop ids: ' + Object.keys(ids).join(' ').replace(/stop_id: /g, ''));
  console.log('routes ' + JSON.stringify(routes));
  console.log('entities ' + (t.match(/^entity/mg) || []).length);
  // Subway stations near St George, Bloor-Yonge and Union in Transitous.
  for (var b of [['St George', 43.6682, -79.3997], ['Bloor-Yonge', 43.6709, -79.3857], ['Union', 43.6453, -79.3806], ['Finch', 43.7806, -79.4155]]) {
    var d = 0.002;
    var s = JSON.parse(await get('https://api.transitous.org/api/v6/map/stops?min=' + (b[1] - d) + ',' + (b[2] + d) + '&max=' + (b[1] + d) + ',' + (b[2] - d)));
    s.filter(function (x) { return (x.modes || []).indexOf('SUBWAY') >= 0 || /Station|Platform/.test(x.name); })
      .forEach(function (x) { console.log(b[0] + ' | ' + x.stopId + ' | ' + x.name + ' | ' + (x.parentId || '') + ' | ' + (x.modes || []).join('/') + ' | code ' + x.stopCode); });
  }
  var p = await get('https://gtfsrt.ttc.ca/trips/update?format=text');
  var m = p.match(/stop_?[iI]d"?: "?(\d+)/g) || [];
  console.log('surface sample stop ids: ' + m.slice(0, 30).join(' '));
})();
