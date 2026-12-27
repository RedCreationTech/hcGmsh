"""Independent TET4 check for the generated E05 ramp, hold and release deck."""
import argparse
import csv
from pathlib import Path

import meshio
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve


def read_deck(path):
    blocks = {}
    stack = []
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line == "[]":
            stack.pop()
        elif line.startswith("["):
            stack.append(line[1:-1])
            key = "/".join(stack)
            if key in blocks:
                raise ValueError("duplicate section " + key)
            blocks[key] = {}
        else:
            key, value = line.split("=", 1)
            blocks["/".join(stack)][key.strip()] = value.strip().strip("'")
    if stack:
        raise ValueError("unclosed blocks")
    return blocks


def right_displacement(blocks, start, end):
    values = []
    for name, control in blocks.items():
        if not name.startswith("Controls/"):
            continue
        if (control["type"] != "TimePeriod" or control["set_sync_times"] != "true"
                or control["reverse_on_false"] != "true"
                or control["execute_on"].split() != ["INITIAL", "TIMESTEP_END"]):
            raise ValueError("unexpected activation " + name)
        # End-of-increment controls decide which object acts in the next solve.
        if not float(control["start_time"]) <= start < float(control["end_time"]):
            continue
        bc = blocks["BCs/" + control["enable_objects"].split("::")[1]]
        if bc["boundary"] != "right" or bc["variable"] != "disp_x":
            raise ValueError("wrong boundary target")
        if bc["type"] == "FunctionDirichletBC":
            fn = blocks["Functions/" + bc["function"]]
            values.append(np.interp(end, np.fromstring(fn["x"], sep=" "),
                                    np.fromstring(fn["y"], sep=" ")))
        elif bc["type"] == "DirichletBC":
            values.append(float(bc["value"]))
        else:
            raise ValueError("unsupported load")
    if len(values) > 1:
        raise ValueError("overlapping prescribed displacements")
    return values[0] if values else None


def check(deck):
    blocks = read_deck(deck)
    mesh = meshio.read(deck.parent / blocks["Mesh/file"]["file"])
    pts, cells = mesh.points, mesh.cells_dict["tetra"]
    tags = mesh.cell_data_dict["gmsh:physical"]["triangle"]

    def face_nodes(name):
        nodes = np.unique(mesh.cells_dict["triangle"][tags == mesh.field_data[name][0]])
        if not nodes.size:
            raise ValueError("empty group " + name)
        return nodes

    fixed = []
    for key, axis in zip(("left_x", "sym_y", "sym_z"), "xyz"):
        bc = blocks["BCs/" + key]
        if bc["variable"] != "disp_" + axis or float(bc["value"]) != 0:
            raise ValueError(key)
        fixed.extend(3 * face_nodes(bc["boundary"]) + "xyz".index(axis))
    tip = 3 * face_nodes("right")
    elastic, thermal = blocks["Materials/elasticity"], blocks["Materials/thermal"]
    young, nu = float(elastic["youngs_modulus"]), float(elastic["poissons_ratio"])
    heat = float(thermal["thermal_expansion_coeff"]) * (
        float(blocks["AuxVariables/T"]["initial_condition"]) -
        float(thermal["stress_free_temperature"]))
    # Assemble the full 3D stiffness and thermal eigenstrain load vector.
    coords = np.ones((len(cells), 4, 4))
    coords[:, :, 1:] = pts[cells]
    volume = np.abs(np.linalg.det(coords)) / 6
    grad = np.linalg.inv(coords)[:, 1:, :]
    strain = np.zeros((len(cells), 6, 12))
    for i in range(3):
        j = (i + 1) % 3
        strain[:, i, i::3] = grad[:, i]
        strain[:, i + 3, i::3] = grad[:, j]
        strain[:, i + 3, j::3] = grad[:, i]
    mu = young / (2 * (1 + nu))
    tensor = np.diag([2 * mu] * 3 + [mu] * 3)
    tensor[:3, :3] += 2 * mu * nu / (1 - 2 * nu)
    bt = strain.transpose(0, 2, 1) @ tensor * volume[:, None, None]
    dof = (cells[:, :, None] * 3 + np.arange(3)).reshape(-1, 12)
    ij = np.broadcast_arrays(dof[:, :, None], dof[:, None, :])
    matrix = coo_matrix(((bt @ strain).ravel(), tuple(x.ravel() for x in ij))).tocsr()
    eigen = np.array([heat] * 3 + [0.] * 3)
    force = np.bincount(dof.ravel(), (bt @ eigen).ravel(), minlength=pts.size)
    np.testing.assert_equal([float(blocks["Executioner"][x]) for x in ("dt", "end_time")], [1., 6.])
    results = []
    for time, target in enumerate([.0002, .0004, .0001, .0001, .0002, .0002], 1):
        imposed = right_displacement(blocks, time - 1, time)
        u = np.zeros(pts.size)
        locks = list(fixed)
        if imposed is not None:
            u[tip] = imposed
            locks.extend(tip)
        free = np.setdiff1d(np.arange(pts.size), locks)
        u[free] = spsolve(matrix[free][:, free], (force - matrix @ u)[free])
        stresses = (np.einsum("ijk,ik->ij", strain, u[dof]) - eigen) @ tensor
        axial = young * (target - heat)
        np.testing.assert_allclose(u[0::3], pts[:, 0] * target, atol=1e-11)
        np.testing.assert_allclose(stresses[:, 0], axial, atol=.01)
        np.testing.assert_allclose(stresses[:, 1:], 0, atol=.01)
        np.testing.assert_allclose((matrix @ u - force)[tip].sum(), axial * .05**2, atol=1e-5)
        results.append((time, u[tip].mean(), np.average(stresses[:, 0], weights=volume)))
    print(f"E05B TET4 {len(pts)} nodes, {len(cells)} elements")
    for t, u, s in results:
        print(f"t={t}  ux_right={1000*u:.4f} mm  sxx_mean={s/1e6:.4f} MPa")
    return results


def verify_csv(path, results):
    with path.open(encoding="utf-8-sig") as stream:
        actual = [(float(r["time"]), float(r["ux_right"]), float(r["sxx_mean"]))
                  for r in csv.DictReader(stream) if float(r["time"]) > 0]
    if len(actual) != len(results):
        raise ValueError("unexpected number of time points")
    for i, tolerance in enumerate((1e-9, 1e-10, .1)):
        np.testing.assert_allclose(np.array(actual)[:, i], np.array(results)[:, i],
                                   rtol=1e-6, atol=tolerance)
    print("Solver CSV matches the six independent increments")


def verify_exodus(path, results):
    from netCDF4 import Dataset, chartostring

    with Dataset(path) as dataset:
        dataset.set_auto_mask(False)
        np.testing.assert_array_equal(dataset["time_whole"][:], np.arange(7))
        nodes = list(chartostring(dataset["name_nod_var"][:]))
        cells = list(chartostring(dataset["name_elem_var"][:]))
        peak_u = peak_s = 0.
        for frame, ux, stress in results:
            # Uniform thermal strain plus axial stress with traction-free sides.
            transverse = .0002 - .2 * stress / 30e9
            for axis, slope in zip("xyz", [ux, transverse, transverse]):
                i = nodes.index("disp_" + axis) + 1
                j = cells.index("stress_" + axis * 2) + 1
                u = dataset[f"vals_nod_var{i}"][frame, :]
                s = dataset[f"vals_elem_var{j}eb1"][frame, :]
                np.testing.assert_equal([len(u), len(s)], [351, 805])
                du = u - dataset["coord" + axis][:] * slope
                ds = s - (stress if axis == "x" else 0.)
                np.testing.assert_allclose(du, 0., atol=1e-10)
                np.testing.assert_allclose(ds, 0., atol=.1)
                peak_u = max(peak_u, np.abs(du).max())
                peak_s = max(peak_s, np.abs(ds).max())
    print(f"Exodus 6 increments: max displacement error {peak_u:.4g} m, "
          f"max normal stress error {peak_s:.4g} Pa")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("deck", type=Path)
    parser.add_argument("--csv", type=Path)
    parser.add_argument("--exodus", type=Path)
    args = parser.parse_args()
    results = check(args.deck)
    if args.csv:
        verify_csv(args.csv, results)
    if args.exodus:
        verify_exodus(args.exodus, results)
