var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var weather = require('./weather');
// Clay builds the settings page and sends the values to the watch.
var clay = new Clay(clayConfig);

var subscription = null;
var lastSent = '';

function settings() {
  try {
    return JSON.parse(localStorage.getItem('clay-settings')) || {};
  } catch (e) {
    return {};
  }
}

function onWeather(envelope) {
  var msg = weather.toMessage(envelope, settings().TempUnit, Date.now() / 1000);
  if (!msg) {
    console.log('weather: no reading; add a weather location in the Pebble app');
    return;
  }
  // Each message wakes the watch's radio, so repeats are dropped.
  var key = JSON.stringify(msg);
  if (key === lastSent) { return; }
  lastSent = key;
  Pebble.sendAppMessage(msg, function () {}, function () { lastSent = ''; });
}

// Reads whichever weather plugin the user chose in the Pebble app (its own by
// default). Subscribing again always gets the current reading back, so this
// also answers the watch when it wants a refresh.
function updateWeather() {
  if (subscription) {
    subscription.unsubscribe();
    subscription = null;
  }
  lastSent = '';
  if (settings().ShowWeather === false) { return; }
  if (typeof Pebble.subscribeToSource !== 'function') {
    console.log('weather: needs Pebble app 2.0.0 or later');
    return;
  }
  subscription = Pebble.subscribeToSource({
    category: 'weather',
    item: 'location',
    properties: ['temperature', 'condition_code', 'sunrise', 'sunset'],
    limit: 1,
    onData: onWeather,
    onError: function (err) { console.log('weather: ' + err.code + ' ' + (err.message || '')); }
  });
}

Pebble.addEventListener('ready', updateWeather);
Pebble.addEventListener('appmessage', function (e) {
  if (e.payload && (e.payload.WeatherReq !== undefined || e.payload.WEATHER_REQ !== undefined)) {
    updateWeather();
  }
});
// Settings may have changed the unit or turned weather on; Clay saves first.
Pebble.addEventListener('webviewclosed', function () { setTimeout(updateWeather, 500); });
