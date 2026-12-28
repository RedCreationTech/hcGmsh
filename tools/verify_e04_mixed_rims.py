"""Verify the two independent rims, their depth order and the exported loads."""
from pathlib import Path
import re


def verify(folder):
    msh = (folder / "mixed_rims.msh").read_text().splitlines()
    deck = (folder / "mixed_rims.i").read_text()
    assert "file = mixed_rims.msh" in deck
    names, nodes, cells = {}, {}, {}
    for line in msh[msh.index("$PhysicalNames")+2:msh.index("$EndPhysicalNames")]:
        dim, tag, name = line.split()
        assert dim == "3"
        names[int(tag)] = name.strip('"')
    for line in msh[msh.index("$Nodes")+2:msh.index("$EndNodes")]:
        tag, *xyz = line.split()
        nodes[int(tag)] = tuple(map(float, xyz))
    for line in msh[msh.index("$Elements")+2:msh.index("$EndElements")]:
        tag, kind, count, *data = map(int, line.split())
        cells[tag] = (kind, names[data[0]], set(data[count:]))
    assert len(nodes) == 28
    assert cells == {1: (5, "LEFT.BODY", set(range(1, 9))),
                     2: (17, "RIGHT.BODY", set(range(9, 29)))}

    def rim(cell, x, z):
        return sorted(i for i in cells[cell][2]
                      if nodes[i][0] == x and nodes[i][2] == z)

    right = 1 + 1 / 256
    assert rim(1, 1, 1.5) == [6, 7] and rim(1, 1, 0) == [2, 3]
    assert rim(2, right, .25) == [9, 12, 20]
    front = rim(2, right, 1.5)
    assert front == [13, 16, 24]
    assert nodes[24] == (right, 1, 1.5)
    assert [nodes[i][1] for i in (6, 7, 13, 16)] == [0, 2, 0, 2]
    sources = re.findall(r'^  \[TipPair_cf_\d+\]\n(.*?)^  \[\]', deck, re.M | re.S)
    assert len(sources) == deck.count("type = ConstantPointSource") == 3
    points = set()
    for block in sources:
        fields = dict(line.strip().split(" = ", 1) for line in block.splitlines())
        assert fields["type"] == "ConstantPointSource" and fields["block"] == "RIGHT.BODY"
        assert fields["variable"] == "disp_z" and float(fields["value"]) == -8
        points.add(tuple(map(float, fields["point"].strip("'").split())))
    assert points == {nodes[i] for i in front}
    print("E04Z PASS C3D8 / C3D20, gap 1/256, front z=1.5, rear z=0.25 and 0")
    print("E04Z PASS RIGHT.BODY 13 16 24 CF3 total -24 N (input only)")


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04z")
