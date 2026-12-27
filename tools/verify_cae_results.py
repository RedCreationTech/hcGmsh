"""Compare supported Exodus checkpoints, or export a nodal ODB field history."""
import argparse
import csv
import math
from contextlib import contextmanager
from pathlib import Path


@contextmanager
def exclusive(path):
    stream = path.open("x", encoding="utf-8", newline="")
    try:
        with stream:
            yield stream
    except BaseException:
        path.unlink()
        raise


def export(odb, step, instance, node, field, component, output):
    selected = odb.steps[step]
    region = odb.rootAssembly.instances[instance]
    if not selected.frames:
        raise ValueError("empty step")
    last = -math.inf
    with exclusive(output) as stream:
        writer = csv.writer(stream)
        writer.writerow(["time", component or field])
        for frame in selected.frames:
            t = float(frame.frameValue)
            if not math.isfinite(t) or t <= last:
                raise ValueError("expected strictly increasing frame times")
            last = t
            values = frame.fieldOutputs[field].getSubset(region=region)
            index = list(values.componentLabels).index(component) if component else None
            matches = [v for v in values.values
                       if str(v.position) == "NODAL" and v.nodeLabel == node]
            if len(matches) != 1:
                raise ValueError("expected one nodal value at time %s" % t)
            v = matches[0]
            data = v.dataDouble if str(v.precision) == "DOUBLE_PRECISION" else v.data
            value = float(data if index is None else data[index])
            if not math.isfinite(value):
                raise ValueError("non-finite value")
            writer.writerow([t, value])
    print("ODB", step, instance, node, component or field, len(selected.frames), "frames")


def compare(first, second, rtol, atol):
    import netCDF4
    import numpy as np

    if not all(math.isfinite(x) and x >= 0 for x in (rtol, atol)):
        raise ValueError("invalid tolerance")
    if first.samefile(second):
        raise ValueError("provide two independent results")
    with netCDF4.Dataset(first) as a, netCDF4.Dataset(second) as b:
        if set(a.variables) != set(b.variables):
            raise ValueError("different Exodus variables")
        n = len(a.dimensions["time_step"])
        if not n or n != len(b.dimensions["time_step"]):
            raise ValueError("missing frames")
        if not any(k.startswith(("vals_nod_var", "vals_elem_var")) for k in a.variables):
            raise ValueError("no field variables")
        for key, x in a.variables.items():
            if key.startswith(("qa_records", "info_records")):
                continue  # run metadata differs between original and restart
            y = b.variables[key]
            if x.dimensions != y.dimensions or x.shape != y.shape or x.dtype != y.dtype:
                raise ValueError("schema mismatch " + key)
            if getattr(x, "elem_type", None) != getattr(y, "elem_type", None):
                raise ValueError("element type mismatch " + key)
            timed = x.dimensions[:1] == ("time_step",)
            for i in range(n if timed else 1):
                left, right = (x[i], y[i]) if timed else (x[:], y[:])
                label = f"{key} frame {i}"
                np.testing.assert_array_equal(np.ma.getmaskarray(left), np.ma.getmaskarray(right),
                                              err_msg=label)
                u, v = map(np.ma.compressed, (left, right))
                if u.dtype.kind == "f":
                    if not np.isfinite(u).all() or not np.isfinite(v).all():
                        raise ValueError("nonfinite data " + label)
                    if timed and key.startswith("vals_"):
                        if not u.size:
                            raise ValueError("missing data " + label)
                        np.testing.assert_allclose(u, v, rtol=rtol, atol=atol, err_msg=label)
                        continue
                np.testing.assert_array_equal(u, v, err_msg=label)
        print(f"PASS {n} frames, {len(a.variables)} variables including metadata")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest="mode")
    check = commands.add_parser("compare")
    check.add_argument("first", type=Path)
    check.add_argument("second", type=Path)
    check.add_argument("--rtol", default=1e-9, type=float)
    check.add_argument("--atol", default=0., type=float)
    read = commands.add_parser("odb")
    read.add_argument("path")
    read.add_argument("step")
    read.add_argument("instance")
    read.add_argument("node", type=int)
    read.add_argument("field")
    read.add_argument("output", type=Path)
    read.add_argument("--component")
    args = parser.parse_args()
    if args.mode == "compare":
        compare(args.first, args.second, args.rtol, args.atol)
    else:
        from odbAccess import openOdb
        db = openOdb(path=args.path, readOnly=True)
        try:
            export(db, args.step, args.instance, args.node, args.field, args.component, args.output)
        finally:
            db.close()
