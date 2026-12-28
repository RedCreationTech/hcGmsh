"""Check the E07BF cone and cut rotating-shell fixtures using only Python 3."""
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


def read(directory, name):
    return json.loads((directory / (name + ".json")).read_text(encoding="utf-8"))


def turn(vector):
    x, y, z = vector
    return [z, y, -x]


def samples(face):
    assert "material_error" not in face and "material_direction_1" not in face
    points = face["material_samples"]
    assert len(points) == len({tuple(p["point"]) for p in points}) == 5
    return points


def triad(sample, normal, ref):
    # Use two cross products, independent of the application's projection formula.
    close(sample["normal"], normal, 5e-6)
    two = unit(cross(normal, ref))
    close(sample["direction_2"], two, 1e-5)
    close(sample["direction_1"], cross(two, normal), 1e-5)


def verify_cone(directory):
    cos30 = math.sqrt(3)/2
    source = None
    for axis, ref in enumerate(((0, cos30, .5), (-.5, 0, cos30), (cos30, .5, 0)), 1):
        face = read(directory, f"cone{axis}")
        if axis == 1:
            source = face["material_frame_feature_id"]
        assert source and source == face["material_frame_feature_id"]
        assert face["material_normal_axis"] == axis
        assert face["material_angle"] == (-30 if axis == 2 else 30)
        assert abs(face["area"] - 54 * math.pi * math.sqrt(2)) < .001
        close(face["material_axis"], [(i == axis % 3) for i in range(3)])
        for sample in samples(face):
            x, y, z = sample["point"]
            radius = math.hypot(x, z-60)
            assert x > 0 and z > 60 and -3 < y < 3 and abs(radius-18-y) < 1e-5
            triad(sample, unit((-x, radius, 60-z)), ref)
    print("E07BF PASS conical shell, three sketch axes, 15 triads and signed angles")


def verify_repair(directory):
    def index(name):
        faces = read(directory, name)
        table = {round(f["area"]/math.pi, 3): f for f in faces}
        assert len(faces) == 4 and set(table) == {18, 4.5, 2.25, 15.75}
        assert "material_samples" not in table[4.5] and "material_axis" not in table[4.5]
        assert len({f["shell_group"] for f in faces}) == 1
        return table

    before, after = index("top"), index("side")
    cos30 = math.sqrt(3)/2
    sin15, cos15 = math.sin(math.pi/12), math.cos(math.pi/12)
    source = before[18]["material_frame_feature_id"]
    for area, axis, degrees, low, high, ref in (
            (18, 1, 30, -3, .5, (0, cos30, .5)),
            (2.25, None, 15, 2, 2.25, (-sin15/math.sqrt(2), cos15, sin15/math.sqrt(2))),
            (15.75, 3, -30, 2.75, 6, (cos30, -.5, 0))):
        top, side = before[area], after[area]
        assert top["shell_region"] != side["shell_region"]
        assert top["shell_group"] == side["shell_group"]
        assert top["effective_section_id"] == side["effective_section_id"]
        for face, label in ((top, "top"), (side, "side")):
            assert face.get("material_normal_axis") == axis and face["material_angle"] == degrees
            assert face.get("material_frame_feature_id") == (source if axis else None)
            lines = (directory / (label + ".txt")).read_text(encoding="utf-8").splitlines()
            line, = [s for s in lines if face["shell_region"] in s]
            assert ("SYSTEM" if axis else "VECTOR") in line
            displayed = line.split("参考点方向 1 (")[1].split(")")[0]
            close(list(map(float, displayed.split(","))), samples(face)[0]["direction_1"], .000051)
        for old, new in zip(samples(top), samples(side)):
            x, y, z = old["point"]
            theta = math.atan2(z-60, x)
            # Quarter turn with 12 mm pitch. Test both the helical strip
            # and the retained slot interval, not just the UV rectangle.
            assert 0 < theta < math.pi/2 and abs(math.hypot(x, z-60)-18) < 1e-5
            assert low < y < high and -3 < y-6*theta/math.pi < 3
            triad(old, [math.cos(theta), 0, math.sin(theta)], ref)
            close(new["point"], (z-10, y, 55-x), 1e-5)
            for field in ("direction_1", "direction_2", "normal"):
                close(new[field], turn(old[field]), 1e-5)
    keywords = (directory / "curved.inp").read_text(encoding="utf-8")
    for area, pair in ((18, "1, 30"), (15.75, "3, -30")):
        assert f"0, 0, -1, 0, 1, 0\n{pair}\n*SHELL SECTION, ELSET={after[area]['shell_region']}," in keywords
    print("E07BF PASS 15 retained sites before and after repair, 30 triads, query text and keywords")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        sys.exit("Usage: python3 tests/verify_shell_curved.py CONE_DIRECTORY CURVED_DIRECTORY (without -O)")
    verify_cone(Path(sys.argv[1]))
    verify_repair(Path(sys.argv[2]))
