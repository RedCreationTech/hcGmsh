"""Read-only Abaqus Python 3 bridge. Executed in a private session directory."""
from array import array
from collections import OrderedDict
import ast
import hashlib
import json
import os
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
        self.connectivity = []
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
        if variable.startswith("connect"):
            self.connectivity.append(len(self.fixed))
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
        self.offsets = []
        for h, length, _ in arrays:
            self.offsets.append(offset)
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
    types = {}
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
            types.setdefault(element.type, {}).setdefault(name, []).append(element.label)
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
    return nodes, points, blocks, cells, types


def display_nodes(assembly, nodes):
    # Preserve file order, including nodes not referenced by any element.
    owners, labels, sets, internal = [], [], {}, {}

    def catalog(group):
        return internal if getattr(group, "isInternal", False) else sets

    for owner, part in assembly.instances.items():
        check_cancel()
        owners.append(owner)
        labels.append([n.label for n in part.nodes])
        for name, group in getattr(part, "nodeSets", {}).items():
            values = [n.label for n in group.nodes if (owner, n.label) in nodes]
            if values:
                catalog(group)[owner + "." + name] = {owner: values}
    for name, group in getattr(assembly, "nodeSets", {}).items():
        check_cancel()
        names, arrays = group.instanceNames, group.nodes
        if not names or not len(arrays):
            continue
        if len(names) == 1 and hasattr(arrays[0], "label"):
            arrays = (arrays,)
        if len(names) != len(arrays):
            continue
        selected = {}
        for owner, items in zip(names, arrays):
            values = [n.label for n in items if (owner, n.label) in nodes]
            if values:
                selected.setdefault(owner, []).extend(values)
        if selected:
            target = catalog(group)
            target[name if name not in target else "ASSEMBLY." + name] = selected
    return dict(node_owners=owners, node_labels=labels, node_sets=sets,
                internal_node_sets=internal)


def display_elements(odb, blocks, cells, types):
    assembly = odb.rootAssembly
    # Use the exact order of connectivity records. The original type is finer
    # than the Exodus topology (e.g. C3D8R and C3D8 both map to HEX8).
    labels = [[key[1] for key, _ in block] for block in blocks.values()]
    sets, materials, sections = {}, {}, {}
    definitions = getattr(odb, "sections", {})

    def collect(name, groups):
        target = {}
        for owner, members in groups:
            valid = [e.label for e in members if (owner, e.label) in cells]
            if valid:
                target.setdefault(owner, []).extend(valid)
        if target:
            sets[name] = target

    for owner, part in assembly.instances.items():
        for assignment in getattr(part, "sectionAssignments", ()):
            check_cancel()
            if getattr(assignment, "suppressed", False):
                continue
            section = assignment.sectionName
            labels_in_region = [e.label for e in assignment.region.elements
                                if (owner, e.label) in cells]
            if not labels_in_region:
                continue
            sections.setdefault(section, {}).setdefault(owner, []).extend(labels_in_region)
            if section in definitions:
                material = getattr(definitions[section], "material", None)
                if isinstance(material, str) and material:
                    materials.setdefault(material, {}).setdefault(owner, []).extend(labels_in_region)
        for name, group in getattr(part, 'elementSets', {}).items():
            check_cancel()
            collect(owner + '.' + name, [(owner, group.elements)])
    for name, group in getattr(assembly, 'elementSets', {}).items():
        check_cancel()
        owners, groups = group.instanceNames, group.elements
        if not owners or not len(groups):
            continue
        if len(owners) == 1 and hasattr(groups[0], 'label'):
            groups = (groups,)
        if len(owners) == len(groups):
            collect(name if name not in sets else 'ASSEMBLY.' + name, zip(owners, groups))
    return dict(labels=labels, types=types, sets=sets, materials=materials, sections=sections)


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


class SectionData:
    """Map ODB section points by category and number, not row or output order."""
    def __init__(self, assembly, blocks):
        self.elements, self.categories, self.frames = {}, {}, []
        self.saved = set()
        definitions = {}
        for owner, instance in assembly.instances.items():
            for element in instance.elements:
                if not element.type.startswith(("S3", "S4")):
                    continue
                category = getattr(element, "sectionCategory", None)
                if category is not None and len(category.sectionPoints):
                    definitions[owner, element.label] = category
        next_id = 1
        for b, block in enumerate(blocks.values(), 1):
            for row, (key, _) in enumerate(block):
                source = definitions.get(key)
                if source is None:
                    continue
                if source.name not in self.categories:
                    pts = {}
                    for pt in sorted(source.sectionPoints, key=lambda x: x.number):
                        pts[pt.number] = dict(id=next_id, number=pt.number,
                                              label=pt.description or str(pt.number))
                        # Keep the original ply identity even for duplicate captions.
                        match = re.search(r"(?:^|,)\s*Ply\s*=\s*([^,]+)", pt.description or "", re.I)
                        if match:
                            pts[pt.number]["ply"] = match.group(1).strip()
                        next_id += 1
                    counts = {}
                    for pt in pts.values():
                        counts[pt["label"]] = counts.get(pt["label"], 0) + 1
                    for pt in pts.values():
                        if counts[pt["label"]] > 1:
                            pt["label"] += " (#%d)" % pt["number"]
                    bottom = next((pt for pt in pts.values() if pt["label"].upper().startswith("SNEG")),
                                  next(iter(pts.values())))
                    self.categories[source.name] = dict(points=pts, bottom=bottom["id"])
                self.elements[key] = b, row, self.categories[source.name]

    def point(self, key, value):
        if key not in self.elements:
            return 0
        pt = getattr(value, "sectionPoint", None)
        if pt is None:
            return 0
        point = self.elements[key][2]["points"][pt.number]["id"]
        self.saved.add(point)
        return point

    def report(self):
        categories = []
        for name, category in self.categories.items():
            points = [p for p in category["points"].values() if p["id"] in self.saved]
            if points:
                categories.append(dict(name=name, points=points))
        return dict(categories=categories, frames=self.frames) if categories else {}


def section_samples(field, spec, sections, output, position, directions=None):
    """Keep signed values and the original IP or node label. Never average
    across neighbouring elements, instances or section points."""
    _, labels, vector, _, tensor = spec
    width = max(1, len(labels))
    stride = 3 if vector else width
    record = struct.Struct(">IIII%dd" % (stride + (6 if tensor else 0)))
    start = output.tell()
    axis_start = directions.tell() if directions is not None else None
    seen = set()
    try:
        samples = field.getSubset(position=position, readOnly=True).values
        for i, item in enumerate(samples):
            if i % 8192 == 0:
                check_cancel()
            if str(item.position) != str(position):
                continue
            key = item.instance.name, item.elementLabel
            layer = sections.point(key, item)
            if not layer:
                continue
            b, row, _ = sections.elements[key]
            sample = item.integrationPoint if str(position) == "INTEGRATION_POINT" else item.nodeLabel
            identity = b, row, layer, sample
            if not sample or identity in seen:
                raise ValueError("Ambiguous section point position")
            seen.add(identity)
            double = str(item.precision) == "DOUBLE_PRECISION"
            data = item.dataDouble if double else item.data
            values = list(data) if hasattr(data, "__len__") else [data]
            if len(values) != width or not all(map(math.isfinite, values)):
                raise ValueError("Invalid section point components")
            values.extend([0.] * (stride - width))
            if tensor or directions is not None:
                matrix = getattr(item, "localCoordSystemDouble" if double else "localCoordSystem", None)
                axes = check_axes(matrix, key)
                components = [x for axis in axes[:2] for x in axis]
                if tensor:
                    values.extend(components)
                elif directions is not None:
                    # Keep planar directions aligned with the node samples
                    # without changing the envelope record layout.
                    directions.write(struct.pack(">6d", *components))
            output.write(record.pack(*identity, *values))
    except InterruptedError:
        raise
    except (RuntimeError, AttributeError, ValueError, TypeError, KeyError):
        # A field need not support extrapolation. Disable just this position
        # without keeping any partial range or substituting centroid samples.
        output.seek(start)
        output.truncate()
        if directions is not None:
            directions.seek(axis_start)
            directions.truncate()
    return [start, output.tell()]


def field_data(field, spec, index, sections, stream):
    point, labels, vector, complex_field, tensor = spec
    if not point:
        from abaqusConstants import CENTROID
        field = field.getSubset(position=CENTROID, readOnly=True)
    width = max(1, len(labels))
    stride = 3 if vector else width
    out = [array("d", [0.]) * len(index) for _ in range(stride * (2 if complex_field else 1) + (6 if tensor else 0))]
    seen = bytearray(len(index))
    # .e retains the default location for stand-alone readers. Store alternate
    # centroids separately by solver row, never average through thickness.
    first = stream.tell()
    record = struct.Struct(">III%dd" % len(out))
    saved = set()
    for item in field.values:
        if str(item.position) != ("NODAL" if point else "CENTROID"):
            continue
        key = (item.instance.name, item.nodeLabel if point else item.elementLabel)
        i = index[key]
        layer = sections.point(key, item) if not point else 0
        if layer:
            if seen[i] == 1 or (i, layer) in saved:
                raise ValueError("Duplicate section sample at %s" % (key,))
            saved.add((i, layer))
            seen[i] = 2
        elif seen[i]:
            raise ValueError("Multiple values or section points at %s" % (key,))
        else:
            seen[i] = 1
        if i % 16384 == 0:
            check_cancel()
        values_out = [0.] * len(out) if layer else None
        double = str(item.precision) == "DOUBLE_PRECISION"
        if tensor:
            matrix = getattr(item, "localCoordSystemDouble" if double else "localCoordSystem", None)
            axes = check_axes(matrix, key)
            for k in range(6):
                if layer:
                    values_out[k-6] = axes[k//3][k%3]
                else:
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
                if layer:
                    values_out[part * stride + j] = v
                else:
                    out[part * stride + j][i] = v
        if layer:
            b, row, category = sections.elements[key]
            stream.write(record.pack(b, row, layer, *values_out))
            if layer == category["bottom"]:
                for col, value in zip(out, values_out):
                    col[i] = value
    if saved:
        for key, (b, row, category) in sections.elements.items():
            i = index[key]
            if seen[i] != 1 and (i, category["bottom"]) not in saved:
                for col in out:
                    col[i] = math.nan
                seen[i] = 2
    if not all(seen):
        raise ValueError("Incomplete spatial coverage in " + field.name)
    return out, first, sorted({layer for _, layer in saved})


def node_basis(kind, a, b, point):
    """*TRANSFORM axes are fixed at the original node, including C and S."""
    def difference(p, q):
        return tuple(x-y for x, y in zip(p, q))

    def unit(v):
        size = math.hypot(*v)
        if not math.isfinite(size) or not size:
            raise ValueError("节点位于极轴或方向退化")
        return tuple(t/size for t in v)

    def normal(x, y):
        v = tuple(x[i-2]*y[i-1]-x[i-1]*y[i-2] for i in range(3))
        if math.hypot(*v) < 1.e-12:
            raise ValueError("方向共线或节点位于极轴")
        return unit(v)

    if kind == "R":
        x = unit(a)
        z = normal(x, unit(b))
        return x, normal(z, x), z
    pole = unit(difference(b, a))
    radial = unit(difference(point, a))
    tangent = normal(pole, radial)
    if kind == "C":
        return normal(tangent, pole), tangent, pole
    return radial, tangent, normal(radial, tangent)


def keyword_fields(line):
    # Delimiters inside a quoted file or label are part of its name.
    fields, start, quoted = [], 0, False
    for i, char in enumerate(line):
        if char == '"':
            quoted = not quoted
        elif char == "," and not quoted:
            fields.append(line[start:i])
            start = i+1
    if quoted:
        raise ValueError("关键字引号未闭合")
    fields.append(line[start:])
    return fields


def unquote(text):
    text = text.strip()
    return text[1:-1] if text.startswith('"') and text.endswith('"') else "".join(text.split())


def deck_lines(deck, files):
    """Expand local model input, retaining the submitting directory at all depths."""
    root = deck.absolute().parent.resolve()
    active = set()
    visits = 0

    def expand(relative):
        nonlocal visits
        visits += 1
        if len(active) >= 32 or visits > 4096:
            raise ValueError("引用层级或次数超出限制")
        if not relative or relative.startswith(("//", "\\\\")) or "\0" in relative:
            raise ValueError("引用路径无效")
        path = Path(os.path.abspath(root / relative))
        # No indirect or out-of-tree reads from a sidecar discovered automatically.
        try:
            linked = root not in path.parents or path.is_symlink() or path.resolve() != path
        except RuntimeError as exc:
            raise ValueError("引用路径包含循环链接") from exc
        if linked:
            raise ValueError("引用不在作业目录内或使用了链接")
        name = path.relative_to(root).as_posix()
        if path in active:
            raise ValueError("循环引用 " + name)
        if not path.is_file():
            raise ValueError("找不到输入文件 " + name)
        active.add(path)
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            check_cancel()
            continued = ""
            for number, raw in enumerate(stream, 1):
                digest.update(raw)
                if number % 16384 == 0:
                    check_cancel()
                line = raw.decode("utf-8-sig" if number == 1 else "utf-8").strip()
                if not line or line.startswith("**"):
                    continue
                if continued:
                    line = continued + line
                    continued = ""
                if not line.startswith("*"):
                    yield line
                    continue
                if line.endswith(","):
                    if len(line) > 8192:
                        raise ValueError("关键字续行过长")
                    continued = line
                    continue
                if "".join(line.partition(",")[0].upper().split()) != "*INCLUDE":
                    yield line
                    continue
                args = keyword_fields(line)[1:]
                key, _, value = args[0].partition("=") if len(args) == 1 else ("", "", "")
                if key.strip().upper() != "INPUT":
                    raise ValueError("需要未加密的 INCLUDE INPUT 文件")
                yield from expand(unquote(value))
            if continued:
                raise ValueError("关键字续行不完整")
        active.remove(path)
        if files.setdefault(name, digest.hexdigest()) != digest.hexdigest():
            raise ValueError("读取期间输入文件发生变化")

    yield from expand(deck.name)


def assign_parameter(line, parameters):
    """Evaluate scalar assignments only. Never execute user Python."""
    functions = {"sin": math.sin, "cos": math.cos, "tan": math.tan,
                 "sqrt": math.sqrt, "abs": abs, "exp": math.exp}

    def number(node):
        if isinstance(node, ast.Name):
            result = parameters[node.id]
        elif isinstance(node, ast.Constant) and type(node.value) in (int, float):
            result = node.value
        elif isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd)):
            result = number(node.operand)
            if isinstance(node.op, ast.USub):
                result = -result
        elif isinstance(node, ast.BinOp):
            a, b = number(node.left), number(node.right)
            if isinstance(node.op, ast.Add):
                result = a+b
            elif isinstance(node.op, ast.Sub):
                result = a-b
            elif isinstance(node.op, ast.Mult):
                result = a*b
            elif isinstance(node.op, ast.Div):
                result = a//b if type(a) is type(b) is int else a/b
            elif isinstance(node.op, ast.Pow):
                if type(a) is type(b) is int and b >= 0:
                    # Preserve integer division downstream, without building huge powers.
                    if abs(a) > 1 and b > 53:
                        raise ValueError
                    result = a**b
                else:
                    result = math.pow(a, b)
            else:
                raise ValueError
        elif (isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and
              len(node.args) == 1 and not node.keywords):
            result = functions[node.func.id](number(node.args[0]))
        else:
            raise ValueError
        if not math.isfinite(result) or (type(result) is int and result.bit_length() > 53):
            raise ValueError
        return result

    try:
        if len(line) > 1024:
            raise ValueError
        for statement in ast.parse(line).body:
            if not (isinstance(statement, ast.Assign) and len(statement.targets) == 1
                    and isinstance(statement.targets[0], ast.Name)):
                raise ValueError
            parameters[statement.targets[0].id] = number(statement.value)
    except (ArithmeticError, KeyError, ValueError, SyntaxError, RecursionError) as exc:
        raise ValueError("参数赋值无效或使用了不支持的表达式") from exc


def transform_cards(deck, parts, files):
    # Evaluate assignments in input order. Data substitutions use the final
    # parameter values, including definitions appearing after *TRANSFORM.
    parameters = {"pi": math.pi}
    cards = []
    scope = pending = None
    assigning = False
    model = True
    for line in deck_lines(deck, files):
        if line.startswith("*"):
            if pending:
                raise ValueError("节点变换缺少坐标")
            keyword = "".join(line.partition(",")[0].upper().split())
            assigning = keyword == "*PARAMETER"
            if keyword == "*STEP":
                model = False
            if not model:
                continue
            if keyword in ("*ENDPART", "*ENDINSTANCE"):
                scope = None
            if keyword not in ("*PART", "*INSTANCE", "*TRANSFORM"):
                continue
            opts = {}
            for arg in keyword_fields(line)[1:]:
                key, _, value = arg.partition("=")
                opts[key.strip().upper()] = unquote(value).upper()
            if keyword == "*TRANSFORM":
                kind = opts.get("TYPE", "R")
                if kind not in ("R", "C", "S") or not opts.get("NSET"):
                    raise ValueError("节点变换类型或节点集无效")
                pending = scope, opts["NSET"], kind
            else:
                if not opts.get("NAME"):
                    raise ValueError("无法识别部件或实例名称")
                scope = keyword, opts["NAME"]
                if keyword == "*INSTANCE":
                    parts[opts["NAME"]] = opts.get("PART")
        elif assigning:
            assign_parameter(line, parameters)
        elif pending:
            cards.append((*pending, line))
            pending = None
    if pending:
        raise ValueError("节点变换缺少坐标")
    for scope, name, kind, line in cards:
        values = []
        for item in line.rstrip(",").split(","):
            text = item.strip()
            if text.startswith("<") and text.endswith(">"):
                key = text[1:-1].strip()
                if key not in parameters:
                    raise ValueError("未定义参数 " + key)
                values.append(parameters[key])
            else:
                try:
                    values.append(float(text.upper().replace("D", "E") or 0.))
                except ValueError as exc:
                    raise ValueError("节点变换坐标格式无效") from exc
        if len(values) != 6 or not all(map(math.isfinite, values)):
            raise ValueError("节点变换需要两个三维点")
        yield scope, name, kind, values[:3], values[3:]


def transform_nodes(assembly, scope, name, parts):
    # Use the ODB's resolved membership, including generated sets. Labels
    # are only unique inside an instance. Never guess from a bare label.
    def node_set(obj):
        keys = [key for key in obj.nodeSets.keys() if key.upper() == name]
        return obj.nodeSets[keys[0]] if len(keys) == 1 else None

    if scope is None:
        group = node_set(assembly)
        if group is not None:
            owners, groups = group.instanceNames, group.nodes
            if len(owners) == 1 and len(groups) and hasattr(groups[0], "label"):
                groups = (groups,)
            if len(owners) != len(groups):
                raise ValueError("无法匹配装配节点集")
            for key, nodes in zip(owners, groups):
                yield key, nodes, None
            return
        if len(assembly.instances) != 1:
            raise ValueError("找不到装配节点集 " + name)
    found = False
    for key, instance in assembly.instances.items():
        if scope:
            kind, owner = scope
            source = key.upper() if kind == "*INSTANCE" else parts.get(key.upper())
            if source != owner:
                continue
        group = node_set(instance)
        if group is None:
            raise ValueError("找不到实例节点集 " + name)
        found = True
        yield key, group.nodes, instance.localCoordSystem if scope else None
    if not found:
        raise ValueError("节点集没有匹配实例")


def nodal_directions(assembly, deck, index, points, files):
    # odbAccess.FieldValue does not promise a nodal rotation for ordinary
    # vectors. Bind sibling input definitions to ODB sets, all or nothing.
    try:
        if not deck or not deck.is_file():
            return [], 0, ""
        parts = {}
        cards = list(transform_cards(deck, parts, files))
        if not cards:
            return [], 0, ""
        axes, used = [], bytearray(len(index))
        if parts and set(parts) != {k.upper() for k in assembly.instances.keys()}:
            raise ValueError("实例清单与输出数据库不一致")
        for scope, name, kind, a, b in cards:
            matched = 0
            for key, group, placement in transform_nodes(assembly, scope, name, parts):
                p, q = a, b
                if placement:
                    if len(placement) != 4 or len(placement[3]) != 3:
                        raise ValueError("无法识别实例定位")
                    basis = check_axes(placement[:3], key)
                    offset = placement[3] if kind != "R" else (0., 0., 0.)

                    def world(v):
                        return tuple(offset[j]+sum(t*r[j] for t, r in zip(v, basis))
                                     for j in range(3))
                    p, q = world(a), world(b)
                if not axes:
                    axes = [array("d", [IDENTITY[k//3][k%3]]) * len(index) for k in range(6)]
                for node in group:
                    if matched % 16384 == 0:
                        check_cancel()
                    i = index[key, node.label]
                    if used[i]:
                        raise ValueError("同一节点存在重复变换")
                    local = node_basis(kind, p, q, points[i])
                    for k in range(6):
                        axes[k][i] = local[k//3][k%3]
                    used[i] = 1
                    matched += 1
            if not matched:
                raise ValueError("节点集为空")
    except InterruptedError:
        raise
    except (UnicodeError, OSError):
        return [], 0, "无法读取配套的 UTF-8 输入文件"
    except ValueError as exc:
        return [], 0, str(exc)[:100]
    except (KeyError, AttributeError, TypeError, IndexError):
        return [], 0, "无法匹配实例和节点集"
    return axes, sum(used), ""


def extrapolated(field, spec, cells, blocks, nodes, offsets, frame_values):
    """Return contributions in connectivity order, never a centroid substitute for IP data."""
    from abaqusConstants import ELEMENT_NODAL
    locations = {str(loc.position) for loc in field.locations}
    if locations == {"CENTROID"}:
        return [array("d", (value for i, value in enumerate(col)
                            for _ in range(offsets[i+1]-offsets[i]))) for col in frame_values]
    width = max(1, len(spec[1]))
    stride = 3 if spec[2] else width
    size = stride * (2 if spec[3] else 1)
    # The directions of extrapolated contributions need not coincide with
    # the centroid directions. Keep the first two local axes for each corner.
    values = [array("d", [0.]) * offsets[-1] for _ in range(size + (6 if spec[4] else 0))]
    seen = bytearray(offsets[-1])
    for n, item in enumerate(field.getSubset(position=ELEMENT_NODAL, readOnly=True).values):
        if n % 16384 == 0:
            check_cancel()
        owner = item.instance.name
        index = cells[owner, item.elementLabel]
        position = offsets[index] + blocks[index].index(nodes[owner, item.nodeLabel]+1)
        if seen[position] or str(item.position) != "ELEMENT_NODAL":
            raise ValueError("Ambiguous contribution")
        seen[position] = 1
        double = str(item.precision) == "DOUBLE_PRECISION"
        if spec[4]:
            axes = check_axes(getattr(item, "localCoordSystemDouble" if double else "localCoordSystem", None),
                              (owner, item.elementLabel, item.nodeLabel))
            for k in range(6):
                values[size+k][position] = axes[k//3][k%3]
        parts = [item.dataDouble if double else item.data]
        if spec[3]:
            parts.append(item.conjugateDataDouble if double else item.conjugateData)
        for part, data in enumerate(parts):
            if not hasattr(data, "__len__"):
                data = (data,)
            if len(data) != width or not all(map(math.isfinite, data)):
                raise ValueError("Invalid contribution")
            for j, value in enumerate(data):
                values[part * stride + j][position] = value
    if not all(seen):
        raise ValueError("Missing nodal contributions")
    return values


def integration_points(kind):
    """Abaqus IP order in VTK parametric space (not brick connectivity order)."""
    if kind in ("S4R", "S4RT", "S4R5"):
        return ((.5, .5, 0.),)
    if kind in ("S3", "S3R", "S3RT"):
        return ((1./3, 1./3, 0.),)
    if kind == "S4":
        g = (.5 - .5/math.sqrt(3), .5 + .5/math.sqrt(3))
        return tuple((x, y, 0.) for y in g for x in g)
    if kind in ("C3D8R", "C3D8RH", "C3D8RT"):
        return ((.5, .5, .5),)
    if kind in ("C3D8", "C3D8I", "C3D8H", "C3D8T", "C3D8IH"):
        g = (.5 - .5/math.sqrt(3), .5 + .5/math.sqrt(3))
        return tuple((x, y, z) for z in g for y in g for x in g)
    if kind in ("C3D4", "C3D4H", "C3D4T"):
        return ((.25, .25, .25),)
    if kind in ("C3D10", "C3D10H"):
        a, b = (5+3*math.sqrt(5))/20, (5-math.sqrt(5))/20
        return ((b, b, b), (a, b, b), (b, a, b), (b, b, a))
    return ()


def material_directions(frame, rows, stream, sections):
    """Save only explicit integration point directions, never extrapolated axes."""
    record = struct.Struct(">III12f")
    start = stream.tell()
    skipped = 0
    written = set()
    # Prefer stress. Another tensor may cover a disjoint instance.
    fields = frame.fieldOutputs
    for field_name in sorted(fields.keys(), key=lambda k: k != "S"):
        field = fields[field_name]
        if (not str(field.type).startswith("TENSOR") or
                not any(str(loc.position) == "INTEGRATION_POINT" for loc in field.locations)):
            continue
        try:
            from abaqusConstants import INTEGRATION_POINT
            values = field.getSubset(position=INTEGRATION_POINT, readOnly=True).values
            grouped = {}
            for n, item in enumerate(values):
                if n % 8192 == 0:
                    check_cancel()
                if str(item.position) != "INTEGRATION_POINT":
                    continue
                key = item.instance.name, item.elementLabel
                layer = sections.point(key, item)
                sample = key, layer
                if sample in written or key not in rows:
                    continue
                block, row, points = rows[key]
                if sample not in grouped:
                    # Avoid retaining an ODB object or 9 Python floats per point.
                    grouped[sample] = [None] * len(points) if points else None
                buffer = grouped[sample]
                if buffer is None:
                    continue
                number = item.integrationPoint
                double = str(item.precision) == "DOUBLE_PRECISION"
                axes = getattr(item, "localCoordSystemDouble" if double else "localCoordSystem", None)
                # Require a complete set per layer, independent of other plies.
                if (not number or not 1 <= number <= len(points) or
                        buffer[number-1] or axes is None or not len(axes)):
                    grouped[sample] = None
                    continue
                try:
                    axes = check_axes(axes, key)
                except ValueError:
                    grouped[sample] = None
                    continue
                buffer[number-1] = (integer(layer) if sections.elements else b"") + record.pack(block, row, number, *points[number-1],
                                               *(x for axis in axes for x in axis))
        except InterruptedError:
            raise
        except Exception:
            # Some databases cannot expose IP values. Other field plots still work.
            skipped += 1
            continue
        for key, buffer in grouped.items():
            if buffer is None or not all(buffer):
                skipped += 1
                continue
            written.add(key)
            stream.writelines(buffer)
        if not sections.elements and len(written) == len(rows):
            break
    return [start, stream.tell(), skipped]


def convert(odb, target, deck=None):
    nodes, points, blocks, cells, types = mesh(odb)
    frames, steps = timeline(odb)
    specs, skipped = schema(frames)
    names = {k: [col for name, spec in specs.items() if spec[0] == k
                 for col in columns(name, spec)] for k in (True, False)}
    files = {}
    directions, count, error = nodal_directions(odb.rootAssembly, deck, nodes, points, files)
    if directions:
        names[True].extend("__gmp_N"+a+c for a in "ab" for c in "XYZ")
    if any(len(set(v)) != len(v) for v in names.values()):
        raise ValueError("Ambiguous field component names")
    dims = dict(num_nodes=len(nodes), num_elem=len(cells), num_el_blk=len(blocks),
                num_node_sets=1, num_nod_ns1=len(nodes))
    for i, ((_, kind), block) in enumerate(blocks.items(), 1):
        dims["num_el_in_blk%d" % i] = len(block)
        dims["num_nod_per_el%d" % i] = len(block[0][1])
    if names[True]:
        dims["num_nod_var"] = len(names[True])
    if names[False]:
        dims["num_elem_var"] = len(names[False])
    db = Exodus(dims, len(frames))
    # A separate optional node set keeps orphan and interior nodes addressable
    # without enabling their incident volume elements.
    db.var("ns_status", "num_node_sets", [1], "i")
    db.var("ns_prop1", "num_node_sets", [1], "i", name="ID")
    db.var("ns_names", "num_node_sets len_name", ["GMP-ODB-Nodes"], "s")
    db.var("node_ns1", "num_nod_ns1", range(1, len(nodes) + 1), "i")
    db.var("eb_status", "num_el_blk", [1] * len(blocks), "i")
    db.var("eb_prop1", "num_el_blk", range(1, len(blocks) + 1), "i", name="ID")
    db.var("eb_names", "num_el_blk len_name", ["Block-%s" % i for i in range(1, len(blocks) + 1)], "s")
    db.var("coor_names", "num_dim len_name", ["x", "y", "z"], "s")
    coordinate_start = len(db.fixed)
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

    # Read the complete current frame, not just the current VTK display group.
    # Nodal values and topology use the existing CDF offsets. Only element-node
    # contributions need separate storage, local to this read-only ODB session.
    links = [conn for block in blocks.values() for _, conn in block]
    offsets = [0]
    for conn in links:
        offsets.append(offsets[-1]+len(conn))
    catalog, unavailable = {}, set()
    direction_offsets = []
    material_offsets = []
    sections = SectionData(odb.rootAssembly, blocks)
    # The original block/row is stable through display-group extraction.
    rules = {name: integration_points(name) for name in types}
    material_rows = {}
    if any(str(field.type).startswith("TENSOR") and any(
            str(loc.position) == "INTEGRATION_POINT" for loc in field.locations)
           for frame in frames for field in frame.fieldOutputs.values()):
        by_cell = {(owner, label): rules[name] for name, instances in types.items()
                   for owner, labels in instances.items() for label in labels}
        material_rows = {key: (b, i, by_cell[key]) for b, block in enumerate(blocks.values(), 1)
                         for i, (key, _) in enumerate(block)}
        del by_cell

    def records():
        for i, frame in enumerate(frames):
            check_cancel()
            section_frame = []
            sections.frames.append(section_frame)
            row, extra = [[float(i)]], []
            for name, spec in specs.items():
                vals, start, saved = field_data(frame.fieldOutputs[name], spec, nodes if spec[0] else cells,
                                         sections, layers)
                if layers.tell() != start:
                    # VTK groups XYZ columns into one vector.
                    columns_out = list(columns(name, spec))
                    keys = []
                    while columns_out:
                        col = columns_out.pop(0)
                        width = 1
                        if col.endswith("X") and columns_out[:2] == [col[:-1]+"Y", col[:-1]+"Z"]:
                            width, col = 3, col[:-1]
                            del columns_out[:2]
                        keys.append([col, width])
                    section_frame.append(dict(start=start, end=layers.tell(), arrays=keys, saved=saved,
                        dual=any(str(loc.position) == "INTEGRATION_POINT"
                                 for loc in frame.fieldOutputs[name].locations)))
                    if not spec[3]:
                        from abaqusConstants import ELEMENT_NODAL, INTEGRATION_POINT
                        field = frame.fieldOutputs[name]
                        entry = section_frame[-1]
                        entry["centroid"] = [start, layers.tell()]
                        entry["ip"] = section_samples(field, spec, sections, envelope, INTEGRATION_POINT)
                        planar = str(field.type) in ("TENSOR_3D_PLANAR", "TENSOR_2D_PLANAR")
                        if planar:
                            entry["node_axes"] = contributions.tell()
                        entry["engineering"] = bool(getattr(field, "isEngineeringTensor", False))
                        entry["node"] = section_samples(field, spec, sections, envelope, ELEMENT_NODAL,
                                                         contributions if planar else None)
                    unavailable.add(name)
                    catalog.pop("C:" + name, None)
                point, labels, vector, complex_field, tensor = spec
                if name not in unavailable:
                    key = ("P:" if point else "C:") + name
                    entry = catalog.setdefault(key, dict(labels=labels, vector=vector, tensor=bool(tensor),
                                                         complex=complex_field, offsets=[]))
                    if tensor:
                        prefix, entry["engineering"] = tensor
                        entry["order"] = [labels.index(prefix + suffix)
                                          for suffix in ("11", "22", "33", "12", "13", "23")]
                        valid = {str(k) for k in getattr(frame.fieldOutputs[name], "validInvariants", ())}
                        entry["invariants"] = sorted(valid.intersection(entry.get("invariants", valid)))
                    if point:
                        entry["offsets"].append(f.tell()+8+len(row[1:])*8*len(nodes))
                    else:
                        try:
                            rows = extrapolated(frame.fieldOutputs[name], spec, cells, links, nodes, offsets, vals)
                        except InterruptedError:
                            raise
                        except Exception:
                            # Some ODBs cannot extrapolate this field. Keep the
                            # normal plot available but do not offer bad bounds.
                            unavailable.add(name)
                            del catalog[key]
                        else:
                            entry["offsets"].append(contributions.tell())
                            for col in rows:
                                contributions.write(packed("d", col))
                if spec[0]:
                    row.extend(vals)
                else:
                    extra.extend(col[s] for col in vals for s in slices)
            if directions:
                direction_offsets.append(f.tell()+8+(len(row)-1)*8*len(nodes))
            if material_rows:
                material_offsets.append(material_directions(frame, material_rows, orientations, sections))
            yield row + directions + extra

    with target.open("xb") as f, target.with_suffix(".contributions").open("xb") as contributions, \
            target.with_suffix(".sections").open("xb") as layers, \
            target.with_suffix(".envelope").open("xb") as envelope, \
            target.with_suffix(".orient").open("xb") as orientations:
        db.write(f, records())
    return dict(steps=steps, nodal_count=count, nodal_error=error, deck_files=files,
                tensor_fields=[k for k, v in specs.items() if v[4]],
                element_vectors=[k for k, v in specs.items() if not v[0] and v[2]],
                nodal_vectors=[k for k, v in specs.items() if v[0] and v[2]],
                angular_fields=[k for k, v in specs.items()
                                if k in ("U", "COORD") and v[0] and v[2] and not v[3]],
                systems=datum_systems(odb.rootAssembly),
                elements=dict(display_elements(odb, blocks, cells, types),
                              value_fields=catalog, material_offsets=material_offsets,
                              section_axes=bool(sections.elements), section_points=sections.report(),
                              coordinate_offsets=db.offsets[coordinate_start:coordinate_start+3],
                              direction_offsets=direction_offsets,
                              connectivity=[[db.offsets[j], len(block[0][1])]
                                            for j, block in zip(db.connectivity, blocks.values())],
                              **display_nodes(odb.rootAssembly, nodes)),
                block_instances=[owner for owner, _ in blocks],
                instances=list(odb.rootAssembly.instances.keys()),
                fields=list(specs), skipped=skipped, frames=len(frames))


def main():
    from odbAccess import openOdb
    request = json.loads(Path("request.json").read_text(encoding="utf8"))
    output = Path("fields.e")
    db = openOdb(path=request["path"], readOnly=True)
    try:
        report = convert(db, output, Path(request["path"]).with_suffix(".inp"))
    finally:
        db.close()
    Path("report.json").write_text(json.dumps(report, allow_nan=False), encoding="utf8")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        Path("error.txt").write_text(str(exc), encoding="utf8")
        raise
