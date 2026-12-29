// Phone side of Transit Ring: location, live departures and trip planning.
// The watch is a display plus buttons; everything network-shaped happens here.

var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var T = require('./transit');
var SUBWAY_NAMES = require('./subway_stops');
var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

var VERSION = '1.4.0';
var UA = 'TransitRing/' + VERSION + ' (+https://github.com/imdaddymc/pebble-pilot-chrono)';
var MOTIS = 'https://api.transitous.org/api';
var UMO = ['https://retro.umoiq.com/service/publicJSONFeed', 'https://webservices.umoiq.com/service/publicJSONFeed'];
var SUBWAY_FEED = 'https://gtfsrt.ttc.ca/trips/subway?format=text';
var GO_API = 'https://api.openmetrolinx.com/OpenDataAPI/api/V1/Stop/NextService/';
// Metrolinx key filled in by the release build from a private GitHub secret (never in the source).
// A key pasted in settings wins over it.
var BUILT_GO_KEY = '__METROLINX_KEY__';
var goCache = {};
var TORONTO = { lat: 43.6532, lon: -79.3832 };

var CMD = { HELLO: 0, STOP: 1, REFRESH: 2, PLACES: 3, GO: 4, TRIP: 5, SPOKEN: 6, TRIP_END: 7, AT_STEP: 8 };
var TYPE = { STATUS: 1, STOP: 2, DEP: 3, PLACE: 4, TRIP: 5, STEP: 6, PROGRESS: 7 };
var SCREEN = { STOPS: 0, PLACES: 1, TRIPS: 2 };

var here = null, gpsWatch = null, gpsPrecise = false, lastFixAt = 0;
var active = null;        // trip being followed: {idx, trip, tracker, timer}
var paused = null;        // the last followed trip, so reopening its steps carries on where it was
var stops = [], stopsAt = null, stopsBusy = false;
var places = [];          // what the watch's destination menu shows, in order
var trips = [];           // last planned trips
var depCache = {};        // stop index key -> {at, list}
var subwayCache = null;   // {at, text}

// ---------- storage and settings ----------

function load(k) { try { return JSON.parse(localStorage.getItem(k)); } catch (e) { return null; } }
function save(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} }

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
function status(text, screen) { send({ Type: TYPE.STATUS, Text: text.substring(0, 60), Arg: screen || 0 }); }
function cut(s, n) { s = String(s || ''); return s.length > n ? s.substring(0, n - 1) + '…' : s; }

// ---------- networking ----------

function get(url, timeoutMs, done, raw) {
  var xhr = new XMLHttpRequest(), finished = false;
  var timer = setTimeout(function () { finish(null); try { xhr.abort(); } catch (e) {} }, timeoutMs || 15000);
  function finish(v) { if (finished) { return; } finished = true; clearTimeout(timer); done(v); }
  xhr.open('GET', url, true);
  // Transitous asks every client to name itself; some phone web views refuse this header.
  try { xhr.setRequestHeader('User-Agent', UA); } catch (e) {}
  xhr.onload = function () {
    if (xhr.status !== 200) { console.log('GET ' + url + ' -> ' + xhr.status); return finish(null); }
    if (raw) { return finish(xhr.responseText); }
    try { finish(JSON.parse(xhr.responseText)); } catch (e) { finish(null); }
  };
  xhr.onerror = function () { console.log('GET ' + url + ' failed'); finish(null); };
  xhr.send();
}

function all(tasks, done) {
  var left = tasks.length, results = [];
  if (!left) { return done(results); }
  tasks.forEach(function (t, i) { t(function (r) { results[i] = r; if (--left === 0) { done(results); } }); });
}

// ---------- GPS ----------

// Normal use asks for a rough fix; a trip being followed asks for a precise one, which costs
// more phone battery, so only while the trip's steps are open on the watch.
function startGps(precise) {
  precise = !!precise || !!active;
  if (gpsWatch !== null && gpsPrecise === precise) { return; }
  if (gpsWatch !== null) { try { navigator.geolocation.clearWatch(gpsWatch); } catch (e) {} gpsWatch = null; }
  gpsPrecise = precise;
  var opts = precise ? { enableHighAccuracy: true, maximumAge: 3000, timeout: 20000 }
                     : { enableHighAccuracy: false, maximumAge: 15000, timeout: 20000 };
  gpsWatch = navigator.geolocation.watchPosition(onFix, function (err) {
    console.log('GPS error ' + err.code + ' ' + err.message);
    if (!here) { status(err.code === 1 ? 'Allow location for the Pebble app on your phone' : 'Finding you...'); }
  }, opts);
}

function onFix(pos) {
  here = { lat: pos.coords.latitude, lon: pos.coords.longitude, speed: pos.coords.speed > 0 ? pos.coords.speed : 0,
           acc: pos.coords.accuracy || 0 };
  lastFixAt = Date.now();
  save('lastFix', { lat: here.lat, lon: here.lon });
  if (active) { follow(); }
  // Walked a block or more since the list was made: find stops again.
  if (!stopsAt || T.distance(stopsAt, here) > 150) { findStops(); }
}

// ---------- nearby stops ----------

function findStops() {
  if (!here) { status('Finding you...'); startGps(); return; }
  if (stopsBusy) { return; }
  stopsBusy = true;
  var at = { lat: here.lat, lon: here.lon };
  (function look(radius) {
    var b = T.box(at, radius);
    get(MOTIS + '/v6/map/stops?min=' + b.min + '&max=' + b.max, 12000, function (json) {
      var groups = json ? T.groupStops(json, at, 8) : [];
      if (groups.length < 3 && radius < 1600 && json) { return look(radius * 2); }
      stopsBusy = false;
      if (!json) { if (!stops.length) { status('No connection. Hold the middle button to retry.'); } return; }
      stopsAt = at;
      stops = groups;
      depCache = {};
      if (!stops.length) { status('No stops within 1.5 km'); return; }
      stops.forEach(function (g, i) {
        send({ Type: TYPE.STOP, Index: i, Count: stops.length, Text: cut(T.shortName(g.name), 40), Sub: cut(T.stopSub(g), 31) });
      });
      sendDepartures(0);
    });
  })(400);
}

// ---------- departures ----------

function subwayText(done) {
  if (subwayCache && Date.now() - subwayCache.at < 20000) { return done(subwayCache.text); }
  get(SUBWAY_FEED, 12000, function (t) {
    if (t) { subwayCache = { at: Date.now(), text: t }; }
    done(t);
  }, true);
}

function umo(code, done) {
  var first = load('umoServer') || 0;
  (function attempt(n) {
    if (n >= UMO.length) { return done(null); }
    var which = (first + n) % UMO.length;
    get(UMO[which] + '?command=predictions&a=ttc&stopId=' + encodeURIComponent(code), 8000, function (j) {
      if (!j || j.Error) { return attempt(n + 1); }
      save('umoServer', which);
      done(j);
    });
  })(0);
}

function fetchDepartures(g, done) {
  var nowS = Math.floor(Date.now() / 1000);
  var tasks = [];
  var ttcSurface = [], platforms = {}, nPlatforms = 0, other = [];
  g.ids.forEach(function (id) {
    if (!T.isTTC(id)) { other.push(id); }
    // Subway and LRT platforms are in the TTC's subway feed, not in NextBus.
    else if (SUBWAY_NAMES[T.ttcCode(id)] && /Platform/.test(g.names[id] || '')) { platforms[id] = g.names[id]; nPlatforms++; }
    else { ttcSurface.push(id); }
  });
  // TTC buses and streetcars: live NextBus predictions, at most 4 stop codes per corner.
  ttcSurface.slice(0, 4).forEach(function (id) {
    tasks.push(function (cb) {
      umo(T.ttcCode(id), function (j) {
        if (j) { return cb(T.parseUmo(j, nowS)); }
        // Feed down: fall back to the timetable.
        get(MOTIS + '/v6/stoptimes?stopId=' + encodeURIComponent(id) + '&n=8&radius=0', 10000, function (s) { cb(T.parseStoptimes(s, nowS)); });
      });
    });
  });
  if (nPlatforms) {
    tasks.push(function (cb) { subwayText(function (t) { cb(T.parseSubway(t, platforms, nowS)); }); });
  }
  // GO with the rider's own free Metrolinx key: live times, delays and platforms.
  var goKey = (load('goKey') || '').trim() || (BUILT_GO_KEY.indexOf('__') === 0 ? '' : BUILT_GO_KEY);
  if (goKey) {
    other.filter(T.isGO).slice(0, 2).forEach(function (id) {
      tasks.push(function (cb) {
        // The shared key serves every rider, so ask Metrolinx at most once per stop every 30 s.
        var c = goCache[id];
        if (c && Date.now() - c.at < 30000) { cb(T.parseGoNext(c.j, nowS, id)); return; }
        get(GO_API + encodeURIComponent(T.goCode(id)) + '?key=' + encodeURIComponent(goKey), 10000, function (j) {
          if (j && j.NextService) { goCache[id] = { at: Date.now(), j: j }; }
          cb(T.parseGoNext(j, nowS, id));
        });
      });
    });
  }
  // GO, UP Express, YRT, MiWay, Brampton and the rest: Transitous, with realtime where the agency has it.
  other.slice(0, 3).forEach(function (id) {
    tasks.push(function (cb) {
      get(MOTIS + '/v6/stoptimes?stopId=' + encodeURIComponent(id) + '&n=10&radius=0', 10000, function (s) { cb(T.parseStoptimes(s, nowS)); });
    });
  });
  all(tasks, function (lists) { done(T.mergeDepartures(lists, 12)); });
}

function sendDepartures(i) {
  var g = stops[i];
  if (!g) { return; }
  var c = depCache[g.ids.join()];
  if (c && Date.now() - c.at < 25000) { return push(c.list); }
  fetchDepartures(g, function (list) {
    depCache[g.ids.join()] = { at: Date.now(), list: list };
    push(list);
  });
  function push(list) {
    if (!list.length) { send({ Type: TYPE.DEP, Index: 0, Count: 0, Arg: i, Text: 'No departures in the next hour' }); return; }
    list.forEach(function (d, k) {
      send({ Type: TYPE.DEP, Index: k, Count: list.length, Arg: i, Route: cut(d.route, 6), Text: cut(d.to, 30),
             Sub: cut(d.sub || d.name, 24), Epoch: d.epoch, Live: d.live ? 1 : 0, Delay: d.delay || 0,
             Color: d.colour, Kind: d.kind });
    });
  }
}

// ---------- destinations and trips ----------

function savedPlaces() { return load('places') || []; }

function sendPlaces(list, results) {
  places = list;
  if (!list.length) {
    status(results ? 'Nothing found. Try again.' : 'Add Home, Work and favourites in the app settings', SCREEN.PLACES);
    return;
  }
  list.forEach(function (p, i) {
    send({ Type: TYPE.PLACE, Index: i, Count: list.length, Arg: results ? 1 : 0, Text: cut(p.title, 30), Sub: cut(p.sub, 31) });
  });
}

function plan(p) {
  if (!here) { status('Finding you...', SCREEN.TRIPS); startGps(); return; }
  status('Planning...', SCREEN.TRIPS);
  var url = MOTIS + '/v6/plan?fromPlace=' + here.lat.toFixed(6) + ',' + here.lon.toFixed(6) +
            '&toPlace=' + p.lat.toFixed(6) + ',' + p.lon.toFixed(6) +
            '&detailedTransfers=false&detailedLegs=false&numItineraries=4&maxItineraries=5';
  get(url, 25000, function (json) {
    if (!json) { status('No connection. Try again.', SCREEN.TRIPS); return; }
    trips = T.parsePlan(json).slice(0, 5);
    if (!trips.length) { status('No route found right now', SCREEN.TRIPS); return; }
    trips.forEach(function (t, i) {
      send({ Type: TYPE.TRIP, Index: i, Count: trips.length, Text: cut(t.title, 30), Sub: cut(t.sub, 31),
             Epoch: t.board, End: t.end });
    });
    rememberRecent(p);
  });
}

function rememberRecent(p) {
  if (p.saved) { return; }
  var r = (load('recent') || []).filter(function (x) { return x.title !== p.title; });
  r.unshift({ title: p.title, sub: 'Recent', lat: p.lat, lon: p.lon });
  save('recent', r.slice(0, 3));
}

function pushSteps(t) {
  t.steps.forEach(function (s, k) {
    // Arg: what the step is for, so the watch can follow by the clock on its own.
    send({ Type: TYPE.STEP, Index: k, Count: t.steps.length, Kind: s.kind, Route: cut(s.route, 6),
           Arg: s.board ? 1 : s.alight ? 2 : s.kind === T.KIND.ARRIVE ? 3 : 0,
           Text: cut(s.title, 48), Sub: T.stepSub(s, 48), Epoch: s.epoch, Color: s.colour,
           Live: s.live ? 1 : 0, Delay: s.delay || 0, End: s.end || 0 });
  });
}

// Live tracking on a planned trip: look up the vehicle the rider will board at each boarding
// stop and move that step (and the matching get-off step) to its live time.
function sendSteps(i) {
  var t = trips[i];
  if (!t) { return; }
  pushSteps(t);
  var nowS = Math.floor(Date.now() / 1000);
  var tasks = [];
  t.steps.forEach(function (s, k) {
    if (!s.board || !s.stopId) { return; }
    if (s.planned === undefined) { s.planned = s.epoch; t.steps[k + 1].planned = t.steps[k + 1].epoch; }
    // Already on board, or too far ahead for live times to exist yet.
    if (s.epoch < nowS - 120 || s.planned > nowS + 90 * 60) { return; }
    var names = {};
    names[s.stopId] = s.stopName || '';
    tasks.push(function (cb) {
      fetchDepartures({ ids: [s.stopId], names: names, kinds: {} }, function (deps) {
        var d = T.matchRide(s, deps);
        // GO (and other rail) departures carry their platform, tracked or not; a newer one wins.
        if (d && d.platform) { s.platform = String(d.platform); }
        if (d && d.live) {
          var shift = d.epoch - s.planned;
          s.epoch = d.epoch; s.live = true; s.delay = Math.round(shift / 60);
          var off = t.steps[k + 1];
          if (off && off.alight) { off.epoch = off.planned + shift; off.live = true; off.delay = s.delay; }
        }
        cb();
      });
    });
  });
  all(tasks, function () { if (tasks.length) { pushSteps(t); } });   // live times and platforms
}

function geocode(text, near, done) {
  var bias = near || TORONTO;
  get(MOTIS + '/v1/geocode?text=' + encodeURIComponent(text) + '&place=' + bias.lat + ',' + bias.lon +
      '&placeBias=3&numResults=8', 10000, function (json) {
    done(json ? T.parseGeocode(json, bias).slice(0, 6) : null);
  });
}

// ---------- trip mode ----------

function follow() {
  if (!active) { return; }
  var nowS = Math.floor(Date.now() / 1000);
  var age = here ? Math.round((Date.now() - lastFixAt) / 1000) : -1;
  var fix = here ? { lat: here.lat, lon: here.lon, speed: here.speed, acc: here.acc, stale: age > 60 } : null;
  var tr = active.tracker;
  var ev = T.update(tr, fix, nowS);
  var left = T.stopsLeft(tr, fix, nowS);
  // How well the phone can see you, shown small on the watch so a dead GPS is obvious.
  var gps = !here ? 'No GPS yet' : age > 60 ? 'GPS ' + Math.round(age / 60) + ' min old' :
            'GPS ' + Math.round(here.acc || 0) + ' m';
  var a = active;
  // The watch hears from us at least every minute, so it knows the phone is still following
  // (if it doesn't, it moves the steps along by the clock on its own).
  // Walking to a stop: about how long the rest of the walk takes, from how far away it is.
  var cs = tr.steps[tr.cur], ns = tr.steps[tr.cur + 1];
  var walk = -1;
  if (cs && cs.kind === T.KIND.WALK && ns && ns.board && ns.at && fix && !fix.stale) {
    // Straight-line distance times 1.3 for the streets, at 1.25 m/s.
    walk = Math.round(T.distance(fix, ns.at) * 1.3 / 1.25);
  }
  if (ev || left !== a.sentLeft || gps !== a.sentGps || Math.abs(walk - (a.sentWalk === undefined ? -1 : a.sentWalk)) > 20 ||
      Date.now() - (a.sentAt || 0) > 55000) {
    send({ Type: TYPE.PROGRESS, Index: ev ? ev.step : tr.cur, Arg: ev ? ev.alert : 0, Text: ev ? cut(ev.text, 60) : '',
           Count: left, Sub: gps, WalkLeft: walk });
    a.sentWalk = walk;
    a.sentLeft = left; a.sentGps = gps; a.sentAt = Date.now();
  }
  if (ev && ev.alert === T.ALERT.ARRIVED) { stopFollowing(); }
}

function startFollowing(i) {
  if (active && active.idx === i) { return; }
  stopFollowing();
  var t = trips[i];
  if (!t) { return; }
  var tracker = paused && paused.trip === t ? paused.tracker : T.newTracker(t.steps);
  active = { idx: i, trip: t, tracker: tracker };
  // The clock moves things along where GPS can't (subway tunnels).
  active.timer = setInterval(follow, 20000);
  startGps(true);
  follow();
}

function stopFollowing() {
  if (!active) { return; }
  clearInterval(active.timer);
  paused = active;
  active = null;
  startGps(false);
}

// ---------- settings ----------

function saveGoKey(s) {
  var k = (s.GoKey || '').trim();
  save('goKey', k);
}

var SLOTS = [['Home', 'HomeAddr'], ['Work', 'WorkAddr'], ['Fav1Name', 'Fav1Addr'], ['Fav2Name', 'Fav2Addr'], ['Fav3Name', 'Fav3Addr']];

function geocodeSettings(s) {
  var old = savedPlaces();
  var list = [];
  var tasks = SLOTS.map(function (slot, i) {
    return function (cb) {
      var addr = (s[slot[1]] || '').trim();
      if (!addr) { return cb(); }
      var label = i < 2 ? slot[0] : ((s[slot[0]] || '').trim() || addr);
      var prev = old.filter(function (p) { return p.addr === addr; })[0];
      if (prev) { list[i] = { title: label, sub: prev.sub, addr: addr, lat: prev.lat, lon: prev.lon, saved: true }; return cb(); }
      geocode(addr, here, function (r) {
        if (r && r.length) { list[i] = { title: label, sub: cut(r[0].title, 31), addr: addr, lat: r[0].lat, lon: r[0].lon, saved: true }; }
        else { console.log('Could not find ' + addr); }
        cb();
      });
    };
  });
  all(tasks, function () { save('places', list.filter(Boolean)); });
}

function sendTheme(s) {
  if (s.ThemeMode === undefined) { return; }
  send({ ThemeMode: Number(s.ThemeMode), DarkFrom: Number(s.DarkFrom), LightFrom: Number(s.LightFrom) });
}

Pebble.addEventListener('showConfiguration', function () { Pebble.openURL(clay.generateUrl()); });
Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) { return; }
  var dict = clay.getSettings(e.response, false);
  var s = {};
  Object.keys(dict).forEach(function (k) { s[k] = dict[k] && dict[k].value !== undefined ? dict[k].value : dict[k]; });
  sendTheme(s);
  saveGoKey(s);
  geocodeSettings(s);
});

// ---------- watch commands ----------

Pebble.addEventListener('ready', function () {
  here = load('lastFix');
  startGps();
  if (here) { findStops(); }
});

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload, cmd = p.Cmd, arg = p.Arg;
  if (cmd === CMD.HELLO) { stopsAt = null; findStops(); }
  else if (cmd === CMD.STOP) { sendDepartures(arg); }
  else if (cmd === CMD.REFRESH) { stopsAt = null; findStops(); }
  else if (cmd === CMD.PLACES) { sendPlaces(savedPlaces().concat(load('recent') || []), false); }
  else if (cmd === CMD.GO) { if (places[arg]) { plan(places[arg]); } }
  else if (cmd === CMD.TRIP) { sendSteps(arg); startFollowing(arg); }
  else if (cmd === CMD.TRIP_END) { stopFollowing(); }
  else if (cmd === CMD.AT_STEP) {
    // The watch moved the steps along by the clock while we weren't heard from: catch up.
    if (active && arg > active.tracker.cur) { active.tracker.cur = arg; follow(); }
  }
  else if (cmd === CMD.SPOKEN) {
    status('Searching...', SCREEN.PLACES);
    geocode(p.Text || '', here, function (r) { sendPlaces(r || [], true); });
  }
});
