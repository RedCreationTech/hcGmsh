"""Targeted recovery comparison and ODB adapter contract. Takes two independent .e files."""
import csv
import shutil
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace as Obj

import netCDF4
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_cae_results import compare, export


def large(path):
    # Independent tetrahedra with one nodal scalar, not a padded small file.
    n = 400000
    with netCDF4.Dataset(path, "w", format="NETCDF3_64BIT_OFFSET") as db:
        db.title = "Cancel fixture"
        db.version = db.api_version = np.float32(5.1)
        db.floating_point_word_size = 8
        db.file_size = 1
        for k, size in dict(time_step=None, len_string=33, len_line=81, four=4, num_dim=3,
                            num_nodes=4*n, num_elem=n, num_el_blk=1, num_el_in_blk1=n,
                            num_nod_per_el1=4, num_nod_var=1).items():
            db.createDimension(k, size)

        def var(name, dims, kind="f8"):
            return db.createVariable(name, kind, dims.split())

        var("eb_status", "num_el_blk", "i4")[:] = 1
        block = var("eb_prop1", "num_el_blk", "i4")
        block.setncattr("name", "ID")
        block[:] = 1
        conn = var("connect1", "num_el_in_blk1 num_nod_per_el1", "i4")
        conn.elem_type = "TETRA4"
        conn[:] = np.arange(1, n*4 + 1).reshape(n, 4)
        for j, axis in enumerate("xyz"):
            coords = np.tile(np.eye(4)[j+1], n)
            if not j:
                coords += np.repeat(np.arange(n) * 2, 4)
            var("coord"+axis, "num_nodes")[:] = coords
        var("name_nod_var", "num_nod_var len_string", "S1")[0, 0] = b"T"
        var("time_whole", "time_step")[0] = 0.
        var("vals_nod_var1", "time_step num_nodes")[0] = np.arange(n*4)


def contracts(first, second):
    compare(first, second, 1e-9, 0.)
    with tempfile.TemporaryDirectory() as folder:
        bad = Path(folder) / "bad.e"
        shutil.copyfile(second, bad)
        with netCDF4.Dataset(bad, "a") as db:
            db.variables["vals_nod_var1"][-1, 0] += 1.
        try:
            compare(first, bad, 1e-9, 0.)
        except AssertionError as error:
            assert "vals_nod_var1 frame" in str(error)
        else:
            raise AssertionError("missed last-frame mismatch")
        frames = []
        for i in range(3):
            val = Obj(position="NODAL", nodeLabel=5, precision="DOUBLE_PRECISION",
                      dataDouble=(0., float(i), 0.))
            subset = Obj(componentLabels=["U1", "U2", "U3"], values=[val])
            frames.append(Obj(frameValue=i, fieldOutputs={"U": Obj(
                getSubset=lambda region, s=subset: s)}))
        odb = Obj(steps={"A": Obj(frames=frames)}, rootAssembly=Obj(instances={"Beam": 1}))
        out = bad.with_suffix(".csv")
        export(odb, "A", "Beam", 5, "U", "U2", out)
        with out.open() as stream:
            assert list(csv.reader(stream))[-1] == ["2.0", "2.0"]
        out.unlink()
        frames[-1].frameValue = 1
        try:
            export(odb, "A", "Beam", 5, "U", "U2", out)
        except ValueError:
            assert not out.exists()
        else:
            raise AssertionError("invalid timeline accepted")
    print("E06 PASS recovery, modified last frame rejected, mock ODB nodal subset and cleanup")


if __name__ == "__main__":
    if sys.argv[1] == "--fixture":
        large(Path(sys.argv[2]))
    else:
        contracts(*map(Path, sys.argv[1:]))
