// Tests the phone side with a fake Pebble.
//   node tools/test_phone.js        uses saved Pearson samples in tools/fixtures (clock set to their time)
//   LIVE=1 node tools/test_phone.js  uses the live Pearson feed and the real clock
var Module = require('module');
var path = require('path');
var fs = require('fs');
var LIVE = !!process.env.LIVE;

var failures = 0;
function check(ok, what) { console.log((ok ? '  ok   ' : '  FAIL ') + what); if (!ok) { failures++; } }

// ---- clock and fixtures ----
var fixtures = {
  DEP: JSON.parse(fs.readFileSync(path.join(__dirname, 'fixtures/dep-sample.json'))),
  ARR: JSON.parse(fs.readFileSync(path.join(__dirname, 'fixtures/arr-sample.json'))),
  wait: JSON.parse(fs.readFileSync(path.join(__dirname, 'fixtures/wait-sample.json')))
};
if (!LIVE) {
  var fixed = Date.parse('2026-12-19T00:16:00-05:00');
  Date.now = function () { return fixed; };
}

// ---- fake phone ----
var store = {};
global.localStorage = { getItem: function (k) { return k in store ? store[k] : null; }, setItem: function (k, v) { store[k] = String(v); } };
var requests = [], failMode = null;
global.XMLHttpRequest = function () {
  var self = this, url;
  this.open = function (m, u) { url = u; };
  this.setRequestHeader = function () {};
  this.abort = function () {};
  this.send = function () {
    requests.push(url);
    if (failMode) {
      var mode = failMode;
      if (mode === 'offline-once') { failMode = null; }
      setTimeout(function () {
        if (mode === 'blocked') { self._notAllowed = true; return self.onerror(); }
        if (mode === '403') { self.status = 403; self.responseText = 'Access Denied'; return self.onload(); }
        self.onerror();
      }, 5);
      return;
    }
    if (!LIVE) {
      var body = null, m = /type=(DEP|ARR)&day=(\w+)/.exec(url);
      if (m) { body = m[2] === 'today' ? fixtures[m[1]] : { list: [], today: '' }; }
      if (/getcheckpoints/.test(url)) { body = fixtures.wait; }
      setTimeout(function () {
        self.status = body ? 200 : 404; self.responseText = JSON.stringify(body); self.onload();
      }, 5);
      return;
    }
    fetch(url, { headers: { Accept: 'application/json' } }).then(function (r) {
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
var F = require(path.join(__dirname, '../src/pkjs/flights.js'));
var App = require(path.join(__dirname, '../src/pkjs/index.js'));

function wait(ms) { return new Promise(function (r) { setTimeout(r, ms); }); }
async function until(pred, ms) { var t = Date.now(), start = new Date().getTime(); while (new Date().getTime() - start < ms) { if (pred()) { return true; } await wait(50); } return false; }
function take() { var m = inbox; inbox = []; return m; }
function cmd(c, arg, text) { handlers.appmessage({ payload: { Cmd: c, Arg: arg || 0, Text: text } }); }
function clock(e) { return new Date(e * 1000).toLocaleTimeString('en-CA', { timeZone: 'America/Toronto', hour: '2-digit', minute: '2-digit', hour12: false }); }
function show(m) {
  if (!m.Count) { return '    (empty) ' + m.Text; }
  return '    ' + [m.Num, m.Text, m.Sub, m.Term, m.Gate || '-', clock(m.Est), m.Label, 'board ' + (m.Board ? clock(m.Board) : '-'),
    'wait ' + m.Wait, m.Extra, m.Tracked ? 'tracked' + m.Tracked : ''].join(' | ');
}

async function unit() {
  console.log('Matching and summaries');
  check(F.normalize('ac 0472') === 'AC472', 'normalize "ac 0472" -> AC472');
  check(F.normalize('2T-601') === '2T601', 'normalize "2T-601" -> 2T601');
  var dep = fixtures.DEP.list, arr = fixtures.ARR.list, now = Math.round(Date.now() / 1000);
  var ac472 = F.find([dep, arr], 'AC 472', now);
  check(ac472 && ac472.key === 'A1219ACA472YYZYOW', 'finds AC 472 by its own number');
  check((F.find([dep], 'CX1606', now) || {}).key === 'A1219ACA472YYZYOW', 'finds AC 472 by its Cathay codeshare CX 1606');
  check((F.find([arr], '2T601', now) || {}).key === 'A1218BMA601BDAYYZ', 'finds BermudAir 2T 601 (digit in airline code)');
  check(F.find([dep, arr], 'AC9999', now) === null, 'unknown flight -> null');
  if (!LIVE) {
    var s = F.summarize(ac472, {});
    check(s.num === 'AC 472' && s.city === 'Ottawa' && s.code === 'YOW', 'AC 472 to Ottawa YOW');
    check(s.label === 'Delayed 30 min' && s.delay === 30, 'delay label from estimate: ' + s.label);
    check(s.board === s.est - 30 * 60, 'Canada flight boards 30 min before the estimate');
    check(s.extra === 'Check-in aisle 2', 'check-in aisle: ' + s.extra);
    check(F.summarize(ac472, { boardLead: '45' }).board === s.est - 45 * 60, 'boarding lead from settings');
    var eva = F.summarize(dep[3], {});
    check(eva.board === eva.est - 45 * 60, 'international flight boards 45 min before');
    var mal = dep[2];
    check(F.bestTime(mal) === F.epoch(mal.schTime), 'ignores an estimate from another day');
    check(F.board(dep, now, '', 20).every(function (f) { return f.svctype !== 'F'; }), 'board leaves out cargo');
    check(F.board(dep, now, 'T1', 20).every(function (f) { return f.term === 'T1'; }), 'terminal filter');
    var ac91 = F.summarize(arr[2], {});
    check(ac91.city === 'Buenos Aires' && ac91.label === 'Cancelled', 'arrival origin and cancelled label');
    check(F.summarize(arr[1], {}).extra === '7', 'arrival carousel');
    var moved = JSON.parse(JSON.stringify(ac472)); moved.gate = 'D53';
    check(F.change(s, F.summarize(moved, {})) === 'AC 472: Gate now D53 (was D51)', 'gate change alert');
    var later = JSON.parse(JSON.stringify(ac472)); later.latestTm = '2026-12-19T01:20:00-05:00';
    check(/20 min later/.test(F.change(s, F.summarize(later, {}))), 'delay grows alert');
    check(F.securityWait(fixtures.wait, 'T1', 'INTL') === 7, 'security wait T1 international = 7 min');
  }
}

async function phone() {
  console.log('\nPhone side with a fake watch' + (LIVE ? ' (live Pearson feed)' : ''));
  handlers.ready();
  var ok = await until(function () { return inbox.some(function (m) { return m.Type === 2; }); }, 20000);
  var first = take();
  check(ok && first.some(function (m) { return m.Type === 2 && m.Count === 0; }), 'no flights yet -> empty home card');

  // Pick real flights from whatever the board shows.
  var depList = LIVE ? null : fixtures.DEP.list;
  if (LIVE) {
    cmd(1, 0, '');
    await until(function () { return inbox.filter(function (m) { return m.Type === 3; }).length >= 3; }, 25000);
    var b = take().filter(function (m) { return m.Type === 3; });
    console.log('  Departures board (' + b.length + ' rows):');
    b.slice(0, 8).forEach(function (m) { console.log(show(m)); });
    check(b.length >= 3, 'departures board has flights');
    check(b.every(function (m) { return m.Num && m.Key && m.Est; }), 'every row has a number, key and time');
    depList = b.map(function (m) { return { key: m.Key, num: m.Num }; });
    cmd(1, 1, 'T3');
    await until(function () { return inbox.filter(function (m) { return m.Type === 3; }).length >= 3; }, 25000);
    var a = take().filter(function (m) { return m.Type === 3; });
    console.log('  Arrivals board, T3 (' + a.length + ' rows):');
    a.slice(0, 5).forEach(function (m) { console.log(show(m)); });
    check(a.length >= 1 && a.every(function (m) { return m.Term === 'T3'; }), 'arrivals board filtered to T3');
  } else {
    cmd(1, 0, '');
    await until(function () { return inbox.some(function (m) { return m.Type === 3; }); }, 5000);
    var rows = take().filter(function (m) { return m.Type === 3; });
    rows.forEach(function (m) { console.log(show(m)); });
    check(rows.length >= 3 && rows.every(function (m) { return m.Num !== 'XX 7051'; }), 'departures board without cargo');
    depList = depList.filter(function (f) { return f.status !== 'DEP'; }).map(function (f) { return { key: f.key, num: F.display(f.id2) }; });
  }

  // Follow one flight from the board, and one by number from settings.
  var pick = depList[depList.length > 1 ? 1 : 0];
  store.settings = JSON.stringify({ Flights: LIVE ? depList[0].num : 'AC 744', Alerts: true });
  cmd(3, 0, pick.key);
  await until(function () { return inbox.filter(function (m) { return m.Type === 2; }).length >= 2; }, 25000);
  var mine = take().filter(function (m) { return m.Type === 2; });
  console.log('  My flights:');
  mine.forEach(function (m) { console.log(show(m)); });
  check(mine.some(function (m) { return m.Key === pick.key && m.Tracked === 1; }), 'followed flight ' + pick.num + ' is on the home card');
  check(mine.some(function (m) { return m.Tracked === 2; }), 'flight number from settings is found');

  cmd(2, 0, pick.key);
  await until(function () { return inbox.some(function (m) { return m.Type === 4; }); }, 25000);
  var d = take().filter(function (m) { return m.Type === 4; })[0];
  check(d && d.Key === pick.key, 'flight detail comes back for ' + pick.num);

  cmd(6);
  await until(function () { return inbox.filter(function (m) { return m.Type === 6; }).length >= 6; }, 25000);
  var sec = take().filter(function (m) { return m.Type === 6; });
  sec.forEach(function (m) { console.log('    security ' + m.Text + ': ' + m.Sub); });
  check(sec.length >= 6, 'security lines for both terminals');

  if (!LIVE) {
    // A gate change between two looks becomes an alert.
    fixtures.DEP.list.forEach(function (f) { if (f.key === pick.key) { f.gate = 'Z99'; } });
    await wait(50);
    var t0 = fixed; fixed += 60000;
    cmd(5);
    await until(function () { return inbox.some(function (m) { return m.Type === 5; }); }, 5000);
    var al = take().filter(function (m) { return m.Type === 5; });
    al.forEach(function (m) { console.log('    alert: ' + m.Text); });
    check(al.some(function (m) { return /Gate now/.test(m.Text) && m.Key === pick.key; }), 'gate change buzzes the watch');
    fixed = t0;
    cmd(4, 0, pick.key);
    await until(function () { return inbox.some(function (m) { return m.Type === 2; }); }, 5000);
    var after = take().filter(function (m) { return m.Type === 2; });
    check(!after.some(function (m) { return m.Key === pick.key; }), 'stop following removes it');
  }
  if (!LIVE) {
    console.log('\nWhen Pearson fails');
    async function boardStatus(mode, kind) {
      failMode = mode;
      App._forget();   // no saved copy to fall back on, like a first open
      cmd(1, kind, 'T1');
      await until(function () { return inbox.some(function (m) { return m.Type === 1 && m.Arg === 1 && !/^Loading/.test(m.Text); }) || inbox.some(function (m) { return m.Type === 3; }); }, 8000);
      failMode = null;
      var m = take().filter(function (x) { return (x.Type === 1 && !/^Loading/.test(x.Text)) || x.Type === 3; });
      return m.length ? (m[0].Type === 3 ? 'rows' : m[0].Text) : '(nothing)';
    }
    var t;
    t = await boardStatus('blocked', 1); console.log('    blocked: ' + t);
    check(/Allow Gate Ring/.test(t) && t.length <= 60, 'a refused permission says to allow it in the Pebble app');
    t = await boardStatus('403', 0); console.log('    403: ' + t);
    check(/HTTP 403/.test(t), 'an HTTP refusal names the code');
    t = await boardStatus('offline', 1); console.log('    offline: ' + t);
    check(/reach Pearson/.test(t), 'no connection says to check the internet');
    t = await boardStatus('offline-once', 1); console.log('    offline once: ' + t);
    check(t === 'rows', 'one dropped request is retried and the board loads');
  }
  console.log('\nRequests: ' + requests.length + ' (' + requests.filter(function (u) { return /getflightlist/.test(u); }).length + ' flight lists)');
}

(async function () {
  await unit();
  await phone();
  console.log(failures ? '\n' + failures + ' FAILED' : '\nAll passed');
  process.exit(failures ? 1 : 0);
})();
