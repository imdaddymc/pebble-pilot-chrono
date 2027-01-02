// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}

module.exports = [
  { type: 'heading', defaultValue: 'Round Caddie' },
  {
    type: 'section',
    items: [
      {
        type: 'select', messageKey: 'Units', label: 'Distances in',
        defaultValue: 'yd',
        options: [{ label: 'Yards', value: 'yd' }, { label: 'Metres', value: 'm' }]
      },
      {
        type: 'toggle', messageKey: 'AutoAdvance', defaultValue: true,
        label: 'Move to the next hole when I reach its tee'
      }
    ]
  },
  {
    type: 'text',
    defaultValue: 'Course, hole and green outlines come from OpenStreetMap. ' +
      'Keep the Pebble app allowed to use location while you play.'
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
      { type: 'select', messageKey: 'LightFrom', label: 'Auto: light from', defaultValue: '7', options: HOURS }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
