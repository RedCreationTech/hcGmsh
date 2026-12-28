"""Check the three MSH 4.1 previews from native_nested_revolution_contract."""
from pathlib import Path
import argparse
import math


def measure(path):
    nodes = {}
    results = []
    with path.open(encoding="ascii") as stream:
        for line in stream:
            if line.strip() == "$Nodes":
                break
        blocks, count, _, _ = map(int, next(stream).split())
        for _ in range(blocks):
            _, _, _, n = map(int, next(stream).split())
            tags = [int(next(stream)) for _ in range(n)]
            for tag in tags:
                nodes[tag] = tuple(map(float, next(stream).split()[:3]))
        assert len(nodes) == count and next(stream).strip() == "$EndNodes"
        assert next(stream).strip() == "$Elements"
        blocks, total, _, _ = map(int, next(stream).split())
        assert blocks == 2
        for _ in range(blocks):
            dim, cell, kind, n = map(int, next(stream).split())
            assert dim == 3 and kind == 4 and n > 0
            minimum, quality, volume = math.inf, 1., 0.
            for _ in range(n):
                tag, *ids = map(int, next(stream).split())
                p = [nodes[k] for k in ids]
                (a,b,c), (d,e,f), (g,h,i) = [
                    [s-t for s,t in zip(pt, p[0])] for pt in p[1:]
                ]
                det = a*(e*i-f*h) - b*(d*i-f*g) + c*(d*h-e*g)
                assert det > 0, (path, tag, det)
                minimum = min(det, minimum)
                volume += det / 6
                # Tetrahedron mean ratio, normalized to 1 for a regular tet.
                edges = sum(sum((s-t)**2 for s,t in zip(pt, other))
                            for j,pt in enumerate(p) for other in p[:j])
                quality = min(quality, 12 * (det/2)**(2/3) / edges)
            results.append((volume, cell, n, minimum, quality))
        assert sum(row[2] for row in results) == total and next(stream).strip() == "$EndElements"
    return sorted(results, reverse=True)


def verify(directory):
    # Match by volume, independent of file names and filesystem timestamps.
    cases = {(36, 1.), (-54, 1.), (-54, 1.4)}
    for mesh in sorted((directory / "features").glob("*.msh")):
        rows = measure(mesh)
        def volumes(case):
            pitch, r = case
            area = 25 - math.pi*r*r
            return (96 * math.hypot(math.pi*(19-4/9), pitch/2),
                    area * math.hypot(math.pi*(19+12.5/area), pitch/2))
        matches = [case for case in cases if all(abs(row[0]/exact-1) < .02
                   for row, exact in zip(rows, volumes(case)))]
        assert len(matches) == 1, (mesh, matches, rows)
        pitch, radius = matches[0]
        cases.remove(matches[0])
        for volume, cell, n, det, quality in rows:
            print(f"E07AT PASS pitch {pitch} bore {radius} cell {cell} TET4 {n} "
                  f"min_det {det:.7g} min_mean_ratio {quality:.7g} volume {volume:.8g}")
    assert not cases, cases


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tour_directory", type=Path)
    verify(parser.parse_args().tour_directory)
