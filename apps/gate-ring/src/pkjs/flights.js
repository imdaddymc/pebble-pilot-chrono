// Pure helpers for Toronto Pearson's flight feed: matching, status, boarding times and change alerts.
// No phone APIs here, so tools/test_flights.js can run it in Node.

var STATUS = {
  // code: [watch status id, label, colour]
  ONT: [1, 'On time', 0x00AA55],
  ERL: [2, 'Early', 0x00AA55],
  DEL: [3, 'Delayed', 0xFFAA00],
  CAN: [4, 'Cancelled', 0xFF0055],
  DEP: [5, 'Departed', 0x55AAFF],
  ARR: [6, 'Arrived', 0x55AAFF],
  LND: [7, 'Landed', 0x55AAFF],
  DIV: [8, 'Diverted', 0xFF0055]
};
var UNKNOWN = [0, '', 0xAAAAAA];

// Minutes before departure that boarding usually starts, by where the flight goes.
var BOARD_LEAD = { CAN: 30, USA: 35, INTL: 45 };
var GATE_CLOSE = 15;

function statusOf(code) { return STATUS[code] || [UNKNOWN[0], code || '', UNKNOWN[2]]; }

function epoch(iso) {
  var t = Date.parse(iso);
  return isNaN(t) ? 0 : Math.round(t / 1000);
}

// "AC 0856", "ac856", "ACA856" all become "AC856" / "ACA856".
function normalize(q) {
  var s = String(q || '').toUpperCase().replace(/[^A-Z0-9]/g, '');
  var m = /^([A-Z0-9]{2}[A-Z]?)0*([0-9]{1,4}[A-Z]?)$/.exec(s);
  if (m && /[A-Z]/.test(m[1])) { return m[1] + m[2]; }
  return s;
}

function numbersOf(f) {
  var out = [f.id2, f.id];
  (f.ids || []).forEach(function (c) { out.push(c.id2, c.id); });
  return out.filter(Boolean).map(normalize);
}

function matches(f, q) {
  var n = normalize(q);
  if (!n) { return false; }
  if (/^[0-9]+$/.test(n)) {
    return numbersOf(f).some(function (x) { return x.replace(/^[A-Z0-9]{2}[A-Z]?(?=[0-9])/, '') === n; });
  }
  return numbersOf(f).indexOf(n) >= 0;
}

// "AC856" -> "AC 856". The airline part is the first two characters (IATA), e.g. "2T 601".
function display(id2) {
  var s = String(id2 || '');
  return s.length > 2 ? s.substring(0, 2) + ' ' + s.substring(2) : s;
}

// The time the board shows now. The feed sometimes carries a stale estimate from another day;
// ignore estimates more than 18 hours from the schedule.
function bestTime(f) {
  var s = epoch(f.schTime), l = epoch(f.latestTm);
  if (!l || Math.abs(l - s) > 18 * 3600) { return s; }
  return l;
}

function place(f) {
  var r = f.routes || [];
  var p = f.type === 'DEP' ? r[r.length - 1] : r[0];
  return p || { code: '', city: '' };
}

function boardLead(f, setting) {
  var s = parseInt(setting, 10);
  if (s > 0) { return s; }
  return BOARD_LEAD[f.termzone] || 40;
}

// A compact record of one flight, the shape the watch is sent.
function summarize(f, opts) {
  opts = opts || {};
  var st = statusOf(f.status), p = place(f);
  var sch = epoch(f.schTime), est = bestTime(f);
  var dep = f.type === 'DEP';
  var delay = Math.round((est - sch) / 60);
  var board = 0;
  if (dep && f.status !== 'CAN' && f.status !== 'DEP') { board = est - boardLead(f, opts.boardLead) * 60; }
  var extra = '';
  if (dep) {
    if (f.aisle) { extra = 'Check-in aisle ' + f.aisle; }
    else if (f.zone) { extra = 'Check-in ' + f.zone; }
  } else {
    extra = String(f.carousel || '');   // the watch shows it as "Bags at carousel 8"
  }
  var label = st[1];
  if (f.status === 'DEL' && delay > 0) { label = 'Delayed ' + mins(delay); }
  if (f.status === 'ERL' && delay < 0) { label = 'Early ' + mins(-delay); }
  return {
    key: f.key,
    num: display(f.id2 || f.id),
    city: String(p.city || p.name || '').substring(0, 30),
    code: p.code || '',
    kind: dep ? 0 : 1,
    status: st[0],
    raw: f.status || '',
    label: label,
    colour: st[2],
    term: String(f.term || ''),
    gate: String(f.gate || ''),
    sched: sch,
    est: est,
    delay: delay,
    board: board,
    closes: dep ? est - GATE_CLOSE * 60 : 0,
    extra: extra,
    carousel: f.carousel || '',
    zone: f.termzone || '',
    airline: f.al || ''
  };
}

function mins(m) {
  if (m < 60) { return m + ' min'; }
  var h = Math.floor(m / 60), r = m % 60;
  return h + ' h' + (r ? ' ' + r : '');
}

// The next flight matching a number, from lists of raw feed flights. Prefers one that hasn't
// happened yet (or happened in the last hour); otherwise the latest.
function find(lists, q, now) {
  var found = [];
  lists.forEach(function (l) { (l || []).forEach(function (f) { if (matches(f, q)) { found.push(f); } }); });
  if (!found.length) { return null; }
  found.sort(function (a, b) { return bestTime(a) - bestTime(b); });
  for (var i = 0; i < found.length; i++) {
    var done = found[i].status === 'DEP' || found[i].status === 'ARR' || found[i].status === 'LND';
    if (bestTime(found[i]) > now - (done ? 0 : 3600)) { return found[i]; }
  }
  return found[found.length - 1];
}

// Departures or arrivals from a little before now, sorted by the time on the board.
function board(list, now, terminal, limit) {
  return (list || []).filter(function (f) {
    if (terminal && f.term !== terminal) { return false; }
    if (f.svctype === 'F') { return false; }   // cargo
    var t = bestTime(f);
    return t >= now - 15 * 60;
  }).sort(function (a, b) { return bestTime(a) - bestTime(b); }).slice(0, limit || 20);
}

// What changed between two summaries of the same flight, as one line for the watch, or ''.
// Priority: cancelled, gate, delay, bags, landed/departed. Boarding is timed by index.js.
function change(prev, cur) {
  if (!prev || !cur || prev.key !== cur.key) { return ''; }
  // "AC 856: ..." so the watch can put the flight on one line and the news on the next.
  var n = cur.num + ': ';
  if (cur.raw === 'CAN' && prev.raw !== 'CAN') { return n + 'Cancelled'; }
  if (cur.gate && prev.gate && cur.gate !== prev.gate) { return n + 'Gate now ' + cur.gate + ' (was ' + prev.gate + ')'; }
  if (cur.gate && !prev.gate) { return n + 'Gate ' + cur.gate; }
  var moved = Math.round((cur.est - prev.est) / 60);
  if (moved >= 10) { return n + (cur.kind === 0 ? 'Leaves ' : 'Lands ') + moved + ' min later'; }
  if (moved <= -10 && cur.raw !== 'ARR' && cur.raw !== 'LND' && cur.raw !== 'DEP') {
    return n + (cur.kind === 0 ? 'Leaves ' : 'Lands ') + (-moved) + ' min earlier';
  }
  if (cur.carousel && cur.carousel !== prev.carousel) { return n + 'Bags at carousel ' + cur.carousel; }
  if ((cur.raw === 'LND' || cur.raw === 'ARR') && prev.raw !== 'LND' && prev.raw !== 'ARR') { return n + 'Landed'; }
  if (cur.raw === 'DEP' && prev.raw !== 'DEP') { return n + 'Departed'; }
  return '';
}

// Security wait for a terminal and zone (CAN, USA, INTL), in minutes, or -1.
function securityWait(wait, term, zone) {
  var cps = (wait && wait.checkpoints) || [];
  for (var i = 0; i < cps.length; i++) {
    if (cps[i].terminal === term && cps[i].zone === zone) { return Math.round((cps[i].waitTimeInSecond || 0) / 60); }
  }
  return -1;
}

var ZONE_NAME = { CAN: 'Canada', USA: 'USA', INTL: 'International' };

module.exports = {
  STATUS: STATUS, normalize: normalize, matches: matches, display: display, bestTime: bestTime,
  summarize: summarize, find: find, board: board, change: change, securityWait: securityWait,
  epoch: epoch, mins: mins, ZONE_NAME: ZONE_NAME
};
