"""Exercise the production pinned-edge worker on a structured million-quad mesh."""
import json
import pathlib
import subprocess
import sys
import tempfile
import time

with tempfile.TemporaryDirectory() as tmp:
    geo = pathlib.Path(tmp) / "grid.geo"
    mesh = geo.with_suffix(".msh")
    job = geo.with_suffix(".json")
    geo.write_text("""Point(1)={0,0,0}; Point(2)={1,0,0};
Point(3)={1,1,0}; Point(4)={0,1,0};
Line(1)={1,2}; Line(2)={2,3}; Line(3)={3,4}; Line(4)={4,1};
Curve Loop(1)={1:4}; Plane Surface(1)={1};
Transfinite Curve{1:4}=1001;
Transfinite Surface{1}; Recombine Surface{1};
Physical Surface("Grid")={1};
""")
    job.write_text(json.dumps(dict(source=str(geo), output=str(mesh), dim=2,
                                   order=1, options={"Mesh.MshFileVersion": 2.2},
                                   edges={"1": [i / 1000 for i in range(1, 1000)]})))
    start = time.monotonic()
    subprocess.run([sys.argv[1], "--mesh-pinned-edges", str(job)], check=True, timeout=240)
    with mesh.open() as data:
        for line in data:
            if line.strip() == "$Nodes":
                break
        n = int(next(data))
        if n != 1002001:
            raise ValueError(n)
        nodes = bytearray(n + 1)
        for _ in range(n):
            tag = int(next(data).split()[0])
            if tag <= 0 or nodes[tag]:
                raise ValueError(tag)
            nodes[tag] = 1
        for line in data:
            if line.strip() == "$Elements":
                break
        count = int(next(data))
        if count != 1000000:
            raise ValueError(count)
        for _ in range(count):
            row = next(data).split()
            quad = set(map(int, row[3 + int(row[2]):]))
            if row[1] != "3" or len(quad) != 4 or min(quad) < 1 or max(quad) > n:
                raise ValueError(row)
        if next(data).strip() != "$EndElements":
            raise ValueError("truncated file")
    print(f"E04 PASS {n} nodes, {count} QUAD4, {time.monotonic()-start:.2f}s")
    if sys.platform == "darwin":
        import resource
        print("worker peak RSS (bytes)", resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
