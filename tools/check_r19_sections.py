"""Independent checks of the R19 tour exports. See docs/p0-r19b/verification.md."""
from pathlib import Path
import argparse
from math import isclose

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve


def prandtl(kind, n):
    """Solve -Laplacian(phi)=2 inside a 20 x 10 x 4 mm open profile."""
    y, x = np.mgrid[0:10*n, 0:20*n]
    wall = (y < 4*n) | ((kind != "L") & (y >= 6*n))
    wall |= ((x >= 8*n) & (x < 12*n)) if kind == "I" else (x < 4*n)
    # A grid vertex is interior iff all four incident cells are in the wall.
    inside = np.zeros((10*n+1, 20*n+1), dtype=bool)
    inside[1:-1, 1:-1] = (wall[:-1, :-1] & wall[1:, :-1] &
                          wall[:-1, 1:] & wall[1:, 1:])
    r, c = np.nonzero(inside)
    ids = np.full(inside.shape, -1)
    nodes = np.arange(len(r))
    ids[inside] = nodes
    rows, cols, vals = [nodes], [nodes], [np.full(len(r), 4.)]
    for dr, dc in [(0, 1), (0, -1), (1, 0), (-1, 0)]:
        near = ids[r + dr, c + dc]
        found = near >= 0
        rows.append(nodes[found])
        cols.append(near[found])
        vals.append(-np.ones(found.sum()))
    matrix = coo_matrix((np.concatenate(vals), (np.concatenate(rows),
                                                np.concatenate(cols)))).tocsr()
    phi = spsolve(matrix, np.full(len(r), 2 / n**2))
    return 2 * phi.sum() / n**2


def check_open(table):
    for k, (kind, coarse, fine) in enumerate(table):
        assert kind == "ICL"[k]
        a, b = (prandtl(kind, n) for n in (8, 16))
        delta = abs(float(fine) / b - 1)
        print(f"{kind} FEM {coarse} -> {fine}, Prandtl {a:.5f} -> {b:.5f} mm^4, "
              f"relative difference {delta:.3%}")
        assert abs(a / b - 1) < .01 and abs(float(coarse) / float(fine) - 1) < .02
        assert delta < .01


def values(lines, keyword, offset=1):
    pos = next(i for i, line in enumerate(lines) if line.startswith(keyword))
    return [float(x) for x in lines[pos + offset].split(",")]


def check_shell(folder):
    """Uniform small-strain extension of the 100 x 60 mm planar shell."""
    import openseespy.opensees as ops
    lines = (folder / "Skin.inp").read_text().splitlines()
    young, nu = values(lines, "*ELASTIC")
    thickness = values(lines, "*SHELL SECTION")[0] * .001
    length, width, force = .1, .06, 100.
    assert force / (width * thickness) < values(lines, "*PLASTIC")[0]
    ops.wipe()
    ops.model("basic", "-ndm", 3, "-ndf", 6)
    for i, (x, y) in enumerate([(0, 0), (length, 0), (length, width), (0, width)], 1):
        ops.node(i, x, y, 0.)
        ops.fix(i, int(i in (1, 4)), int(i in (1, 2)), 1, 1, 1, 1)
    ops.section("ElasticMembranePlateSection", 1, young, nu, thickness, 0.)
    ops.element("ShellMITC4", 1, 1, 2, 3, 4, 1)
    ops.timeSeries("Linear", 1)
    ops.pattern("Plain", 1, 1)
    for i in (2, 3):
        ops.load(i, force / 2, 0., 0., 0., 0., 0.)
    linear_step(ops)
    expected = force * length / (young * thickness * width)
    reaction = sum(ops.nodeReaction(i, 1) for i in (1, 4))
    u = ops.nodeDisp(3, 1)
    print(f"OpenSees {ops.version()} Skin u={u:.10g} m, expected={expected:.10g} m, R={reaction:.8g} N")
    assert isclose(u, expected, rel_tol=1e-8)
    assert isclose(reaction, -force, rel_tol=1e-8)
    assert isclose(ops.nodeDisp(3, 2), -nu * u * width / length, rel_tol=1e-8)
    ops.wipe()


def solve(folder, rod):
    """SI units. E and G in Pa, dimensions in mm in the original UI."""
    import openseespy.opensees as ops
    name = "Rod" if rod else "Girder"
    lines = (folder / (name + ".inp")).read_text().splitlines()
    ops.wipe()
    ops.model("basic", "-ndm", 3, "-ndf", 3 if rod else 6)
    ops.node(1, 0., 0., 0.)
    ops.node(2, 1., 0., 0.)
    if rod:
        young, nu = values(lines, "*ELASTIC")
        area, = values(lines, "*SOLID SECTION")
        ops.fix(1, 1, 1, 1)
        ops.fix(2, 0, 1, 1)
        ops.uniaxialMaterial("Elastic", 1, young)
        ops.element("Truss", 1, 1, 2, area*1e-6, 1)
        load = [100., 0., 0.]
        expected = 100. / (young * area * 1e-6)
        dof = 1
    else:
        beam = "*BEAM GENERAL SECTION"
        area, i1, i12, i2, torsion = values(lines, beam)
        n1 = values(lines, beam, 2)
        young, shear = values(lines, beam, 3)
        assert i12 == 0 and n1 == [0., 1., 0.]
        ops.fix(1, 1, 1, 1, 1, 1, 1)
        ops.geomTransf("Linear", 1, 0., 0., 1.)
        ops.element("elasticBeamColumn", 1, 1, 2, area*1e-6, young, shear,
                    torsion*1e-12, i1*1e-12, i2*1e-12, 1)
        load = [0., 1., 0., 0., 0., 0.]
        expected = 1. / (3 * young * i2 * 1e-12)
        dof = 2
    ops.timeSeries("Linear", 1)
    ops.pattern("Plain", 1, 1)
    ops.load(2, *load)
    linear_step(ops)
    u = ops.nodeDisp(2, dof)
    reaction = ops.nodeReaction(1, dof)
    print(f"OpenSees {ops.version()} {name} u={u:.10g} m, expected={expected:.10g} m, R={reaction:.8g} N")
    assert isclose(u, expected, rel_tol=1e-8)
    assert isclose(reaction, -load[dof-1], rel_tol=1e-8)
    ops.wipe()


def linear_step(ops):
    ops.constraints("Plain")
    ops.numberer("Plain")
    ops.system("BandGeneral")
    ops.integrator("LoadControl", 1.)
    ops.algorithm("Linear")
    ops.analysis("Static")
    if ops.analyze(1) != 0:
        raise RuntimeError("OpenSees analysis failed")
    ops.reactions()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    folder = parser.parse_args().folder
    rows = [s.split() for s in (folder / "torsion.txt").read_text().splitlines()]
    if len(rows) != 3 or not __debug__:
        raise RuntimeError("Requires three profiles and Python assertions")
    check_open(rows)
    solve(folder, True)
    solve(folder, False)
    check_shell(folder)
