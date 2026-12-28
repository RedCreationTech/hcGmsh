"""Independent checks of the E04Y two-instance C3D20 mesh and point loads."""
from math import atan, degrees, isclose
from pathlib import Path
import re


def verify(folder):
    msh = (folder / 'partial_rims.msh').read_text().splitlines()
    deck = (folder / 'partial_rims.i').read_text()
    assert 'file = partial_rims.msh' in deck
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
    assert len(nodes) == 64 and len(cells) == 4
    assert regions == {1: 'LEFT.BODY', 2: 'LEFT.BODY',
                       3: 'RIGHT.BODY', 4: 'RIGHT.BODY'}
    assert (cells[1] | cells[2]).isdisjoint(cells[3] | cells[4])
    assert roof[1] & roof[2] == {6, 7, 14}

    # At x=1 only dz/dx differs. Recover its quadratic profile from the
    # three exported points at x=2, then check both sides of the interface.
    c = nodes[23][2] - 2
    a = (nodes[23][2] + nodes[24][2]) / 2 - nodes[29][2]
    b = nodes[29][2] - 2 - a - c

    def slope(y):
        return (a*y + b)*y + c

    for tag in set.union(*roof.values()):
        x, y, z = nodes[tag]
        assert isclose(z, 2 + min(1, max(0, x-1))*slope(y), rel_tol=1e-12)
    peak = -b/(2*a)
    assert a < 0 and isclose(peak, .875)
    old = max(degrees(atan(abs(slope(i/4)))) for i in range(9))
    turn = degrees(atan(slope(peak)))
    assert old < 26.4 < turn < 26.6
    left = {i for i in roof[2] if nodes[i][0] == 2}
    rim = {i for i in roof[3] | roof[4] if nodes[i][0] == 2}
    assert left == {23, 24, 29} and rim == {37, 40, 48, 56, 62}
    assert sorted(nodes[i][1] for i in left) == [0, 1, 2]
    assert sorted(nodes[i][1] for i in rim) == [.5, .875, 1.25, 1.5, 1.75]
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count('type = ConstantPointSource') == 5
    points = set()
    for block in sources:
        fields = dict(line.strip().split(' = ', 1) for line in block.splitlines())
        assert fields['type'] == 'ConstantPointSource' and fields['block'] == 'RIGHT.BODY'
        assert fields['variable'] == 'disp_z' and float(fields['value']) == -8
        points.add(tuple(map(float, fields['point'].strip("'").split())))
    assert points == {nodes[i] for i in rim}
    print(f'E04Y PASS old nine samples {old:.8f} deg, peak {turn:.8f} at y={peak:g}')
    print('E04Y PASS long edge', sorted(left), 'RIGHT.BODY', sorted(rim),
          'CF3 total -40 N (input only)')


if __name__ == '__main__':
    verify(Path(__file__).resolve().parents[1] / 'docs/p0-e04y')
