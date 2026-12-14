// Prints raw answers from the Transitous API for a few Toronto spots, so the phone code can be
// checked against what the live server really sends. Run: node tools/probe_api.js
var BASE = 'https://api.transitous.org';
var UA = 'TransitRing/0.1 (+https://github.com/imdaddymc/pebble-pilot-chrono)';
function get(path) {
  var t0 = Date.now();
  return fetch(BASE + path, { headers: { 'User-Agent': UA } }).then(function (r) {
    return r.text().then(function (t) {
      console.log('\n### GET ' + path + '  -> ' + r.status + ' in ' + (Date.now() - t0) + ' ms, ' + t.length + ' bytes');
      try { return JSON.parse(t); } catch (e) { console.log(t.slice(0, 500)); return null; }
    });
  }).catch(function (e) { console.log('\n### GET ' + path + ' failed: ' + e); return null; });
}
function show(o, n) { console.log(JSON.stringify(o, null, 1).slice(0, n || 3000)); }
(async function () {
  var health = await get('/api/v1/health'); show(health, 500);
  // King St W & Spadina Ave
  var lat = 43.6455, lon = -79.3953, d = 0.004;
  var stops = null, ver;
  for (ver of ['v6', 'v5', 'v4', 'v3', 'v2', 'v1']) {
    stops = await get('/api/' + ver + '/map/stops?min=' + (lat - d) + ',' + (lon + d * 1.4) + '&max=' + (lat + d) + ',' + (lon - d * 1.4));
    if (Array.isArray(stops)) { break; }
  }
  console.log('map/stops works on ' + ver + ', ' + (stops ? stops.length : 0) + ' stops');
  if (stops) { show(stops.slice(0, 4)); stops.slice(0, 40).forEach(function (s) { console.log(s.stopId, '|', s.name, '|', s.parentId || '', '|', (s.modes || []).join('/'), s.importance); }); }
  var stopV;
  var first = stops && stops[0];
  for (stopV of ['v6', 'v5', 'v4', 'v3', 'v2', 'v1']) {
    var st = await get('/api/' + stopV + '/stoptimes?stopId=' + encodeURIComponent(first ? first.stopId : '') + '&n=8&center=' + lat + ',' + lon + '&radius=150');
    if (st && st.stopTimes) {
      console.log('stoptimes works on ' + stopV);
      show(st.stopTimes.slice(0, 2), 4000);
      st.stopTimes.forEach(function (s) { console.log(s.routeShortName, '|', s.displayName, '|', s.headsign, '|', s.mode, '|', s.place.departure, s.place.scheduledDeparture, s.realTime, '|', s.routeColor, '|', s.agencyName, '|', s.place.name); });
      break;
    }
  }
  // Union Station GO / Line 1
  var u = await get('/api/' + stopV + '/stoptimes?center=43.6453,-79.3806&n=12&radius=200');
  if (u && u.stopTimes) { u.stopTimes.forEach(function (s) { console.log(s.routeShortName, '|', s.displayName, '|', s.headsign, '|', s.mode, '|', s.place.departure, s.realTime, '|', s.agencyName, '|', s.place.name); }); }
  var g = await get('/api/v1/geocode?text=' + encodeURIComponent('Yorkdale') + '&place=43.6455,-79.3953&numResults=5');
  if (g) { g.forEach(function (m) { console.log(m.type, '|', m.name, '|', m.lat, m.lon, '|', (m.areas || []).map(function (a) { return a.name; }).join(', ')); }); show(g[0], 1500); }
  var planV;
  for (planV of ['v6', 'v5', 'v4', 'v3', 'v2', 'v1']) {
    var p = await get('/api/' + planV + '/plan?fromPlace=' + lat + ',' + lon + '&toPlace=43.7254,-79.4520&detailedTransfers=false&detailedLegs=false&maxItineraries=3');
    if (p && p.itineraries) {
      console.log('plan works on ' + planV + ', ' + p.itineraries.length + ' itineraries');
      p.itineraries.forEach(function (it) {
        console.log('--', it.startTime, it.endTime, it.duration, 'transfers', it.transfers);
        it.legs.forEach(function (l) { console.log('   ', l.mode, l.routeShortName || '', l.displayName || '', '|', l.headsign || '', '|', l.from.name, '->', l.to.name, '|', l.startTime, l.endTime, Math.round(l.distance || 0) + 'm', l.realTime, (l.intermediateStops || []).length); });
      });
      show(p.itineraries[0].legs[1], 2500);
      break;
    }
  }
})();
