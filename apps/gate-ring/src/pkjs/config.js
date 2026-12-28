// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}

module.exports = [
  { type: 'heading', defaultValue: 'Gate Ring' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Your flights' },
      { type: 'text', defaultValue: 'Flight numbers to follow at Toronto Pearson, separated by commas. ' +
        'Codeshare numbers work too. A number you fly often is picked up again each day it shows on the board. ' +
        'You can also add a flight from the Departures or Arrivals board on the watch by holding the middle button.' },
      { type: 'input', messageKey: 'Flights', label: 'Flight numbers', attributes: { placeholder: 'AC 856, WS 1234' } }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Boarding' },
      { type: 'text', defaultValue: 'Pearson does not publish boarding times, so the countdown uses a typical lead before departure. ' +
        'Auto is 30 minutes for flights in Canada, 35 for the USA and 45 for international. Your boarding pass has the real time.' },
      {
        type: 'select', messageKey: 'BoardLead', label: 'Boarding starts', defaultValue: '0',
        options: [
          { label: 'Auto', value: '0' }, { label: '20 min before', value: '20' }, { label: '25 min before', value: '25' },
          { label: '30 min before', value: '30' }, { label: '40 min before', value: '40' }, { label: '45 min before', value: '45' },
          { label: '50 min before', value: '50' }, { label: '60 min before', value: '60' }
        ]
      },
      { type: 'toggle', messageKey: 'Alerts', label: 'Buzz when a flight changes', defaultValue: true }
    ]
  },
  {
    type: 'text',
    defaultValue: 'Flight times, gates and security waits come from the public flight board on torontopearson.com. ' +
      'Not affiliated with Toronto Pearson or the GTAA. Always check the screens at the airport and your airline.'
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select', messageKey: 'ThemeMode', label: 'Light or dark',
        defaultValue: '1',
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
