"""Independent checks of the E04X two-instance C3D20 mesh and point loads."""
from math import atan, degrees, dist, isclose
from pathlib import Path
import re


def verify(folder):
    msh = (folder / 'curved_fan.msh').read_text().splitlines()
    deck = (folder / 'curved_fan.i').read_text()
    assert 'file = curved_fan.msh' in deck
    names = {}
    for line in msh[msh.index('$PhysicalNames') + 2:msh.index('$EndPhysicalNames')]:
        dim, tag, name = line.split()
        assert dim == '3'
        names[int(tag)] = name.strip('"')
    nodes = {}
    for line in msh[msh.index('$Nodes') + 2:msh.index('$EndNodes')]:
        tag, *xyz = line.split()
        nodes[int(tag)] = tuple(map(float, xyz))
    cells, regions, roof = {}, {}, {}
    for line in msh[msh.index('$Elements') + 2:msh.index('$EndElements')]:
        tag, kind, ntags, *data = map(int, line.split())
        vertices = data[ntags:]
        assert kind == 17 and len(set(vertices)) == len(vertices) == 20
        cells[tag] = set(vertices)
        regions[tag] = names[data[0]]
        # MSH 2.2 type 17: 4 top corners and 4 midside nodes on the roof.
        roof[tag] = set(vertices[4:8] + vertices[16:20])
    assert len(nodes) == 122 and len(cells) == 8
    for i in range(1, 5):
        assert regions[i] == ('LEFT.BODY' if i <= 3 else 'LEFT.WING')
        assert regions[i+4] == regions[i].replace('LEFT', 'RIGHT')
        assert cells[i+4] == {n + 61 for n in cells[i]}
    for tag in range(1, 62):
        x, y, z = nodes[tag]
        assert dist(nodes[tag+61], (6-x, 2-y, z)) < 1e-10

    # Reconstruct the two polynomial patches from the actual exported nodes.
    # z = 2 on the first face, 2 + k*(x-1)*(y-1)^2 on the next two.
    k = nodes[23][2] - 2
    assert isclose(k, .25)
    for i in (1, 2, 3):
        for tag in roof[i]:
            x, y, z = nodes[tag]
            assert isclose(z, 2 + k*max(x-1, 0)*(y-1)**2)
    seam = roof[1] & roof[2]
    assert seam == {6, 7, 14} and all(nodes[n][0] == 1 for n in seam)
    # At x=1, dz/dy is zero on both sides. Only dz/dx changes.
    turns = [degrees(atan(k*(nodes[n][1]-1)**2)) for n in seam]
    assert min(turns) == 0 and 14 < max(turns) < 14.1
    top = set.union(roof[1], roof[2], roof[3])
    assert len(roof[1]) == 8 and len(top) == 18
    branch = cells[2] & cells[4]
    assert branch == {7, 24, 30} and all(nodes[n][1] == 2 for n in branch)
    left, right = {35, 36, 41}, {96, 97, 102}
    assert left <= roof[3] and right <= roof[7] and left.isdisjoint(right)
    assert all(any(dist(nodes[n], nodes[m]) < 1e-10 for m in right) for n in left)
    rim = {i for i in top if nodes[i][1] == 0}
    assert rim == {5, 6, 13, 23, 28, 35, 40}
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count('type = ConstantPointSource') == 7
    points = set()
    for block in sources:
        fields = dict(line.strip().split(' = ', 1) for line in block.splitlines())
        assert fields['type'] == 'ConstantPointSource' and fields['block'] == 'LEFT.BODY'
        assert fields['variable'] == 'disp_z' and float(fields['value']) == -8
        points.add(tuple(map(float, fields['point'].strip("'").split())))
    assert points == {nodes[i] for i in rim}
    print(f'E04X PASS fold {min(turns):g} to {max(turns):.8f} deg, 8/18 roof nodes,',
          'branch', sorted(branch), 'coincident', sorted(left), sorted(right))
    print('E04X PASS LEFT.BODY', sorted(rim), 'CF3 total -56 N (input only)')


if __name__ == '__main__':
    verify(Path(__file__).resolve().parents[1] / 'docs/p0-e04x')
