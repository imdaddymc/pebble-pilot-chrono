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
    holes = 'way["golf"="hole"](around:1200,' + course.lat + ',' + course.lon + ')->.h;';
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

  var byRef = {};
  holeWays.forEach(function (h) {
    var n = parseInt(h.tags.ref, 10);
    if (!(n >= 1 && n <= 36)) { return; }
    var first = h.line[0], last = h.line[h.line.length - 1];
    var gFirst = nearestGreen(first, 80), gLast = nearestGreen(last, 80);
    // Mappers usually draw tee -> green, but not always.
    var dFirst = gFirst ? distance(first, gFirst.center) : 1e9;
    var dLast = gLast ? distance(last, gLast.center) : 1e9;
    if (dFirst < dLast) { var tmp = first; first = last; last = tmp; gLast = gFirst; }
    var green = gLast || { center: last, pin: null, poly: null };
    var hole = {
      ref: n,
      par: parseInt(h.tags.par, 10) || 0,
      tee: first,
      green: green,
      length: distance(first, green.center)
    };
    // Some complexes reuse refs across loops: keep the one nearest the course middle.
    var prev = byRef[n];
    if (!prev || distance(course, hole.green.center) < distance(course, prev.green.center)) {
      byRef[n] = hole;
    }
  });

  var holes = Object.keys(byRef).map(function (k) { return byRef[k]; });
  holes.sort(function (a, b) { return a.ref - b.ref; });
  return { holes: holes, greens: greens };
}

// Compact copy for localStorage and for the active round.
function slimGreen(g) {
  function r(p) { return p ? { lat: +p.lat.toFixed(6), lon: +p.lon.toFixed(6) } : null; }
  return { center: r(g.center), pin: r(g.pin), poly: g.poly ? g.poly.map(r) : null };
}

function slimCourse(course, parsed) {
  return {
    id: course.id, name: course.name, lat: course.lat, lon: course.lon,
    holes: parsed.holes.map(function (h) {
      return { ref: h.ref, par: h.par, tee: h.tee, green: slimGreen(h.green) };
    }),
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
  slimCourse: slimCourse,
  nearestGreenOf: nearestGreenOf,
  convert: convert
};
