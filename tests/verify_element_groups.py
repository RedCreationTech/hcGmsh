"""Independently reconstruct the exposed faces and fields from the brick fixture."""
import csv
import json
import math
from collections import defaultdict
from pathlib import Path
from xml.etree import ElementTree

folder = Path(__file__).resolve().parents[1] / 'docs/p0-e06ah'
source = json.loads((folder / 'elements.odb.mock.json').read_text())
definitions = ElementTree.parse(folder / 'groups.xml').getroot()
groups = {group.attrib['name']: sorted(m.text for m in group) for group in definitions}
assert len(definitions) == 3 and groups == {
    'Core': ['E:41:East-1', 'E:51:East-1'],
    'Middle': ['E:41:East-1', 'E:41:West-1', 'E:51:East-1', 'E:51:West-1'],
    'Odd': ['E:31:West-1', 'E:51:West-1']}
# Each string indexes bricks in physical order from left to right, independent
# of their order in the connectivity records. West, East, frame.
states = {
    'all': ('1234','1234',1), 'single': ('2','',1), 'invalid': ('2','',1),
    'stride': ('13','',1), 'saved': ('13','',1), 'add': ('13','23',1),
    'frame': ('13','23',2), 'intersect': ('13','',2), 'invert': ('24','1234',2),
    'type': ('13','13',2), 'steel': ('14','14',2), 'head': ('1','1',2), 'ends': ('14','',2), 'centre': ('23','23',2),
    'whole': ('1234','1234',2), 'remove': ('14','1234',2), 'core': ('','23',2),
    'inherit': ('','23',2), 'both': ('23','23',2), 'first': ('','23',2),
    'reordered': ('','23',1), 'odd': ('13','',1), 'restored': ('23','23',1)}
samples = defaultdict(list)
with (folder / 'elements.csv').open() as f:
    for row in csv.DictReader(f):
        samples[row['stage']].append(row)
assert list(samples) == list(states)
counts = {'node': 0, 'face': 0}
for stage, rows in samples.items():
    west, east, frame = states[stage]
    amplitude = source['steps']['Load'][frame][1]
    nodes, faces = {}, {}
    for index, selection in enumerate((west, east)):
        if stage in ('reordered', 'odd', 'restored'):
            index = 1 - index
        for brick in selection:
            j = int(brick) - 1
            x = 2.3 * index + j / 2
            pressure = amplitude * (10 * (index+1) + j)
            for side in (0,1):
                for y in (0,1):
                    for z in (0,1):
                        key = (round(x+side/2, 5), y, z)
                        nodes[key] = amplitude*(index+1)*(4*(j+side)+2*z+y+1)
                # Interior faces occur twice. Keep only the external boundary.
                for dx, y, z in [(side/2,.5,.5),(.25,side,.5),(.25,.5,side)]:
                    key = (round(x+dx, 5), y, z)
                    if key in faces:
                        del faces[key]
                    else:
                        faces[key] = pressure
    for row in rows:
        assert int(row['frame']) == frame
        key = tuple(round(float(row[a]),5) for a in 'xyz')
        kind = row['kind']
        counts[kind] += 1
        if kind == 'node':
            value = nodes.pop(key)
            assert math.isclose(float(row['temp']), 290+value, abs_tol=1e-5), row
            assert math.isclose(float(row['u3']), value/80, abs_tol=1e-6), row
        else:
            assert math.isclose(float(row['press']), faces.pop(key), abs_tol=1e-6), row
    assert not nodes and not faces, (stage, nodes, faces)
print(f'E06AH PASS {len(states)} states, {counts["node"]} nodes, {counts["face"]} exposed faces, '
      'TEMP/U3/PRESS, XML, reversed instance and element order')
