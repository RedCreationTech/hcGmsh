"""Read-only Abaqus Python 3 bridge. Executed in a private session directory."""
from array import array
from collections import OrderedDict
import json
import math
from pathlib import Path
import re
import struct
import sys


def check_cancel():
    if Path("cancel").exists():
        raise InterruptedError("Cancelled")


def packed(code, values):
    raw = array(code, values)
    if sys.byteorder == "little":
        raw.byteswap()
    return raw.tobytes()


def integer(*numbers):
    return struct.pack(">" + "i" * len(numbers), *numbers)


def pad(data):
    return data + b"\0" * (-len(data) % 4)


def string(name):
    b = name.encode("utf8")
    return integer(len(b)) + pad(b)


def attrs(pairs):
    data = bytearray(integer(12 if pairs else 0, len(pairs)))
    for key, value in pairs.items():
        data += string(key)
        if isinstance(value, str):
            b = value.encode("utf8")
            data += integer(2, len(b)) + pad(b)
        elif isinstance(value, float):
            data += integer(5, 1) + struct.pack(">f", value)
        else:
            data += integer(4, 1, value)
    return data


class Exodus:
    """CDF-2 with fixed mesh arrays followed by interleaved frame records.

    Abaqus Python does not need a second Python installation or netCDF4.
    """
    def __init__(self, dims, count):
        self.dims = dict(time_step=0, len_name=65, len_string=33, num_dim=3, **dims)
        self.count = count
        self.fixed = []
        self.timed = []

    def var(self, variable, shape, values=None, code="d", **properties):
        names = shape.split()
        ids = [list(self.dims).index(k) for k in names]
        size = math.prod(self.dims[k] for k in names if k != "time_step")
        length = size * {"i": 4, "d": 8, "s": 1}[code]
        if length >= 2**31 - 4:
            raise ValueError("Array exceeds CDF-2 bridge limit: " + variable)
        head = (string(variable) + integer(len(ids), *ids) + attrs(properties) +
                integer({"i": 4, "d": 6, "s": 2}[code], (length + 3) & ~3))
        if values is None:
            self.timed.append((head, length, None))
            return
        if code == "s":
            if any(len(v.encode("utf8")) >= 65 for v in values):
                raise ValueError("Exodus name exceeds 64 bytes")
            data = b"".join(v.encode("utf8").ljust(65, b"\0") for v in values)
        else:
            data = packed(code, values)
        if len(data) != length:
            raise ValueError("Array size mismatch: " + variable)
        self.fixed.append((head, length, pad(data)))

    def write(self, stream, frames):
        arrays = self.fixed + self.timed
        header = bytearray(b"CDF\2" + integer(self.count, 10, len(self.dims)))
        for name, size in self.dims.items():
            header += string(name) + integer(size)
        header += attrs(dict(api_version=7.0, version=7.0, floating_point_word_size=8,
                             file_size=1, maximum_name_length=64, int64_status=0,
                             title="GMP ODB read-only session"))
        header += integer(11, len(arrays))
        offset = len(header) + sum(len(h) + 8 for h, _, _ in arrays)
        for h, length, _ in arrays:
            header += h + struct.pack(">Q", offset)
            offset += (length + 3) & ~3
        stream.write(header)
        for _, _, data in self.fixed:
            stream.write(data)
        for record in frames:
            if len(record) != len(self.timed):
                raise ValueError("Incomplete frame")
            for values, (_, length, _) in zip(record, self.timed):
                data = packed("d", values)
                if len(data) != length:
                    raise ValueError("Incomplete field")
                stream.write(data)


# Only types with matching Abaqus and Exodus node order.
ELEMENTS = {
    "C3D4": ("TETRA4", 4), "C3D8": ("HEX8", 8), "C3D6": ("WEDGE6", 6),
    "C3D10": ("TETRA10", 10), "S3": ("TRI3", 3), "S4": ("QUAD4", 4),
    "CPS3": ("TRI3", 3), "CPS4": ("QUAD4", 4),
    "CPE3": ("TRI3", 3), "CPE4": ("QUAD4", 4),
    "CAX3": ("TRI3", 3), "CAX4": ("QUAD4", 4),
    "DC3D4": ("TETRA4", 4), "DC3D8": ("HEX8", 8),
}


def mesh(odb):
    nodes, points, blocks = {}, [], OrderedDict()
    for name, instance in odb.rootAssembly.instances.items():
        check_cancel()
        for node in instance.nodes:
            key = name, node.label
            xyz = tuple(node.coordinates)
            if key in nodes or len(xyz) not in (2, 3) or not all(map(math.isfinite, xyz)):
                raise ValueError("Invalid node %s" % (key,))
            nodes[key] = len(points)
            points.append(xyz + (0.,) * (3 - len(xyz)))
        for element in instance.elements:
            family = re.sub(r"[RIHTM]+$", "", element.type)
            if family not in ELEMENTS:
                raise ValueError("Unsupported element: " + element.type)
            kind, width = ELEMENTS[family]
            if len(element.connectivity) != width:
                raise ValueError("Unexpected connectivity: " + element.type)
            cell = [(nodes[name, label] + 1) for label in element.connectivity]
            blocks.setdefault((name, kind), []).append(((name, element.label), cell))
    cells = {}
    for block in blocks.values():
        for key, _ in block:
            if key in cells:
                raise ValueError("Duplicate element %s" % (key,))
            cells[key] = len(cells)
    if not cells:
        raise ValueError("No instance elements")
    return nodes, points, blocks, cells


def timeline(odb):
    frames, steps, end, elapsed = [], [], 0., 0.
    for name, step in odb.steps.items():
        check_cancel()
        if not len(step.frames):
            continue
        group = list(step.frames)
        domain = str(step.domain).lower()
        end_key = len(frames) + len(group) - .5
        obj = dict(name=name, description=step.description, domain=domain, begin=end, end=end_key)
        if domain == "time":
            times = [float(f.frameValue) for f in group]
            if (times[0] < 0 or not all(map(math.isfinite, times)) or
                    any(a >= b for a, b in zip(times, times[1:]))):
                raise ValueError("Invalid step time or repeated load cases: " + name)
            obj.update(frame_times=times, start_time=elapsed, period=max(times[-1], float(step.timePeriod)))
            elapsed += obj["period"]
        elif domain in ("frequency", "modal"):
            hz = [float(f.frequency) for f in group]
            if domain == "modal":
                modes = [int(f.mode) for f in group]
                if modes[0] == 0:
                    hz[0] = None
                    obj["base_state"] = True
                obj["modes"] = modes
            obj["frequencies"] = hz
        else:
            raise ValueError("Unsupported ODB step domain: " + domain)
        steps.append(obj)
        end = end_key
        frames.extend(group)
    if not frames:
        raise ValueError("No output frames")
    return frames, steps


IDENTITY = ((1., 0., 0.), (0., 1., 0.), (0., 0., 1.))


def check_axes(matrix, label):
    """ODB tensor rows are the local axes in global coordinates."""
    if matrix is None or len(matrix) == 0:
        return IDENTITY
    def dot(a, b):
        return sum(x*y for x, y in zip(a, b))
    if (len(matrix) != 3 or any(len(row) != 3 or not all(map(math.isfinite, row))
                               for row in matrix) or
            any(abs(dot(a, b) - (i == j)) > 1e-5
                for i, a in enumerate(matrix) for j, b in enumerate(matrix))):
        raise ValueError("Invalid tensor orientation at " + str(label))
    a, b, c = matrix
    if sum(c[i]*(a[i-2]*b[i-1]-a[i-1]*b[i-2]) for i in range(3)) < 0:
        raise ValueError("Left-handed tensor orientation at " + str(label))
    return matrix


def datum_systems(assembly):
    systems = {}
    for name, system in getattr(assembly, "datumCsyses", {}).items():
        kind = str(system.coordSysType)
        if kind == "CARTESIAN":
            origin = system.localToGlobal((0., 0., 0.))
            axes = [[a-b for a, b in zip(system.localToGlobal(e), origin)] for e in IDENTITY]
        elif kind in ("CYLINDRICAL", "SPHERICAL"):
            # localToGlobal for angular coordinates is not a linear rotation.
            # The datum members are points on the reference axes.
            if not all(hasattr(system, key) for key in ("origin", "xAxis", "yAxis", "zAxis")):
                continue
            origin = system.origin
            axes = []
            for point in (system.xAxis, system.yAxis, system.zAxis):
                delta = [x-y for x, y in zip(point, origin)]
                length = math.sqrt(sum(v*v for v in delta))
                if not length:
                    raise ValueError("Invalid datum axis at " + str(name))
                axes.append([v/length for v in delta])
        else:
            continue
        if len(origin) != 3 or not all(map(math.isfinite, origin)):
            raise ValueError("Invalid datum origin at " + str(name))
        systems[name] = dict(origin=origin, axes=check_axes(axes, name), type=kind)
    return systems


def tensor_spec(field, labels):
    if str(field.type) != "TENSOR_3D_FULL" or len(labels) != 6:
        return None
    prefix = labels[0][:-2]
    if not prefix or set(labels) != {prefix+s for s in ("11","22","33","12","13","23")}:
        return None
    return prefix, bool(field.isEngineeringTensor)


def schema(frames):
    common, seen = None, set()
    for frame in frames:
        check_cancel()
        current = {}
        for name, field in frame.fieldOutputs.items():
            seen.add(name)
            locations = {str(loc.position) for loc in field.locations}
            if "NODAL" in locations:
                point = True
            elif locations & {"CENTROID", "INTEGRATION_POINT"}:
                point = False
            else:
                continue
            labels = tuple(field.componentLabels)
            if not labels and str(field.type) != "SCALAR":
                continue
            vector = str(field.type) == "VECTOR" and len(labels) in (2, 3)
            current[name] = (point, labels, vector, bool(field.isComplex), tensor_spec(field, labels))
        if common is None:
            common = current
        else:
            common = {k: v for k, v in common.items() if current.get(k) == v}
    if not common:
        raise ValueError("No common nodal or centroid field across frames")
    return common, sorted(seen - set(common))


def columns(name, spec):
    _, labels, vector, complex_field, tensor = spec
    for suffix in ([".real", ".imag"] if complex_field else [""]):
        if vector:
            for axis in "XYZ":
                yield name + suffix + axis
        else:
            for component in labels or (name,):
                if component.startswith("__gmp_"):
                    raise ValueError("Reserved tensor metadata name: " + component)
                yield component + suffix
    if tensor:
        prefix, engineering = tensor
        # VTK reassembles consecutive XYZ scalars into one three-vector.
        # Two right-handed axes determine the third, shared by real and imag.
        for axis in ("a", "b"):
            for coord in "XYZ":
                yield "__gmp_" + ("E" if engineering else "T") + axis + "." + prefix + coord


def field_data(field, spec, index):
    point, labels, vector, complex_field, tensor = spec
    if not point:
        from abaqusConstants import CENTROID
        field = field.getSubset(position=CENTROID, readOnly=True)
    width = max(1, len(labels))
    stride = 3 if vector else width
    out = [array("d", [0.]) * len(index) for _ in range(stride * (2 if complex_field else 1) + (6 if tensor else 0))]
    seen = bytearray(len(index))
    for item in field.values:
        if str(item.position) != ("NODAL" if point else "CENTROID"):
            continue
        key = (item.instance.name, item.nodeLabel if point else item.elementLabel)
        i = index[key]
        if seen[i]:
            raise ValueError("Multiple values or section points at %s" % (key,))
        seen[i] = 1
        if i % 16384 == 0:
            check_cancel()
        double = str(item.precision) == "DOUBLE_PRECISION"
        if tensor:
            matrix = getattr(item, "localCoordSystemDouble" if double else "localCoordSystem", None)
            axes = check_axes(matrix, key)
            for k in range(6):
                out[k-6][i] = axes[k//3][k%3]
        parts = [item.dataDouble if double else item.data]
        if complex_field:
            parts.append(item.conjugateDataDouble if double else item.conjugateData)
        for part, values in enumerate(parts):
            if not hasattr(values, "__len__"):
                values = (values,)
            if len(values) != width or not all(map(math.isfinite, values)):
                raise ValueError("Invalid field components at %s" % (key,))
            for j, v in enumerate(values):
                out[part * stride + j][i] = v
    if not all(seen):
        raise ValueError("Incomplete spatial coverage in " + field.name)
    return out


def convert(odb, target):
    nodes, points, blocks, cells = mesh(odb)
    frames, steps = timeline(odb)
    specs, skipped = schema(frames)
    names = {k: [col for name, spec in specs.items() if spec[0] == k
                 for col in columns(name, spec)] for k in (True, False)}
    if any(len(set(v)) != len(v) for v in names.values()):
        raise ValueError("Ambiguous field component names")
    dims = dict(num_nodes=len(nodes), num_elem=len(cells), num_el_blk=len(blocks))
    for i, ((_, kind), block) in enumerate(blocks.items(), 1):
        dims["num_el_in_blk%d" % i] = len(block)
        dims["num_nod_per_el%d" % i] = len(block[0][1])
    if names[True]:
        dims["num_nod_var"] = len(names[True])
    if names[False]:
        dims["num_elem_var"] = len(names[False])
    db = Exodus(dims, len(frames))
    db.var("eb_status", "num_el_blk", [1] * len(blocks), "i")
    db.var("eb_prop1", "num_el_blk", range(1, len(blocks) + 1), "i", name="ID")
    db.var("eb_names", "num_el_blk len_name", ["Block-%s" % i for i in range(1, len(blocks) + 1)], "s")
    db.var("coor_names", "num_dim len_name", ["x", "y", "z"], "s")
    for j, axis in enumerate("xyz"):
        db.var("coord" + axis, "num_nodes", (p[j] for p in points))
    slices, start = [], 0
    for i, ((_, kind), block) in enumerate(blocks.items(), 1):
        db.var("connect%d" % i, "num_el_in_blk%d num_nod_per_el%d" % (i, i),
               (x for _, row in block for x in row), "i", elem_type=kind)
        slices.append(slice(start, start + len(block)))
        start += len(block)
    db.var("time_whole", "time_step")
    if names[True]:
        db.var("name_nod_var", "num_nod_var len_name", names[True], "s")
        for i in range(1, len(names[True]) + 1):
            db.var("vals_nod_var%d" % i, "time_step num_nodes")
    if names[False]:
        db.var("name_elem_var", "num_elem_var len_name", names[False], "s")
        db.var("elem_var_tab", "num_el_blk num_elem_var", [1] * (len(blocks) * len(names[False])), "i")
        for i in range(1, len(names[False]) + 1):
            for j in range(1, len(blocks) + 1):
                db.var("vals_elem_var%deb%d" % (i, j), "time_step num_el_in_blk%d" % j)

    def records():
        for i, frame in enumerate(frames):
            check_cancel()
            row, extra = [[float(i)]], []
            for name, spec in specs.items():
                vals = field_data(frame.fieldOutputs[name], spec, nodes if spec[0] else cells)
                if spec[0]:
                    row.extend(vals)
                else:
                    extra.extend(col[s] for col in vals for s in slices)
            yield row + extra

    with target.open("xb") as f:
        db.write(f, records())
    return dict(steps=steps, tensor_fields=[k for k, v in specs.items() if v[4]],
                nodal_vectors=[k for k, v in specs.items() if v[0] and v[2]],
                angular_fields=[k for k, v in specs.items()
                                if k in ("U", "COORD") and v[0] and v[2] and not v[3]],
                systems=datum_systems(odb.rootAssembly),
                instances=list(odb.rootAssembly.instances.keys()),
                fields=list(specs), skipped=skipped, frames=len(frames))


def main():
    from odbAccess import openOdb
    request = json.loads(Path("request.json").read_text(encoding="utf8"))
    output = Path("fields.e")
    db = openOdb(path=request["path"], readOnly=True)
    try:
        report = convert(db, output)
    finally:
        db.close()
    Path("report.json").write_text(json.dumps(report, allow_nan=False), encoding="utf8")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        Path("error.txt").write_text(str(exc), encoding="utf8")
        raise
