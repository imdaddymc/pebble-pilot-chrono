// Turns a `weather/location` update from the Pebble app's weather plugin into
// what the watch draws. Kept free of Pebble calls so tools/test_weather.js can
// run it in Node.

// Weather icon codes understood by the watch (see WeatherIcon in quadrant.c).
var ICON = { CLEAR_DAY: 0, CLEAR_NIGHT: 1, PARTLY: 2, CLOUDY: 3, RAIN: 5, SNOW: 6 };

var DAY_S = 24 * 60 * 60;

function mod(a, n) { return ((a % n) + n) % n; }

// Compares times of day, so a forecast fetched yesterday still answers right.
function isDay(properties, nowS) {
  var rise = properties.sunrise && properties.sunrise.timestamp;
  var set = properties.sunset && properties.sunset.timestamp;
  if (!rise || !set) { return true; }
  return mod(nowS - rise.value, DAY_S) < mod(set.value - rise.value, DAY_S);
}

function iconFor(code, day) {
  switch (code) {
    case 'sun': return day ? ICON.CLEAR_DAY : ICON.CLEAR_NIGHT;
    case 'partly_cloudy': return day ? ICON.PARTLY : ICON.CLOUDY;
    case 'light_rain':
    case 'heavy_rain':
    case 'rain_and_snow': return ICON.RAIN;
    case 'light_snow':
    case 'heavy_snow': return ICON.SNOW;
    default: return ICON.CLOUDY;
  }
}

// unit is 'c' or 'f', from the settings page. The reading says which it is in.
function convert(reading, unit) {
  var fahrenheit = /F/.test(reading.unit || '');
  var value = reading.value;
  if (unit === 'f' && !fahrenheit) { value = value * 9 / 5 + 32; }
  if (unit !== 'f' && fahrenheit) { value = (value - 32) * 5 / 9; }
  return Math.round(value);
}

// The message for the watch, or null when there is no temperature to show.
// The first instance is the first weather location in the Pebble app.
function toMessage(envelope, unit, nowS) {
  var place = envelope && envelope.instances && envelope.instances[0];
  var p = place && place.properties;
  var temp = p && p.temperature && p.temperature.numericValue;
  if (!temp || typeof temp.value !== 'number') { return null; }
  var code = p.condition_code && (p.condition_code.longText || p.condition_code.shortText);
  return {
    Temperature: convert(temp, unit),
    WeatherIcon: iconFor(code && code.text, isDay(p, nowS))
  };
}

module.exports = { ICON: ICON, toMessage: toMessage };
