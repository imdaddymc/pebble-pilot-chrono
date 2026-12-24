// Phone side of Gate Ring: fetches Toronto Pearson's live flight board, keeps your flights,
// and tells the watch what changed. The watch only draws and takes buttons.

var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var F = require('./flights');
var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

var BASE = 'https://www.torontopearson.com/api';
var CACHE_MS = 45000;
var POLL_NEAR_MS = 2 * 60000;  // a flight of yours is within 4 hours
var POLL_FAR_MS = 10 * 60000;

var CMD = { HELLO: 0, BOARD: 1, FLIGHT: 2, TRACK: 3, UNTRACK: 4, REFRESH: 5, SECURITY: 6 };
var TYPE = { STATUS: 1, MINE: 2, BOARD: 3, DETAIL: 4, ALERT: 5, SECURITY: 6 };
var SCREEN = { MINE: 0, BOARD: 1, SECURITY: 2, DETAIL: 3 };

var feeds = {};            // "DEP:today" -> {at, data}
var pending = {};          // requests in flight -> callbacks
var pollTimer = null;
var lastMine = [];

// ---------- storage and settings ----------

function load(k, def) { try { var v = JSON.parse(localStorage.getItem(k)); return v === null || v === undefined ? def : v; } catch (e) { return def; } }
function save(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} }
function settings() { return load('settings', {}); }
function now() { return Math.round(Date.now() / 1000); }

function queries() {
  return String(settings().Flights || '').split(/[,;\n]+/).map(function (s) { return F.normalize(s); })
    .filter(function (s) { return s.length >= 3; }).slice(0, 8);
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
function status(text, screen) { send({ Type: TYPE.STATUS, Text: String(text).substring(0, 60), Arg: screen || 0 }); }

// ---------- networking ----------

// Why the last request failed, so the watch can say what to do about it.
var lastError = '';

function get(url, done, retried) {
  var xhr = new XMLHttpRequest(), finished = false;
  var timer = setTimeout(function () { fail('timeout'); try { xhr.abort(); } catch (e) {} }, 20000);
  function finish(v) { if (finished) { return; } finished = true; clearTimeout(timer); done(v); }
  function fail(why) {
    if (finished) { return; }
    console.log('GET ' + url + ' failed: ' + why);
    lastError = why;
    // One more try for a blip (no answer, a timeout or a server error), not for a refusal.
    if (!retried && (why === 'offline' || why === 'timeout' || /^HTTP 5/.test(why))) {
      finished = true;
      clearTimeout(timer);
      return setTimeout(function () { get(url, done, true); }, 3000);
    }
    finish(null);
  }
  xhr.open('GET', url, true);
  xhr.setRequestHeader('Accept', 'application/json');
  xhr.onload = function () {
    if (xhr.status !== 200) { return fail('HTTP ' + xhr.status); }
    var v;
    try { v = JSON.parse(xhr.responseText); } catch (e) { return fail('bad data'); }
    lastError = '';
    finish(v);
  };
  xhr.onerror = function () { fail(xhr._notAllowed ? 'blocked' : 'offline'); };
  xhr.ontimeout = function () { fail('timeout'); };
  try { xhr.send(); } catch (e) { fail(xhr._notAllowed ? 'blocked' : 'offline'); }
}

// A line for the watch (at most 60 characters) saying why Pearson's board didn't load.
function failText() {
  switch (lastError) {
    case 'blocked': return 'Allow Gate Ring to use the internet in the Pebble app';
    case 'timeout': return 'Pearson took too long to answer. Retrying soon.';
    case 'offline': return 'Can\'t reach Pearson. Check your phone\'s internet.';
    case 'bad data': return 'Pearson sent an unexpected answer. Retrying soon.';
    case '': return 'Pearson flight info is not answering.';
    default: return 'Pearson refused the request (' + lastError + ')';
  }
}

// One day's departures or arrivals. day: yesterday | today | tomorrow.
function feed(type, day, done) {
  var k = type + ':' + day, c = feeds[k];
  if (c && Date.now() - c.at < CACHE_MS) { return done(c.data); }
  if (pending[k]) { return pending[k].push(done); }
  pending[k] = [done];
  get(BASE + '/flightsapidata/getflightlist?type=' + type + '&day=' + day + '&useScheduleTimeOnly=false', function (d) {
    var waiting = pending[k];
    delete pending[k];
    if (d && d.list) { feeds[k] = { at: Date.now(), data: d }; }
    else { d = c ? c.data : null; }   // keep the last good copy if the network blips
    waiting.forEach(function (cb) { cb(d); });
  });
}

function security(done) {
  var c = feeds.wait;
  if (c && Date.now() - c.at < CACHE_MS * 2) { return done(c.data); }
  get(BASE + '/waittimeapidata/getcheckpoints?scenario=departure', function (d) {
    if (d && d.checkpoints) { feeds.wait = { at: Date.now(), data: d }; return done(d); }
    done(c ? c.data : null);
  });
}

function all(tasks, done) {
  var left = tasks.length, results = [];
  if (!left) { return done(results); }
  tasks.forEach(function (t, i) { t(function (r) { results[i] = r; if (--left === 0) { done(results); } }); });
}

// DEP and ARR lists for the given days, flattened.
function lists(days, done) {
  var tasks = [];
  days.forEach(function (d) {
    tasks.push(function (cb) { feed('DEP', d, cb); });
    tasks.push(function (cb) { feed('ARR', d, cb); });
  });
  all(tasks, function (r) {
    var out = [], ok = false;
    r.forEach(function (x) { if (x) { ok = true; out.push(x.list); } });
    done(ok ? out : null, r[0]);
  });
}

// ---------- flights sent to the watch ----------

function flightMsg(type, s, i, n, extra) {
  var m = {
    Type: type, Index: i, Count: n,
    Key: s.key, Num: s.num, Text: s.city, Sub: s.code, Kind: s.kind, Status: s.status,
    Label: s.label, Color: s.colour, Term: s.term, Gate: s.gate, Sched: s.sched, Est: s.est,
    Board: s.board, Closes: s.closes, Extra: s.extra, Wait: s.wait === undefined ? -1 : s.wait,
    Tracked: s.fromSettings ? 2 : (s.tracked ? 1 : 0)
  };
  if (extra) { Object.keys(extra).forEach(function (k) { m[k] = extra[k]; }); }
  return m;
}

function withWait(s, wait) {
  s.wait = s.kind === 0 && s.raw !== 'DEP' && s.raw !== 'CAN' ? F.securityWait(wait, s.term, s.zone) : -1;
  return s;
}

function trackedKeys() { return load('tracked', []); }
function isTracked(key) { return trackedKeys().indexOf(key) >= 0; }

// Keys look like A1219ACA472YYZYOW: month and day, flight, from, to.
function keyType(k) { return /YYZ$/.test(k) ? 'ARR' : 'DEP'; }
function keyDay(k) { return String(k).substring(1, 5); }
function mmdd(today, offset) {
  var d = new Date(Date.parse(today + 'T12:00:00Z') + offset * 86400000);
  return ('0' + (d.getUTCMonth() + 1)).slice(-2) + ('0' + d.getUTCDate()).slice(-2);
}

function fetchDay(types, day, done) {
  var tasks = types.map(function (t) { return function (cb) { feed(t, day, cb); }; });
  all(tasks, function (r) { done(r); });
}

// Fetches only the boards your flights need (each is about 270 KB): today's departures and/or
// arrivals, plus yesterday or tomorrow only for flights dated then or numbers not found today.
function gather(keys, qs, done) {
  var types = {};
  keys.forEach(function (k) { types[keyType(k)] = true; });
  if (qs.length) { types.DEP = types.ARR = true; }
  var tlist = Object.keys(types);
  all([function (cb) { fetchDay(tlist, 'today', cb); }, function (cb) { security(cb); }], function (r) {
    var todays = r[0].filter(Boolean), wait = r[1];
    if (!todays.length) { return done(null); }
    var today = todays[0].today, t = now();
    var near = todays.map(function (d) { return d.list; });
    var tom = {}, yest = {};
    keys.forEach(function (k) {
      if (today && keyDay(k) === mmdd(today, 1)) { tom[keyType(k)] = true; }
      if (today && keyDay(k) === mmdd(today, -1)) { yest[keyType(k)] = true; }
    });
    qs.forEach(function (q) {
      var f = F.find(near, q, t);
      if (!f || F.bestTime(f) < t - 3600) { tom.DEP = tom.ARR = true; }
    });
    all([function (cb) { fetchDay(Object.keys(tom), 'tomorrow', cb); },
         function (cb) { fetchDay(Object.keys(yest), 'yesterday', cb); }], function (r2) {
      r2[0].forEach(function (d) { if (d) { near.push(d.list); } });
      var old = r2[1].filter(Boolean).map(function (d) { return d.list; });
      done(near, old, wait);
    });
  });
}

// Finds every flight of yours, sends them to the watch and checks what changed.
function refreshMine(quiet) {
  var keys = trackedKeys(), qs = queries();
  if (!keys.length && !qs.length) {
    lastMine = [];
    send({ Type: TYPE.MINE, Index: 0, Count: 0, Text: 'No flights yet' });
    return schedule();
  }
  if (!quiet) { status('Checking Pearson...', SCREEN.MINE); }
  gather(keys, qs, function (near, old, wait) {
    if (!near) {
      if (!quiet || !lastMine.length) { status(failText(), SCREEN.MINE); }
      return schedule(true);
    }
    var everything = old.concat(near), byKey = {};
    everything.forEach(function (l) { l.forEach(function (f) { byKey[f.key] = f; }); });
    var t = now(), found = {}, mine = [], keep = [];
    keys.forEach(function (k) {
      var f = byKey[k];
      if (!f) { return; }  // gone from the board: drop it
      var s = F.summarize(f, { boardLead: settings().BoardLead });
      var done = s.raw === 'CAN' || s.raw === 'DEP' || s.raw === 'ARR' || s.raw === 'LND';
      if (done && s.est < t - 3 * 3600) { return; }
      keep.push(k);
      s.tracked = true;
      found[k] = true;
      mine.push(s);
    });
    if (keep.length !== keys.length) { save('tracked', keep); }
    qs.forEach(function (q) {
      var f = F.find(near, q, t) || F.find(old, q, t);
      if (!f || found[f.key]) { return; }
      var s = F.summarize(f, { boardLead: settings().BoardLead });
      s.fromSettings = true;
      found[f.key] = true;
      mine.push(s);
    });
    mine.sort(function (a, b) { return a.est - b.est; });
    mine = mine.slice(0, 8);
    mine.forEach(function (s) { withWait(s, wait); });
    lastMine = mine;
    if (!mine.length) {
      send({ Type: TYPE.MINE, Index: 0, Count: 0, Text: qs.length ? 'Not on the Pearson board yet: ' + qs.join(', ') : 'No flights yet' });
    }
    mine.forEach(function (s, i) { send(flightMsg(TYPE.MINE, s, i, mine.length)); });
    alerts(mine);
    schedule();
  });
}

// Compares with the last look and sends one alert line per changed flight.
function alerts(mine) {
  if (settings().Alerts === false) { return; }
  var snap = load('snap', {}), noticed = load('noticed', {}), t = now(), next = {};
  mine.forEach(function (s) {
    var line = F.change(snap[s.key], s);
    if (!line && s.kind === 0 && s.board && t >= s.board && t < s.est && s.raw !== 'CAN' && !noticed[s.key]) {
      line = s.num + ': Boarding now' + (s.gate ? ' at ' + s.gate : '');
      noticed[s.key] = t;
    }
    if (line) { send({ Type: TYPE.ALERT, Text: line.substring(0, 60), Key: s.key }); }
    next[s.key] = { key: s.key, gate: s.gate, raw: s.raw, est: s.est, carousel: s.carousel, num: s.num, kind: s.kind };
  });
  Object.keys(noticed).forEach(function (k) { if (t - noticed[k] > 2 * 86400) { delete noticed[k]; } });
  save('snap', next);
  save('noticed', noticed);
}

function schedule(soon) {
  if (pollTimer) { clearTimeout(pollTimer); }
  var t = now(), near = lastMine.some(function (s) { return Math.abs(s.est - t) < 4 * 3600; });
  pollTimer = setTimeout(function () { refreshMine(true); }, soon ? 30000 : (near ? POLL_NEAR_MS : POLL_FAR_MS));
}

// ---------- boards ----------

function sendBoard(kind, terminal) {
  var type = kind === 1 ? 'ARR' : 'DEP';
  status('Loading ' + (kind === 1 ? 'arrivals' : 'departures') + '...', SCREEN.BOARD);
  all([function (cb) { feed(type, 'today', cb); }, function (cb) { security(cb); }], function (r) {
    var d = r[0], wait = r[1];
    if (!d) { return status(failText(), SCREEN.BOARD); }
    var t = now(), rows = F.board(d.list, t, terminal, 24);
    var finish = function (rows) {
      if (!rows.length) { return status('No more flights today', SCREEN.BOARD); }
      rows.forEach(function (f, i) {
        var s = withWait(F.summarize(f, { boardLead: settings().BoardLead }), wait);
        s.tracked = isTracked(s.key);
        send(flightMsg(TYPE.BOARD, s, i, rows.length, { Arg: kind }));
      });
    };
    if (rows.length >= 12) { return finish(rows); }
    // Late in the evening: carry on into tomorrow's board.
    feed(type, 'tomorrow', function (d2) {
      finish(rows.concat(d2 ? F.board(d2.list, t, terminal, 24 - rows.length) : []));
    });
  });
}

function sendDetail(key) {
  var type = keyType(key), days = ['today', 'tomorrow', 'yesterday'];
  security(function (wait) {
    (function next(i) {
      if (i >= days.length) { return status('That flight is no longer on the board.', SCREEN.DETAIL); }
      feed(type, days[i], function (d) {
        var f = null;
        ((d && d.list) || []).forEach(function (x) { if (x.key === key) { f = x; } });
        if (!f) { return next(i + 1); }
        var s = withWait(F.summarize(f, { boardLead: settings().BoardLead }), wait);
        s.tracked = isTracked(key);
        send(flightMsg(TYPE.DETAIL, s, 0, 1));
      });
    })(0);
  });
}

function sendSecurity() {
  status('Loading security lines...', SCREEN.SECURITY);
  security(function (w) {
    var cps = (w && w.checkpoints) || [];
    if (!cps.length) { return status('Wait times are not available right now.', SCREEN.SECURITY); }
    cps.forEach(function (c, i) {
      var m = Math.round((c.waitTimeInSecond || 0) / 60);
      send({ Type: TYPE.SECURITY, Index: i, Count: cps.length,
             Text: c.terminal + ' ' + (F.ZONE_NAME[c.zone] || c.zone),
             Sub: (m < 5 ? 'Under 5 min' : m + ' min') + (c.zone === 'USA' ? ' incl. US customs' : ''),
             Wait: m });
    });
  });
}

function track(key, on) {
  var keys = trackedKeys().filter(function (k) { return k !== key; });
  if (on) { keys.push(key); }
  save('tracked', keys.slice(-8));
  refreshMine(true);
}

// ---------- events ----------

function sendTheme(s) {
  if (s.ThemeMode === undefined) { return; }
  send({ ThemeMode: Number(s.ThemeMode), DarkFrom: Number(s.DarkFrom), LightFrom: Number(s.LightFrom) });
}

Pebble.addEventListener('showConfiguration', function () { Pebble.openURL(clay.generateUrl()); });
Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) { return; }
  var dict = clay.getSettings(e.response, false), s = {};
  Object.keys(dict).forEach(function (k) { s[k] = dict[k] && dict[k].value !== undefined ? dict[k].value : dict[k]; });
  save('settings', s);
  sendTheme(s);
  refreshMine();
});

Pebble.addEventListener('ready', function () { refreshMine(); });

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload || {};
  switch (p.Cmd) {
    case CMD.HELLO: case CMD.REFRESH: refreshMine(); break;
    case CMD.BOARD: sendBoard(p.Arg || 0, p.Text || ''); break;
    case CMD.FLIGHT: sendDetail(p.Text || ''); break;
    case CMD.TRACK: track(p.Text || '', true); break;
    case CMD.UNTRACK: track(p.Text || '', false); break;
    case CMD.SECURITY: sendSecurity(); break;
  }
});

module.exports = { _refreshMine: refreshMine, _sendBoard: sendBoard, _forget: function () { feeds = {}; } };
