"""Recompute E04W face and ridge membership from the actual C3D20 export."""
from pathlib import Path
import re


def verify(folder):
    msh = (folder / 'feature_edges.msh').read_text().splitlines()
    deck = (folder / 'feature_edges.i').read_text()
    assert 'file = feature_edges.msh' in deck
    start = msh.index('$Nodes') + 2
    points = {}
    for line in msh[start:msh.index('$EndNodes')]:
        tag, *xyz = line.split()
        points[int(tag)] = tuple(map(float, xyz))
    assert len(points) == 81
    top = {i for i, (_, _, z) in points.items() if z == 2}
    ridge = {i for i in top if points[i][1] == 0}
    assert len(top) == 21 and ridge == {19, 20, 21, 63, 69}

    # A full C3D20 face has eight nodes, an edge has three.
    cells = {}
    for line in msh[msh.index('$Elements') + 2:msh.index('$EndElements')]:
        tag, kind, ntags, *data = map(int, line.split())
        if kind == 17:
            cells[tag] = set(data[ntags:])
            assert len(cells[tag]) == 20
    on_face = {i for i, nodes in cells.items() if len(nodes & top) == 8}
    on_edge = {i for i, nodes in cells.items() if len(nodes & ridge) == 3}
    assert len(cells) == 8 and len(on_face) == 4 and len(on_edge) == 2
    assert on_edge <= on_face
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count('type = ConstantPointSource') == 5
    pos = set()
    for block in sources:
        values = dict(line.strip().split(' = ', 1) for line in block.splitlines())
        assert values['type'] == 'ConstantPointSource' and values['block'] == 'BODY'
        assert values['variable'] == 'disp_z' and float(values['value']) == -8
        pos.add(tuple(map(float, values['point'].strip("'").split())))
    assert pos == {points[i] for i in ridge}
    print('E04W PASS top elements', sorted(on_face), 'ridge elements', sorted(on_edge),
          'ridge nodes', sorted(ridge), 'CF3 total -40 N (input only)')


if __name__ == '__main__':
    verify(Path(__file__).resolve().parents[1] / 'docs/p0-e04w')
