// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}
function mins(list) {
  return list.map(function (m) { return { label: m ? m + ' minutes before' : 'Off', value: String(m) }; });
}

module.exports = [
  { type: 'heading', defaultValue: 'Park Ring' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Warnings' },
      { type: 'select', messageKey: 'Warn1', label: 'First warning', defaultValue: '15', options: mins([60, 45, 30, 20, 15, 0]) },
      { type: 'select', messageKey: 'Warn2', label: 'Second warning', defaultValue: '5', options: mins([10, 5, 3, 0]) },
      {
        type: 'select', messageKey: 'Units', label: 'Distance in', defaultValue: '0',
        options: [{ label: 'Metres and kilometres', value: '0' }, { label: 'Feet and miles', value: '1' }]
      }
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
    defaultValue: 'On an iPhone, set Location to "Always" for the Pebble app, so the arrow keeps up while the phone is in ' +
      'your pocket. Your parking spot is kept on this phone only.'
  },
  { type: 'submit', defaultValue: 'Save' }
];
