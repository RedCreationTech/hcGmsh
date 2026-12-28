"""Verify the E04AB clipping rays and the real node labels in the load deck."""
from pathlib import Path
import re


def verify(folder):
    msh = (folder / "clipping.msh").read_text().splitlines()
    deck = (folder / "clipping.i").read_text()
    assert "file = clipping.msh" in deck
    names, nodes, cells, orders = {}, {}, {}, {}
    for line in msh[msh.index("$PhysicalNames")+2:msh.index("$EndPhysicalNames")]:
        dim, tag, name = line.split()
        assert dim == "3"
        names[int(tag)] = name.strip('"')
    for line in msh[msh.index("$Nodes")+2:msh.index("$EndNodes")]:
        tag, *xyz = line.split()
        nodes[int(tag)] = tuple(map(float, xyz))
    for line in msh[msh.index("$Elements")+2:msh.index("$EndElements")]:
        tag, kind, count, *data = map(int, line.split())
        orders[tag] = data[count:]
        cells[tag] = (kind, names[data[0]], set(data[count:]))
    assert len(nodes) == 240 and len(cells) == 12
    rims = []
    layers = ["LEFT", "RIGHT"] + [f"LAYER{i}" for i in range(3, 13)]
    for i, name in enumerate(layers):
        base = i * 20
        assert cells[i+1] == (17, name+".BODY", set(range(base+1, base+21)))
        # Gmsh 17 stores the upper right midside node in slot 19 (1-based).
        order = orders[i+1]
        labels = [order[5], order[18], order[6]]
        assert labels == [base+6, base+14, base+7]
        rims.append(labels)
    loaded = rims[1]

    def project(point):
        # Intersect the ray from the clipping camera with z=2.
        x, y, z = point
        return 4*x/(6-z), 4*y/(6-z)

    def interpolate(edge, t):
        weights = [(1-t)*(1-2*t), 4*t*(1-t), t*(2*t-1)]
        return tuple(sum(w*nodes[n][j] for n, w in zip(edge, weights))
                     for j in range(3))

    # The front arc crosses the eye plane. Neither endpoint nor the
    # midside node is in the narrow slab, but the quarter point is.
    assert [6-nodes[k][2] for k in rims[0]] == [6, 2, -2]
    assert [6-interpolate(rims[0], u)[2] for u in (.125, .375)] == [5, 3]
    hits = []
    for i, edge in enumerate(rims):
        point = interpolate(edge, .25)
        assert project(point) == (.53125, -.5)
        hits.append((6-point[2], i+1))
    for near, far, expected in [(3, 5, [1]), (1, 32, list(range(1, 13))),
                                (7.5, 14.5, [2, 3, 4, 5]), (7.5, 8.5, [2])]:
        actual = [i for d, i in sorted(hits) if near <= d <= far]
        assert actual == expected
        print("E04AB PASS clipping range", near, far, "front to back", actual)
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count("type = ConstantPointSource") == 3
    points = set()
    for block in sources:
        fields = dict(line.strip().split(" = ", 1) for line in block.splitlines())
        assert fields["type"] == "ConstantPointSource" and fields["block"] == "RIGHT.BODY"
        assert fields["variable"] == "disp_z" and float(fields["value"]) == -8
        points.add(tuple(map(float, fields["point"].strip("'").split())))
    assert points == {nodes[i] for i in loaded}
    print("E04AB PASS RIGHT.BODY 26 27 34 CF3 total -24 N (input only)")


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04ab")
