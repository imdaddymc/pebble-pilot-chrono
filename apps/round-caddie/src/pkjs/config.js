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
  { type: 'submit', defaultValue: 'Save' }
];
