// The phone's side: saves the parking spot and says how far and which way it is.
// The spot stays on this phone.
var Clay = require('@rebble/clay');
var clay = new Clay(require('./config'));
var geo = require('./geo');

var CMD = { SAVE: 1, FIND: 2, WALK: 3, STOP: 4, CLEAR: 5 };
var TYPE = { READY: 1, SPOT: 2, POS: 3, NOSPOT: 4, FAIL: 5 };
var SAVE_MS = 12000;     // keep improving the spot this long; any longer and you've walked off
var GOOD_M = 10;
var GIVE_UP_MS = 25000;

var watchId = null, poll = null, saving = null;
var busy = false, waiting = null;

function send(msg) {
  // One at a time. Only the newest position is worth keeping while one is on its way.
  if (busy) {
    if (msg.Type !== TYPE.POS || !waiting || waiting.Type === TYPE.POS) { waiting = msg; }
    return;
  }
  busy = true;
  function done() { busy = false; var w = waiting; waiting = null; if (w) { send(w); } }
  Pebble.sendAppMessage(msg, done, done);
}

function load() { try { return JSON.parse(localStorage.getItem('spot')); } catch (e) { return null; } }

function stop() {
  if (watchId !== null) { navigator.geolocation.clearWatch(watchId); watchId = null; }
  if (poll) { clearInterval(poll); poll = null; }
  if (saving) { clearTimeout(saving.enough); clearTimeout(saving.giveUp); saving = null; }
}

function save(sid) {
  stop();
  var job = { best: null, since: Date.now() };
  saving = job;
  function finish() {
    if (saving !== job) { return; }
    stop();
  }
  job.enough = setTimeout(function () { if (job.best) { finish(); } }, SAVE_MS);
  job.giveUp = setTimeout(function () {
    if (saving !== job) { return; }
    finish();
    send({ Type: TYPE.FAIL, Sid: sid, Acc: 2 });
  }, GIVE_UP_MS);
  watchId = navigator.geolocation.watchPosition(function (p) {
    if (saving !== job) { return; }
    // A position from before you parked would be somewhere down the road.
    if (p.timestamp && job.since - p.timestamp > 5000) { return; }
    var acc = Math.round(p.coords.accuracy || 999);
    if (!job.best || acc < job.best.acc) {
      var first = !job.best;
      job.best = { sid: sid, lat: p.coords.latitude, lon: p.coords.longitude, acc: acc };
      localStorage.setItem('spot', JSON.stringify(job.best));
      if (first) { send({ Type: TYPE.SPOT, Sid: sid, Acc: acc }); }
    }
    if (acc <= GOOD_M || Date.now() - job.since > SAVE_MS) { finish(); }
  }, function (err) {
    if (err.code === 1 && saving === job) { finish(); send({ Type: TYPE.FAIL, Sid: sid, Acc: 1 }); }
  }, { enableHighAccuracy: true, maximumAge: 0, timeout: GIVE_UP_MS });
}

function report(spot) {
  return function (p) {
    var here = { lat: p.coords.latitude, lon: p.coords.longitude };
    send({
      Type: TYPE.POS, Sid: spot.sid, Dist: Math.round(geo.distance(here, spot)),
      Bearing: geo.compassBearing(here, spot), Acc: Math.round(p.coords.accuracy || 0)
    });
  };
}

function find(sid, once) {
  var spot = load();
  if (!spot || spot.sid !== sid) { send({ Type: TYPE.NOSPOT, Sid: sid }); return; }
  if (once && saving) { return; }
  stop();
  function fail(err) { if (err.code === 1) { send({ Type: TYPE.FAIL, Sid: sid, Acc: 1 }); } }
  if (once) {
    navigator.geolocation.getCurrentPosition(report(spot), fail, { enableHighAccuracy: false, maximumAge: 60000, timeout: 20000 });
    return;
  }
  var opts = { enableHighAccuracy: true, maximumAge: 2000, timeout: 20000 };
  watchId = navigator.geolocation.watchPosition(report(spot), fail, opts);
  // Some phones go quiet while you stand still; ask again so the watch doesn't call it old.
  poll = setInterval(function () { navigator.geolocation.getCurrentPosition(report(spot), fail, opts); }, 12000);
}

Pebble.addEventListener('ready', function () { send({ Type: TYPE.READY }); });

Pebble.addEventListener('appmessage', function (e) {
  var cmd = e.payload.Cmd, sid = e.payload.Sid;
  if (cmd === CMD.SAVE) { save(sid); }
  else if (cmd === CMD.FIND) { find(sid, false); }
  else if (cmd === CMD.WALK) { find(sid, true); }
  else if (cmd === CMD.STOP) { stop(); }
  else if (cmd === CMD.CLEAR) { stop(); localStorage.removeItem('spot'); }
});
