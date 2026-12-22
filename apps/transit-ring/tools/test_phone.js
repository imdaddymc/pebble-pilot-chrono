// Runs the phone side against the live feeds with a fake Pebble, from a few Toronto spots,
// and prints what the watch would receive. Fails if a core screen gets nothing.
// Run: node tools/test_phone.js
var Module = require('module');
var path = require('path');
var UA = 'TransitRing/1.0.0 (+https://github.com/imdaddymc/pebble-pilot-chrono)';

// ---- fake phone environment ----
var store = {};
global.localStorage = { getItem: function (k) { return k in store ? store[k] : null; }, setItem: function (k, v) { store[k] = String(v); } };
var fix = null, gpsCb = null;
function moveTo(lat, lon) { fix = { lat: lat, lon: lon }; if (gpsCb) { gpsCb({ coords: { latitude: lat, longitude: lon, accuracy: 10 } }); } }
global.navigator = { geolocation: { watchPosition: function (ok) { gpsCb = ok; setTimeout(function () { if (fix) { moveTo(fix.lat, fix.lon); } }, 10); return 1; } } };
global.XMLHttpRequest = function () {
  var self = this, url;
  this.open = function (m, u) { url = u; };
  this.setRequestHeader = function () {};
  this.abort = function () {};
  this.send = function () {
    fetch(url, { headers: { 'User-Agent': UA } }).then(function (r) {
      return r.text().then(function (t) { self.status = r.status; self.responseText = t; self.onload(); });
    }).catch(function (e) { console.log('  (network) ' + url + ' ' + e); self.onerror(); });
  };
};
var handlers = {}, inbox = [];
global.Pebble = {
  addEventListener: function (n, f) { handlers[n] = f; },
  sendAppMessage: function (m, ok) { inbox.push(m); setTimeout(ok, 0); },
  openURL: function () {}
};
var realLoad = Module._load;
Module._load = function (req) {
  if (req === '@rebble/clay') { return function () { this.generateUrl = function () { return ''; }; this.getSettings = function () { return {}; }; }; }
  return realLoad.apply(this, arguments);
};
require(path.join(__dirname, '../src/pkjs/index.js'));

function wait(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
async function until(pred, ms) { var t = Date.now(); while (Date.now() - t < ms) { if (pred()) { return true; } await wait(100); } return false; }
function take() { var m = inbox; inbox = []; return m; }
function cmd(c, arg, text) { handlers.appmessage({ payload: { Cmd: c, Arg: arg || 0, Text: text } }); }
function mins(e) { return Math.round((e - Date.now() / 1000) / 60); }
var failures = 0;
function check(ok, what) { console.log((ok ? '  ok   ' : '  FAIL ') + what); if (!ok) { failures++; } }

function showDeps(msgs) {
  msgs.filter(function (m) { return m.Type === 3; }).forEach(function (m) {
    console.log('    dep ' + (m.Count ? [m.Route, m.Text, m.Sub, mins(m.Epoch) + ' min', m.Live ? 'live' : 'sched', '#' + (m.Color >>> 0).toString(16), 'kind ' + m.Kind].join(' | ') : m.Text));
  });
}

(async function () {
  var spots = [
    ['Spadina & King (streetcars)', 43.6455, -79.3953],
    ['St George (subway)', 43.6682, -79.3997],
    ['Union (GO + subway)', 43.6453, -79.3806],
    ['Finch West (bus + LRT)', 43.7650, -79.4910]
  ];
  handlers.ready();
  for (var s = 0; s < spots.length; s++) {
    console.log('\n== ' + spots[s][0]);
    store = {};
    take();
    moveTo(spots[s][1], spots[s][2]);   // walking there finds new stops
    await wait(300);
    await until(function () { return inbox.some(function (m) { return m.Type === 3; }); }, 25000);
    await wait(1500);
    var msgs = take();
    var stops = msgs.filter(function (m) { return m.Type === 2; });
    stops.forEach(function (m) { console.log('    stop ' + m.Index + ': ' + m.Text + ' | ' + m.Sub); });
    msgs.filter(function (m) { return m.Type === 1; }).forEach(function (m) { console.log('    status: ' + m.Text); });
    showDeps(msgs);
    check(stops.length > 0, 'nearby stops found');
    check(msgs.some(function (m) { return m.Type === 3 && m.Count > 0; }), 'departures for the nearest stop');
    // Second stop too.
    if (stops.length > 1) {
      cmd(1, 1);
      await until(function () { return inbox.some(function (m) { return m.Type === 3; }); }, 20000);
      await wait(1000);
      console.log('  -- stop 1');
      showDeps(take());
    }
    // The station's subway platforms, if any stop is a subway one.
    var sub = stops.filter(function (m) { return /Subway/.test(m.Sub); })[0];
    if (sub && sub.Index > 1) {
      cmd(1, sub.Index);
      await until(function () { return inbox.some(function (m) { return m.Type === 3; }); }, 20000);
      await wait(1000);
      console.log('  -- subway stop ' + sub.Index);
      var sm = take();
      showDeps(sm);
      check(sm.some(function (m) { return m.Type === 3 && m.Kind === 2; }), 'live subway trains');
    }
  }

  console.log('\n== Spoken place search and trip planning from Union');
  moveTo(43.6453, -79.3806);
  await wait(4000);
  take();
  cmd(6, 0, 'Oakville GO');
  await until(function () { return inbox.some(function (m) { return m.Type === 4 || m.Type === 1; }); }, 15000);
  await wait(800);
  var pl = take();
  pl.forEach(function (m) { console.log('    ' + (m.Type === 4 ? 'place ' + m.Index + ': ' + m.Text + ' | ' + m.Sub : 'status: ' + m.Text)); });
  check(pl.some(function (m) { return m.Type === 4; }), 'place search results');
  cmd(4, 0);
  await until(function () { return inbox.some(function (m) { return m.Type === 5 || (m.Type === 1 && m.Arg === 2 && !/Planning/.test(m.Text)); }); }, 30000);
  await wait(800);
  var tr = take();
  tr.forEach(function (m) { console.log('    ' + (m.Type === 5 ? 'trip ' + m.Index + ': ' + m.Text + ' | ' + m.Sub + ' | board in ' + mins(m.Epoch) + ' min' : 'status: ' + m.Text)); });
  check(tr.some(function (m) { return m.Type === 5; }), 'trip options (GO train)');
  if (tr.some(function (m) { return m.Type === 5; })) {
    cmd(5, 0);
    await until(function () { return inbox.some(function (m) { return m.Type === 6 && m.Index === m.Count - 1; }); }, 5000);
    take().forEach(function (m) { console.log('    step ' + m.Index + ': [' + (m.Route || '-') + '] ' + m.Text + ' | ' + m.Sub + ' | in ' + mins(m.Epoch) + ' min'); });
  }

  console.log('\n== Trip inside Toronto (Spadina & King to Yorkdale), needs the TTC timetable');
  moveTo(43.6455, -79.3953);
  await wait(4000);
  take();
  cmd(6, 0, 'Yorkdale');
  await until(function () { return inbox.some(function (m) { return m.Type === 4 || m.Type === 1; }); }, 15000);
  await wait(800);
  take().forEach(function (m) { console.log('    ' + (m.Type === 4 ? 'place ' + m.Index + ': ' + m.Text + ' | ' + m.Sub : 'status: ' + m.Text)); });
  cmd(4, 0);
  await until(function () { return inbox.some(function (m) { return m.Type === 5 || (m.Type === 1 && m.Arg === 2 && !/Planning/.test(m.Text)); }); }, 30000);
  await wait(800);
  var t2 = take();
  t2.forEach(function (m) { console.log('    ' + (m.Type === 5 ? 'trip ' + m.Index + ': ' + m.Text + ' | ' + m.Sub : 'status: ' + m.Text)); });
  if (t2.some(function (m) { return m.Type === 5; })) {
    cmd(5, 0);
    await until(function () { return inbox.some(function (m) { return m.Type === 6 && m.Index === m.Count - 1; }); }, 5000);
    take().forEach(function (m) { console.log('    step ' + m.Index + ': [' + (m.Route || '-') + '] ' + m.Text + ' | ' + m.Sub + ' | in ' + mins(m.Epoch) + ' min'); });
  }

  console.log('\n' + (failures ? failures + ' check(s) failed' : 'All checks passed'));
  process.exit(failures ? 1 : 0);
})();
