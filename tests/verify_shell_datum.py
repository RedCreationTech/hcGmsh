"""Recompute E07BJ shell frames from fixture geometry, not from reported axes."""
import json
import math
import sys
from pathlib import Path


def unit(v):
    length = math.sqrt(sum(x*x for x in v))
    return [x / length for x in v]


def cross(a, b):
    return [a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]]


def close(a, b, tolerance=1e-7):
    assert len(a) == len(b) == 3 and max(abs(x-y) for x, y in zip(a, b)) < tolerance, (a, b)


def verify(folder, label, system):
    pieces = label == "pieces"
    polar = system != "RECTANGULAR"
    axis = 1 if polar else 3
    degrees = -30 if system == "SPHERICAL" else 30
    faces = json.loads((folder / (label + ".json")).read_text(encoding="utf-8"))
    lines = (folder / (label + ".inp")).read_text(encoding="utf-8").splitlines()
    assert len(faces) == len({f["shell_region"] for f in faces}) == (4 if pieces else 1)
    assert len({f["shell_group"] for f in faces}) == 1
    assert len({f["material_datum_id"] for f in faces}) == 1
    if pieces:
        assert {round(f["area"]/math.pi, 3) for f in faces} == {18, 4.5, 2.25, 15.75}
        report = (folder / "top.txt").read_text(encoding="utf-8").splitlines()
    for face in faces:
        region = face["shell_region"]
        assert face["material_datum_id"] and face["effective_section_id"]
        assert face["material_coordinate_system"] == system
        assert face["material_normal_axis"] == axis and face["material_angle"] == degrees
        assert "material_frame_feature_id" not in face and "material_error" not in face
        assert ("material_axis" in face) != polar
        section, = [s for s in lines if s.startswith("*SHELL SECTION, ELSET=" + region + ",")]
        name = section.split("ORIENTATION=")[1]
        i = lines.index("*ORIENTATION, NAME=" + name + (", SYSTEM=" + system if polar else ""))
        assert list(map(float, lines[i+1].split(","))) == (
            [0, 0, 60, 0, 1, 60] if polar else [1, 0, 0, 0, 0, -1])
        assert list(map(float, lines[i+2].split(","))) == [axis, degrees]
        samples = face["material_samples"]
        assert len(samples) == len({tuple(p["point"]) for p in samples}) == 5
        if pieces:
            line, = [s for s in report if region in s]
            assert "Bore" in line and system in line
            value = line.split("参考点方向 1 (")[1].split(")")[0]
            close(list(map(float, value.split(","))), samples[0]["direction_1"], .000051)
        for sample in samples:
            x, y, z = sample["point"]
            r = math.hypot(x, z-60)
            assert x > 0 and z > 60
            if pieces:
                assert abs(r-18) < 1e-5 and -3 < y-6*math.atan2(z-60, x)/math.pi < 3
                normal = unit([x, 0, z-60])
            else:
                assert -3 < y < 3 and abs(r-18-y) < 1e-5
                normal = unit([-x, r, 60-z])
            close(sample["normal"], normal, 5e-6)
            if polar:
                radial = unit([x, y if degrees < 0 else 0, z-60])
                ref = unit([z-60, 0, -x])
                close(sample["reference_axis"], ref)
                other = cross(radial, ref)
            else:
                ref, other = [1, 0, 0], [0, 0, -1]
                close(face["material_axis"], ref)
            rotated = [a*math.sqrt(3)/2 + b*degrees/60 for a, b in zip(ref, other)]
            two = unit(cross(normal, rotated))
            close(sample["direction_2"], two, 1e-5)
            close(sample["direction_1"], cross(two, normal), 1e-5)
    print("E07BJ PASS", label, system, len(faces)*5, "triads and INP")
    return faces[0]["material_datum_id"]


if __name__ == "__main__":
    cone, split = map(Path, sys.argv[1:])
    assert len({verify(cone, f"cone{i}", system) for i, system in
                enumerate(("RECTANGULAR", "CYLINDRICAL", "SPHERICAL"), 1)}) == 3
    verify(split, "pieces", "CYLINDRICAL")
