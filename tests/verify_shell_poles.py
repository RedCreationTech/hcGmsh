"""Check E07BK axis contacts against the analytic cone and trimmed helical strip."""
import json
import math
import sys
from pathlib import Path


def close(a, b):
    assert len(a) == len(b) == 3
    assert all(abs(x-y) < 2.e-5 for x, y in zip(a, b)), (a, b)


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def unit(v):
    length = math.sqrt(sum(x*x for x in v))
    return [x/length for x in v]


def check_samples(face, origin, pole, name):
    samples = face["material_samples"]
    assert len(samples) == (4 if name == "Center" else 5)
    assert len({tuple(s["point"]) for s in samples}) == len(samples)
    for sample in samples:
        x, y, z = sample["point"]
        normal = unit((-x, 18+y, 60-z) if name in ("Pierce", "Center") else (x, 0, z-60))
        close(sample["normal"], normal)
        offset = [a-b for a, b in zip(sample["point"], origin)]
        theta = unit(cross(pole, offset))
        radial = unit(offset) if name == "Center" else cross(theta, pole)
        first, second = (theta, pole) if name == "Generator" else (radial, theta)
        close(sample["reference_axis"], first)
        rotated = [a*math.sqrt(3)/2 + b/2 for a, b in zip(first, second)]
        two = unit(cross(normal, rotated))
        close(sample["direction_1"], cross(two, normal))
        close(sample["direction_2"], two)
    return len(samples)


def verify(folder, name, origin, pole):
    faces = json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))
    lines = (folder / (name + ".inp")).read_text(encoding="utf-8").splitlines()
    cone = name in ("Pierce", "Center")
    assert len(faces) == len({f["shell_region"] for f in faces}) == (1 if cone else 4)
    assert len({f["material_datum_id"] for f in faces}) == 1
    hits = valid = 0
    shift = 6*math.atan2(14.4, 10.8)/math.pi
    # Area / pi identifies each surviving sheet independently of its ID.
    intervals = {18: (-3+shift, .5), 4.5: (1, 1.5), 2.25: (2, 2.25), 15.75: (2.75, 3+shift)}
    for face in faces:
        region = face["shell_region"]
        assert "material_error" not in face and "material_axis" not in face
        system = "SPHERICAL" if name == "Center" else "CYLINDRICAL"
        assert face["material_coordinate_system"] == system
        axis = 1 if name == "Generator" else 3
        assert face["material_normal_axis"] == axis and face["material_angle"] == 30
        section, = [line for line in lines if line.startswith("*SHELL SECTION, ELSET=" + region + ",")]
        ref = section.split("ORIENTATION=")[1]
        i = lines.index("*ORIENTATION, NAME=" + ref + ", SYSTEM=" + system)
        values = list(map(float, lines[i+1].split(",")))
        close(values[:3], origin)
        close(values[3:], [a+b for a, b in zip(origin, pole)])
        assert list(map(float, lines[i+2].split(","))) == [axis, 30]
        valid += check_samples(face, origin, pole, name)
        contacts = face["material_pole_contacts"]
        area = round(face["area"]/math.pi, 3)
        if not cone:
            low, high = intervals.pop(area)
        if name == "Slot" or (name == "Web" and area != 4.5):
            assert contacts == []
            continue
        hit, = contacts
        hits += 1
        assert hit["material_error"] and "direction_1" not in hit
        if name == "Generator":
            assert hit["type"] == "segment"
            a, b = sorted((hit["point"], hit["end"]), key=lambda p: p[1])
            close(a, (10.8, low, 74.4))
            close(b, (10.8, high, 74.4))
            report = (folder / "top.txt").read_text(encoding="utf-8").splitlines()
            line, = [s for s in report if region in s]
            assert "重合 1 段" in line and "Generator" in line
        else:
            assert hit["type"] == "point" and "end" not in hit
            x, y, _ = origin
            radius = 18+y if cone else 18
            close(hit["point"], (x, y, 60+math.sqrt(radius**2-x**2)))
    assert cone or not intervals
    print("E07BK PASS", name, hits, "contacts,", valid, "valid directions, INP")
    return hits, valid


if __name__ == "__main__":
    cone, trim = map(Path, sys.argv[1:])
    z, y = (0, 0, 1), (0, 1, 0)
    r = 18/math.sqrt(2)
    results = [verify(cone, "Pierce", (11.7, .37, 60), z),
               verify(cone, "Center", (r, 0, 60+r), y),
               verify(trim, "Slot", (11.7, 1.737, 60), z),
               verify(trim, "Web", (11.7, 1.237, 60), z),
               verify(trim, "Generator", (10.8, 0, 74.4), y)]
    assert sum(h for h, _ in results) == 7 and sum(n for _, n in results) == 69
