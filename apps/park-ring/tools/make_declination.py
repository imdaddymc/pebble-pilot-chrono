#!/usr/bin/env python3
"""Writes src/pkjs/declination.js: how far compass north is from true north, every 10 degrees.
From the World Magnetic Model through pygeomag (pip install pygeomag)."""
import os
from pygeomag import GeoMag

gm = GeoMag()
rows = []
for lat in range(-80, 81, 10):
    rows.append([round(gm.calculate(glat=lat, glon=lon, alt=0, time=2027.0).d) for lon in range(-180, 180, 10)])
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../src/pkjs/declination.js')
with open(out, 'w') as o:
    o.write('// Made by tools/make_declination.py from the World Magnetic Model, for 2027.\n')
    o.write('// Rows: latitude -80 to 80. Columns: longitude -180 to 170. Degrees, east positive.\n')
    o.write('module.exports = [\n' + ',\n'.join('  [' + ', '.join(map(str, r)) + ']' for r in rows) + '\n];\n')
print('Toronto', gm.calculate(glat=43.65, glon=-79.38, alt=0, time=2027.0).d)
