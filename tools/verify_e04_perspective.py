"""Verify the E04AA perspective rays and the real node labels in the load deck."""
from pathlib import Path
import re


def verify(folder):
    msh = (folder / "perspective.msh").read_text().splitlines()
    deck = (folder / "perspective.i").read_text()
    assert "file = perspective.msh" in deck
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
    assert len(nodes) == 80 and len(cells) == 4
    rims = []
    for i, name in enumerate(["LEFT", "RIGHT", "CROSSA", "CROSSB"]):
        base = i * 20
        assert cells[i+1] == (17, name+".BODY", set(range(base+1, base+21)))
        # Gmsh 17 stores the upper right midside node in slot 19 (1-based).
        order = orders[i+1]
        labels = [order[5], order[18], order[6]]
        assert labels == [base+6, base+14, base+7]
        rims.append(labels)
    front = rims[1]
    assert all(nodes[i][2] == 0 for i in front)

    def project(point):
        # Intersect the ray from the perspective camera with z=2.
        x, y, z = point
        return 4*x/(6-z), 4*y/(6-z)

    def interpolate(edge, t):
        weights = [(1-t)*(1-2*t), 4*t*(1-t), t*(2*t-1)]
        return tuple(sum(w*nodes[n][j] for n, w in zip(edge, weights))
                     for j in range(3))

    for t, expected in [(.75, [1, 2]), (.25, [1, 2, 3, 4])]:
        target = (.90625, 2*t-1)
        matches = []
        for i, edge in enumerate(rims):
            point = interpolate(edge, t)
            expected_z = 2-2*i - ((2*t-.5)/8 if i==2 else 0)
            assert point[2] == expected_z
            x, y = project(point)
            assert y == target[1]
            if x == target[0]:
                matches.append((6-point[2], i+1))
        assert [i for _, i in sorted(matches)] == expected
        print("E04AA PASS projected", target, "front to back", expected)
    # At t=3/4 the previous two chords missed by 7/32 on z=2.
    _, m, b = front
    chord = tuple((x+y)/2 for x, y in zip(nodes[m], nodes[b]))
    assert project(chord) == (.6875, .5)
    assert project(interpolate(front, .75))[0] - project(chord)[0] == 7/32
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count("type = ConstantPointSource") == 3
    points = set()
    for block in sources:
        fields = dict(line.strip().split(" = ", 1) for line in block.splitlines())
        assert fields["type"] == "ConstantPointSource" and fields["block"] == "RIGHT.BODY"
        assert fields["variable"] == "disp_z" and float(fields["value"]) == -8
        points.add(tuple(map(float, fields["point"].strip("'").split())))
    assert points == {nodes[i] for i in front}
    print("E04AA PASS RIGHT.BODY 26 27 34 CF3 total -24 N (input only)")


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04aa")
