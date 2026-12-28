"""Compare E07BE's saved shell orientations, INP snippets and MCP face records."""
import json
import math
import re
import sys
from pathlib import Path


def close(actual, expected):
    assert len(actual) == len(expected) == 3
    assert all(abs(a - b) < 1e-7 for a, b in zip(actual, expected)), (actual, expected)


def unit(vector):
    length = math.sqrt(sum(x * x for x in vector))
    return [x / length for x in vector]


def cross(a, b):
    return [a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]]


def verify(directory, case, axis, degrees, normal, rotated, project):
    face = json.loads((directory / (case + ".json")).read_text(encoding="utf-8"))
    region = face["shell_region"]
    assert region == face["shell_group"] and face["effective_section_id"]
    assert face["cell_groups"] == [] and abs(face["area"] - 6000) < 1e-6
    assert face["material_normal_axis"] == axis and face["material_angle"] == degrees
    assert "material_frame_feature_id" not in face
    close(face["normal"], normal)
    reference = {1: [0, 1, 0], 2: [0, 0, 1], 3: [1, 0, 0]}[axis]
    close(face["material_axis"], reference)
    # The surface normal cross the rotated vector gives direction 2.
    # Recover direction 1 by the right-hand rule, independently of the UI.
    two = unit(cross(normal, rotated))
    one = cross(two, normal)
    close(face["material_direction_1"], one)
    close(face["material_direction_2"], two)
    lines = (directory / (case + ".inp")).read_text(encoding="utf-8").splitlines()
    index = lines.index("*ORIENTATION, NAME=Ori_1")
    assert lines[index + 1:index + 3] == ["1, 0, 0, 0, 1, 0", f"{axis}, {degrees}"]
    assert lines[index + 3] == f"*SHELL SECTION, ELSET={region}, MATERIAL=Plastic, ORIENTATION=Ori_1"
    # The fixture saves an independent copy for each normal-axis choice.
    key = re.escape(region)
    record, = [row for row in project.split("\n    - id: ")
               if "\n      kind: Parts\n" in row and f"\n        region_groups: {region}\n" in row]
    assert f"\n        material_normal_axes:\n          {region}: {axis}\n" in record
    assert f"\n        material_angles:\n          {region}: {degrees}\n" in record
    match = re.search(rf"material_axes:\n          {key}:\n            - (\S+)\n"
                      r"            - (\S+)\n            - (\S+)", record)
    assert match
    close(list(map(float, match.groups())), reference)
    print("E07BE PASS", case, "axis", axis, "angle", degrees, "YAML, INP and MCP projections")


if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        sys.exit("Usage: python3 tests/verify_shell_normals.py TOUR_DIRECTORY (without -O)")
    folder = Path(sys.argv[1])
    cos30 = math.sqrt(3) / 2
    for number, vector in enumerate(((0, cos30, .5), (-.5, 0, cos30), (cos30, .5, 0)), 1):
        text = (folder / f"normal{number}.gmp.yaml").read_text(encoding="utf-8")
        verify(folder, "Flat", 3, 30, (0, 0, 1), (cos30, .5, 0), text)
        verify(folder, f"Slope{number}", number, -30 if number == 2 else 30,
               unit((1, 1, 1)), vector, text)
