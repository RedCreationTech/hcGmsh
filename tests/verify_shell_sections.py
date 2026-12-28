"""Check E07AY/E07AZ/E07BA/E07BB/E07BC/E07BD tour output independently using only Python 3 and the saved files."""
import re
import sys
from pathlib import Path


def block(mesh, name):
    return iter(mesh.split("$" + name + "\n")[1].split("$End" + name)[0].splitlines())


def verify(directory, case="sections"):
    # Match the specific YAML fixture emitted by the tour, not general YAML.
    recut = case in ("history", "recut", "resumed", "support", "side", "frame")
    history = case == "history"
    code = {"sections": "E07AY", "recut": "E07AZ", "history": "E07BA",
            "joined": "E07BB", "resumed": "E07BB", "support": "E07BC", "side": "E07BC", "frame": "E07BD"}[case]
    frame = case in ("frame", "side") and "--frame" in sys.argv
    if frame:
        code = "E07BD"
    region_count = 4 if recut else 3
    project = (directory / (case + ".gmp.yaml")).read_text(encoding="utf-8")
    objects = re.split(r"^    - id: ", project, flags=re.M)[1:]
    part, = [row for row in objects if "\n      kind: Parts\n" in row]
    sections = {}
    for row in objects:
        if "\n      kind: Sections\n" in row:
            name = re.search(r"\n      name: (\w+)", row)[1]
            thickness = float(re.search(r"\n        thickness: (\S+)", row)[1])
            sections[row.splitlines()[0]] = (name, thickness)
    assert sorted(sections.values()) == [("Thick", 3), ("Thin", 1)]
    parent = re.search(r"\n        shell_groups: (face_\w+)", part)[1]
    records = re.findall(r"- region: (\w+)\s+section: (\w+)\s+section_id: (\S+)"
                         r"\s+shell_group: (\w+)\s+shell_ref: \"([^\"]+)\"\s+suppressed: false", part)
    assert [r[1] for r in records] == ["Thin"] * region_count + ["Thick"] * (region_count - 2)
    assert len({r[0] for r in records[:region_count]}) == region_count
    assert len({r[0] for r in records[region_count:]}) == region_count - 2
    for row in objects:
        if "\n      kind: Sections\n" in row:
            assigned = {r[0] for r in records if r[2] == row.splitlines()[0]}
            targets = re.search(r"\n        block: ([^\n]+)", row)[1].split()
            assert set(targets) == assigned and len(targets) == len(assigned)
    effective = {}
    for region, name, identifier, group, ref in records:
        assert group == parent and sections[identifier][0] == name
        assert ref.startswith("@boundary:2:") and "@shell:" in ref
        if region in effective:
            assert effective[region][0] == ref
        effective[region] = (ref, sections[identifier][1])
    assert len(effective) == len({r[0] for r in effective.values()}) == region_count
    if recut or case == "joined":
        thick = {region for region, (_, value) in effective.items() if value == 3}
        angles = part.split("\n        material_angles:\n")[1].split("\n        material_axes:\n")[0]
        axes = part.split("\n        material_axes:\n")[1].split("\n        mesh:")[0]
        assigned = dict(re.findall(r"^          (\w+): (\S+)$", angles, re.M))
        vectors = re.findall(r"^          (\w+):\n            - (\S+)\n            - (\S+)\n            - (\S+)$",
                             axes, re.M)
        if frame:
            import math
            by_area = {round(float(ref.split(":")[5]) / math.pi, 3): region
                       for region, (ref, _) in effective.items()}
            linked = by_area[15.75]
            source, = [row.splitlines()[0] for row in objects
                       if "\n      kind: Features\n" in row and "\n        type: ShellExtrude\n" in row]
            links = axes.split("\n        material_frames:\n")[1]
            assert re.findall(r"^          (\w+): (\S+)$", links, re.M) == [(linked, source)]
            expected = {linked: (0, .8, -.6) if case == "side" else (.6, .8, 0),
                        by_area[18]: (.6, .8, 0), by_area[2.25]: (0, 1, 0)}
            assert assigned == dict.fromkeys(expected, "15") and len(vectors) == 3
            assert {k for k, *_ in vectors} == set(expected)
            for k, *values in vectors:
                assert all(abs(float(v) - x) < 1e-8 for v, x in zip(values, expected[k]))
            print(code, "PASS", case, "feature link, three angles and resolved directions", expected[linked])
        else:
            assert assigned == dict.fromkeys(thick, "15")
            assert {k: (x, y, z) for k, x, y, z in vectors} == dict.fromkeys(thick, ("0", "1", "0"))
            print(code, "PASS material axes (0,1,0) and 15 degrees only on", len(thick), "thick region(s)")
    path = (directory / re.search(r"\n        mesh: (\S+)", part)[1]).resolve()
    assert directory in path.parents and path.suffix == ".msh"
    mesh = path.read_text(encoding="utf-8")
    assert next(block(mesh, "MeshFormat")).startswith("4.1 0 ")
    lines = block(mesh, "PhysicalNames")
    names = {}
    for _ in range(int(next(lines))):
        dim, tag, name = next(lines).split()
        if dim == "2":
            names[int(tag)] = name.strip('"')
    assert set(names.values()) == set(effective) | {parent}
    lines = block(mesh, "Entities")
    points, edges, faces, _ = map(int, next(lines).split())
    for _ in range(points + edges):
        next(lines)
    members = {}
    for _ in range(faces):
        fields = next(lines).split()
        if int(fields[7]):
            assert int(fields[7]) == 2
            groups = {names[int(tag)] for tag in fields[8:10]}
            assert parent in groups
            members[int(fields[0])] = (groups - {parent}).pop()
    assert len(members) == region_count and set(members.values()) == set(effective)
    lines = block(mesh, "Nodes")
    points_by_node = {}
    for _ in range(int(next(lines).split()[0])):
        count = int(next(lines).split()[3])
        ids = [int(next(lines)) for _ in range(count)]
        for node in ids:
            xyz = next(lines).split()
            points_by_node[node] = tuple(map(float, xyz[:3]))
    lines = block(mesh, "Elements")
    result = []
    for _ in range(int(next(lines).split()[0])):
        dim, tag, kind, count = map(int, next(lines).split())
        nodes = [int(i) for _ in range(count) for i in next(lines).split()[1:]]
        if dim == 2:
            assert count and kind == 2 and len(nodes) == 3 * count
            x, y, z = zip(*(points_by_node[i] for i in nodes))
            if case in ("recut", "support", "side", "frame"):
                base = {"support": 85, "recut": 60, "side": 50, "frame": 60}[case]
                normal = x if case == "side" else z
                assert abs(min(normal) - base) < 1e-5 and abs(max(normal) - base - 18) < 1e-5
                if case == "side":
                    assert abs(min(z) - 37) < 1e-5 and abs(max(z) - 55) < 1e-5
            result.append((round(min(y), 5), round(max(y), 5), effective[members[tag]][1], count))
    result.sort()
    print(code, "source mesh Y limits, thickness and triangles", result)
    low, high = (1.6, 2.1) if history else (1.5, 2)
    upper = [(high, 2.25, 3), (2.75, 6, 3)] if recut else [(2, 6, 3)]
    assert [r[:3] for r in result] == [(-3, .5, 1), (1, low, 1)] + upper
    print(code, "PASS source MSH4 parent +", region_count, "subsets, YAML assignments and triangle nodes")
    return parent, sections, effective


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[2:] not in ([], ["--recut"], ["--history"], ["--merge"], ["--support"], ["--frame"]) or not __debug__:
        sys.exit("Usage: python3 tests/verify_shell_sections.py TOUR_DIRECTORY [--recut | --history | --merge | --support | --frame] (without -O)")
    directory = Path(sys.argv[1]).resolve()
    parent, library, before = verify(directory)
    if len(sys.argv) == 3:
        group, current, after = verify(directory, "recut")
        assert (group, current) == (parent, library)
        unchanged = {k: v for k, v in before.items() if v[1] == 1}
        assert unchanged == {k: v for k, v in after.items() if v[1] == 1}
        assert set(before) & set(after) == set(unchanged)
        print("E07AZ PASS preserved source group, section IDs and two thin siblings")
        if "--history" in sys.argv:
            new_group, updated, shifted = verify(directory, "history")
            assert (new_group, updated) == (parent, library)
            same = set(after) & set(shifted)
            assert sorted(after[k][1] for k in same) == [1, 3]
            assert all(after[k] == shifted[k] for k in same)
            print("E07BA PASS two changed aliases, two stable aliases, same source and section IDs")
        if "--merge" in sys.argv:
            assert verify(directory, "joined") == (parent, library, before)
            assert verify(directory, "resumed") == (parent, library, after)
            print("E07BB PASS original 3 and 4 aliases, geometry references, section IDs and thicknesses")
        if "--support" in sys.argv or "--frame" in sys.argv:
            is_frame = "--frame" in sys.argv
            group, current, moved = verify(directory, "frame" if is_frame else "support")
            assert (group, current) == (parent, library)
            if is_frame:
                assert moved == after
            else:
                assert not (set(after) & set(moved))

            def local_shape(records, height):
                result = []
                for ref, thickness in records.values():
                    coords = ref.split("@shell:")[0].split(":")[2:]
                    # Center, area and two bounding corners in part coordinates.
                    assert len(coords) == 10
                    if height is None:
                        # Inverse of (x,y,z) -> (50+z,y,55-x). The sign
                        # change exchanges lower and upper Z bounds.
                        x, y, z, area, x0, y0, z0, x1, y1, z1 = map(float, coords)
                        local = [55-z, y, x-50, area, 55-z1, y0, x0-50, 55-z0, y1, x1-50]
                    else:
                        local = [float(x) - (height if i in (2, 6, 9) else 0)
                                 for i, x in enumerate(coords)]
                    result.append((thickness, *local))
                return sorted(result)

            for source, target in zip(local_shape(after, 60), local_shape(moved, 60 if is_frame else 85)):
                assert all(abs(a - b) < 1e-5 for a, b in zip(source, target))
            if not is_frame:
                print("E07BC PASS local centers, areas, bounds, thickness and mesh Z 60..78 -> 85..103")
            group, current, side = verify(directory, "side")
            assert (group, current) == (parent, library)
            assert set(side).isdisjoint(set(moved) | set(after))
            for source, target in zip(local_shape(after, 60), local_shape(side, None)):
                assert all(abs(a - b) < 1e-5 for a, b in zip(source, target)), (source, target)
            print("E07BC PASS side plane, four rotated regions X 50..68, Z 37..55 and local geometry")
