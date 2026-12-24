// node tools/test_weather.js
var assert = require('assert');
var weather = require('../src/pkjs/weather');
var ICON = weather.ICON;

var RISE = 1798200000, SET = RISE + 9 * 3600, NOON = RISE + 4 * 3600, NIGHT = SET + 3600;

function envelope(value, unit, code) {
  return { instances: [{ instanceId: 'a', properties: {
    temperature: { numericValue: { value: value, unit: unit } },
    condition_code: { longText: { text: code } },
    sunrise: { timestamp: { value: RISE } },
    sunset: { timestamp: { value: SET } }
  } }] };
}
function check(env, unit, now, temp, icon) {
  assert.deepStrictEqual(weather.toMessage(env, unit, now), { Temperature: temp, WeatherIcon: icon });
}

check(envelope(18, '°C', 'sun'), 'c', NOON, 18, ICON.CLEAR_DAY);
check(envelope(18, '°C', 'sun'), undefined, NIGHT, 18, ICON.CLEAR_NIGHT);
check(envelope(-5, '°C', 'heavy_snow'), 'f', NOON, 23, ICON.SNOW);
check(envelope(23, '°F', 'light_rain'), 'c', NOON, -5, ICON.RAIN);
check(envelope(70, '°F', 'partly_cloudy'), 'f', NIGHT, 70, ICON.CLOUDY);
check(envelope(0, '°C', 'unknown'), 'c', NOON, 0, ICON.CLOUDY);
// A day-old forecast still knows day from night.
check(envelope(1, '°C', 'sun'), 'c', NOON + 86400, 1, ICON.CLEAR_DAY);
check(envelope(1, '°C', 'sun'), 'c', NIGHT + 86400, 1, ICON.CLEAR_NIGHT);
check(envelope(1, '°C', 'sun'), 'c', RISE - 3600, 1, ICON.CLEAR_NIGHT);
// No location set up, and a plugin that sent only the temperature.
assert.strictEqual(weather.toMessage({ instances: [] }, 'c', NOON), null);
check({ instances: [{ properties: { temperature: { numericValue: { value: 3, unit: '°C' } } } }] }, 'c', NOON, 3, ICON.CLOUDY);
console.log('weather: all checks passed');
