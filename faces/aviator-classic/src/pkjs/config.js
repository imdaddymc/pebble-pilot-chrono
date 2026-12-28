var DIAL_OPTIONS = [
  { label: 'Running seconds (active mode only)', value: '0' },
  { label: 'Notification indicator (WhatsApp, email, calls)', value: '5' },
  { label: 'Steps today', value: '1' },
  { label: 'Battery', value: '3' },
  { label: 'Off', value: '4' }
];

// 12 AM to 11 PM, for the Auto light/dark times.
var HOURS = [];
for (var h = 0; h < 24; h++) {
  HOURS.push({ label: (h % 12 || 12) + (h < 12 ? ' AM' : ' PM'), value: String(h) });
}

module.exports = [
  { type: 'heading', defaultValue: 'Aviator Classic' },
  {
    type: 'text',
    defaultValue: 'Choose what each chrono subdial shows, and how the face saves battery.'
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Subdials' },
      {
        type: 'select', messageKey: 'TopDial', label: 'Top subdial (12 o\'clock)',
        defaultValue: '5', options: DIAL_OPTIONS
      },
      {
        type: 'select', messageKey: 'LeftDial', label: 'Left yellow subdial (9 o\'clock)',
        defaultValue: '0', options: DIAL_OPTIONS
      },
      {
        type: 'select', messageKey: 'BottomDial', label: 'Bottom subdial (6 o\'clock)',
        defaultValue: '3', options: DIAL_OPTIONS
      },
      {
        type: 'input', messageKey: 'StepGoal', label: 'Daily step goal',
        defaultValue: '10000', attributes: { type: 'number', min: 1000, max: 50000 }
      },
      {
        type: 'text',
        defaultValue: 'The notification indicator counts pop-ups (messages, email, calls) since you last looked, and clears when you flick your wrist. To count only WhatsApp, email and calls, turn off the other apps in the Pebble phone app\'s notification settings.'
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
        defaultValue: 'Turns the backlight on when you turn your wrist to read the watch, without a flick. Uses more battery. Your watch\'s own backlight settings still apply, and it rests in Quiet Time, while you sleep, when the watch lies still, and at 20% battery if the switch above is on.'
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
      { type: 'toggle', messageKey: 'ShowDate', label: 'Date window at 3', defaultValue: true },
      {
        type: 'color', messageKey: 'AccentColor', label: 'Subdial seconds hand colour',
        defaultValue: 'FF0000', sunlight: false, capabilities: ['COLOR']
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
