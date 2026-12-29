// Phone side of Round Caddie: GPS, course lookup from OpenStreetMap, round state.
// The watch is a display plus buttons; the round lives here in localStorage.

var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var golf = require('./golf');
var clay = new Clay(clayConfig);

var CMD = { HELLO: 0, FIND: 1, SELECT: 2, HOLE: 3, MARK: 4, ADD: 5, UNDO: 6, SCORECARD: 7, END: 8, LOOP: 9, SET: 10 };
var TYPE = { STATUS: 1, ITEM: 2, HOLE: 3, CARD: 4, LOOP: 5 };
var ROUND_TTL_MS = 14 * 3600 * 1000;
// Public OpenStreetMap query servers. Any one can be slow or refuse a client, so try
// them in turn and start with whichever answered last time.
var OVERPASS = ['https://overpass-api.de/api/interpreter',
                'https://overpass.private.coffee/api/interpreter',
                'https://maps.mail.ru/osm/tools/overpass/api/interpreter'];

var here = null;          // latest fix {lat, lon, acc}
var gpsWatch = null;
var listing = [];         // what the watch's course menu shows, in order
var coursesFoundAt = null;
var round = load('round');
var lastSent = '';

// ---------- storage and settings ----------

function load(k) {
  try { return JSON.parse(localStorage.getItem(k)); } catch (e) { return null; }
}
function save(k, v) {
  try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) { console.log('save failed ' + k); }
}
function settings() {
  var s = load('clay-settings') || {};
  return { units: s.Units === 'm' ? 'm' : 'yd', auto: s.AutoAdvance !== false };
}

// ---------- AppMessage queue (one in flight at a time) ----------

var queue = [], busy = false;
function send(msg) { queue.push(msg); pump(); }
function pump() {
  if (busy || !queue.length) { return; }
  busy = true;
  var msg = queue.shift(), tries = 0;
  (function attempt() {
    Pebble.sendAppMessage(msg, function () { busy = false; pump(); }, function () {
      if (++tries < 3) { setTimeout(attempt, 300); } else { busy = false; pump(); }
    });
  })();
}
function status(text) { send({ Type: TYPE.STATUS, Text: text }); }

// ---------- networking ----------

function overpass(query, done, onSlow) {
  var first = load('overpassServer') || 0;
  (function attempt(n) {
    if (n >= OVERPASS.length) { return done(null); }
    var which = (first + n) % OVERPASS.length;
    var finished = false;
    var xhr = new XMLHttpRequest();
    function fail() {
      if (finished) { return; }
      finished = true;
      clearTimeout(slow);
      console.log('overpass server ' + which + ' failed (' + xhr.status + ')');
      attempt(n + 1);
    }
    // Public map servers can take 20-40 s for a course, so be patient before moving on.
    var slow = setTimeout(function () { if (onSlow) { onSlow(); } }, 12000);
    var timer = setTimeout(function () { fail(); try { xhr.abort(); } catch (e) {} }, 50000);
    xhr.open('POST', OVERPASS[which], true);
    xhr.setRequestHeader('Content-Type', 'application/x-www-form-urlencoded');
    xhr.onload = function () {
      if (finished) { return; }
      if (xhr.status !== 200) { clearTimeout(timer); return fail(); }
      var json;
      try { json = JSON.parse(xhr.responseText); } catch (e) { clearTimeout(timer); return fail(); }
      finished = true;
      clearTimeout(timer);
      clearTimeout(slow);
      save('overpassServer', which);
      done(json);
    };
    xhr.onerror = function () { clearTimeout(timer); fail(); };
    xhr.send('data=' + encodeURIComponent(query));
  })(0);
}

// ---------- GPS ----------

function startGps() {
  if (gpsWatch !== null) { return; }
  gpsWatch = navigator.geolocation.watchPosition(onFix, function (err) {
    console.log('GPS error ' + err.code + ' ' + err.message);
    if (!here) {
      status(err.code === 1 ? 'Allow location for the Pebble app on your phone'
                            : 'Waiting for GPS...');
    }
  }, { enableHighAccuracy: true, maximumAge: 2000, timeout: 20000 });
}

function onFix(pos) {
  here = { lat: pos.coords.latitude, lon: pos.coords.longitude,
           acc: Math.round(pos.coords.accuracy || 0) };
  if (!coursesFoundAt) { findCourses(); }
  if (round && round.active) {
    autoAdvance();
    pushHole(false);
  }
}

// ---------- course list ----------

function roundIsFresh() {
  return round && round.active && (Date.now() - round.touched) < ROUND_TTL_MS;
}

function sendListing() {
  listing.forEach(function (it, i) {
    send({ Type: TYPE.ITEM, Index: i, Count: listing.length, Text: it.title.substring(0, 40), Sub: it.sub.substring(0, 31) });
  });
}

function baseListing() {
  var l = [];
  if (roundIsFresh()) {
    l.push({ resume: true, title: 'Resume round',
             sub: (round.course.name + '  \u00b7  ' +
                   (round.course.holes.length ? 'hole ' + currentHole().ref : 'nearest green')).substring(0, 31) });
  }
  return l;
}

function findCourses() {
  if (!here) { status('Waiting for GPS...'); startGps(); return; }
  coursesFoundAt = here;
  status('Finding golf courses...');
  overpass(golf.coursesQuery(here.lat, here.lon, 15000), function (json) {
    if (!json) { coursesFoundAt = null; status('No signal. Course lookup failed.'); return; }
    var list = golf.parseCourses(json, here);
    listing = baseListing();
    list.forEach(function (c) {
      var km = c.dist / 1000;
      var s = settings();
      var sub = s.units === 'm' ? (km < 10 ? km.toFixed(1) : Math.round(km)) + ' km away'
                                : (km / 1.609 < 10 ? (km / 1.609).toFixed(1) : Math.round(km / 1.609)) + ' mi away';
      listing.push({ course: c, title: c.name, sub: sub });
    });
    listing.push({ greensOnly: true, title: 'Nearest green', sub: 'Any course' });
    sendListing();
  });
}

// ---------- round ----------

var pendingCourse = null;   // a club with several courses, waiting for the player to pick one
var pendingOrder = [];

// A club whose outline holds several courses (Angus Glen North/South, an 18 plus a 9)
// asks the player which one to play. The one with the nearest tee is listed first.
function startCourse(course) {
  if (course.loops && course.loops.length > 1) {
    pendingCourse = course;
    var first = golf.pickLoop(course.loops, here);
    pendingOrder = [first].concat(course.loops.map(function (l, i) { return i; })
                                  .filter(function (i) { return i !== first; }));
    pendingOrder.forEach(function (li, i) {
      var loop = course.loops[li];
      var par = loop.reduce(function (a, h) { return a + (h.par || 0); }, 0);
      var name = (course.loopNames && course.loopNames[li]) || ('Course ' + String.fromCharCode(65 + li));
      var sub = loop.length + ' holes' + (par ? ' \u00b7 par ' + par : '') +
                (i === 0 && here ? ' \u00b7 nearest' : '');
      var title = course.loopNames ? name + ' course' : name;
      send({ Type: TYPE.LOOP, Index: i, Count: pendingOrder.length, Text: title.substring(0, 40),
             Sub: sub.substring(0, 31) });
    });
    return;
  }
  newRound(course);
  pushHole(true);
}

function chooseLoop(i) {
  var course = pendingCourse, li = pendingOrder[i];
  if (!course || li === undefined) { return; }
  pendingCourse = null;
  var name = (course.loopNames && course.loopNames[li]) || ('Course ' + String.fromCharCode(65 + li));
  newRound({ id: course.id, name: course.name + ' ' + name, lat: course.lat, lon: course.lon,
             holes: course.loops[li], greens: course.greens });
  pushHole(true);
}

function newRound(course) {
  if (course.loops) {
    course = { id: course.id, name: course.name, lat: course.lat, lon: course.lon,
               holes: course.loops[0], greens: course.greens };
  }
  round = {
    active: true, touched: Date.now(), course: course,
    hole: 0, scores: course.holes.map(function () { return { strokes: 0, marks: [] }; })
  };
  if (!course.holes.length) { round.scores = [{ strokes: 0, marks: [] }]; }
  save('round', round);
}

function currentHole() {
  return round.course.holes[round.hole] || null;
}

function stillLoading() { status('Still loading. Map servers can be slow, this is a one-time wait per course.'); }

function selectCourse(idx) {
  var it = listing[idx];
  if (!it) { return; }
  if (it.resume) { round.touched = Date.now(); save('round', round); pushHole(true); return; }
  if (it.greensOnly) { return loadGreensNearHere(); }
  var cached = load('course:' + it.course.id);
  if (cached) { startCourse(cached); return; }
  status('Loading ' + it.course.name + '...');
  function loaded(json, loose) {
    if (!json) { status('Could not load the course. Try again.'); return; }
    var parsed = golf.parseCourse(json, it.course);
    if (!parsed.holes.length && !loose) {
      // Outline missing or drawn too small: look around the middle instead.
      return overpass(golf.courseFeaturesQuery(it.course, true), function (j) { loaded(j, true); }, stillLoading);
    }
    // A wide search can pick up a few stray holes; fewer than 6 in a row isn't a course.
    if (!parsed.holes.length || (loose && parsed.holes.length < 6)) {
      status('No holes mapped for this course yet. Try Nearest green.');
      return;
    }
    var slim = golf.slimCourse(it.course, parsed);
    save('course:' + slim.id, slim);
    startCourse(slim);
  }
  overpass(golf.courseFeaturesQuery(it.course, false), function (j) { loaded(j, false); }, stillLoading);
}

function loadGreensNearHere() {
  if (!here) { status('Waiting for GPS...'); return; }
  status('Finding greens...');
  var c = { id: 'near/0', name: 'Nearest green', lat: here.lat, lon: here.lon };
  var q = '[out:json][timeout:25];(way["golf"="green"](around:1500,' + here.lat + ',' + here.lon +
          ');node["golf"="pin"](around:1500,' + here.lat + ',' + here.lon + '););out geom;';
  overpass(q, function (json) {
    if (!json) { status('Could not load greens. Try again.'); return; }
    var parsed = golf.parseCourse(json, c);
    if (!parsed.greens.length) { status('No greens mapped near you.'); return; }
    parsed.holes = [];
    parsed.loops = [];
    newRound(golf.slimCourse(c, parsed));
    pushHole(true);
  });
}

function score() { return round.scores[round.hole]; }

function targetGreen() {
  var h = currentHole();
  if (h) { return h.green; }
  return here ? golf.nearestGreenOf(round.course.greens, here) : null;
}

// marks holds one entry per stroke: a GPS spot, null (stroke without GPS) or {putt: true}.
function gpsMarks(s) { return s.marks.filter(function (m) { return m && m.lat !== undefined; }); }

// Rounds saved before putts were counted have no putts field.
function puttsOf(sc) { return sc.putts || 0; }

// Set a hole's strokes and putts from the scorecard editor, keeping its GPS spots where it can.
function setScore(i, strokes, putts) {
  var sc = round.scores[i];
  if (!sc) { return; }
  strokes = Math.max(0, Math.min(15, strokes));
  putts = Math.max(0, Math.min(strokes, putts));
  var others = sc.marks.filter(function (m) { return !(m && m.putt); }).slice(0, strokes - putts);
  while (others.length < strokes - putts) { others.push(null); }
  for (var k = 0; k < putts; k++) { others.push({ putt: true }); }
  sc.strokes = strokes;
  sc.putts = putts;
  sc.marks = others;
}

function pushHole(force, vibe) {
  if (!round || !round.active) { return; }
  var s = settings(), h = currentHole(), sc = score(), g = targetGreen();
  var d = (here && g) ? golf.greenDistances(here, g) : { front: null, center: null, back: null };
  var marks = gpsMarks(sc);
  var shot = marks.length >= 2 ? golf.distance(marks[marks.length - 2], marks[marks.length - 1]) : null;
  var fromMark = (marks.length && here) ? golf.distance(marks[marks.length - 1], here) : null;
  var msg = {
    Type: TYPE.HOLE,
    Hole: h ? h.ref : 0,
    HoleCount: round.course.holes.length,
    Par: h ? h.par : 0,
    Front: golf.convert(d.front, s.units),
    Center: golf.convert(d.center, s.units),
    Back: golf.convert(d.back, s.units),
    Accuracy: here ? here.acc : -1,
    Strokes: sc.strokes,
    Putts: puttsOf(sc),
    Shot: golf.convert(shot, s.units),
    FromMark: golf.convert(fromMark, s.units),
    Units: s.units === 'm' ? 1 : 0,
    // Neighbouring hole numbers for the button hints (0 = none). Mapped courses can skip numbers.
    Prev: h && round.hole > 0 ? round.course.holes[round.hole - 1].ref : 0,
    Next: h && round.hole + 1 < round.course.holes.length ? round.course.holes[round.hole + 1].ref : 0,
    Text: round.course.name.substring(0, 40)
  };
  var key = JSON.stringify(msg);
  if (!force && key === lastSent) { return; }
  lastSent = key;
  if (vibe) { msg.Vibe = 1; }
  send(msg);
}

function autoAdvance() {
  if (!settings().auto || !here) { return; }
  var holes = round.course.holes, i = round.hole;
  if (i + 1 >= holes.length || score().strokes === 0) { return; }
  var nextTee = golf.distance(here, holes[i + 1].tee);
  var green = golf.distance(here, holes[i].green.pin || holes[i].green.center);
  if (nextTee < 30 && green > 60) {
    round.hole = i + 1;
    save('round', round);
    pushHole(true, true);
  }
}

function sendScorecard() {
  if (!round) { return; }
  var holes = round.course.holes;
  var parts = round.scores.map(function (sc, i) {
    return (holes[i] ? holes[i].ref + ':' + holes[i].par : '0:0') + ':' + sc.strokes + ':' + puttsOf(sc);
  });
  // Index is the position of the current hole, so the watch can put its cursor there.
  send({ Type: TYPE.CARD, Text: parts.join(',').substring(0, 500), Hole: holes.length ? currentHole().ref : 0,
         Index: round.hole });
}

// ---------- watch commands ----------

function onCommand(cmd, arg) {
  if (cmd === CMD.HELLO || cmd === CMD.FIND) {
    if (cmd === CMD.FIND) { coursesFoundAt = null; }
    listing = baseListing();
    if (listing.length) { sendListing(); }
    startGps();
    if (here) { findCourses(); } else { status('Waiting for GPS...'); }
    return;
  }
  if (cmd === CMD.SELECT) { return selectCourse(arg); }
  if (cmd === CMD.LOOP) { return chooseLoop(arg); }
  if (!round || !round.active) { return; }
  round.touched = Date.now();
  var sc = score();
  if (cmd === CMD.HOLE) {
    var n = round.scores.length;
    round.hole = Math.max(0, Math.min(n - 1, round.hole + arg));
  } else if (cmd === CMD.MARK) {
    sc.strokes++;
    sc.marks.push(here ? { lat: here.lat, lon: here.lon } : null);
  } else if (cmd === CMD.ADD) {
    // Arg 1 is a putt (hold Select); 0 is a stroke without GPS, such as a penalty.
    sc.strokes++;
    if (arg === 1) { sc.putts = puttsOf(sc) + 1; sc.marks.push({ putt: true }); } else { sc.marks.push(null); }
  } else if (cmd === CMD.UNDO) {
    if (sc.strokes > 0) {
      sc.strokes--;
      var m = sc.marks.pop();
      if (m && m.putt) { sc.putts = Math.max(0, puttsOf(sc) - 1); }
    }
  } else if (cmd === CMD.SET) {
    // Arg packs hole position, strokes and putts: index * 10000 + strokes * 100 + putts.
    setScore(Math.floor(arg / 10000), Math.floor(arg / 100) % 100, arg % 100);
    save('round', round);
    pushHole(true);
    return sendScorecard();
  } else if (cmd === CMD.SCORECARD) {
    save('round', round);
    return sendScorecard();
  } else if (cmd === CMD.END) {
    round.active = false;
    save('round', round);
    return;
  }
  save('round', round);
  pushHole(true);
}

// The watch app launching starts this script, so 'ready' doubles as the watch saying hello.
Pebble.addEventListener('ready', function () { onCommand(CMD.HELLO, 0); });

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload;
  onCommand(p.Cmd, p.Arg || 0);
});

Pebble.addEventListener('webviewclosed', function () {
  setTimeout(function () { lastSent = ''; pushHole(true); }, 500);
});
