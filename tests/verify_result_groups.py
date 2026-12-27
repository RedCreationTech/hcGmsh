"""Rebuild the two simulated cubes and verify the displayed subset and its field values."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1] / 'docs'
source = json.loads((root / 'p0-e06o/demo.odb.mock.json').read_text())
report = root / 'p0-e06ag'
saved = ElementTree.parse(report / 'groups.xml').getroot()
assert saved.tag == 'gmp-display-groups' and saved.attrib == {'version': '1'}
groups = {item.attrib['name']: [m.text for m in item] for item in saved}
assert len(saved) == 3 and groups == {
    'West': ['I:West-1'], 'East': ['I:East-1'], 'Pair': ['I:East-1', 'I:West-1']}
stages = {
    'all': 'Pair', 'west': 'West', 'selection': 'West', 'union': 'Pair',
    'intersection': 'East', 'frame': 'East', 'invert': 'West', 'remove': 'East',
    'plot': 'West', 'add': 'Pair', 'detach': 'West', 'edit': 'Pair',
    'preview': 'East', 'cancel': 'Pair', 'inherited': 'West', 'left': 'West',
    'right': 'East', 'leftAgain': 'West', 'error': 'West', 'xml': 'East',
    'reversed': 'West', 'restored': 'Pair'}
positions = [(0,0,0),(2,0,0),(2,1,0),(0,1,0),(0,0,1),(2,0,1),(2,1,1),(0,1,1)]
samples = defaultdict(list)
with (report / 'groups.csv').open() as f:
    for row in csv.DictReader(f):
        samples[row['stage']].append(row)
assert list(samples) == list(stages)
for index, (stage, rows) in enumerate(samples.items()):
    owners = list(source['instances'])
    if stage in ('reversed', 'restored'):
        owners.reverse()
    frame = 1 if index < 5 or stage in ('reversed', 'restored') else 2
    amplitude = source['steps']['Load'][frame][1]
    expected = {}
    for instance in groups[stages[stage]]:
        i = owners.index(instance[2:])
        for j,(x,y,z) in enumerate(positions, 1):
            expected[round(x+2.3*i,5),y,z] = amplitude*(i+1)*j
    for row in rows:
        assert int(row['frame']) == frame, (stage, row)
        point = tuple(round(float(row[k]),5) for k in 'xyz')
        value = expected.pop(point)
        assert math.isclose(float(row['u3']), value/80, abs_tol=1e-6), (stage, row)
        assert math.isclose(float(row['temp']), 290+value, abs_tol=1e-5), (stage, row)
    assert not expected
print(f'E06AG PASS {len(samples)} states, {sum(map(len, samples.values()))} points, '
      'TEMP/U3, three named groups, XML and reversed instance order')
