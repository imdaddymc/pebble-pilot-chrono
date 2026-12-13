// Lists every golf=hole way in a box straight from the main OSM API (not Overpass),
// with its id, ref, par and length, so map fixes can name exact ways.
// usage: node tools/osm_holes.js <lat> <lon> [halfSizeDeg]
var lat = +process.argv[2], lon = +process.argv[3], d = +(process.argv[4] || 0.012);
var url = 'https://api.openstreetmap.org/api/0.6/map.json?bbox=' +
  [lon - d, lat - d, lon + d, lat + d].map(function (x) { return x.toFixed(5); }).join(',');
function dist(a, b) {
  var R = 6371000, r = Math.PI / 180, dLat = (b.lat - a.lat) * r, dLon = (b.lon - a.lon) * r;
  var h = Math.sin(dLat / 2) ** 2 + Math.cos(a.lat * r) * Math.cos(b.lat * r) * Math.sin(dLon / 2) ** 2;
  return 2 * R * Math.asin(Math.sqrt(h));
}
fetch(url, { headers: { 'User-Agent': 'round-caddie-check/1.0' } }).then(function (r) {
  if (!r.ok) throw new Error('HTTP ' + r.status);
  return r.json();
}).then(function (j) {
  var nodes = {};
  j.elements.forEach(function (e) { if (e.type === 'node') nodes[e.id] = e; });
  var holes = j.elements.filter(function (e) { return e.type === 'way' && e.tags && e.tags.golf === 'hole'; });
  console.log(holes.length + ' hole ways in box around ' + lat + ',' + lon);
  holes.map(function (w) {
    var pts = w.nodes.map(function (n) { return nodes[n]; }).filter(Boolean), len = 0;
    for (var i = 1; i < pts.length; i++) len += dist(pts[i - 1], pts[i]);
    var t = pts[0] || {}, g = pts[pts.length - 1] || {};
    return { id: w.id, ref: w.tags.ref || '?', par: w.tags.par || '?', yd: Math.round(len / 0.9144),
      name: w.tags.name || '', tee: (t.lat || 0).toFixed(5) + ',' + (t.lon || 0).toFixed(5),
      green: (g.lat || 0).toFixed(5) + ',' + (g.lon || 0).toFixed(5) };
  }).sort(function (a, b) { return a.tee < b.tee ? -1 : 1; }).forEach(function (h) {
    console.log('way/' + h.id + '  ref=' + h.ref + '  par=' + h.par + '  ' + h.yd + ' yd  tee ' + h.tee +
      '  green ' + h.green + (h.name ? '  name=' + h.name : ''));
  });
}).catch(function (e) { console.log('FAILED ' + e.message); });
