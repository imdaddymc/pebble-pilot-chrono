function place(n) {
  return [
    { type: 'input', messageKey: 'Fav' + n + 'Name', label: 'Favourite ' + n + ' name', attributes: { placeholder: 'Gym', limit: 24 } },
    { type: 'input', messageKey: 'Fav' + n + 'Addr', label: 'Favourite ' + n + ' address or place', attributes: { placeholder: '100 Queen St W, Toronto' } }
  ];
}

module.exports = [
  { type: 'heading', defaultValue: 'Transit Ring' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Places to go' },
      { type: 'text', defaultValue: 'These show up when you hold the middle button to plan a trip. Type an address, a station or a place name.' },
      { type: 'input', messageKey: 'HomeAddr', label: 'Home', attributes: { placeholder: 'Address or intersection' } },
      { type: 'input', messageKey: 'WorkAddr', label: 'Work', attributes: { placeholder: 'Address or intersection' } }
    ].concat(place(1), place(2), place(3))
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Live GO times' },
      { type: 'text', defaultValue: 'GO trains and buses show the timetable unless you add a free Metrolinx Open Data access key. ' +
        'Live GO times are built in. If they stop working, you can paste your own free key here. ' +
        'Register at <a href="https://api.openmetrolinx.com/OpenDataAPI/Help/Index/en">Metrolinx Open Data</a>; the key arrives by email.' },
      { type: 'input', messageKey: 'GoKey', label: 'Metrolinx access key', attributes: { placeholder: 'Paste your key' } }
    ]
  },
  {
    type: 'text',
    defaultValue: 'Live TTC bus, streetcar and subway times come from the TTC\'s open data feeds. ' +
      'GO Transit, other agencies, place search and trip planning come from ' +
      '<a href="https://transitous.org/sources/">Transitous</a> (map data © OpenStreetMap contributors). ' +
      'GO data is used with the permission of Metrolinx, which makes no warranties about it. ' +
      'Not affiliated with any transit agency.'
  },
  { type: 'submit', defaultValue: 'Save' }
];
