"""Check E07AY tour output independently using only Python 3 and the saved files."""
import re
import sys
from pathlib import Path


def block(mesh, name):
    return iter(mesh.split("$" + name + "\n")[1].split("$End" + name)[0].splitlines())


def verify(directory):
    # Match the specific YAML fixture emitted by the tour, not general YAML.
    project = (directory / "sections.gmp.yaml").read_text(encoding="utf-8")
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
    assert [r[1] for r in records] == ["Thin"] * 3 + ["Thick"]
    effective = {}
    for region, name, identifier, group, ref in records:
        assert group == parent and sections[identifier][0] == name
        assert ref.startswith("@boundary:2:") and "@shell:" in ref
        if region in effective:
            assert effective[region][0] == ref
        effective[region] = (ref, sections[identifier][1])
    assert len(effective) == len({r[0] for r in effective.values()}) == 3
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
    assert len(members) == 3 and set(members.values()) == set(effective)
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
    print("E07AY source mesh Y limits, thickness and triangles", result)
    assert [r[:3] for r in result] == [(-3, .5, 1), (1, 1.5, 1), (2, 6, 3)]
    print("E07AY PASS source MSH4 parent + 3 subsets, YAML assignments and triangle nodes")


if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        sys.exit("Usage: python3 tests/verify_shell_sections.py TOUR_DIRECTORY (without -O)")
    verify(Path(sys.argv[1]).resolve())
