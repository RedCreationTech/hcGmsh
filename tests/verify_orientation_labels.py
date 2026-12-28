"""Check E07BL rendered labels and query evidence. Requires Python 3.8+."""
import collections
import json
import math
import re
import sys
from pathlib import Path


def inspect(folder, name):
    # Scan the actual Qt raster, not proposed label anchors. Detect the
    # opaque navy box around each axis digit and classify its text color.
    with (folder / (name + ".ppm")).open("rb") as f:
        assert f.readline().strip() == b"P6"
        width, height = map(int, f.readline().split())
        assert f.readline().strip() == b"255"
        rgb = f.read()
    assert len(rgb) == width*height*3
    inks = [bytes.fromhex(h) for h in ("112236", "162a41")]
    # The pole background is slightly translucent over the dotted line.
    patterns = [re.escape(inks[0]), b"[\\x15-\\x25][\\x28-\\x38][\\x3d-\\x4c]"]
    points = {m.start()//3 for pattern in patterns
              for m in re.finditer(pattern, rgb) if m.start()%3 == 0}
    boxes = []
    counts = collections.Counter()
    while points:
        todo = [points.pop()]
        area = []
        while todo:
            p = todo.pop()
            area.append(p)
            for q in (p-1, p+1, p-width, p+width):
                if q in points:
                    points.remove(q)
                    todo.append(q)
        if len(area) < 40:
            continue
        x = [p%width for p in area]
        l, r, t, b = min(x), max(x), min(area)//width, max(area)//width
        if r-l < 8 or b-t < 9:  # Interior of a glyph.
            continue
        assert 0 <= l < r < width and 0 <= t < b < height
        if len(area) < (r-l)*(b-t)*.4:
            continue
        box = (l, t, r, b)
        for a, c, d, e in boxes:
            assert r+1 < a or d+1 < l or b+1 < c or e+1 < t, (name, box, boxes)

        colors = collections.Counter()
        for y in range(t+1, b):
            for xx in range(l+1, r):
                pos = 3*(y*width+xx)
                red, green, blue = rgb[pos:pos+3]
                if max(red, green, blue) < 105:
                    continue
                key = ("t" if red > green > blue and green > red*.64 else
                       "1" if red > max(green, blue) else
                       "2" if green > blue else "3")
                colors[key] += 1

        if colors:
            boxes.append(box)
            bg = rgb[3*min(area):3*min(area)+3]
            counts["pole" if bg != inks[0] else colors.most_common(1)[0][0]] += 1
    print(name, width, height, "visible labels", dict(counts))
    return counts


def read(folder, name):
    return json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))


def close(a, b):
    assert len(a) == len(b) == 3
    assert all(abs(x-y) < .00006 for x, y in zip(a, b)), (a, b)


def beams(folder):
    def report(name, selected):
        text = (folder / (name + ".txt")).read_text(encoding="utf-8")
        assert "梁方向" in text and text.count("▶ ") == selected
        return text

    assert report("empty", 2).count("未指派截面") == 2
    assert report("unset", 1).count("未指派梁方向") == 2
    axes = read(folder, "axes")
    assert len(axes) == 2
    u = 1/math.sqrt(2)
    for name, selected in (("both", 2), ("one", 1), ("truss", 2)):
        text = report(name, selected)
        for region, axis in axes.items():
            close(axis, [0, u, u])
            line, = [s for s in text.splitlines() if region in s]
            straight = region.endswith("_1")
            if name == "truss" and straight:
                assert "Rod" in line and "仅有杆轴" in line and "n₁" not in line
                continue
            assert "Girder" in line and "参数中点" in line
            if name == "one":
                assert line.startswith("▶") == (not straight)
            approx, n1, n2 = [list(map(float, a.split(","))) for a in re.findall(r"\(([^()]+)\)", line)]
            close(approx, axis)
            close(n1, [0, 0, 1] if straight else [0, u, u])
            close(n2, [1, 0, 0] if straight else [0, u, -u])
    for stage, expected in [("empty", {}), ("unset", {}), ("both", {"1":6, "2":6}),
                            ("one", {"1":5, "2":5}), ("truss", {"1":5, "2":5, "t":1})]:
        assert inspect(folder, stage) == expected, stage
    print("E07BL PASS straight and curved beam projections, partial selection, truss and MCP")


def shells(folder):
    before = read(folder, "Generator")
    assert before == read(folder, "after") and len(before) == 4
    text = (folder / "top.txt").read_text(encoding="utf-8").splitlines()
    for face in before:
        samples = face["material_samples"]
        assert len(samples) == 5
        hit, = face["material_pole_contacts"]
        assert hit["type"] == "segment"
        line, = [s for s in text if face["shell_region"] in s]
        assert "重合 1 段" in line and "5 点" in line
        close(list(map(float, line.split("方向 1 (")[1].split(")")[0].split(","))),
              samples[0]["direction_1"])
    for stage in ("near", "far", "tilted", "zoomed"):
        labels = inspect(folder, stage)
        assert labels["pole"] == 4 and labels["1"] == labels["2"] == labels["3"] >= 4, stage
    print("E07BL PASS four views, separate pole labels and axis triplets, 20 samples unchanged")


if __name__ == "__main__":
    beams(Path(sys.argv[1]))
    shells(Path(sys.argv[2]))
