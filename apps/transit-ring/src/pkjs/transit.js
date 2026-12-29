// Transit Ring data layer: turns answers from the live feeds into the short rows the watch shows.
// Pure functions only (no Pebble or network calls), so tools/test_phone.js can run them in Node.
//
// Sources:
//   - Transitous (api.transitous.org, MOTIS): nearby stops, departures for every agency it carries
//     (GO Transit, UP Express, YRT, MiWay, ...), place search and trip planning.
//   - TTC NextBus feed (UmoIQ): live bus and streetcar predictions by stop code.
//   - TTC GTFS-realtime subway feed (gtfsrt.ttc.ca/trips/subway): live subway and LRT arrivals.

var KIND = { BUS: 0, STREETCAR: 1, SUBWAY: 2, RAIL: 3, OTHER: 4, WALK: 5, ARRIVE: 6 };

function arr(x) { return x === undefined || x === null ? [] : (Array.isArray(x) ? x : [x]); }

function distance(a, b) {
  var R = 6371000, toR = Math.PI / 180;
  var dLat = (b.lat - a.lat) * toR, dLon = (b.lon - a.lon) * toR;
  var x = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
          Math.cos(a.lat * toR) * Math.cos(b.lat * toR) * Math.sin(dLon / 2) * Math.sin(dLon / 2);
  return 2 * R * Math.asin(Math.sqrt(x));
}

// A box of about `m` metres around a point, as the "min" and "max" corners map/stops wants
// (min = lower right, max = upper left).
function box(p, m) {
  var dLat = m / 111320, dLon = m / (111320 * Math.cos(p.lat * Math.PI / 180));
  return { min: (p.lat - dLat).toFixed(5) + ',' + (p.lon + dLon).toFixed(5),
           max: (p.lat + dLat).toFixed(5) + ',' + (p.lon - dLon).toFixed(5) };
}

function isGO(id) { return /^ca-on-Metrolinx-gotransit_/.test(id || ''); }
function goCode(id) { return (id || '').replace(/^ca-on-Metrolinx-gotransit_/, ''); }

function isTTC(id) { return /^ca-on-TTC_/.test(id || ''); }
function ttcCode(id) { return (id || '').replace(/^ca-on-TTC_/, ''); }

function kindOfMode(mode) {
  switch (mode) {
    case 'BUS': case 'COACH': return KIND.BUS;
    case 'TRAM': return KIND.STREETCAR;
    case 'SUBWAY': case 'METRO': return KIND.SUBWAY;
    case 'RAIL': case 'REGIONAL_RAIL': case 'REGIONAL_FAST_RAIL': case 'SUBURBAN': case 'LONG_DISTANCE':
    case 'HIGHSPEED_RAIL': case 'NIGHT_RAIL': return KIND.RAIL;
    case 'WALK': return KIND.WALK;
    default: return KIND.OTHER;
  }
}

var KIND_WORD = ['Bus', 'Streetcar', 'Subway', 'Train', 'Transit'];

// The stop name without the side-of-street or platform part, so both directions at a corner
// (and every platform of a station) become one entry on the watch.
function baseName(name) {
  var n = (name || '').trim();
  if (/Platform/.test(n)) { n = n.replace(/\s*-\s*[^-]*Platform.*$/, '').replace(/\s+(LRT|Subway|Streetcar|Bus)?\s*Platform.*$/i, ''); }
  // "Keele St at Four Winds Dr - Finch West Station" is a street stop that serves a station.
  if (/ at /.test(n)) { n = n.replace(/\s+-\s+[^-]*St(ation|n)\.?$/i, ''); }
  n = n.replace(/\s+(North|South|East|West)\s+Side\b/i, '')
       .replace(/\s+(North|South|East|West)bound\b/i, '');
  return n;
}

// Turns "Spadina Ave at King St West" into "Spadina Ave / King St W" so it fits two lines.
function shortName(name) {
  return (name || '')
    .replace(/ at /g, ' / ')
    .replace(/\bSt West\b/g, 'St W').replace(/\bSt East\b/g, 'St E')
    .replace(/\bAve West\b/g, 'Ave W').replace(/\bAve East\b/g, 'Ave E')
    .replace(/\bRd West\b/g, 'Rd W').replace(/\bRd East\b/g, 'Rd E')
    .replace(/\bStation\b/g, 'Stn')
    .replace(/\s+/g, ' ').trim();
}

// map/stops answer -> nearest groups: [{name, ids:[stopId], lat, lon, dist, kinds:{}}]
function groupStops(places, here, max) {
  var groups = {};
  arr(places).forEach(function (p) {
    if (!p || !p.stopId || typeof p.lat !== 'number') { return; }
    var modes = arr(p.modes);
    var subway = modes.indexOf('SUBWAY') >= 0 || modes.indexOf('METRO') >= 0;
    var key = (subway ? 'S:' : '') + baseName(p.name).toLowerCase();
    var d = distance(here, p);
    var g = groups[key];
    if (!g) {
      g = groups[key] = { name: baseName(p.name), ids: [], names: {}, lat: p.lat, lon: p.lon, dist: d, kinds: {}, subway: subway };
    }
    if (g.ids.indexOf(p.stopId) < 0) { g.ids.push(p.stopId); g.names[p.stopId] = p.name; }
    if (d < g.dist) { g.dist = d; g.lat = p.lat; g.lon = p.lon; }
    modes.forEach(function (m) { g.kinds[kindOfMode(m)] = true; });
  });
  var list = Object.keys(groups).map(function (k) { return groups[k]; });
  // Interchanges where each line's platforms carry their own name (Bloor and Yonge) become one.
  list.sort(function (a, b) { return a.dist - b.dist; });
  for (var i = 0; i < list.length; i++) {
    for (var j = i + 1; j < list.length; j++) {
      var a = list[i], b = list[j];
      if (!a.subway || !b.subway || distance(a, b) > 200) { continue; }
      if (a.name !== b.name && a.name.indexOf(b.name.replace(/ Station$/, '')) < 0) {
        a.name = (a.name.replace(/ Station$/, '') + '-' + b.name).replace(/^Yonge-Bloor/, 'Bloor-Yonge');
      }
      b.ids.forEach(function (id) { a.ids.push(id); a.names[id] = b.names[id]; });
      Object.keys(b.kinds).forEach(function (k) { a.kinds[k] = true; });
      list.splice(j, 1);
      j--;
    }
  }
  // A subway station beats a bus stop a little further away: people walk further for trains.
  list.sort(function (a, b) { return score(a) - score(b); });
  return list.slice(0, max || 8);
}
function score(g) { return g.dist - (g.kinds[KIND.SUBWAY] || g.kinds[KIND.RAIL] ? 150 : 0); }

function stopSub(g) {
  var kinds = Object.keys(g.kinds).map(Number).sort();
  var what = kinds.length ? kinds.map(function (k) { return KIND_WORD[k] || 'Transit'; }).join(' + ') : 'Stop';
  return Math.round(g.dist) + ' m · ' + what;
}

// ---------- route colours (64-colour watch, so bold and distinct) ----------

var SUBWAY_COLOURS = { '1': 'FFCC00', '2': '00A651', '3': '0082C9', '4': 'A1237E', '5': 'FF8000', '6': '8A8C8E' };

function ttcColour(route, kind) {
  if (kind === KIND.SUBWAY) { return SUBWAY_COLOURS[route] || 'AAAAAA'; }
  var n = parseInt(route, 10);
  if (n >= 300 && n < 400) { return '0055AA'; }   // overnight network
  if (n >= 900 && n < 1000) { return '00AA55'; }   // express
  return 'FF0000';
}

function hexToInt(h) {
  h = (h || '').replace('#', '');
  return /^[0-9a-fA-F]{6}$/.test(h) ? parseInt(h, 16) : -1;
}

function colourFor(route, kind, gtfsColour, ttc) {
  if (ttc) { return hexToInt(ttcColour(route, kind)); }
  var c = hexToInt(gtfsColour);
  // White or near-black route colours vanish on the watch; fall back to a mode colour.
  if (c < 0 || c === 0xFFFFFF || c < 0x202020) {
    return [0xFF0000, 0xFF0000, 0xFFAA00, 0x00AA55, 0x5555AA][kind] || 0x5555AA;
  }
  return c;
}

// ---------- headsigns ----------

// "East - 504 King towards Broadview Station" -> {dir: "East", to: "Broadview Station", name: "King"}
function splitTTCHeadsign(h) {
  var out = { dir: '', to: '', name: '' };
  var m = (h || '').match(/^(North|South|East|West)\s*-\s*(.*)$/i);
  var rest = h || '';
  if (m) { out.dir = m[1]; rest = m[2]; }
  var t = rest.match(/^(\S+)\s+(.*?)\s+towards\s+(.*)$/i);
  if (t) { out.name = t[2]; out.to = t[3]; } else { out.to = rest; }
  out.to = out.to.replace(/\s+Station$/, ' Stn');
  return out;
}

// GO: "Union Station GO 21:17 - Aldershot GO 22:27" -> "Aldershot GO"
function cleanHeadsign(h) {
  var s = (h || '').replace(/\s+\d{1,2}:\d{2}/g, '');
  var parts = s.split(' - ');
  if (parts.length === 2 && /GO|Station/.test(parts[0])) { s = parts[1]; }
  s = s.replace(/^\d+[A-Z]?\s*-\s*/, '').replace(/\s+Station$/, ' Stn');
  return s.trim();
}

// ---------- departures ----------
// A departure row: {route, to, sub, epoch (s), live, kind, colour, key}

// UmoIQ "predictions" answer for one stop code.
function parseUmo(json, nowS) {
  var out = [];
  arr(json && json.predictions).forEach(function (p) {
    arr(p.direction).forEach(function (d) {
      arr(d.prediction).forEach(function (x) {
        var epoch = Math.round(Number(x.epochTime) / 1000);
        if (!epoch || epoch < nowS - 30) { return; }
        var h = splitTTCHeadsign(d.title);
        var route = String(x.branch || p.routeTag || '').replace(/[^0-9A-Z]/gi, '');
        var routeNum = String(p.routeTag || route);
        var kind = /^(5\d\d|30[1456]|310)$/.test(routeNum) ? KIND.STREETCAR : KIND.BUS;
        out.push({
          route: route || routeNum, to: h.to || d.title, sub: (h.dir ? h.dir + 'bound' : '') ,
          name: h.name || (p.routeTitle || '').replace(/^\d+-/, ''),
          epoch: epoch, live: x.affectedByLayover !== 'true', kind: kind,
          colour: colourFor(routeNum, kind, null, true), key: 'umo' + (x.tripTag || '') + routeNum
        });
      });
    });
  });
  return out;
}

// Line 1 is a U: which way a platform's trains end up depends on the side of the U it is on.
var UNIVERSITY_SIDE = /^(St Andrew|Osgoode|St Patrick|Queen's Park|Museum|St George|Spadina|Dupont|St Clair West|Cedarvale|Eglinton West|Glencairn|Lawrence West|Yorkdale|Wilson|Sheppard West|Downsview Park|Finch West|York University|Pioneer Village|Highway 407|Vaughan)/;
var LINE_ENDS = {
  '2': { East: 'Kennedy', West: 'Kipling' },
  '4': { East: 'Don Mills', West: 'Sheppard-Yonge' },
  '5': { East: 'Kennedy', West: 'Mount Dennis' },
  '6': { East: 'Finch West', West: 'Humber College' }
};

// Where a train from this platform is heading, from the platform's own name.
function platformHeading(route, platformName, feedDir) {
  var name = platformName || '';
  var towards = (name.match(/Towards\s+(.+)$/i) || [])[1];
  var dir = (name.match(/(North|South|East|West)bound/i) || [])[1] || '';
  // Platforms without a direction in their name (the LRT ones): trust the feed on a straight line.
  if (!dir && route !== '1' && feedDir) { dir = feedDir; }
  dir = dir ? dir.charAt(0).toUpperCase() + dir.slice(1).toLowerCase() : '';
  var to = '';
  if (towards) { to = towards.replace(/Vaughan Metropolitan Centre/, 'Vaughan'); }
  else if (route === '1' && dir) {
    var uni = UNIVERSITY_SIDE.test(baseName(name));
    to = (dir === 'North') === uni ? 'Vaughan' : 'Finch';
  } else if (LINE_ENDS[route] && dir) { to = LINE_ENDS[route][dir] || ''; }
  return { to: to.replace(/\s+Station$/, ''), dir: dir };
}

// gtfsrt.ttc.ca/trips/subway?format=text (protobuf text format). Returns arrivals at the
// platforms in `platforms` ({stopId: platform name}).
function parseSubway(text, platforms, nowS) {
  var want = {};
  Object.keys(platforms || {}).forEach(function (id) { want[ttcCode(id)] = platforms[id]; });
  var out = [];
  String(text || '').split(/\nentity \{/).forEach(function (b) {
    var route = (b.match(/route_id: "([^"]+)"/) || [])[1];
    var trip = (b.match(/trip_id: "([^"]+)"/) || [])[1] || '';
    var feedDir = (b.match(/id: "[^"|]*\|(North|South|East|West)/) || [])[1] || '';
    if (!route) { return; }
    var re = /stop_id: "(\d+)"[\s\S]*?(?:arrival|departure) \{\s*time: (\d+)/g, m, seen = {};
    while ((m = re.exec(b))) {
      var id = m[1], t = Number(m[2]);
      if (want[id] === undefined || seen[id] || t < nowS - 30 || t > nowS + 3 * 3600) { continue; }
      seen[id] = true;
      var h = platformHeading(route, want[id], feedDir);
      out.push({
        route: route, to: h.to || (h.dir ? h.dir + 'bound' : 'Line ' + route),
        sub: h.dir ? h.dir + 'bound' : '', name: 'Line ' + route,
        epoch: t, live: true, kind: KIND.SUBWAY, colour: colourFor(route, KIND.SUBWAY, null, true),
        key: 'sub' + trip + id
      });
    }
  });
  return out;
}

// "2026-12-13 21:47:00" in Toronto time (the phone's clock zone) -> epoch seconds.
function goTime(t) {
  var m = String(t || '').match(/(\d{4})-(\d\d)-(\d\d)[ T](\d\d):(\d\d)(?::(\d\d))?/);
  if (!m) { return 0; }
  return Math.round(new Date(+m[1], +m[2] - 1, +m[3], +m[4], +m[5], +(m[6] || 0)).getTime() / 1000);
}

// Metrolinx Open Data API Stop/NextService/{code}: live GO train and bus times with platforms.
function parseGoNext(json, nowS, stopId) {
  var out = [];
  arr(json && json.NextService && json.NextService.Lines).forEach(function (l) {
    var sched = goTime(l.ScheduledDepartureTime), comp = goTime(l.ComputedDepartureTime);
    var epoch = comp || sched;
    if (!epoch || epoch < nowS - 30 || epoch > nowS + 3 * 3600) { return; }
    // Metrolinx fills ComputedDepartureTime even for trips it isn't tracking; Status 'M' means the
    // train or bus is moving and tracked, so only that (or a changed time) counts as live.
    var live = l.Status === 'M' || (!!comp && !!sched && comp !== sched);
    var kind = l.ServiceType === 'B' ? KIND.BUS : KIND.RAIL;
    var plat = l.ActualPlatform || l.ScheduledPlatform || '';
    var to = String(l.DirectionName || l.LineName || '').replace(/^\w+\s*-\s*/, '');
    out.push({
      route: String(l.LineCode || ''), to: to, sub: plat ? 'Platform ' + plat : (l.LineName || ''),
      name: l.LineName || '', epoch: epoch, live: live, delay: live && comp && sched ? Math.floor((comp - sched) / 60) : 0,
      platform: plat, kind: kind, colour: colourFor(l.LineCode, kind, null, false),
      key: 'go' + (l.TripNumber || '') + (stopId || ''), trip: String(l.TripNumber || '')
    });
  });
  return out;
}

// Transitous stoptimes answer.
function parseStoptimes(json, nowS) {
  var out = [];
  arr(json && json.stopTimes).forEach(function (s) {
    var p = s.place || {};
    var when = p.departure || p.arrival;
    if (!when || s.cancelled || s.tripCancelled) { return; }
    var epoch = Math.round(Date.parse(when) / 1000);
    if (epoch < nowS - 30) { return; }
    // A trip that ends at this stop is an arrival, not a departure.
    if (s.tripTo && s.tripTo.stopId === p.stopId) { return; }
    var kind = kindOfMode(s.mode);
    var ttc = isTTC(p.stopId);
    if (epoch > nowS + 3 * 3600) { return; }
    var route = s.routeShortName || s.displayName || s.tripShortName || '';
    if (route.length > 5) { route = route.split(/\s+/)[0].substring(0, 5); }
    var h = ttc ? splitTTCHeadsign(s.headsign) : null;
    var to = ttc ? h.to : cleanHeadsign(s.headsign || (s.tripTo && s.tripTo.name) || s.routeLongName);
    var sched = Date.parse(p.scheduledDeparture || p.scheduledArrival || when) / 1000;
    var track = p.track || p.scheduledTrack || '';
    out.push({
      route: route, to: to,
      sub: ttc ? (h.dir ? h.dir + 'bound' : '') : (track ? 'Platform ' + track : (s.agencyName || '')),
      name: s.routeLongName || '', epoch: epoch, live: !!s.realTime,
      delay: s.realTime ? Math.round((epoch - sched) / 60) : 0, platform: track, kind: kind,
      colour: colourFor(route, kind, s.routeColor, ttc), key: 'mt' + (s.tripId || '') + p.stopId,
      trip: s.tripShortName || ''
    });
  });
  return out;
}

function mergeDepartures(lists, max) {
  var seen = {}, all = [], liveTrips = {};
  lists.forEach(function (l) { arr(l).forEach(function (d) { if (d.live && d.trip) { liveTrips[d.route + d.trip] = true; } }); });
  lists.forEach(function (l) {
    arr(l).forEach(function (d) {
      if (seen[d.key]) { return; }
      // The same GO trip from the timetable, when a live copy of it is already in the list.
      if (!d.live && d.trip && liveTrips[d.route + d.trip]) { return; }
      seen[d.key] = true;
      all.push(d);
    });
  });
  all.sort(function (a, b) { return a.epoch - b.epoch; });
  return all.slice(0, max || 12);
}

// ---------- places ----------

function placeLabel(m) {
  var areas = arr(m.areas).filter(function (a) { return a.adminLevel >= 8 && !a.matched; })
                .map(function (a) { return a.name; });
  var street = m.street ? (m.houseNumber ? m.houseNumber + ' ' : '') + m.street : '';
  return { title: m.type === 'STOP' ? titleCase(m.name) : (m.name || street),
           sub: (m.type === 'STOP' ? 'Stop' : (street && street !== m.name ? street : (areas[0] || ''))) };
}
function titleCase(s) {
  return /[a-z]/.test(s) ? s : String(s).toLowerCase().replace(/\b\w/g, function (c) { return c.toUpperCase(); });
}

// Geocode answers, nearest-relevant first, within 200 km of `near`.
function parseGeocode(json, near) {
  return arr(json).filter(function (m) {
    return typeof m.lat === 'number' && (!near || distance(near, m) < 200000);
  }).map(function (m) {
    var l = placeLabel(m);
    return { title: l.title, sub: l.sub, lat: m.lat, lon: m.lon };
  });
}

// ---------- trips ----------

function legLabel(l) {
  var kind = kindOfMode(l.mode);
  var r = l.routeShortName || l.displayName || l.tripShortName || '';
  if (kind === KIND.SUBWAY && /^\d$/.test(r)) { return 'Line ' + r; }
  return r || KIND_WORD[kind] || l.mode;
}

function clock(epoch) {
  var d = new Date(epoch * 1000);
  var h = d.getHours(), m = d.getMinutes();
  return h + ':' + (m < 10 ? '0' : '') + m;
}

// plan answer -> [{title, sub, start, end, steps:[...]}]
function parsePlan(json) {
  var out = [];
  arr(json && json.itineraries).forEach(function (it) {
    var legs = arr(it.legs);
    var transit = legs.filter(function (l) { return kindOfMode(l.mode) !== KIND.WALK; });
    var start = Math.round(Date.parse(it.startTime) / 1000), end = Math.round(Date.parse(it.endTime) / 1000);
    var mins = Math.round((end - start) / 60);
    var title = transit.length ? transit.map(function (l) { var r = legLabel(l); return r.replace(/^Line /, 'L'); }).join(' › ') : 'Walk';
    var firstRide = transit[0];
    var board = firstRide ? Math.round(Date.parse(firstRide.startTime) / 1000) : start;
    out.push({
      title: title,
      sub: clock(start) + '–' + clock(end) + ' · ' + mins + ' min',
      start: start, end: end, board: board,
      steps: legsToSteps(legs, end)
    });
  });
  arr(json && json.direct).forEach(function (it) {
    var legs = arr(it.legs);
    if (!legs.length || legs[0].mode !== 'WALK') { return; }
    var start = Math.round(Date.parse(it.startTime) / 1000), end = Math.round(Date.parse(it.endTime) / 1000);
    var mins = Math.round((end - start) / 60);
    if (mins > 45) { return; }
    out.push({ title: 'Walk', sub: mins + ' min · ' + km(legs[0].distance), start: start, end: end,
               board: start, steps: legsToSteps(legs, end) });
  });
  return out;
}

function km(m) { return !m ? '' : (m < 950 ? Math.round(m / 10) * 10 + ' m' : (m / 1000).toFixed(1) + ' km'); }

// A step row: {kind, route, title, sub, epoch, colour}
function legsToSteps(legs, end) {
  var steps = [];
  legs.forEach(function (l, i) {
    var kind = kindOfMode(l.mode);
    var t0 = Math.round(Date.parse(l.startTime) / 1000), t1 = Math.round(Date.parse(l.endTime) / 1000);
    var toName = l.to && l.to.name;
    if (kind === KIND.WALK) {
      var mins = Math.max(1, Math.round((t1 - t0) / 60));
      var last = i === legs.length - 1;
      steps.push({ kind: KIND.WALK, route: '', colour: 0x555555, epoch: t0, end: t1, at: pt(l.to), toName: toName,
                   title: 'Walk ' + mins + ' min',
                   sub: (last || toName === 'END' ? 'to your destination' : 'to ' + shortName(baseName(toName))) +
                        (l.distance ? ' · ' + km(l.distance) : '') });
      return;
    }
    var ttc = /TTC/.test(l.agencyName || '') || isTTC(l.from && l.from.stopId);
    var r = l.routeShortName || l.displayName || '';
    var head = ttc ? splitTTCHeadsign(l.headsign).to : cleanHeadsign(l.headsign);
    var n = arr(l.intermediateStops).length + 1;
    steps.push({ kind: kind, route: r, colour: colourFor(r, kind, l.routeColor, ttc), epoch: t0, board: true,
                 stopId: l.from && l.from.stopId, stopName: l.from && l.from.name, trip: l.tripShortName || '', at: pt(l.from),
                 title: (kind === KIND.SUBWAY ? 'Line ' + r : r + (l.routeLongName ? ' ' + l.routeLongName : '')) +
                        (head ? ' to ' + head : ''),
                 platform: (l.from && (l.from.track || l.from.scheduledTrack)) || '',
                 sub: 'Board at ' + shortName(baseName(l.from && l.from.name)) },
               { kind: kind, route: r, colour: colourFor(r, kind, l.routeColor, ttc), epoch: t1, alight: true,
                 at: pt(l.to), from: pt(l.from), stopName: toName,
                 before: pt(arr(l.intermediateStops).length ? arr(l.intermediateStops)[arr(l.intermediateStops).length - 1] : null),
                 // Every stop the ride makes after boarding, the last being where to get off, for
                 // the live "stops left" count.
                 stops: arr(l.intermediateStops).concat([l.to]).map(function (p) {
                   var q = pt(p);
                   if (q) { q.t = Math.round(Date.parse(p.arrival || p.departure || l.endTime) / 1000) || t1; }
                   return q;
                 }).filter(Boolean),
                 title: 'Get off at ' + shortName(baseName(toName)),
                 sub: n + (n === 1 ? ' stop' : ' stops') + ' · ' + Math.round((t1 - t0) / 60) + ' min ride' });
  });
  var lastLeg = legs[legs.length - 1];
  steps.push({ kind: KIND.ARRIVE, route: '', colour: 0x00AA55, epoch: end, title: 'Arrive', sub: 'at ' + clock(end),
               at: pt(lastLeg && lastLeg.to) });
  return steps;
}

function pt(p) { return p && typeof p.lat === 'number' ? { lat: p.lat, lon: p.lon } : null; }

// ---------- trip mode ----------
// Follows the rider along a planned trip from GPS fixes (and the clock where GPS can't see, like
// in the subway) and says when to act. update() returns null or
// {step, alert, text} where alert is one of ALERT.

var ALERT = { NONE: 0, AT_STOP: 1, ON_BOARD: 2, GET_OFF_NEXT: 3, OFF: 4, ARRIVED: 5 };
var NEAR_STOP_M = 60, LEFT_STOP_M = 150, NEXT_STOP_M = 150, ALIGHT_EARLY_S = 120;
// A fix counts as "at" a stop within this many metres. Phone GPS downtown is often 30-60 m off,
// and a station's stop point can sit well inside it, so a poor fix widens the circle.
function nearM(fix) { return Math.max(NEAR_STOP_M, Math.min(150, ((fix && fix.acc) || 0) + 30)); }

function newTracker(steps) {
  var t = { steps: steps, cur: 0, warned: {}, done: false, passed: {} };
  // A trip that starts with a ride means the rider is already at the stop.
  return t;
}

function stepPoint(s) { return s && s.at; }

function advance(t, to, alert, text) {
  t.cur = to;
  return { step: to, alert: alert, text: text };
}

function boardText(s, nowS) {
  var m = Math.max(0, Math.round((s.epoch - nowS) / 60));
  return (s.route || 'Ride') + (m <= 0 ? ' due now' : ' in ' + m + ' min') + (s.live ? '' : ' (sched)') +
         (s.platform ? ' \u00b7 Platform ' + s.platform : '');
}

function update(t, fix, nowS) {
  if (t.done) { return null; }
  var s = t.steps[t.cur], next = t.steps[t.cur + 1];
  if (!s) { return null; }
  var d = function (p) { return fix && p ? distance(fix, p) : Infinity; };

  if (s.kind === KIND.WALK) {
    // Walking to a stop: arriving there makes the boarding step current.
    var near = nearM(fix);
    if (next && next.board && d(next.at) < near) {
      return advance(t, t.cur + 1, ALERT.AT_STOP, 'At ' + shortName(baseName(next.stopName)) + '. ' + boardText(next, nowS));
    }
    // GPS never put us at the stop (big station, poor fix, phone asleep): go by the clock.
    // Two minutes before the ride leaves, the boarding step comes up; once it has left, we
    // assume the rider is on it.
    if (next && next.board && t.steps[t.cur + 2] && nowS > next.epoch + 90 &&
        (!fix || fix.stale || d(next.at) > LEFT_STOP_M)) {
      return advance(t, t.cur + 2, ALERT.ON_BOARD, 'On board? Get off at ' + shortName(baseName(t.steps[t.cur + 2].stopName)));
    }
    if (next && next.board && nowS >= next.epoch - 120 && (!fix || fix.stale || d(next.at) < 400)) {
      return advance(t, t.cur + 1, ALERT.AT_STOP, boardText(next, nowS) + ' from ' + shortName(baseName(next.stopName)));
    }
    if (next && next.kind === KIND.ARRIVE && d(next.at) < near * 1.5) {
      t.done = true;
      return advance(t, t.cur + 1, ALERT.ARRIVED, 'You have arrived');
    }
    // Walked past the stop and already moving fast: probably on board.
    if (next && next.board && t.steps[t.cur + 2] && d(next.at) < 2000 && fix && fix.speed > 6 && nowS > next.epoch - 60) {
      return advance(t, t.cur + 2, ALERT.ON_BOARD, 'On board. Get off at ' + shortName(baseName(t.steps[t.cur + 2].stopName)));
    }
    return null;
  }
  if (s.board) {
    var ride = t.steps[t.cur + 1];
    // Moving away from the stop after the departure time: on board.
    var away = d(s.at);
    var left = away !== Infinity && (away > Math.max(LEFT_STOP_M, nearM(fix) + 60) || (away > nearM(fix) && fix.speed > 4));
    var timeGone = nowS > s.epoch + 90;
    if ((left && nowS > s.epoch - 120) || (timeGone && (!fix || d(s.at) > LEFT_STOP_M || fix.stale))) {
      return advance(t, t.cur + 1, ALERT.ON_BOARD, 'On board. Get off at ' + shortName(baseName(ride.stopName)));
    }
    return null;
  }
  if (s.alight) {
    var stopName = shortName(baseName(s.stopName));
    if (d(s.at) < nearM(fix) && nowS > s.epoch - 600) {
      var after = t.steps[t.cur + 1];
      if (after && after.kind === KIND.ARRIVE) { t.done = true; return advance(t, t.cur + 1, ALERT.ARRIVED, 'You have arrived'); }
      return advance(t, t.cur + 1, ALERT.OFF, after ? after.title + (after.sub ? ', ' + after.sub : '') : 'Off');
    }
    if (!t.warned[t.cur]) {
      var nearBefore = s.before && d(s.before) < NEXT_STOP_M;
      var nearEnd = !s.before && d(s.at) < 400;
      var byClock = nowS >= s.epoch - ALIGHT_EARLY_S;   // underground or no fix: go by the clock
      if (nearBefore || nearEnd || byClock) {
        t.warned[t.cur] = true;
        return { step: t.cur, alert: ALERT.GET_OFF_NEXT, text: 'Get off next: ' + stopName };
      }
    }
    // No fix for a while (subway), or the fix never came close to the stop: move on a minute
    // after the planned arrival if we're anywhere near it, and ten minutes after it regardless.
    if ((nowS > s.epoch + 60 && (!fix || fix.stale || d(s.at) < 400)) || nowS > s.epoch + 600) {
      var nx = t.steps[t.cur + 1];
      if (nx && nx.kind === KIND.ARRIVE) { t.done = true; return advance(t, t.cur + 1, ALERT.ARRIVED, 'You have arrived'); }
      return advance(t, t.cur + 1, ALERT.OFF, nx ? nx.title : 'Off');
    }
    return null;
  }
  return null;
}

// Stops left on the ride being followed, counting the one to get off at: by GPS, the stop the
// rider is nearest to (never going back), and by the clock, the stops already due. -1 when the
// current step isn't a ride.
function stopsLeft(t, fix, nowS) {
  var s = t.steps[t.cur];
  if (s && s.board) { s = t.steps[t.cur + 1]; }
  if (!s || !s.alight || !s.stops || !s.stops.length) { return -1; }
  var k = t.cur + (t.steps[t.cur].board ? 1 : 0);
  var passed = t.passed[k] || 0;
  var onRide = !t.steps[t.cur].board;
  if (onRide && fix && !fix.stale) {
    var best = -1, bestD = Math.max(250, nearM(fix) * 2);
    s.stops.forEach(function (p, i) { var dd = distance(fix, p); if (dd < bestD) { bestD = dd; best = i; } });
    // At (or just past) stop i: that stop is no longer ahead.
    if (best >= 0 && best + 1 > passed) { passed = best + 1 - (bestD > nearM(fix) ? 1 : 0); }
  }
  if (onRide) {
    var due = 0;
    s.stops.forEach(function (p) { if (p.t && p.t < nowS - 30) { due++; } });
    // The clock only fills in where GPS can't see (fix missing or stale).
    if ((!fix || fix.stale) && due > passed) { passed = due; }
  }
  passed = Math.min(Math.max(passed, t.passed[k] || 0), s.stops.length);
  t.passed[k] = passed;
  return s.stops.length - passed;
}

// The live departure that is the planned ride: same route, closest to the planned time.
// A step's second line for the watch, with the platform when one is known:
// "Board at Union Stn · Platform 5". The platform is kept even when the line is cut.
function stepSub(step, max) {
  var sub = String(step.sub || '');
  if (!step.platform) { return sub.length > max ? sub.substring(0, max - 1) + '…' : sub; }
  var tail = ' · Platform ' + step.platform;
  var room = max - tail.length;
  return (sub.length > room ? sub.substring(0, room - 1) + '…' : sub) + tail;
}

function matchRide(step, deps) {
  var best = null, bestGap = 20 * 60;
  arr(deps).forEach(function (d) {
    var sameRoute = d.route === step.route || (step.trip && d.trip === step.trip);
    if (!sameRoute) { return; }
    var gap = Math.abs(d.epoch - step.planned);
    if (gap < bestGap) { best = d; bestGap = gap; }
  });
  return best;
}

module.exports = {
  ALERT: ALERT, newTracker: newTracker, update: update, stopsLeft: stopsLeft,
  isGO: isGO, goCode: goCode, parseGoNext: parseGoNext, goTime: goTime, matchRide: matchRide, stepSub: stepSub,
  KIND: KIND, distance: distance, box: box, isTTC: isTTC, ttcCode: ttcCode, baseName: baseName,
  shortName: shortName, groupStops: groupStops, stopSub: stopSub, parseUmo: parseUmo,
  parseSubway: parseSubway, platformHeading: platformHeading, parseStoptimes: parseStoptimes, mergeDepartures: mergeDepartures,
  parseGeocode: parseGeocode, parsePlan: parsePlan, clock: clock, splitTTCHeadsign: splitTTCHeadsign,
  cleanHeadsign: cleanHeadsign, kindOfMode: kindOfMode
};
