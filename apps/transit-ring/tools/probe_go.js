// Checks whether Transitous carries live GO Transit times. Run: node tools/probe_go.js
var UA = 'TransitRing/1.0.0 (+https://github.com/imdaddymc/pebble-pilot-chrono)';
async function j(url) {
  try {
    var r = await fetch(url, { headers: { 'User-Agent': UA } });
    console.log('\n### ' + url + ' -> ' + r.status);
    return await r.json();
  } catch (e) { console.log('\n### ' + url + ' failed ' + e); return {}; }
}
(async function () {
  var reasons = {};
  for (var id of ['ca-on-Metrolinx-gotransit_UN', 'ca-on-Metrolinx-gotransit_OA', 'ca-on-Metrolinx-gotransit_MI']) {
    var st = await j('https://api.transitous.org/api/v6/stoptimes?stopId=' + id + '&n=10');
    (st.stopTimes || []).forEach(function (s) {
      var r = s.agencyName + ' ' + s.realTime + ' ' + s.place.departureTimestampReason;
      reasons[r] = (reasons[r] || 0) + 1;
      console.log([s.routeShortName, s.headsign, s.place.departure, s.place.scheduledDeparture, s.realTime, s.place.departureTimestampReason, s.place.track || ''].join(' | '));
    });
  }
  console.log('\nsummary ' + JSON.stringify(reasons));
})();
