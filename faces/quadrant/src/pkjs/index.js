var Clay = require('@rebble/clay');
var clayConfig = require('./config');
// Clay builds the settings page and sends the values to the watch.
var clay = new Clay(clayConfig);

// Weather icon codes understood by the watch (see WeatherIcon in quadrant.c).
var ICON = { CLEAR_DAY: 0, CLEAR_NIGHT: 1, PARTLY: 2, CLOUDY: 3, FOG: 4, RAIN: 5, SNOW: 6, STORM: 7 };

function settings() {
  try {
    return JSON.parse(localStorage.getItem('clay-settings')) || {};
  } catch (e) {
    return {};
  }
}

function iconFor(code, isDay) {
  // WMO weather codes as used by Open-Meteo.
  if (code === 0 || code === 1) { return isDay ? ICON.CLEAR_DAY : ICON.CLEAR_NIGHT; }
  if (code === 2) { return isDay ? ICON.PARTLY : ICON.CLOUDY; }
  if (code === 3) { return ICON.CLOUDY; }
  if (code === 45 || code === 48) { return ICON.FOG; }
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) { return ICON.SNOW; }
  if (code >= 95) { return ICON.STORM; }
  if (code >= 51 && code <= 82) { return ICON.RAIN; }
  return ICON.CLOUDY;
}

function fetchWeather(lat, lon) {
  var s = settings();
  if (s.ShowWeather === false) { return; }
  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lat.toFixed(2) +
    '&longitude=' + lon.toFixed(2) + '&current=temperature_2m,weather_code,is_day' +
    (s.TempUnit === 'f' ? '&temperature_unit=fahrenheit' : '');
  var xhr = new XMLHttpRequest();
  xhr.onload = function () {
    try {
      var cur = JSON.parse(xhr.responseText).current;
      Pebble.sendAppMessage({
        Temperature: Math.round(cur.temperature_2m),
        WeatherIcon: iconFor(cur.weather_code, cur.is_day === 1)
      });
    } catch (e) {
      console.log('weather parse failed: ' + e);
    }
  };
  xhr.onerror = function () { console.log('weather request failed'); };
  xhr.open('GET', url);
  xhr.send();
}

function updateWeather() {
  navigator.geolocation.getCurrentPosition(function (pos) {
    localStorage.setItem('last-location', JSON.stringify([pos.coords.latitude, pos.coords.longitude]));
    fetchWeather(pos.coords.latitude, pos.coords.longitude);
  }, function () {
    var last = JSON.parse(localStorage.getItem('last-location') || 'null');
    if (last) { fetchWeather(last[0], last[1]); }
  }, { timeout: 15000, maximumAge: 30 * 60 * 1000 });
}

Pebble.addEventListener('ready', updateWeather);
Pebble.addEventListener('appmessage', function (e) {
  if (e.payload && (e.payload.WeatherReq !== undefined || e.payload.WEATHER_REQ !== undefined)) {
    updateWeather();
  }
});
// Settings may have changed the unit or turned weather on; Clay saves first.
Pebble.addEventListener('webviewclosed', function () { setTimeout(updateWeather, 500); });
