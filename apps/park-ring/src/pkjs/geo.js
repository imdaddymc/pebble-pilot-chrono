// Distances and directions. Checked by tools/test_phone.js.
var DECL = require('./declination');
var RAD = Math.PI / 180;

function distance(a, b) {   // metres
  var p = (b.lat - a.lat) * RAD / 2, l = (b.lon - a.lon) * RAD / 2;
  var h = Math.sin(p) * Math.sin(p) + Math.cos(a.lat * RAD) * Math.cos(b.lat * RAD) * Math.sin(l) * Math.sin(l);
  return 2 * 6371000 * Math.asin(Math.min(1, Math.sqrt(h)));
}

function bearing(a, b) {   // degrees clockwise from true north
  var l = (b.lon - a.lon) * RAD;
  var y = Math.sin(l) * Math.cos(b.lat * RAD);
  var x = Math.cos(a.lat * RAD) * Math.sin(b.lat * RAD) - Math.sin(a.lat * RAD) * Math.cos(b.lat * RAD) * Math.cos(l);
  return (Math.atan2(y, x) / RAD + 360) % 360;
}

// Degrees that compass north sits east of true north.
function declination(at) {
  var y = (Math.max(-80, Math.min(79.999, at.lat)) + 80) / 10, x = (((at.lon + 180) % 360 + 360) % 360) / 10;
  var r = Math.floor(y), c = Math.floor(x), fy = y - r, fx = x - c;
  var base = DECL[r][c % 36];
  function near(v) { return base + ((v - base + 540) % 360 - 180); }   // no jump across +-180
  var low = base * (1 - fx) + near(DECL[r][(c + 1) % 36]) * fx;
  var high = near(DECL[r + 1][c % 36]) * (1 - fx) + near(DECL[r + 1][(c + 1) % 36]) * fx;
  return low * (1 - fy) + high * fy;
}

// The way to walk by the watch's own compass, which knows only magnetic north.
function compassBearing(a, b) {
  return Math.round(bearing(a, b) - declination(a) + 720) % 360;
}

module.exports = { distance: distance, bearing: bearing, declination: declination, compassBearing: compassBearing };
