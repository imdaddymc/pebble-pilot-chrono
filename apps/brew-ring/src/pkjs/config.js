// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}

module.exports = [
  { type: 'heading', defaultValue: 'Brew Ring' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Brewing' },
      {
        type: 'select', messageKey: 'TempF', label: 'Water temperature in', defaultValue: '0',
        options: [{ label: 'Celsius', value: '0' }, { label: 'Fahrenheit', value: '1' }]
      },
      { type: 'toggle', messageKey: 'HeadsUp', label: 'Short buzz 3 seconds before each step', defaultValue: true }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select', messageKey: 'ThemeMode', label: 'Light or dark', defaultValue: '1',
        options: [
          { label: 'Light', value: '0' },
          { label: 'Dark', value: '1' },
          { label: 'Auto (dark at night)', value: '2' }
        ]
      },
      { type: 'select', messageKey: 'DarkFrom', label: 'Auto: dark from', defaultValue: '19', options: HOURS },
      { type: 'select', messageKey: 'LightFrom', label: 'Auto: light from', defaultValue: '7', options: HOURS }
    ]
  },
  {
    type: 'text',
    defaultValue: 'The recipes are starting points. If a cup tastes sour or thin, grind finer or use hotter water. ' +
      'If it tastes bitter or harsh, grind coarser or use cooler water.'
  },
  { type: 'submit', defaultValue: 'Save' }
];
