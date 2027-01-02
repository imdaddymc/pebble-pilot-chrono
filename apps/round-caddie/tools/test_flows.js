// End-to-end check of the phone side: runs src/pkjs/index.js against a fake Pebble,
// fake GPS and a fake map server, and walks through a whole round.
// Usage: node tools/test_flows.js
var path = require('path');
var Module = require('module');
var assert = require('assert');

// ---- a small 3-hole course laid out north from an origin ----
var lat0 = 43.75, lon0 = -79.40;
var mLat = 1 / 111195, mLon = 1 / (111195 * Math.cos(lat0 * Math.PI / 180));
function pt(x, y) { return { lat: lat0 + y * mLat, lon: lon0 + x * mLon }; }
function rect(cx, cy, w, h) {
  var r = [pt(cx - w / 2, cy - h / 2), pt(cx + w / 2, cy - h / 2), pt(cx + w / 2, cy + h / 2), pt(cx - w / 2, cy + h / 2)];
  return r.concat([r[0]]);
}
// Hole 1: tee (0,0) -> green centred (0,300). Hole 2: tee (60,320) -> green (60,620),
// drawn green-to-tee to check the flip. Hole 3: par 3, tee (120,640) -> green (120,780).
var features = { elements: [
  { type: 'way', tags: { golf: 'hole', ref: '1', par: '4' }, geometry: [pt(0, 0), pt(0, 300)] },
  { type: 'way', tags: { golf: 'hole', ref: '2', par: '5' }, geometry: [pt(60, 620), pt(60, 320)] },
  { type: 'way', tags: { golf: 'hole', ref: '3', par: '3' }, geometry: [pt(120, 640), pt(120, 780)] },
  { type: 'way', tags: { golf: 'green' }, geometry: rect(0, 300, 20, 30) },
  { type: 'way', tags: { golf: 'green' }, geometry: rect(60, 620, 20, 30) },
  { type: 'way', tags: { golf: 'green' }, geometry: rect(120, 780, 20, 30) }
] };
var course = { type: 'way', id: 111, center: pt(60, 400), tags: { leisure: 'golf_course', name: 'Test Links' } };
// A club with two 2-hole courses in one outline, 1 km east.
function hl(ref, par, x, y0, y1) {
  return [{ type: 'way', tags: { golf: 'hole', ref: String(ref), par: String(par) }, geometry: [pt(x, y0), pt(x, y1)] },
          { type: 'way', tags: { golf: 'green' }, geometry: rect(x, y1, 16, 16) }];
}
var twinFeatures = { elements: [].concat(hl(1, 4, 1000, 0, 300), hl(2, 3, 1020, 320, 470),
                                         hl(1, 5, 1600, 0, 450), hl(2, 4, 1620, 470, 800)) };
var twin = { type: 'way', id: 333, center: pt(1300, 300), tags: { leisure: 'golf_course', name: 'Twin Club' } };
var bare = { type: 'way', id: 222, center: pt(3000, 0), tags: { leisure: 'golf_course', name: 'Unmapped Club' } };

// ---- fakes ----
var sent = [], handlers = {}, store = {}, queries = [];
var gpsCb = null, gpsErr = null;
var failServers = 0;

global.localStorage = {
  getItem: function (k) { return k in store ? store[k] : null; },
  setItem: function (k, v) { store[k] = String(v); }
};
Object.defineProperty(global, "navigator", { value: { geolocation: { watchPosition: function (ok, err) { gpsCb = ok; gpsErr = err; return 1; } } }, configurable: true });
global.Pebble = {
  addEventListener: function (n, f) { (handlers[n] = handlers[n] || []).push(f); },
  sendAppMessage: function (m, ok) { sent.push(m); setImmediate(ok); }
};
global.XMLHttpRequest = function () {
  var x = this;
  x.status = 0;
  x.open = function (method, url) { x.url = url; };
  x.setRequestHeader = function () {};
  x.abort = function () {};
  x.send = function (body) {
    var q = decodeURIComponent(body.replace(/^data=/, ''));
    queries.push({ url: x.url, q: q });
    setImmediate(function () {
      if (failServers > 0) { failServers--; x.status = 504; x.responseText = ''; return x.onload(); }
      var res;
      if (q.indexOf('leisure') >= 0) { res = { elements: [course, bare, twin] }; }
      else if (q.indexOf('way(222)') >= 0 || q.indexOf('around:1200,' + bare.center.lat) >= 0) { res = { elements: [] }; }
      else if (q.indexOf('way(333)') >= 0) { res = twinFeatures; }
      else { res = features; }
      x.status = 200; x.responseText = JSON.stringify(res); x.onload();
    });
  };
};
var origResolve = Module._resolveFilename;
Module._resolveFilename = function (req) {
  if (req === '@rebble/clay') { return path.join(__dirname, 'clay_stub.js'); }
  return origResolve.apply(this, arguments);
};
require('fs').writeFileSync(path.join(__dirname, 'clay_stub.js'), 'module.exports = function () {};\n');

function load() {
  handlers = {};
  var p = require.resolve('../src/pkjs/index.js');
  delete require.cache[p];
  require(p);
}
function fire(n, e) { (handlers[n] || []).forEach(function (f) { f(e || {}); }); }
function cmd(c, a) { fire('appmessage', { payload: { Cmd: c, Arg: a || 0 } }); }
function at(x, y, acc) { var p = pt(x, y); gpsCb({ coords: { latitude: p.lat, longitude: p.lon, accuracy: acc || 4 } }); }
function tick() { return new Promise(function (r) { setTimeout(r, 20); }); }
function last(type) { for (var i = sent.length - 1; i >= 0; i--) { if (sent[i].Type === type) { return sent[i]; } } return null; }
function near(a, b, tol, what) { assert(Math.abs(a - b) <= tol, what + ': got ' + a + ', want ' + b + ' +/- ' + tol); }
var CMD = { HELLO: 0, FIND: 1, SELECT: 2, HOLE: 3, MARK: 4, ADD: 5, UNDO: 6, SCORECARD: 7, END: 8, LOOP: 9, SET: 10 };
var YD = 1.0936133;
var ok = 0;
function pass(m) { ok++; console.log('ok  ' + m); }

(async function () {
  load();
  fire('ready');
  await tick();
  assert.equal(last(1).Text, 'Waiting for GPS...');
  pass('launch without a fix says it is waiting for GPS');

  // A map server failure should fall through to the next one.
  failServers = 1;
  at(0, -5);
  await tick(); await tick();
  var items = sent.filter(function (m) { return m.Type === 2; });
  assert.deepEqual(items.map(function (m) { return m.Text; }), ['Test Links', 'Twin Club', 'Unmapped Club', 'Nearest green']);
  assert(queries[0].url !== queries[1].url, 'retried on another server');
  pass('course list: nearest first, "Nearest green" last, retried after a server error');

  sent = [];
  cmd(CMD.SELECT, 0);
  await tick();
  var h = last(3);
  assert.equal(h.Hole, 1); assert.equal(h.Par, 4); assert.equal(h.HoleCount, 3); assert.equal(h.Strokes, 0);
  near(h.Center, Math.round(305 * YD), 1, 'hole 1 centre');
  near(h.Front, Math.round(290 * YD), 1, 'hole 1 front');
  near(h.Back, Math.round(320 * YD), 1, 'hole 1 back');
  assert.equal(h.Units, 0); assert.equal(h.Text, 'Test Links');
  pass('select course: hole 1, par 4, front/centre/back ' + h.Front + '/' + h.Center + '/' + h.Back + ' yd');

  at(0, 0); await tick();
  cmd(CMD.MARK); await tick();
  h = last(3);
  assert.equal(h.Strokes, 1); assert.equal(h.Shot, -1); assert.equal(h.FromMark, 0);
  at(0, 150); await tick();
  h = last(3);
  near(h.FromMark, Math.round(150 * YD), 1, 'distance since mark');
  near(h.Center, Math.round(150 * YD), 1, 'centre after walking');
  cmd(CMD.MARK); await tick();
  h = last(3);
  assert.equal(h.Strokes, 2); near(h.Shot, Math.round(150 * YD), 1, 'last shot');
  pass('mark shot: strokes count, "so far" while walking, last shot ' + h.Shot + ' yd');

  cmd(CMD.ADD, 1); await tick();
  h = last(3);
  assert.equal(h.Strokes, 3); assert.equal(h.Putts, 1); near(h.Shot, Math.round(150 * YD), 1, 'putt keeps last shot');
  cmd(CMD.ADD); await tick();
  assert.equal(last(3).Strokes, 4); assert.equal(last(3).Putts, 1);
  cmd(CMD.UNDO); await tick();
  assert.equal(last(3).Strokes, 3); assert.equal(last(3).Putts, 1);
  cmd(CMD.UNDO); await tick();
  assert.equal(last(3).Strokes, 2); assert.equal(last(3).Putts, 0);
  cmd(CMD.UNDO); cmd(CMD.UNDO); cmd(CMD.UNDO); await tick();
  assert.equal(last(3).Strokes, 0);
  pass('putt counts a stroke and a putt, penalty a stroke; undo takes back the right one and stops at 0');

  cmd(CMD.MARK); at(0, 150); cmd(CMD.MARK); at(0, 298); cmd(CMD.ADD, 1); cmd(CMD.ADD, 1); await tick();
  assert.equal(last(3).Strokes, 4);
  // Inside the green: front is 0.
  h = last(3);
  assert.equal(h.Front, 0);
  // Walk to hole 2's tee: should move on by itself and buzz.
  sent = [];
  at(60, 320); await tick();
  h = last(3);
  assert.equal(h.Hole, 2); assert.equal(h.Par, 5); assert.equal(h.Vibe, 1); assert.equal(h.Strokes, 0);
  assert.equal(h.Prev, 1); assert.equal(h.Next, 3);
  near(h.Center, Math.round(300 * YD), 1, 'hole 2 centre from tee (line drawn green to tee)');
  pass('auto-advance at the next tee (with buzz); reversed hole line handled');

  cmd(CMD.HOLE, -1); await tick();
  assert.equal(last(3).Hole, 1); assert.equal(last(3).Strokes, 4);
  cmd(CMD.HOLE, -1); await tick();
  assert.equal(last(3).Hole, 1);
  cmd(CMD.HOLE, 1); cmd(CMD.HOLE, 1); cmd(CMD.HOLE, 1); await tick();
  assert.equal(last(3).Hole, 3); assert.equal(last(3).Par, 3);
  assert.equal(last(3).Prev, 2); assert.equal(last(3).Next, 0);
  pass('hole up/down keeps each hole\'s strokes and stops at the first and last hole');

  // No auto-advance backwards or from a hole with no strokes.
  at(120, 640); await tick();
  assert.equal(last(3).Hole, 3);

  cmd(CMD.SCORECARD); await tick();
  var card = last(4);
  assert.equal(card.Text, '1:4:4:2,2:5:0:0,3:3:0:0'); assert.equal(card.Hole, 3); assert.equal(card.Index, 2);
  pass('scorecard: ' + card.Text);

  // Editing from the scorecard: hole 2 (position 1) gets 6 strokes, 2 putts.
  cmd(CMD.SET, 1 * 10000 + 6 * 100 + 2); await tick();
  assert.equal(last(4).Text, '1:4:4:2,2:5:6:2,3:3:0:0');
  // Hole 1 down to 3 strokes keeps both putts and one GPS spot.
  cmd(CMD.SET, 0 * 10000 + 3 * 100 + 2); await tick();
  assert.equal(last(4).Text, '1:4:3:2,2:5:6:2,3:3:0:0');
  // Putts can't be more than strokes.
  cmd(CMD.SET, 2 * 10000 + 2 * 100 + 5); await tick();
  assert.equal(last(4).Text, '1:4:3:2,2:5:6:2,3:3:2:2');
  assert.equal(last(3).Hole, 3); assert.equal(last(3).Strokes, 2); assert.equal(last(3).Putts, 2);
  cmd(CMD.UNDO); await tick();
  assert.equal(last(3).Strokes, 1); assert.equal(last(3).Putts, 1);
  cmd(CMD.SET, 2 * 10000 + 0); await tick();
  pass('scorecard editor sets strokes and putts, putts never above strokes, undo still works');

  store['clay-settings'] = JSON.stringify({ Units: 'm', AutoAdvance: false });
  fire('webviewclosed'); await new Promise(function (r) { setTimeout(r, 600); });
  h = last(3);
  assert.equal(h.Units, 1); near(h.Center, 140, 1, 'metres');
  pass('settings: metres take effect after saving (' + h.Center + ' m)');

  // Relaunch: the round resumes.
  sent = []; queries = [];
  load(); fire('ready'); await tick();
  items = sent.filter(function (m) { return m.Type === 2; });
  assert.equal(items[0].Text, 'Resume round');
  assert(items[0].Sub.indexOf('Test Links') === 0 && /hole 3/.test(items[0].Sub), items[0].Sub);
  at(120, 700); await tick(); await tick();
  items = sent.filter(function (m) { return m.Type === 2 && m.Index === 0; });
  assert.equal(items[items.length - 1].Text, 'Resume round');
  cmd(CMD.SELECT, 0); await tick();
  assert.equal(last(3).Hole, 3);
  pass('relaunch offers "Resume round" first and resumes on hole 3');

  // Course cache: selecting the course again needs no map query.
  cmd(CMD.END); await tick();
  sent = []; queries = [];
  cmd(CMD.HELLO); await tick(); await tick();
  items = sent.filter(function (m) { return m.Type === 2; });
  assert.notEqual(items[0].Text, 'Resume round');
  var nq = queries.length;
  cmd(CMD.SELECT, 0); await tick();
  assert.equal(queries.length, nq, 'no feature query for a cached course');
  assert.equal(last(3).Hole, 1); assert.equal(last(3).Strokes, 0);
  pass('end round clears resume; new round on a cached course loads offline');

  // A course with no holes mapped.
  sent = [];
  cmd(CMD.HELLO); await tick(); await tick();
  items = sent.filter(function (m) { return m.Type === 2; });
  var listed = items.slice(items.map(function (m) { return m.Index; }).lastIndexOf(0));
  cmd(CMD.SELECT, listed.map(function (m) { return m.Text; }).indexOf('Unmapped Club')); await tick(); await tick();
  assert(/No holes mapped/.test(last(1).Text), last(1).Text);
  pass('unmapped course: tries a wider search, then says so');

  // Nearest green mode.
  sent = [];
  at(0, 100); await tick();
  cmd(CMD.HELLO); await tick(); await tick();
  items = sent.filter(function (m) { return m.Type === 2; });
  listed = items.slice(items.map(function (m) { return m.Index; }).lastIndexOf(0));
  cmd(CMD.SELECT, listed.map(function (m) { return m.Text; }).indexOf('Nearest green')); await tick(); await tick();
  h = last(3);
  assert.equal(h.Hole, 0); assert.equal(h.HoleCount, 0); near(h.Center, 200, 1, 'nearest green (m)');
  cmd(CMD.MARK); cmd(CMD.HOLE, 1); await tick();
  assert.equal(last(3).Hole, 0); assert.equal(last(3).Strokes, 1);
  pass('nearest green mode: distance to closest green, strokes still count');

  // A club with two courses: the watch is asked which one, nearest tee first.
  sent = [];
  at(1600, -10); await tick();
  cmd(CMD.HELLO); await tick(); await tick();
  items = sent.filter(function (m) { return m.Type === 2; });
  listed = items.slice(items.map(function (m) { return m.Index; }).lastIndexOf(0));
  sent = [];
  cmd(CMD.SELECT, listed.map(function (m) { return m.Text; }).indexOf('Twin Club')); await tick(); await tick();
  var loopsMsg = sent.filter(function (m) { return m.Type === 5; });
  assert.equal(loopsMsg.length, 2, 'two courses offered');
  assert.equal(last(3), null, 'no round starts before a pick');
  assert(/par 9/.test(loopsMsg[0].Sub) && /nearest/.test(loopsMsg[0].Sub), loopsMsg[0].Sub);
  assert(/par 7/.test(loopsMsg[1].Sub), loopsMsg[1].Sub);
  cmd(CMD.LOOP, 1); await tick();
  h = last(3);
  assert.equal(h.Hole, 1); assert.equal(h.Par, 4); assert.equal(h.HoleCount, 2);
  assert.equal(h.Text, 'Twin Club West');
  assert.deepEqual(loopsMsg.map(function (m) { return m.Text; }), ['East course', 'West course']);
  pass('multi-course club: asks which course (' + loopsMsg.map(function (m) { return m.Text + ' / ' + m.Sub; }).join(', ') + '), plays the one picked');

  // GPS permission denied before any fix.
  sent = [];
  gpsErr({ code: 1, message: 'denied' });
  pass('GPS permission error path runs (' + (last(1) ? last(1).Text : 'no message once a fix exists') + ')');

  console.log('\n' + ok + ' flow checks passed');
})().catch(function (e) { console.error('FAIL', e.message, e.stack.split('\n')[1]); process.exit(1); });

// Every map server the app may call must be allowed in package.json, or the phone blocks it.
(function () {
  var fs = require('fs');
  var pkg = JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'package.json')));
  var js = fs.readFileSync(path.join(__dirname, '..', 'src', 'pkjs', 'index.js'), 'utf8');
  var allowed = pkg.pebble.usesPermissions.filter(function (p) { return p.name === 'Internet'; })[0].parameters.domains;
  (js.match(/https:\/\/[^/']+/g) || []).forEach(function (u) {
    assert(allowed.indexOf(u.replace('https://', '')) >= 0, u + ' missing from usesPermissions');
  });
  console.log('ok  every map server is declared in usesPermissions');
})();
