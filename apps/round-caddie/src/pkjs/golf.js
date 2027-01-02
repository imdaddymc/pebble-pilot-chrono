// Pure course and distance logic. No Pebble APIs here, so it can be tested in Node.

var EARTH_R = 6371000;
var M_TO_YD = 1.0936133;

function toRad(d) { return d * Math.PI / 180; }

// Great-circle distance in metres between {lat, lon} points.
function distance(a, b) {
  var dLat = toRad(b.lat - a.lat);
  var dLon = toRad(b.lon - a.lon);
  var s = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
          Math.cos(toRad(a.lat)) * Math.cos(toRad(b.lat)) *
          Math.sin(dLon / 2) * Math.sin(dLon / 2);
  return 2 * EARTH_R * Math.asin(Math.min(1, Math.sqrt(s)));
}

// Flat x/y metres around an origin. Good to well under 1% over a golf hole.
function project(origin, p) {
  return {
    x: toRad(p.lon - origin.lon) * EARTH_R * Math.cos(toRad(origin.lat)),
    y: toRad(p.lat - origin.lat) * EARTH_R
  };
}

function centroid(poly) {
  // Area-weighted centroid of a closed ring, in lat/lon.
  if (poly.length < 3) { return poly[0]; }
  var o = poly[0], a = 0, cx = 0, cy = 0;
  for (var i = 0; i < poly.length; i++) {
    var p = project(o, poly[i]), q = project(o, poly[(i + 1) % poly.length]);
    var f = p.x * q.y - q.x * p.y;
    a += f; cx += (p.x + q.x) * f; cy += (p.y + q.y) * f;
  }
  if (Math.abs(a) < 1e-6) {
    var lat = 0, lon = 0;
    poly.forEach(function (pt) { lat += pt.lat; lon += pt.lon; });
    return { lat: lat / poly.length, lon: lon / poly.length };
  }
  a *= 0.5; cx /= (6 * a); cy /= (6 * a);
  return {
    lat: o.lat + (cy / EARTH_R) * 180 / Math.PI,
    lon: o.lon + (cx / (EARTH_R * Math.cos(toRad(o.lat)))) * 180 / Math.PI
  };
}

function pointInPoly(pt, poly) {
  var o = poly[0], P = project(o, pt), inside = false;
  for (var i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    var a = project(o, poly[i]), b = project(o, poly[j]);
    if (((a.y > P.y) !== (b.y > P.y)) &&
        (P.x < (b.x - a.x) * (P.y - a.y) / (b.y - a.y) + a.x)) { inside = !inside; }
  }
  return inside;
}

// Front, centre and back of the green, in metres, along the line from the
// player to the target point. Front/back fall back to null without a polygon.
function greenDistances(player, green) {
  var center = green.pin || green.center;
  var d = distance(player, center);
  var out = { front: null, center: d, back: null };
  if (!green.poly || green.poly.length < 3 || d < 1) { return out; }
  var c = project(player, center);
  var len = Math.sqrt(c.x * c.x + c.y * c.y);
  var ux = c.x / len, uy = c.y / len;
  var ts = [];
  for (var i = 0; i < green.poly.length; i++) {
    var a = project(player, green.poly[i]);
    var b = project(player, green.poly[(i + 1) % green.poly.length]);
    // Solve player + t*u = a + s*(b-a) for t, with s in [0,1].
    var ex = b.x - a.x, ey = b.y - a.y;
    var den = ux * (-ey) - uy * (-ex);
    if (Math.abs(den) < 1e-9) { continue; }
    var t = (a.x * (-ey) - a.y * (-ex)) / den;
    var s = (ux * a.y - uy * a.x) / den;
    if (s >= 0 && s <= 1) { ts.push(t); }
  }
  if (ts.length < 2) { return out; }
  var lo = Math.min.apply(null, ts), hi = Math.max.apply(null, ts);
  if (hi <= 0) { return out; }
  out.front = Math.max(0, lo);
  out.back = hi;
  return out;
}

// ---- Overpass (OpenStreetMap) queries ----

function coursesQuery(lat, lon, radius) {
  return '[out:json][timeout:25];(' +
    'way["leisure"="golf_course"](around:' + radius + ',' + lat + ',' + lon + ');' +
    'relation["leisure"="golf_course"](around:' + radius + ',' + lat + ',' + lon + ');' +
    ');out center tags;';
}

function parseCourses(json, here) {
  var list = (json.elements || []).map(function (e) {
    var c = e.center || { lat: e.lat, lon: e.lon };
    var t = e.tags || {};
    return {
      id: e.type + '/' + e.id,
      name: t.name || t['name:en'] || 'Golf course',
      lat: c.lat, lon: c.lon,
      dist: distance(here, c)
    };
  });
  list.sort(function (a, b) { return a.dist - b.dist; });
  return list.slice(0, 12);
}

function courseFeaturesQuery(course, loose) {
  // Holes come from inside the course outline only, because neighbouring courses
  // reuse the same hole numbers. Greens and pins are anything close to those holes.
  // "loose" is the fallback for a sloppy outline: holes within 1.2 km of the middle.
  var holes;
  if (loose) {
    // Leave out holes that sit inside another course's outline (a neighbour's holes).
    var around = '(around:1200,' + course.lat + ',' + course.lon + ')';
    holes = 'way["golf"="hole"]' + around + '->.all;' +
      '(way["leisure"="golf_course"]' + around + ';rel["leisure"="golf_course"]' + around + ';)->.oc;' +
      '.oc map_to_area->.oa;way["golf"="hole"](area.oa)->.taken;(.all; - .taken;)->.h;';
  } else {
    var parts = course.id.split('/');
    var sel = (parts[0] === 'relation' ? 'rel' : 'way') + '(' + parts[1] + ')';
    holes = sel + '->.c;.c map_to_area->.a;way["golf"="hole"](area.a)->.h;';
  }
  return '[out:json][timeout:30];' + holes +
    '(way["golf"="green"](around.h:150);node["golf"="pin"](around.h:150);)->.g;' +
    '(.h;.g;);out geom;';
}

function geomOf(e) {
  return (e.geometry || []).map(function (g) { return { lat: g.lat, lon: g.lon }; });
}

// Turn raw OSM features into an ordered hole list:
// [{ref, par, tee:{lat,lon}, green:{center, pin, poly}}]
// plus the list of all greens, for "nearest green" mode.
function parseCourse(json, course) {
  var els = json.elements || [];
  var greens = [], pins = [], holeWays = [];
  els.forEach(function (e) {
    var t = e.tags || {};
    if (t.golf === 'green' && e.type === 'way') {
      var poly = geomOf(e);
      if (poly.length > 2 && poly[0].lat === poly[poly.length - 1].lat &&
          poly[0].lon === poly[poly.length - 1].lon) { poly.pop(); }
      if (poly.length > 2) { greens.push({ poly: poly, center: centroid(poly), pin: null, ref: t.ref }); }
    } else if (t.golf === 'pin' && e.type === 'node') {
      pins.push({ lat: e.lat, lon: e.lon });
    } else if (t.golf === 'hole' && e.type === 'way') {
      var line = geomOf(e);
      if (line.length >= 2) { holeWays.push({ tags: t, line: line }); }
    }
  });

  pins.forEach(function (p) {
    for (var i = 0; i < greens.length; i++) {
      if (pointInPoly(p, greens[i].poly)) { greens[i].pin = p; break; }
    }
  });

  function nearestGreen(pt, maxM) {
    var best = null, bd = maxM;
    greens.forEach(function (g) {
      var d = pointInPoly(pt, g.poly) ? 0 : distance(pt, g.center);
      if (d < bd) { bd = d; best = g; }
    });
    return best;
  }

  var all = [];
  holeWays.forEach(function (h) {
    var n = holeNumber(h.tags);
    if (!(n >= 1 && n <= 36)) { return; }
    var line = h.line.slice();
    var first = line[0], last = line[line.length - 1];
    var gFirst = nearestGreen(first, 80), gLast = nearestGreen(last, 80);
    // Mappers usually draw tee -> green, but not always.
    var dFirst = gFirst ? distance(first, gFirst.center) : 1e9;
    var dLast = gLast ? distance(last, gLast.center) : 1e9;
    if (dFirst < dLast) { line.reverse(); first = line[0]; gLast = gFirst; }
    var green = gLast || { center: line[line.length - 1], pin: null, poly: null };
    var len = lineLength(line);
    all.push({ ref: n, par: fitPar(sanePar(h.tags.par), len), tee: first, green: green,
               length: len, course: courseKey(h.tags) });
  });

  // Holes that say which course they belong to (golf:course:name, or a name such as
  // "Stadium 1") are grouped by it; the rest are chained by position.
  var groups = {}, order = [];
  all.forEach(function (h) {
    var k = h.course || '';
    if (!groups[k]) { groups[k] = []; order.push(k); }
    groups[k].push(h);
  });
  var loops = [], keys = [];
  order.forEach(function (k) {
    splitLoops(groups[k]).forEach(function (l) { loops.push(l); keys.push(k); });
  });
  // Longest first; drop scraps of a single stray hole when real loops exist.
  var idx = loops.map(function (l, i) { return i; }).sort(function (a, b) { return loops[b].length - loops[a].length; });
  idx = idx.filter(function (i) { return loops[i].length > 1 || loops[idx[0]].length === 1; });
  loops = idx.map(function (i) { return loops[i]; });
  keys = idx.map(function (i) { return keys[i]; });
  return { holes: loops[0] || [], loops: loops, loopNames: namesFor(loops, keys), greens: greens };
}

// The hole number: "7", "Black - 7", "Stadium 7", "B7" all give 7.
// A typo in the map (par=18, par=44) would show on the watch as-is; anything outside
// par 3-6 is treated as unknown so the watch shows "par ?" instead.
function sanePar(v) { var p = parseInt(v, 10); return p >= 3 && p <= 6 ? p : 0; }

// A par tag that the hole's own length flatly contradicts is a mapping slip (Lakeview 17 is
// a 99 yd "par 5", Deerfield 7 a 420 yd "par 3"). Only clear cases change; lengths are metres
// along the mapped line, which is never shorter than the hole as played from that tee.
function fitPar(par, len) {
  if (par === 3 && len > 302) { return 4; }              // over 330 yd
  if (par === 4 && len < 174) { return 3; }              // under 190 yd
  if (par >= 5 && len < 274) { return len < 229 ? 3 : 4; } // under 300 yd
  return par;
}

function holeNumber(t) {
  var n = parseInt(t.ref, 10);
  if (n >= 1) { return n; }
  var m = /(\d+)\s*$/.exec(t.ref || '') || /(\d+)\s*$/.exec(t.name || '');
  return m ? parseInt(m[1], 10) : NaN;
}

// Which course of a club a hole belongs to, when the map says so.
function courseKey(t) {
  var k = t['golf:course:name'] || t['golf:course'] || '';
  if (!k) {
    // Only text that ends in the hole number ("Stadium 1", "Black - 7") names a course;
    // a hole's own name ("Outward Bound") does not.
    var src = /\D\s*\d+\s*$/.test(t.ref || '') ? t.ref :
              (/\D\s*\d+\s*$/.test(t.name || '') ? t.name : '');
    k = src.replace(/\d+\s*$/, '').replace(/\bhole\b/i, '').replace(/[\s\-#:,.]+$/, '').trim();
  }
  k = k.replace(/\s+course$/i, '').trim();
  return /^[A-Za-z]/.test(k) && k.length <= 24 ? k : '';
}

function namesFor(loops, keys) {
  if (loops.length < 2) { return undefined; }
  var counts = {};
  keys.forEach(function (k) { counts[k] = (counts[k] || 0) + 1; });
  var named = keys.every(function (k) { return k && counts[k] === 1; });
  if (named) { return keys.slice(); }
  // Mixed or unnamed: map names where they are unique, compass names for the rest.
  var compass = loopNames(loops);
  var used = {};
  var names = loops.map(function (l, i) {
    var k = keys[i];
    var n = (k && counts[k] === 1) ? k : compass[i];
    return n;
  });
  names.forEach(function (n) { used[n] = (used[n] || 0) + 1; });
  return names.map(function (n, i) { return used[n] > 1 ? 'Course ' + String.fromCharCode(65 + i) : n; });
}

// Map data has no names for the courses inside one club, so name each by where it
// lies: "North", "South", "East" or "West" of the club's middle (Angus Glen North and
// South, Cardinal East and West). Falls back to letters when that doesn't tell them apart.
function loopNames(loops) {
  if (loops.length < 2) { return undefined; }
  function mid(loop) {
    var lat = 0, lon = 0, n = 0;
    loop.forEach(function (h) {
      [h.tee, h.green.center].forEach(function (p) { lat += p.lat; lon += p.lon; n++; });
    });
    return { lat: lat / n, lon: lon / n };
  }
  var mids = loops.map(mid);
  var all = { lat: 0, lon: 0 };
  mids.forEach(function (m) { all.lat += m.lat / mids.length; all.lon += m.lon / mids.length; });
  var names = mids.map(function (m) {
    var dy = (m.lat - all.lat) * 111195;
    var dx = (m.lon - all.lon) * 111195 * Math.cos(toRad(all.lat));
    if (Math.abs(dx) < 60 && Math.abs(dy) < 60) { return null; }
    if (Math.abs(dy) >= Math.abs(dx)) { return dy > 0 ? 'North' : 'South'; }
    return dx > 0 ? 'East' : 'West';
  });
  var unique = names.every(function (n, i) { return n && names.indexOf(n) === i; });
  return loops.map(function (l, i) {
    return unique ? names[i] : 'Course ' + String.fromCharCode(65 + i);
  });
}

function lineLength(line) {
  var m = 0;
  for (var i = 1; i < line.length; i++) { m += distance(line[i - 1], line[i]); }
  return m;
}

// One outline can hold several courses that reuse hole numbers (an 18 with a 9,
// or North and South 18s). Chain them into separate loops by walking from each
// green to the nearest unused tee of the next hole number.
function splitLoops(holes) {
  var byRef = {};
  holes.forEach(function (h) { (byRef[h.ref] = byRef[h.ref] || []).push(h); });
  var refs = Object.keys(byRef).map(Number).sort(function (a, b) { return a - b; });
  if (!refs.length) { return []; }
  var chains = [];
  refs.forEach(function (r) {
    var cands = byRef[r].slice();
    var pairs = [];
    chains.forEach(function (c, ci) {
      cands.forEach(function (h, hi) {
        var lastHole = c[c.length - 1];
        pairs.push({ ci: ci, hi: hi, d: distance(lastHole.green.pin || lastHole.green.center, h.tee) });
      });
    });
    pairs.sort(function (a, b) { return a.d - b.d; });
    var usedC = {}, usedH = {};
    pairs.forEach(function (p) {
      if (usedC[p.ci] || usedH[p.hi] || p.d > 1500) { return; }
      usedC[p.ci] = usedH[p.hi] = true;
      chains[p.ci].push(cands[p.hi]);
    });
    cands.forEach(function (h, hi) { if (!usedH[hi]) { chains.push([h]); } });
  });
  // A course whose middle holes are unmapped (Harbor Shores maps 1-9 and 15-18) can leave
  // a gap too long to chain across. A chain that picks up the numbering after a gap where
  // exactly one other chain ends is the same course, not a second one.
  function follows(a, b) {
    return b[0].ref > a[a.length - 1].ref + 1 && b[b.length - 1].ref <= 18 && a.length + b.length <= 18;
  }
  for (var bi = 0; bi < chains.length; bi++) {
    var before = chains.filter(function (a, ai) { return ai !== bi && follows(a, chains[bi]); });
    if (before.length !== 1) { continue; }
    var a = before[0], ai = chains.indexOf(a);
    var after = chains.filter(function (b, j) { return j !== ai && follows(a, b); });
    if (after.length !== 1) { continue; }
    chains[ai] = a.concat(chains[bi]);
    chains.splice(bi, 1);
    bi = -1;
  }
  // Longest loop first; drop scraps of a single stray hole when real loops exist.
  chains.sort(function (a, b) { return b.length - a.length; });
  return chains.filter(function (c) { return c.length > 1 || chains[0].length === 1; });
}

// The loop to play: the one with the tee nearest to where the player stands.
function pickLoop(loops, here) {
  if (!loops || loops.length < 2 || !here) { return 0; }
  var best = 0, bd = 1e12;
  loops.forEach(function (loop, li) {
    loop.forEach(function (h) {
      var d = distance(here, h.tee);
      if (d < bd) { bd = d; best = li; }
    });
  });
  return best;
}

// Compact copy for localStorage and for the active round.
function slimGreen(g) {
  function r(p) { return p ? { lat: +p.lat.toFixed(6), lon: +p.lon.toFixed(6) } : null; }
  return { center: r(g.center), pin: r(g.pin), poly: g.poly ? g.poly.map(r) : null };
}

function slimCourse(course, parsed) {
  function slimHoles(list) {
    return list.map(function (h) {
      return { ref: h.ref, par: h.par, tee: h.tee, green: slimGreen(h.green) };
    });
  }
  var loops = (parsed.loops || [parsed.holes]).map(slimHoles);
  return {
    id: course.id, name: course.name, lat: course.lat, lon: course.lon,
    holes: loops[0] || [],
    loops: loops.length > 1 ? loops : undefined,
    loopNames: loops.length > 1 && parsed.loopNames ? parsed.loopNames : undefined,
    greens: parsed.greens.map(slimGreen)
  };
}

function nearestGreenOf(greens, here) {
  var best = null, bd = 1e12;
  greens.forEach(function (g) {
    var d = distance(here, g.pin || g.center);
    if (d < bd) { bd = d; best = g; }
  });
  return best;
}

function convert(m, units) {
  if (m === null || m === undefined) { return -1; }
  return Math.round(units === 'm' ? m : m * M_TO_YD);
}

module.exports = {
  distance: distance,
  centroid: centroid,
  pointInPoly: pointInPoly,
  greenDistances: greenDistances,
  coursesQuery: coursesQuery,
  parseCourses: parseCourses,
  courseFeaturesQuery: courseFeaturesQuery,
  parseCourse: parseCourse,
  pickLoop: pickLoop,
  slimCourse: slimCourse,
  nearestGreenOf: nearestGreenOf,
  convert: convert
};
