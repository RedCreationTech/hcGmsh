#!/usr/bin/env python3
"""Test executable for the native M2 free-expansion prism only. No MOOSE dependency."""
import argparse
import csv
from pathlib import Path
import re
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("-i", type=Path, required=True)
parser.add_argument("--interrupt", action="store_true")
parser.add_argument("--recover", action="store_true")
args = parser.parse_args()
source = args.i.read_text()
import meshio
import numpy as np
from netCDF4 import Dataset
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve


def value(key):
    (v,) = re.findall(rf"^\s*{key}\s*=\s*(.+)$", source, re.M)
    return v.strip("' ")


for face, axis in zip(("left", "ysym", "zsym"), "xyz"):
    if not re.search(rf"boundary = {face}\s+value = 0\s+variable = disp_{axis}", source):
        raise ValueError(f"Missing symmetry condition on {face}")

mesh = meshio.read(value("file"))
points = mesh.points
cells = mesh.cells_dict["tetra"]
tri = mesh.cells_dict["triangle"]


def nodes(face):
    tags = mesh.cell_data_dict["gmsh:physical"]["triangle"]
    return np.unique(tri[tags == mesh.field_data[face][0]])


# Linear tetrahedra. Columns of the inverse give the affine shape functions.
mat = np.ones((len(cells), 4, 4))
mat[:, :, 1:] = points[cells]
grad = np.linalg.inv(mat)[:, 1:, :]
vol = np.abs(np.linalg.det(mat)) / 6
B = np.zeros((len(cells), 6, 12))
for i in range(3):
    j = (i + 1) % 3
    B[:, i, i::3] = grad[:, i]
    B[:, i + 3, i::3] = grad[:, j]
    B[:, i + 3, j::3] = grad[:, i]

E, nu = float(value("youngs_modulus")), float(value("poissons_ratio"))
mu = E / (2 * (1 + nu))
D = np.diag([2 * mu] * 3 + [mu] * 3)
D[:3, :3] += 2 * mu * nu / (1 - 2 * nu)
t0 = float(value("stress_free_temperature"))
dt = float(value("initial_condition")) - t0
alpha = float(value("thermal_expansion_coeff"))
thermal = alpha * dt * np.array([1., 1., 1., 0., 0., 0.])
dofs = (cells[:, :, None] * 3 + np.arange(3)).reshape(-1, 12)
bt = B.transpose(0, 2, 1) @ D * vol[:, None, None]
ij = np.broadcast_arrays(dofs[:, :, None], dofs[:, None, :])
K = coo_matrix(((bt @ B).ravel(), tuple(x.ravel() for x in ij))).tocsr()
f = np.bincount(dofs.ravel(), (bt @ thermal).ravel(), minlength=points.size)
fixed = np.r_[3 * nodes("left"), 3 * nodes("ysym") + 1, 3 * nodes("zsym") + 2]
free = np.setdiff1d(np.arange(points.size), fixed)
u = np.zeros(points.size)
checkpoint = Path("model_out_cp/0001.rd")
if args.recover:
    with checkpoint.open("rb") as stream:
        u[:] = np.load(stream, allow_pickle=False)
    print("Recovered displacement from", checkpoint, flush=True)
else:
    u[free] = spsolve(K[free][:, free], f[free])
    if args.interrupt:
        checkpoint.parent.mkdir(exist_ok=True)
        with checkpoint.open("wb") as stream:
            np.save(stream, u)
        raise SystemExit("Stopped after solving, before result export")
strain = np.einsum("ijk,ik->ij", B, u[dofs]) - thermal
stress = strain @ D
energy = vol @ (strain * stress).sum(axis=1) / 2
u = u.reshape(-1, 3)
tip = u[nodes("right"), 0].mean()
np.testing.assert_allclose(u, points * alpha * dt, atol=1e-11)
print(f"{len(points)} nodes, {len(cells)} TET4, ux_right = {tip:.10g} m", flush=True)

# Store intermediate load factors by linear superposition (not physical seconds).
with Dataset("model_out.e", "w", format="NETCDF3_CLASSIC") as db, open(
    "model_out.csv", "w", newline=""
) as out:
    db.title = "M2 free expansion - linear load factors"
    db.version = db.api_version = np.float32(5.1)
    db.floating_point_word_size = 8
    db.file_size = 1
    sizes = dict(time_step=None, len_string=33, len_line=81, four=4, num_dim=3,
                 num_nodes=len(points), num_elem=len(cells), num_el_blk=1,
                 num_el_in_blk1=len(cells), num_nod_per_el1=4, num_nod_var=4)
    for key, size in sizes.items():
        db.createDimension(key, size)

    def var(name, dims, kind="f8"):
        return db.createVariable(name, kind, dims.split())

    var("eb_status", "num_el_blk", "i4")[:] = 1
    block = var("eb_prop1", "num_el_blk", "i4")
    block.setncattr("name", "ID")
    block[:] = 1
    conn = var("connect1", "num_el_in_blk1 num_nod_per_el1", "i4")
    conn.elem_type = "TETRA4"
    conn[:] = cells + 1
    for i, axis in enumerate("xyz"):
        var("coord" + axis, "num_nodes")[:] = points[:, i]
    names = var("name_nod_var", "num_nod_var len_string", "S1")
    fields = []
    for i, key in enumerate(["disp_x", "disp_y", "disp_z", "T"]):
        names[i, :len(key)] = list(key)
        fields.append(var(f"vals_nod_var{i+1}", "time_step num_nodes"))
    times = var("time_whole", "time_step")
    history = csv.writer(out)
    history.writerow(["time", "ux_right", "T_mean", "sxx_mean", "strain_energy"])
    for n, factor in enumerate(np.linspace(0, 1, 9)):
        times[n] = factor
        for d in range(3):
            fields[d][n] = factor * u[:, d]
        fields[3][n] = t0 + dt * factor
        history.writerow([factor, tip * factor, t0 + dt * factor,
                          np.average(stress[:, 0], weights=vol) * factor,
                          energy * factor**2])
        print(f"Time Step {n}, time = {factor:g}", flush=True)
        time.sleep(0.25)
