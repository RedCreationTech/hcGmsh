"""Independently verify polar material orientations in the E07BI UI receipts."""
import json
import math
import re
import sys
from pathlib import Path


def close(u, v, tol=1e-9):
    assert len(u) == len(v) and math.dist(u, v) < tol, (u, v)


def reference(point, cylinder, axis, degrees):
    # Project into the polar frame. For the tilted cylinder choose its
    # 3:4:5 equatorial direction and global Z as the two transverse axes.
    x, y, z = point
    z -= 30
    if cylinder:
        a, b = .6*x + .8*y, z
        theta = math.atan2(b, a)
        c, s = math.cos(theta), math.sin(theta)
        basis = [(.6*c, .8*c, s), (-.6*s, -.8*s, c), (.8, -.6, 0)]
    else:
        theta = math.atan2(y, x)
        latitude = math.atan2(z, math.hypot(x, y))
        c, s = math.cos(theta), math.sin(theta)
        h, v = math.cos(latitude), math.sin(latitude)
        basis = [(c*h, s*h, v), (-s, c, 0), (-c*v, -s*v, h)]
    # Rotate only the two complementary directions, in cyclic order.
    j, k = axis % 3, (axis + 1) % 3
    u, v = basis[j], basis[k]
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    basis[j] = [c*m + s*n for m, n in zip(u, v)]
    basis[k] = [c*n - s*m for m, n in zip(u, v)]
    return basis


def verify(folder):
    sections, systems = set(), set()
    center = [0, 0, 30]
    auto = [center, [-28, -16.8, 16.8], [28, -16.8, 43.2],
            [-28, 16.8, 43.2], [28, 16.8, 16.8]]
    for system in ("CYLINDRICAL", "SPHERICAL"):
        cylinder = system == "CYLINDRICAL"
        probes = [center, [8, -6, 30] if cylinder else [0, 0, 42],
                  [12, 16, 42], [-12, -16, 18], [15, -5, 55],
                  [51, 0, 30], [50, 0, 30]]
        polar_end = [.8, -.6, 30] if cylinder else [0, 0, 31]
        datums = set()
        for axis, angle in enumerate([30, -45, 90], 1):
            name = system.lower() + str(axis)
            data = json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))
            assert data["coordinate_system"] == system
            assert data["rotation_axis"] == axis and data["angle"] == angle
            assert data["datum_id"] and data["effective_section_id"]
            assert "material_error" not in data and "direction_1" not in data
            datums.add(data["datum_id"])
            sections.add(data["effective_section_id"])
            for field, expected, errors in [
                    ("material_samples", auto, {0: "极轴"}),
                    ("probe_samples", probes, {0: "极轴", 1: "极轴", 5: "内部", 6: "内部"})]:
                assert len(data[field]) == len(expected)
                for i, (row, point) in enumerate(zip(data[field], expected)):
                    close(row["point"], point, 1e-6)
                    if i in errors:
                        assert errors[i] in row["material_error"]
                        assert not any(k.startswith("direction_") for k in row)
                        continue
                    assert "material_error" not in row
                    for a, target in enumerate(reference(row["point"], cylinder, axis, angle), 1):
                        close(row[f"direction_{a}"], target)
            lines = (folder / (name + ".inp")).read_text(encoding="utf-8").splitlines()
            n = lines.index("*ORIENTATION, NAME=SolidOri_1, SYSTEM=" + system)
            close(list(map(float, lines[n+1].split(","))), center + polar_end)
            close(list(map(float, lines[n+2].split(","))), [axis, angle])
            assert lines[n+3].startswith("*SOLID SECTION, ELSET=")
            assert lines[n+3].endswith(", MATERIAL=Steel, ORIENTATION=SolidOri_1")
        assert len(datums) == 1
        systems.update(datums)
        query = (folder / (system.lower() + ".txt")).read_text(encoding="utf-8")
        assert system in query and "4 个有效点" in query and "1 个极轴奇点" in query
        pt, direction = re.search(r"参考点 \(([^)]+)\) · 方向 1 \(([^)]+)\)", query).groups()
        close(list(map(float, pt.split(","))), auto[1], 1e-5)
        close(list(map(float, direction.split(","))), reference(auto[1], cylinder, 3, 90)[0], 9e-5)
    assert len(sections) == 1 and len(systems) == 2
    print("E07BI PASS 42 local triads, 30 diagnostics, 6 INP orientations and 2 query reports")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
