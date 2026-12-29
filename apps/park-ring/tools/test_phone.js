// Runs the phone side against a pretend watch and GPS. node tools/test_phone.js
var Module = require('module'), assert = require('assert'), path = require('path');
var real = Module._load;
Module._load = function (n) { return n === '@rebble/clay' ? function () {} : real.apply(this, arguments); };

var handlers = {}, sent = [], store = {}, watches = {}, nextId = 1, once = [], timers = [], now = 1e12;
global.Pebble = {
  addEventListener: function (n, f) { handlers[n] = f; },
  sendAppMessage: function (m, ok) { sent.push(m); ok(); }
};
global.localStorage = {
  getItem: function (k) { return k in store ? store[k] : null; },
  setItem: function (k, v) { store[k] = v; }, removeItem: function (k) { delete store[k]; }
};
Object.defineProperty(global, 'navigator', { configurable: true, value: { geolocation: {
  watchPosition: function (ok, bad) { watches[nextId] = { ok: ok, bad: bad }; return nextId++; },
  clearWatch: function (id) { delete watches[id]; },
  getCurrentPosition: function (ok, bad) { once.push({ ok: ok, bad: bad }); }
} } });
Date.now = function () { return now; };
global.setTimeout = function (f, ms) { var t = { f: f, at: now + ms }; timers.push(t); return t; };
global.setInterval = function (f, ms) { var t = { f: f, at: now + ms, every: ms }; timers.push(t); return t; };
global.clearTimeout = global.clearInterval = function (t) { timers = timers.filter(function (x) { return x !== t; }); };
function wait(ms) {
  var end = now + ms;
  for (;;) {
    var t = timers.filter(function (x) { return x.at <= end; }).sort(function (a, b) { return a.at - b.at; })[0];
    if (!t) { break; }
    now = t.at;
    if (t.every) { t.at += t.every; } else { clearTimeout(t); }
    t.f();
  }
  now = end;
}
function fix(lat, lon, acc, age) {
  Object.keys(watches).forEach(function (k) {
    if (watches[k]) { watches[k].ok({ timestamp: now - (age || 0), coords: { latitude: lat, longitude: lon, accuracy: acc } }); }
  });
}
function cmd(c, sid) { sent = []; handlers.appmessage({ payload: { Cmd: c, Sid: sid } }); }
function live() { return Object.keys(watches).length; }

var geo = require(path.join(__dirname, '../src/pkjs/geo.js'));
require(path.join(__dirname, '../src/pkjs/index.js'));
var CAR = { lat: 43.6532, lon: -79.3832 };

// Geometry
function near(a, b, tol, what) { assert(Math.abs(a - b) <= tol, what + ': ' + a + ' not ' + b); }
near(geo.distance(CAR, { lat: 43.6622, lon: -79.3832 }), 1000.8, 2, 'a kilometre north');
near(geo.bearing(CAR, { lat: 43.6532, lon: -79.3700 }), 90, 0.1, 'east');
near(geo.bearing(CAR, { lat: 43.6432, lon: -79.3832 }), 180, 0.1, 'south');
near(geo.declination(CAR), -10.1, 1, 'Toronto');
near(geo.declination({ lat: 49.28, lon: -123.12 }), 15.3, 1.5, 'Vancouver');
near(geo.declination({ lat: 51.5, lon: -0.12 }), 1.2, 1.5, 'London');
near(geo.declination({ lat: 0, lon: 179.9 }), geo.declination({ lat: 0, lon: -179.9 }), 0.5, 'date line');
near(geo.compassBearing(CAR, { lat: 43.6622, lon: -79.3832 }), 10, 1, 'true north by a Toronto compass');

// Saving: skips an old position, takes the first good one, then a better one, never a worse one.
handlers.ready(); assert.equal(sent[0].Type, 1);
cmd(1, 100);
fix(43.60, -79.30, 5, 60000); assert.equal(sent.length, 0, 'used a position from before parking');
fix(43.6535, -79.3835, 40); assert.deepEqual(sent, [{ Type: 2, Sid: 100, Acc: 40 }]);
wait(3000); fix(43.6540, -79.3840, 65); assert.equal(JSON.parse(store.spot).acc, 40);
wait(3000); fix(CAR.lat, CAR.lon, 8); assert.equal(JSON.parse(store.spot).lat, CAR.lat);
assert.equal(live(), 0, 'GPS left on after a good fix');

// A rough position: stops by itself, before you've walked away.
cmd(1, 101); fix(CAR.lat, CAR.lon, 60); wait(12100); assert.equal(live(), 0, 'GPS left on after 12 s');
// Late first position is still used.
cmd(1, 102); wait(15000); fix(CAR.lat, CAR.lon, 30); assert.equal(sent[0].Type, 2); assert.equal(live(), 0);
// No position at all, and no permission.
cmd(1, 103); wait(26000); assert.deepEqual(sent, [{ Type: 5, Sid: 103, Acc: 2 }]); assert.equal(live(), 0);
cmd(1, 104); watches[Object.keys(watches)[0]].bad({ code: 1 }); assert.deepEqual(sent, [{ Type: 5, Sid: 104, Acc: 1 }]);

// Finding.
cmd(1, 200); fix(CAR.lat, CAR.lon, 5);
cmd(2, 200); fix(43.6622, -79.3832, 6);
assert.equal(sent[0].Type, 3); near(sent[0].Dist, 1001, 2, 'distance'); near(sent[0].Bearing, 190, 1, 'direction');
wait(12500); assert.equal(once.length, 1, 'asks again while standing still');
cmd(4, 200); assert.equal(live(), 0); assert.equal(timers.length, 0, 'timers left running');
once = []; cmd(3, 200); assert.equal(once.length, 1); assert.equal(live(), 0);
cmd(2, 999); assert.equal(sent[0].Type, 4, 'used the spot of another parking');
cmd(5, 200); assert.equal(store.spot, undefined); cmd(2, 200); assert.equal(sent[0].Type, 4);
console.log('phone side ok');
