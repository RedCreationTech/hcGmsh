"""Rebuild the expected shell values independently from the affine test case."""
import csv
import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06av"


def verify(root):
    data = json.loads((root / "envelope.odb.mock.json").read_text())
    scale = [a for step in data["steps"].values() for _, a in step]
    sites = {"IP": list(enumerate((-1,1,-1,1), 1)), "Centroid": [(0,0)],
             "Element Nodal": list(zip(data["labels"][:4], [-math.sqrt(3), math.sqrt(3),
                                                            math.sqrt(3), -math.sqrt(3)]))}
    points = [(block, number, desc.split("Ply = ")[-1])
              for block, group in enumerate(data["shells"].values(), 1)
              for number, desc in group.items()]
    values = {}
    records = {}
    for position, local in sites.items():
        for frame, amp in enumerate(scale):
            samples = []
            for layer, (block, number, _) in enumerate(points, 1):
                if (amp == 3 and number in ("5", "8")) or (amp == 4 and position == "Element Nodal"):
                    continue
                mean, gradient = data["affine"][number]
                for site, coord in local:
                    value = amp * (mean + coord * gradient)
                    key = (block, 0, layer) + (() if not site else (site,))
                    samples.append((*key, value, -value, 0., value/2))
                    values.setdefault((position, frame, block), []).append((layer, site, value))
            records[position,frame] = samples

    def read(filename, fmt, positions):
        raw = list(struct.iter_unpack(fmt,(root / filename).read_bytes()))
        start = 0
        for i in range(len(scale)):
            for position in positions:
                entries = records[position,i]
                end = start + len(entries)
                assert sorted(raw[start:end]) == sorted(entries), (i, position)
                start = end
        assert len(raw) == start
        return start

    samples = read("odb.sections",">III4d",["Centroid"]) + read(
        "odb.envelope",">IIII4d",["IP","Element Nodal"])
    assert samples == 187
    stages = {
        "ipAbs": (1,"IP","Abs Max"), "centreAbs": (1,"Centroid","Abs Max"),
        "nodeAbs": (1,"Element Nodal","Abs Max"), "nodeMax": (1,"Element Nodal","Max"),
        "centreMax": (1,"Centroid","Max"), "ipMax": (1,"IP","Max"),
        "ipMin": (1,"IP","Min"), "centreMin": (1,"Centroid","Min"),
        "nodeMin": (1,"Element Nodal","Min"), "cancel": (1,"Element Nodal","Min"),
        "component": (1,"Element Nodal","Min"), "reopen": (1,"Centroid","Abs Max"),
        "labels": (1,"Centroid","Abs Max"), "colour": (1,"Centroid","Abs Max"),
        "plyCancel": (1,"Centroid","Abs Max"), "reverse": (2,"Centroid","Max"),
        "partial": (3,"Centroid","Max"), "missing": (4,"Element Nodal","Max"),
        "restore": (1,"Element Nodal","Max"), "bottom": (1,"Centroid","Bottom")
    }
    with (root/"critical.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    assert [(r["stage"], int(r["block"])) for r in rows] == [(s,i) for s in stages for i in (1,2)]
    for offset in range(0,len(rows),2):
        pair = rows[offset:offset+2]
        name = pair[0]["stage"]
        frame, position, criterion = stages[name]
        colored = name in {"colour", "plyCancel", "reverse", "partial"}
        labeled = colored or name in {"labels","restore"}
        expected = []
        for block, row in enumerate(pair,1):
            component = "S22" if name == "component" else "S11"
            assert row["field"] == component and int(row["frame"]) == frame
            candidates = [(layer,site,v if component == "S11" else -v)
                          for layer,site,v in values.get((position,frame,block),[])]
            if name == "bottom":
                layer,site,v = -1,-1,candidates[0][2]
            elif not candidates:
                layer,site,v = 0,0,math.nan
                assert "No data" in row["legend"]
            else:
                rank = {"Abs Max":abs,"Max":lambda x:x,"Min":lambda x:-x}[criterion]
                layer,site,v = max(candidates,key=lambda x:(rank(x[2]),-x[0],-x[1]))
                assert row["legend"] == ("Ply" if colored else f"{component}|{criterion} / {position}"),row
            assert (int(row["layer"]), int(row["location"])) == (layer,site), row
            assert math.isnan(float(row["value"])) if not layer else math.isclose(float(row["value"]),v,rel_tol=1e-12),row
            assert row["label"] == (points[layer-1][2] if labeled else ""),row
            assert row["colour"] == (points[layer-1][2] if colored else ""),row
            if layer:
                expected.append(v)
        bounds = (min(expected),max(expected)) if expected else (0.,1.)
        for row in pair:
            assert all(math.isclose(float(row[key]),val,rel_tol=1e-12)
                       for key,val in zip(("min","max"),bounds)),row
    print(f"E06AV PASS {len(stages)} mapper states, {len(rows)} cell readings, {samples} samples, 9 envelope combinations")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    verify(ROOT)
