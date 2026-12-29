// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}

module.exports = [
  { type: 'heading', defaultValue: 'Quadrant' },
  {
    type: 'text',
    defaultValue: 'Weather at the top, date on the left, digital time on the right, notifications and battery at the bottom.'
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Weather' },
      { type: 'toggle', messageKey: 'ShowWeather', label: 'Show weather (shows the month when off)', defaultValue: true },
      {
        type: 'radiogroup', messageKey: 'TempUnit', label: 'Temperature',
        defaultValue: 'c',
        options: [
          { label: 'Celsius', value: 'c' },
          { label: 'Fahrenheit', value: 'f' }
        ]
      },
      {
        type: 'text',
        defaultValue: 'Weather comes from the Pebble app (2.0.0 or later), for the first location in its weather settings. If you see --, add a location there.'
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Notifications' },
      {
        type: 'text',
        defaultValue: 'The bottom number counts pop-ups (messages, email, calls) since you last looked, and clears when you flick your wrist. To count only WhatsApp and the apps you care about, turn the others off in the Pebble phone app\'s notification settings.'
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Battery saving' },
      {
        type: 'select', messageKey: 'ActiveMode', label: 'Active mode (seconds hand)',
        defaultValue: '0',
        options: [
          { label: 'On wrist flick, then back to passive', value: '0' },
          { label: 'Always active (uses more battery)', value: '1' },
          { label: 'Never (passive only, best battery)', value: '2' }
        ]
      },
      {
        type: 'slider', messageKey: 'ActiveSeconds', label: 'Active mode lasts (seconds)',
        defaultValue: 15, min: 5, max: 60, step: 5
      },
      {
        type: 'toggle', messageKey: 'LowBatteryPassive',
        label: 'Stay passive when battery is 20% or lower', defaultValue: true
      },
      {
        type: 'toggle', messageKey: 'LookToLight',
        label: 'Light up when you look (experimental)', defaultValue: false
      },
      {
        type: 'text',
        defaultValue: 'Turns the backlight on when you turn your wrist to read the watch, without a flick. Uses more battery. Your watch\'s own backlight settings still apply, and it rests in Quiet Time, when the watch lies still, and at 20% battery if the switch above is on.'
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select', messageKey: 'ThemeMode', label: 'Light or dark',
        defaultValue: '0',
        options: [
          { label: 'Light', value: '0' },
          { label: 'Dark', value: '1' },
          { label: 'Auto (dark at night)', value: '2' }
        ]
      },
      { type: 'select', messageKey: 'DarkFrom', label: 'Auto: dark from', defaultValue: '19', options: HOURS },
      { type: 'select', messageKey: 'LightFrom', label: 'Auto: light from', defaultValue: '7', options: HOURS },
      { type: 'toggle', messageKey: 'ShowDigital', label: 'Digital hour and minute on the right', defaultValue: true },
      {
        type: 'color', messageKey: 'AccentColor', label: 'Accent colour',
        defaultValue: 'FF5500', sunlight: false, capabilities: ['COLOR']
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
