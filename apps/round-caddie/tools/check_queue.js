// Daily course check. Reads course-checks/queue.json, loads each course from the main
// OpenStreetMap API (reliable from CI, unlike the public Overpass servers), rebuilds the
// same data the app gets from Overpass and runs it through the app's own parser
// (golf.parseCourse), then prints holes, pars, yardages and whether the course picker
// appears. The output is compared with official scorecards afterwards.
// usage: node tools/check_queue.js [queue.json]
var fs = require('fs'), path = require('path');
var g = require('../src/pkjs/golf');
var file = process.argv[2] || path.join(__dirname, '..', 'course-checks', 'queue.json');
var queue = JSON.parse(fs.readFileSync(file, 'utf8'));
var API = 'https://api.openstreetmap.org/api/0.6/';
var UA = { 'User-Agent': 'round-caddie-course-check/1.0' };

async function getJson(url) {
  for (var i = 0; i < 3; i++) {
    try {
      var r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(60000) });
      if (r.ok) return await r.json();
      if (r.status === 400 || r.status === 509) return { error: r.status };
    } catch (e) { /* retry */ }
    await new Promise(function (res) { setTimeout(res, 3000 * (i + 1)); });
  }
  throw new Error('OSM API failed: ' + url);
}

async function loadBox(lat, lon) {
  // The API refuses boxes with too many nodes, so shrink until it answers.
  var sizes = [0.016, 0.011, 0.007];
  for (var s of sizes) {
    var dLon = s / Math.cos(lat * Math.PI / 180);
    var j = await getJson(API + 'map.json?bbox=' + [lon - dLon, lat - s, lon + dLon, lat + s].map(function (x) { return x.toFixed(5); }).join(','));
    if (!j.error) return { data: j, half: s };
  }
  throw new Error('area too dense for the OSM API');
}

function rings(wayLists) {
  // Join way node-lists into closed rings (for multipolygon outlines).
  var segs = wayLists.map(function (w) { return w.slice(); }), out = [];
  while (segs.length) {
    var ring = segs.shift(), grew = true;
    while (ring[0] !== ring[ring.length - 1] && grew) {
      grew = false;
      for (var i = 0; i < segs.length; i++) {
        var s = segs[i], end = ring[ring.length - 1];
        if (s[0] === end) { ring = ring.concat(s.slice(1)); }
        else if (s[s.length - 1] === end) { ring = ring.concat(s.slice().reverse().slice(1)); }
        else continue;
        segs.splice(i, 1); grew = true; break;
      }
    }
    out.push(ring);
  }
  return out;
}

function anyInside(pts, polys) {
  return pts.some(function (p) { return polys.some(function (poly) { return g.pointInPoly(p, poly); }); });
}

async function checkOne(c) {
  var box = await loadBox(c.lat, c.lon);
  var els = box.data.elements, nodes = {}, ways = {}, rels = [];
  els.forEach(function (e) {
    if (e.type === 'node') nodes[e.id] = e;
    else if (e.type === 'way') ways[e.id] = e;
    else if (e.type === 'relation') rels.push(e);
  });
  // Relation outer ways can stick out of the box: fetch the ones we are missing.
  for (var r of rels) {
    if (!(r.tags && r.tags.leisure === 'golf_course')) continue;
    var missing = r.members.some(function (m) { return m.type === 'way' && !ways[m.ref]; });
    if (missing) {
      var full = await getJson(API + 'relation/' + r.id + '/full.json');
      (full.elements || []).forEach(function (e) {
        if (e.type === 'node') nodes[e.id] = nodes[e.id] || e;
        else if (e.type === 'way') ways[e.id] = ways[e.id] || e;
      });
    }
  }
  function geom(w) { return w.nodes.map(function (n) { return nodes[n]; }).filter(Boolean).map(function (n) { return { lat: n.lat, lon: n.lon }; }); }
  var outlines = [];
  Object.values(ways).forEach(function (w) {
    if (w.tags && w.tags.leisure === 'golf_course' && w.nodes[0] === w.nodes[w.nodes.length - 1]) {
      outlines.push({ id: 'way/' + w.id, name: w.tags.name || '?', polys: [geom(w)] });
    }
  });
  rels.forEach(function (r) {
    if (!(r.tags && r.tags.leisure === 'golf_course')) return;
    var outer = r.members.filter(function (m) { return m.type === 'way' && m.role !== 'inner' && ways[m.ref]; })
      .map(function (m) { return ways[m.ref].nodes; });
    var polys = rings(outer).map(function (ring) { return ring.map(function (n) { return nodes[n]; }).filter(Boolean).map(function (n) { return { lat: n.lat, lon: n.lon }; }); })
      .filter(function (p) { return p.length > 3; });
    if (polys.length) outlines.push({ id: 'relation/' + r.id, name: r.tags.name || '?', polys: polys });
  });
  var here = { lat: c.lat, lon: c.lon };
  // The app's course list: outlines near the point. Score each outline by how many
  // distinctive words of the requested name it contains (so "Torrey Pines North" picks the
  // North outline even when the point sits in South). Ties go to the outline holding the
  // point, then the nearest. With no word match, fall back to the outline holding the point.
  // Numbers count too, so "Pinehurst No. 4" picks the No. 4 outline over No. 2.
  function distinct(name) { return (name || '').toLowerCase().split(/\W+/).filter(function (w) { return (w.length > 3 || /^\d+$/.test(w)) && !/golf|club|course|country|links/.test(w); }); }
  var words = distinct(c.name);
  // The first distinctive word (the club's own name) must appear, so "St Andrew's Valley"
  // never settles for a neighbour such as "King Valley" on the shared word "valley".
  function score(o) { var n = distinct(o.name); if (words.length && (o.name || '').toLowerCase().indexOf(words[0]) < 0) return 0; return words.filter(function (w) { return /^\d+$/.test(w) ? n.indexOf(w) >= 0 : (o.name || '').toLowerCase().indexOf(w) >= 0; }).length; }
  // Fewer extra words breaks ties, so "Medalist Golf Club" beats "Medalist Village Club & Spa".
  function extra(o) { return distinct(o.name).filter(function (w) { return words.indexOf(w) < 0; }).length; }
  function holds(o) { return o.polys.some(function (p) { return g.pointInPoly(here, p); }); }
  var ranked = outlines.slice().sort(function (a, b) {
    return (score(b) - score(a)) || (extra(a) - extra(b)) || ((holds(b) ? 1 : 0) - (holds(a) ? 1 : 0)) ||
      (g.distance(here, g.centroid(a.polys[0])) - g.distance(here, g.centroid(b.polys[0])));
  });
  var outline = ranked.length && score(ranked[0]) > 0 ? ranked[0] : outlines.filter(holds)[0];
  var lines = [];
  lines.push('outlines near: ' + (outlines.map(function (o) { return o.name + ' ' + o.id + ' (' + Math.round(g.distance(here, g.centroid(o.polys[0]))) + ' m)'; }).join(' | ') || 'none'));
  if (!outline) { lines.push('RESULT: course outline not found in OpenStreetMap, so it would not appear in the app\'s list'); return lines; }
  lines.push('outline used: ' + outline.name + ' ' + outline.id);

  var holeWays = Object.values(ways).filter(function (w) { return w.tags && w.tags.golf === 'hole'; });
  var holes = holeWays.filter(function (w) { return anyInside(geom(w), outline.polys); });
  var mode = 'inside outline';
  if (!holes.length) {
    // The app's wide search: holes within 1.2 km that are not inside another outline.
    var others = outlines.filter(function (o) { return o !== outline; });
    var center = g.centroid(outline.polys[0]);
    holes = holeWays.filter(function (w) {
      var pts = geom(w);
      return pts.some(function (p) { return g.distance(center, p) < 1200; }) &&
             !others.some(function (o) { return anyInside(pts, o.polys); });
    });
    mode = 'wide search';
  }
  var holeGeoms = holes.map(geom);
  function nearHoles(pts) {
    return pts.some(function (p) { return holeGeoms.some(function (hg) { return hg.some(function (q) { return g.distance(p, q) < 150; }); }); });
  }
  var json = { elements: [] };
  holes.forEach(function (w) { json.elements.push({ type: 'way', id: w.id, tags: w.tags, geometry: geom(w) }); });
  Object.values(ways).forEach(function (w) {
    if (w.tags && w.tags.golf === 'green' && nearHoles(geom(w))) json.elements.push({ type: 'way', id: w.id, tags: w.tags, geometry: geom(w) });
  });
  Object.values(nodes).forEach(function (n) {
    if (n.tags && n.tags.golf === 'pin' && nearHoles([n])) json.elements.push({ type: 'node', id: n.id, tags: n.tags, lat: n.lat, lon: n.lon });
  });
  if (holes.length > 18) {
    // Big clubs: show how hole lines are tagged, to see if they say which course they belong to.
    var seen = {};
    holes.forEach(function (w) {
      var k = Object.keys(w.tags).filter(function (t) { return t !== 'golf'; }).sort().map(function (t) { return t + '=' + w.tags[t]; }).join(' ');
      seen[k.replace(/(ref|par)=\S+/g, '$1=…')] = (seen[k.replace(/(ref|par)=\S+/g, '$1=…')] || 0) + 1;
    });
    Object.keys(seen).slice(0, 8).forEach(function (k) { lines.push('  hole tags x' + seen[k] + ': ' + k); });
  }
  var course = { id: outline.id, name: outline.name, lat: c.lat, lon: c.lon };
  var parsed = g.parseCourse(json, course);
  if (mode === 'wide search' && parsed.holes.length < 6) {
    lines.push('RESULT: no holes mapped (' + holes.length + ' hole lines nearby); the app offers Nearest green only');
    return lines;
  }
  lines.push(holes.length + ' hole lines (' + mode + '), ' + parsed.greens.length + ' greens, ' +
             parsed.greens.filter(function (x) { return x.pin; }).length + ' pins');
  var names = parsed.loopNames || parsed.loops.map(function (l, i) { return 'Course ' + String.fromCharCode(65 + i); });
  lines.push('PICKER: ' + (parsed.loops.length > 1 ? 'yes, ' + parsed.loops.length + ' courses: ' + names.join(', ') : 'no (one course)'));
  parsed.loops.forEach(function (loop, li) {
    var par = 0, yd = 0, bad = [];
    var cells = loop.map(function (h) {
      var y = g.convert(g.greenDistances(h.tee, h.green).center, 'yd');
      par += h.par; yd += y;
      if (!h.par) bad.push(h.ref + ' no par');
      if (!h.green.poly) bad.push(h.ref + ' no green outline');
      return h.ref + ':p' + (h.par || '?') + ':' + y;
    });
    var refs = loop.map(function (h) { return h.ref; });
    var dup = refs.filter(function (r, i) { return refs.indexOf(r) !== i; });
    if (dup.length) bad.push('repeated hole numbers ' + dup.join(','));
    lines.push('LOOP ' + (parsed.loops.length > 1 ? names[li] : '') + ': ' + loop.length + ' holes, par ' + par + ', ' + yd + ' yd (tee to green centre)');
    lines.push('  ' + cells.join(' '));
    if (bad.length) lines.push('  ISSUES: ' + bad.join('; '));
  });
  return lines;
}

async function findByName(c) {
  var names = [c.name].concat(c.alt || []);
  for (var i = 0; i < names.length; i++) {
    var hit = await geocode(names[i], c.place);
    if (hit) return hit;
  }
  return null;
}

async function geocode(name, place) {
  var c = { name: name, place: place };
  var q = c.name.replace(/\s*\(.*\)\s*/g, ' ').trim() + (c.place ? ', ' + c.place : '');
  try {
    var r = await fetch('https://nominatim.openstreetmap.org/search?format=jsonv2&limit=5&q=' + encodeURIComponent(q), { headers: UA });
    var j = await r.json();
    var golf = j.filter(function (x) { return x.type === 'golf_course' || x.category === 'leisure'; })[0] || j[0];
    return golf ? { lat: parseFloat(golf.lat), lon: parseFloat(golf.lon), label: golf.display_name.split(',')[0] } : null;
  } catch (e) { return null; }
}

(async function () {
  var list = queue.courses || queue;
  console.log('Course check ' + (queue.date || '') + ': ' + list.length + ' courses');
  for (var c of list) {
    console.log('\n== ' + c.name + (c.place ? ' (' + c.place + ')' : '') + ' ' + c.lat + ',' + c.lon);
    try {
      var out = await checkOne(c);
      // Point may be off the course: ask the OSM geocoder for a golf course with this name and retry there.
      if (out.some(function (l) { return /^RESULT: course outline not found/.test(l); })) {
        var hit = await findByName(c);
        if (hit) {
          out.push('retry at geocoded point ' + hit.lat.toFixed(4) + ',' + hit.lon.toFixed(4) + ' (' + hit.label + ')');
          out = out.concat(await checkOne({ name: c.name, lat: hit.lat, lon: hit.lon }));
        } else out.push('geocoder found no golf course named "' + c.name + '"');
      }
      out.forEach(function (l) { console.log(l); });
    }
    catch (e) { console.log('FAILED: ' + e.message); }
    await new Promise(function (res) { setTimeout(res, 1500); });
  }
})();
