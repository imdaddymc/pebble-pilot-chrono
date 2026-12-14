// Looks for a live TTC subway source. Run: node tools/probe_subway.js
var UA = 'TransitRing/0.1 (+https://github.com/imdaddymc/pebble-pilot-chrono)';
async function get(url, n) {
  var t0 = Date.now();
  try {
    var r = await fetch(url, { headers: { 'User-Agent': UA } });
    var t = await r.text();
    console.log('\n### ' + url + ' -> ' + r.status + ' ' + (r.headers.get('content-type') || '') + ' ' + t.length + ' bytes ' + (Date.now() - t0) + ' ms');
    console.log(t.slice(0, n || 800));
    return t;
  } catch (e) { console.log('\n### ' + url + ' failed ' + e + ' ' + (e.cause || '')); return null; }
}
(async function () {
  var U = 'https://retro.umoiq.com/service/publicJSONFeed?a=ttc&command=';
  var rl = await get(U + 'routeList', 200);
  if (rl) { try { console.log(JSON.parse(rl).route.map(function (r) { return r.tag; }).join(' ')); } catch (e) {} }
  await get(U + 'routeConfig&r=1&terse', 1500);
  await get(U + 'predictions&stopId=14420', 1500);   // a guess at a subway platform code
  await get('https://gtfsrt.ttc.ca/', 3000);
  for (var p of ['trips/update/subway?format=text', 'subway/trips/update?format=text', 'trips/update?format=text&route=1', 'trips/subway?format=text', 'alerts/subway?format=text', 'subway?format=text']) {
    await get('https://gtfsrt.ttc.ca/' + p, 600);
  }
  await get('https://ntas.ttc.ca/api/ntas/get-next-train-time/1', 1500);
  await get('https://www.ttc.ca/ttcapi/routedetail/GetNextTrains?StationId=1', 600);
})();
