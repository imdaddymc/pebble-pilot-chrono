// Prints raw answers from the live transit APIs for a few Toronto spots, so the phone code can
// be checked against what the servers really send. Run: node tools/probe_api.js
var UA = 'TransitRing/0.1 (+https://github.com/imdaddymc/pebble-pilot-chrono)';
function get(url, raw) {
  var t0 = Date.now();
  return fetch(url, { headers: { 'User-Agent': UA } }).then(function (r) {
    return (raw ? r.arrayBuffer().then(function (b) { return Buffer.from(b); }) : r.text()).then(function (t) {
      console.log('\n### GET ' + url + '  -> ' + r.status + ' ' + (r.headers.get('content-type') || '') + ' in ' + (Date.now() - t0) + ' ms, ' + t.length + ' bytes');
      if (raw) { return t; }
      try { return JSON.parse(t); } catch (e) { console.log(String(t).slice(0, 700)); return null; }
    });
  }).catch(function (e) { console.log('\n### GET ' + url + ' failed: ' + e + ' ' + (e.cause || '')); return null; });
}
function show(o, n) { console.log(JSON.stringify(o, null, 1).slice(0, n || 3000)); }
function line(s) { return [s.routeShortName, s.headsign, s.mode, s.place.departure, s.place.scheduledDeparture, s.realTime, s.place.departureTimestampReason, s.agencyName, s.place.name, s.place.stopId].join(' | '); }
var T = 'https://api.transitous.org/api';
(async function () {
  console.log('now ' + new Date().toISOString());
  // Subway: St Andrew station, Union, Bloor-Yonge. Bus: Yonge & Eglinton area.
  var spots = [['St Andrew', '43.6476,-79.3848'], ['Bloor-Yonge', '43.6709,-79.3857'], ['Spadina/King', '43.6455,-79.3953'], ['Finch W bus', '43.7650,-79.4910']];
  for (var i = 0; i < spots.length; i++) {
    var st = await get(T + '/v6/stoptimes?center=' + spots[i][1] + '&n=10&radius=250');
    if (st && st.stopTimes) { console.log(spots[i][0]); st.stopTimes.forEach(function (s) { console.log('  ' + line(s)); }); }
  }
  var t = await get(T + '/v6/stoptimes?stopId=ca-on-TTC_8126&n=6&time=' + new Date().toISOString());
  if (t && t.stopTimes) { t.stopTimes.forEach(function (s) { console.log('  ' + line(s)); }); }
  // Grouped nearby stops, bigger box.
  var g = await get(T + '/v6/map/stops?min=43.640,-79.389&max=43.651,-79.402&grouped=true');
  if (g) { console.log(g.length + ' grouped stops'); g.forEach(function (s) { console.log('  ' + [s.stopId, s.name, s.parentId || '', (s.modes || []).join('/'), s.stopCode].join(' | ')); }); }
  // Trip planning: minimal call first, then with options.
  var plans = [
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.4553,-79.6825&detailedTransfers=false&detailedLegs=false&numItineraries=4&maxItineraries=5',
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.4553,-79.6825&detailedTransfers=false&detailedLegs=false&timetableView=false',
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.4553,-79.6825&detailedTransfers=false&searchWindow=7200',
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.4553,-79.6825',
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.6545,-79.3807&detailedTransfers=false',
    '/v6/plan?fromPlace=43.6455,-79.3953&toPlace=43.7254,-79.4520',
    '/v5/plan?fromPlace=43.6455,-79.3953&toPlace=43.7254,-79.4520',
    '/v5/plan?fromPlace=43.6455,-79.3953&toPlace=43.7254,-79.4520&maxItineraries=3&detailedTransfers=false',
    '/v6/plan?fromPlace=43.6453,-79.3806&toPlace=43.4637,-79.6871&detailedTransfers=false&timetableView=false'
  ];
  for (var k = 0; k < plans.length; k++) {
    var p = await get(T + plans[k]);
    if (p && p.itineraries) {
      console.log(p.itineraries.length + ' itineraries, direct ' + (p.direct || []).length);
      p.itineraries.slice(0, 4).forEach(function (it) {
        console.log('--', it.startTime, it.endTime, it.duration, 'transfers', it.transfers);
        it.legs.forEach(function (l) { console.log('   ', [l.mode, l.routeShortName || '', l.headsign || '', l.from.name + ' -> ' + l.to.name, l.startTime, l.endTime, Math.round(l.distance || 0) + 'm', l.realTime, (l.intermediateStops || []).length + ' stops', l.routeColor || ''].join(' | ')); });
      });
      if (k === 0 && p.itineraries.length) { var leg = p.itineraries[0].legs.filter(function (l) { return l.mode !== 'WALK'; })[0]; if (leg) { delete leg.legGeometry; delete leg.steps; show(leg, 2500); } }
    } else if (p) { show(p, 600); }
    if (p) { console.log('debug ' + JSON.stringify(p.debugOutput || {}).slice(0, 400)); }
  }
  // TTC surface predictions straight from the TTC's NextBus/UmoIQ feed (stop code 8126 = Spadina at King).
  var u = await get('https://retro.umoiq.com/service/publicJSONFeed?command=predictions&a=ttc&stopId=8126');
  if (u) { show(u, 2500); }
  await get('https://webservices.umoiq.com/service/publicJSONFeed?command=predictions&a=ttc&stopId=8126');
  // TTC's own GTFS-realtime.
  var paths = ['https://gtfsrt.ttc.ca/trips/update?format=text', 'https://gtfsrt.ttc.ca/trips/update', 'https://bustime.ttc.ca/gtfsrt/trips', 'https://gtfsrt.ttc.ca/'];
  for (var q = 0; q < paths.length; q++) { var b = await get(paths[q], true); if (b) { console.log(b.toString('utf8').slice(0, 600)); } }
})();
