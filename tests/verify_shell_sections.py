"""Check E07AY/E07AZ/E07BA/E07BB tour output independently using only Python 3 and the saved files."""
import re
import sys
from pathlib import Path


def block(mesh, name):
    return iter(mesh.split("$" + name + "\n")[1].split("$End" + name)[0].splitlines())


def verify(directory, case="sections"):
    # Match the specific YAML fixture emitted by the tour, not general YAML.
    recut = case in ("history", "recut", "resumed")
    history = case == "history"
    code = {"sections": "E07AY", "recut": "E07AZ", "history": "E07BA",
            "joined": "E07BB", "resumed": "E07BB"}[case]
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
        assert dict(re.findall(r"^          (\w+): (\S+)$", angles, re.M)) == dict.fromkeys(thick, "15")
        vectors = re.findall(r"^          (\w+):\n            - (\S+)\n            - (\S+)\n            - (\S+)$",
                             axes, re.M)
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
    y_coords = {}
    for _ in range(int(next(lines).split()[0])):
        count = int(next(lines).split()[3])
        ids = [int(next(lines)) for _ in range(count)]
        for node in ids:
            y_coords[node] = float(next(lines).split()[1])
    lines = block(mesh, "Elements")
    result = []
    for _ in range(int(next(lines).split()[0])):
        dim, tag, kind, count = map(int, next(lines).split())
        nodes = [int(i) for _ in range(count) for i in next(lines).split()[1:]]
        if dim == 2:
            assert count and kind == 2 and len(nodes) == 3 * count
            y = [y_coords[i] for i in nodes]
            result.append((round(min(y), 5), round(max(y), 5), effective[members[tag]][1], count))
    result.sort()
    print(code, "source mesh Y limits, thickness and triangles", result)
    low, high = (1.6, 2.1) if history else (1.5, 2)
    upper = [(high, 2.25, 3), (2.75, 6, 3)] if recut else [(2, 6, 3)]
    assert [r[:3] for r in result] == [(-3, .5, 1), (1, low, 1)] + upper
    print(code, "PASS source MSH4 parent +", region_count, "subsets, YAML assignments and triangle nodes")
    return parent, sections, effective


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[2:] not in ([], ["--recut"], ["--history"], ["--merge"]) or not __debug__:
        sys.exit("Usage: python3 tests/verify_shell_sections.py TOUR_DIRECTORY [--recut | --history | --merge] (without -O)")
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
