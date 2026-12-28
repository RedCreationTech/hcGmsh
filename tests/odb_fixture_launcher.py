#!/usr/bin/env python3
"""Synthetic odbAccess boundary for the targeted GUI test only."""
import json
import math
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace as Obj
import time


def instance(name, index, labels):
    vertices = [(0, 0, 0), (2, 0, 0), (2, 1, 0), (0, 1, 0),
                (0, 0, 1), (2, 0, 1), (2, 1, 1), (0, 1, 1)]
    nodes = [Obj(label=n, coordinates=(x + 2.3 * index, y, z))
             for n, (x, y, z) in zip(labels, vertices)]
    return Obj(name=name, nodes=nodes, elements=[Obj(label=31, type="C3D8R", connectivity=labels)])


def bricks(name, index, data):
    nodes = [Obj(label=101+3*(i*4+j), coordinates=(i*.5+2.3*index, y, z))
             for i in range(5) for j, (y, z) in enumerate(((0,0), (1,0), (0,1), (1,1)))]
    cells = [Obj(label=label, type=data["types"][i],
                 connectivity=[nodes[i*4+j].label for j in (0,4,5,1,2,6,7,3)])
             for i, label in enumerate(data["bricks"])]
    ends = Obj(elements=[cells[0], cells[-1]])
    assignments = [Obj(sectionName=section, region=Obj(elements=members), suppressed=inactive)
                   for section, members, inactive in (("Head", cells[:1], False),
                       ("Body", cells[1:3], False), ("Tail", cells[3:], False),
                       ("Unused", cells, True))]
    if data.get("reorder"):
        cells.reverse()
    sets = {}
    if data.get("orphan"):
        nodes.append(Obj(label=data["orphan"], coordinates=(1.+2.3*index, .5, 1.6)))
        sets = {"MID": Obj(nodes=nodes[8:12]), "FREE": Obj(nodes=[nodes[-1]])}
        if data.get("reorder"):
            nodes.reverse()
    return Obj(name=name, nodes=nodes, nodeSets=sets, elements=cells, elementSets={"ENDS": ends},
               sectionAssignments=assignments)


def frame(t, amplitude, instances):
    u, temp, pressure = [], [], []
    for i, part in enumerate(instances.values(), 1):
        for j, n in enumerate(part.nodes):
            state = dict(instance=part, nodeLabel=n.label, position="NODAL")
            u.append(Obj(**state, precision="DOUBLE_PRECISION",
                         dataDouble=(0., 0., amplitude * i * (j + 1) / 80)))
            temp.append(Obj(**state, precision="SINGLE_PRECISION",
                            data=290. + amplitude * i * (j + 1)))
        for e in part.elements:
            pressure.append(Obj(instance=part, position="CENTROID", elementLabel=e.label,
                                precision="DOUBLE_PRECISION",
                                dataDouble=amplitude * (10*i+(e.label-31)/10)))

    def subset(position, readOnly):
        assert readOnly is True
        if position == "ELEMENT_NODAL":
            contributions = []
            for item in pressure:
                element = next(e for e in item.instance.elements if e.label == item.elementLabel)
                for j, node in enumerate(element.connectivity):
                    # Distinct extrapolated end values; averaging at a shared
                    # face differs from either adjacent integration point.
                    value = item.dataDouble + amplitude*(.25 if j in (1,2,5,6) else -.25)
                    contributions.append(Obj(instance=item.instance, position=position,
                        elementLabel=item.elementLabel, nodeLabel=node,
                        precision="DOUBLE_PRECISION", dataDouble=value))
            return Obj(name="PRESS", values=contributions[::-1])
        assert position == "CENTROID"
        return Obj(name="PRESS", values=pressure[::-1])

    def field(name, values, components=()):
        return Obj(name=name, type="VECTOR" if components else "SCALAR",
                   componentLabels=components, isComplex=False, values=values[::-1],
                   locations=[Obj(position="NODAL")])

    fields = {"U": field("U", u, ("U1", "U2", "U3")), "TEMP": field("TEMP", temp),
              "PRESS": Obj(name="PRESS", type="SCALAR", componentLabels=(), isComplex=False,
                           locations=[Obj(position="INTEGRATION_POINT")], getSubset=subset)}
    if t > 0:
        fields["PARTIAL"] = field("PARTIAL", temp)
    return Obj(frameValue=t, fieldOutputs=fields)


def orientation(degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return ((c, s, 0.), (-s, c, 0.), (0., 0., 1.))


def add_tensors(frame, instances, angles, scale, broken):
    def tensor(name, engineering):
        values = []
        for i, part in enumerate(instances.values()):
            local = orientation(angles[i])
            if scale == 2 and i == 1:
                local = tuple((z, x, y) for x, y, z in local)
            a = scale * (i + 1)
            data = tuple(a * v for v in (2., -4., 1., 8. if engineering else 4., 0., 0.))
            args = dict(instance=part, position="CENTROID", elementLabel=31)
            if i == 0:
                values.append(Obj(**args, precision="DOUBLE_PRECISION", dataDouble=data,
                                  conjugateDataDouble=tuple(-x*.5 for x in data),
                                  localCoordSystemDouble=local))
            else:
                values.append(Obj(**args, precision="SINGLE_PRECISION", data=data,
                                  conjugateData=tuple(-x*.5 for x in data),
                                  localCoordSystem=(local[1], local[0], local[2]) if broken else local))

        def subset(position, readOnly):
            assert position == "CENTROID" and readOnly is True
            return Obj(name=name, values=values[::-1])

        return Obj(name=name, type="TENSOR_3D_FULL", isComplex=not engineering,
                   isEngineeringTensor=engineering, getSubset=subset,
                   locations=[Obj(position="CENTROID")],
                   componentLabels=tuple(name+s for s in ("11", "22", "33", "12", "13", "23")))
    frame.fieldOutputs.update(E=tensor("E", True), S=tensor("S", False))


def add_envelope(f, instances, amp, affine):
    def subset(position, readOnly):
        assert readOnly
        values = []
        for part in instances.values():
            for cell in part.elements:
                for pt in cell.sectionCategory.sectionPoints:
                    a, b = affine[str(pt.number)]
                    if amp == 3 and pt.description.startswith("SPOS"):
                        continue
                    axes = orientation(10 * pt.number + amp)
                    if hasattr(cell, "axes"):
                        axes = cell.axes
                        a += cell.offset
                    if position == "CENTROID":
                        sites = [(0, 0.)]
                    elif position == "INTEGRATION_POINT":
                        sites = enumerate((-1., 1., -1., 1.), 1)
                    else:
                        assert position == "ELEMENT_NODAL"
                        sites = [] if amp == 4 else zip(cell.connectivity, (-math.sqrt(3), math.sqrt(3),
                                                                            math.sqrt(3), -math.sqrt(3)))
                    for sample, xi in sites:
                        value = amp * (a + b * xi)
                        row = dict(instance=part, elementLabel=cell.label, position=position,
                                   sectionPoint=pt, localCoordSystemDouble=axes,
                                   precision="DOUBLE_PRECISION", dataDouble=(value, -value, 0., value / 2))
                        if position == "INTEGRATION_POINT":
                            row["integrationPoint"] = sample
                        elif position == "ELEMENT_NODAL":
                            row["nodeLabel"] = sample
                        values.append(Obj(**row))
        return Obj(name="S", values=values[::-1])
    f.fieldOutputs["S"] = Obj(name="S", type="TENSOR_3D_PLANAR", isComplex=False,
        locations=[Obj(position="INTEGRATION_POINT")], componentLabels=("S11","S22","S33","S12"),
        getSubset=subset)


def add_shells(f, instances, amp):
    def subset(position, readOnly):
        if position == "ELEMENT_NODAL":
            return Obj(name="S", values=[])
        assert readOnly and position in ("CENTROID", "INTEGRATION_POINT")
        rows = []
        for j, part in enumerate(instances.values()):
            for cell in part.elements:
                for pt in cell.sectionCategory.sectionPoints:
                    if amp == 3 and pt.description.startswith("SPOS"):
                        continue
                    value = amp * 100 + j * 10 + pt.number
                    values = (value, -value, 0., value/2)
                    axes = orientation(10 * pt.number + amp)
                    row = dict(instance=part, elementLabel=cell.label, position=position,
                               integrationPoint=1, sectionPoint=pt)
                    if j:
                        rows.append(Obj(**row, precision="SINGLE_PRECISION", data=values,
                                        localCoordSystem=axes))
                    else:
                        rows.append(Obj(**row, precision="DOUBLE_PRECISION", dataDouble=values,
                                        localCoordSystemDouble=axes))
        return Obj(name="S", values=rows[::-1])
    f.fieldOutputs["S"] = Obj(name="S", type="TENSOR_3D_PLANAR", isComplex=False,
        locations=[Obj(position="INTEGRATION_POINT")],
        componentLabels=("S11", "S22", "S33", "S12"), getSubset=subset)


def add_value_tensors(f, instances, cases, amp):
    # A rearranged field with local axes at ELEMENT_NODAL, intentionally
    # distinct from the centroid. Mix the two precision accessors.
    suffixes = ("12", "33", "11", "23", "22", "13")
    paired = "imaginary" in cases

    def subset(position, readOnly, vector=False):
        if position == "INTEGRATION_POINT" and "ip_degrees" in cases:
            assert readOnly and not vector
            rows = []
            for i, part in enumerate(instances.values()):
                for j, e in enumerate(part.elements):
                    for ip in range(1, 2 if e.type.endswith("R") else 9):
                        angle = (-1)**i*(cases["ip_degrees"][j] + 5*ip + 15*amp)
                        axes = orientation(angle) if amp else None
                        # At Release step start, one element lacks the last IP.
                        if amp == 3 and i == 1 and j == 3 and ip == 8:
                            continue
                        row = dict(instance=part, position=position, elementLabel=e.label,
                                   integrationPoint=ip)
                        if i:
                            rows.append(Obj(**row, precision="SINGLE_PRECISION", localCoordSystem=axes))
                        else:
                            rows.append(Obj(**row, precision="DOUBLE_PRECISION", localCoordSystemDouble=axes))
            return Obj(values=rows[::-1])
        assert readOnly and position in ("CENTROID", "ELEMENT_NODAL")
        rows = []
        for i, part in enumerate(instances.values()):
            for j, e in enumerate(part.elements):
                factor = amp * cases["weights"][i]
                h = cases["hydrostatic"][j] * factor
                a = cases["normal"][j] * factor
                raw = (0., h, a+h, 0., h, 0.)
                axes = orientation(cases["angles"][j])
                if position == "CENTROID":
                    raw = (0., 0., 999.*factor, 0., 0., 0.)
                    axes = orientation(0)
                if vector:
                    raw = ((-1)**j * a, 0., 0.)
                if paired:
                    b = cases["imaginary"][j] * factor
                    imag = (0., 0., 0., 0., b, 0.)
                    if vector:
                        raw, imag = raw[:2], (0., b)
                for node in e.connectivity if position == "ELEMENT_NODAL" else (None,):
                    item = dict(instance=part, position=position, elementLabel=e.label, nodeLabel=node)
                    if paired:
                        item["conjugateDataDouble" if i == 0 else "conjugateData"] = imag
                    if i == 0:
                        rows.append(Obj(**item, precision="DOUBLE_PRECISION",
                                        dataDouble=raw, localCoordSystemDouble=axes))
                    else:
                        rows.append(Obj(**item, precision="SINGLE_PRECISION",
                                        data=raw, localCoordSystem=axes))
        return Obj(name="V" if vector else "S", values=rows[::-1])

    f.fieldOutputs["S"] = Obj(name="S", type="TENSOR_3D_FULL", isComplex=paired,
        isEngineeringTensor=False, locations=[Obj(position="INTEGRATION_POINT")],
        validInvariants=("MISES","TRESCA","PRESS","INV3","MAX_PRINCIPAL","MID_PRINCIPAL","MIN_PRINCIPAL"),
        componentLabels=tuple("S"+label for label in suffixes), getSubset=subset)
    f.fieldOutputs["V"] = Obj(name="V", type="VECTOR", isComplex=paired,
        locations=[Obj(position="INTEGRATION_POINT")], componentLabels=("V1","V2") if paired else ("V1","V2","V3"),
        getSubset=lambda **kw: subset(vector=True, **kw))
    if "heat_flux" in cases:
        def heat_flux(position, readOnly):
            assert readOnly and position in ("CENTROID", "ELEMENT_NODAL")
            rows = []
            for i, part in enumerate(instances.values()):
                for j, e in enumerate(part.elements):
                    factor = (i+1)*(j+1)*amp
                    for node in e.connectivity if position == "ELEMENT_NODAL" else (None,):
                        rows.append(Obj(instance=part, position=position, elementLabel=e.label,
                                        nodeLabel=node, precision="DOUBLE_PRECISION",
                                        dataDouble=tuple(factor*v for v in cases["heat_flux"])))
            return Obj(name="HFL", values=rows[::-1])
        f.fieldOutputs["HFL"] = Obj(name="HFL", type="VECTOR", isComplex=False,
                                    locations=[Obj(position="CENTROID")],
                                    componentLabels=("HFL1", "HFL2", "HFL3"), getSubset=heat_flux)
    values = []
    for i, part in enumerate(instances.values()):
        for j, node in enumerate(part.nodes):
            shear = amp * cases["engineering_shear"] * (j + 1 + i * 30)
            values.append(Obj(instance=part, position="NODAL", nodeLabel=node.label,
                              precision="DOUBLE_PRECISION", dataDouble=(shear,0.,0.,0.,0.,0.)))
            if paired:
                values[-1].conjugateDataDouble = (amp * cases["imaginary_shear"],0.,0.,0.,0.,0.)
    f.fieldOutputs["E"] = Obj(name="E", type="TENSOR_3D_FULL", isComplex=paired,
        isEngineeringTensor=True, locations=[Obj(position="NODAL")], values=values[::-1],
        validInvariants=("MISES",) if amp == .5 else ("MISES","TRESCA"),
        componentLabels=tuple("E"+label for label in suffixes))


def open_odb(path, readOnly):
    assert readOnly is True
    source = Path(path)
    data = json.loads(source.read_text(encoding="utf8"))
    assert data["fixture"].startswith("Simulated odbAccess")
    if "Cancel" in source.name:
        for _ in range(100):
            if Path("cancel").exists():
                raise InterruptedError()
            time.sleep(.04)
    instances = {k: bricks(k, i, data) if "bricks" in data else instance(k, i, data["labels"])
                 for i, k in enumerate(data["instances"])}
    if "shells" in data:
        for part, (name, pts) in zip(instances.values(), data["shells"].items()):
            part.nodes = part.nodes[:4]
            cell = part.elements[0]
            cell.type = "S4" if "affine" in data else "S4R"
            if "affine" in data:
                part.sectionAssignments = [Obj(sectionName="Head", region=Obj(elements=[cell]))]
            cell.connectivity = cell.connectivity[:4]
            cell.sectionCategory = Obj(name=name, sectionPoints=[
                Obj(number=int(n), description=v) for n, v in pts.items()])
            if "fold" in data:
                # Two S4s share one edge. The second face can rotate about
                # that edge while its material axes rotate in its own plane.
                i = list(instances).index(part.name)
                angle, spin, shift = data["fold"][i]
                c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
                x = 2.3 * i
                part.nodes[1].coordinates = (x + 1, 0, 0)
                part.nodes[2].coordinates = (x + 1, 1, 0)
                part.nodes.extend(Obj(label=105+y, coordinates=(x+1+c, y, s)) for y in (0, 1))
                cell.axes = orientation(0)
                cell.offset = 0
                basis = [(a*c, b, a*s) for a, b, _ in orientation(spin)[:2]] + [(-s, 0., c)]
                other = Obj(label=41, type="S4", connectivity=[102,105,106,103],
                            sectionCategory=cell.sectionCategory, axes=basis, offset=shift)
                part.elements.append(other)
                part.sectionAssignments[0].region.elements.append(other)
    steps = {k: Obj(description="模拟接口", domain="TIME", timePeriod=1.,
                    frames=[frame(t, a, instances) for t, a in rows])
             for k, rows in data["steps"].items()}
    if "shells" in data:
        for name, step in steps.items():
            for f, (_, amp) in zip(step.frames, data["steps"][name]):
                if "affine" in data:
                    add_envelope(f, instances, amp, data["affine"])
                else:
                    add_shells(f, instances, amp)
    if "tensor_cases" in data:
        for name, step in steps.items():
            for f, (_, amp) in zip(step.frames, data["steps"][name]):
                add_value_tensors(f, instances, data["tensor_cases"], amp)
    systems = {}
    if "reference_angle" in data:
        axes = orientation(data["reference_angle"])
        def to_world(point):
            origin = data.get("reference_origin", (8., 8., 8.))
            return tuple(origin[i] + sum(v * axis[i] for v, axis in zip(point, axes)) for i in range(3))
        systems["Plate-45"] = Obj(coordSysType="CARTESIAN", localToGlobal=to_world)
        if "curved" in data:
            for name, kind in data["curved"].items():
                systems[name] = Obj(coordSysType=kind, origin=(1., -.5, .25),
                                    xAxis=(1., 1.5, .25), yAxis=(1., -.5, 3.25),
                                    zAxis=(5., -.5, .25))
        else:
            systems["Polar"] = Obj(coordSysType="CYLINDRICAL")
        frames = [frame for step in steps.values() for frame in step.frames]
        for i, f in enumerate(frames):
            if "tensor_angles" in data:
                add_tensors(f, instances, data["tensor_angles"][i], i+1, "Broken" in source.name and i == 4)
                if "curved" not in data and not data.get("rigid_case"):
                    continue
            if "rotation_degrees" in data:
                rotations, reactions, coords = [], [], []
                for u in f.fieldOutputs["U"].values:
                    index = data["instances"].index(u.instance.name)
                    theta = data["rotation_degrees"][i]
                    a = math.radians(theta or 0.) * (-1 if index else 1)
                    x, y, z = next(n.coordinates for n in u.instance.nodes if n.label == u.nodeLabel)
                    x -= 2.3*index
                    c, s = math.cos(a), math.sin(a)
                    dx, dy = (c-1)*x-s*y, s*x+(c-1)*y
                    if theta is None and not index:
                        dx, dy = y, -y
                    u.dataDouble = (dx+.03*i, dy-.02*i, .01*i)
                    common = dict(instance=u.instance, nodeLabel=u.nodeLabel, position="NODAL",
                                  precision="DOUBLE_PRECISION")
                    turn = (0., 0., a)
                    if data.get("rigid_case"):
                        if i == 3 and not index and x > 0 and y > 0:
                            u.dataDouble = (dx+.03*i+.08*c, dy-.02*i+.08*s, .01*i)
                        if i == 5:
                            turn = (a, 0., 0.)
                            u.dataDouble = (.03*i, (c-1)*y-s*z-.02*i, s*y+(c-1)*z+.01*i)
                        point = (x+2.3*index, y, z)
                        coords.append(Obj(**common, dataDouble=tuple(r+d for r,d in zip(point,u.dataDouble))))
                    rotations.append(Obj(**common, dataDouble=turn))
                    reactions.append(Obj(**common, dataDouble=(3., 4., -2.) if not index else (-1., 2., 1.)))
                for name, vals in (("UR", rotations), ("RF", reactions), ("COORD", coords)):
                    if not vals:
                        continue
                    f.fieldOutputs[name] = Obj(name=name, type="VECTOR", values=vals, isComplex=False,
                                               componentLabels=tuple(name+n for n in "123"),
                                               locations=[Obj(position="NODAL")])
                continue
            reactions = []
            for u in f.fieldOutputs["U"].values:
                a = (i + 1) * (1 + data["instances"].index(u.instance.name))
                u.dataDouble = tuple(a*x for x in (.05, -.025, .04))
                reactions.append(Obj(instance=u.instance, nodeLabel=u.nodeLabel, position="NODAL",
                                     precision="DOUBLE_PRECISION", dataDouble=(3*a, 4*a, -2*a),
                                     conjugateDataDouble=(2*a, -a, 5*a)))
            if data.get("coordinates"):
                coords = []
                for u in f.fieldOutputs["U"].values:
                    xyz = next(n.coordinates for n in u.instance.nodes if n.label == u.nodeLabel)
                    coords.append(Obj(instance=u.instance, nodeLabel=u.nodeLabel, position="NODAL",
                                      precision="DOUBLE_PRECISION",
                                      dataDouble=tuple(x+du for x, du in zip(xyz, u.dataDouble))))
                f.fieldOutputs["COORD"] = Obj(name="COORD", type="VECTOR", isComplex=False,
                                              componentLabels=("COORD1", "COORD2", "COORD3"),
                                              values=coords, locations=[Obj(position="NODAL")])
            f.fieldOutputs["RF"] = Obj(name="RF", type="VECTOR", componentLabels=("RF1", "RF2", "RF3"),
                                       isComplex=True, values=reactions, locations=[Obj(position="NODAL")])
    elif "Broken" in source.name:
        steps["Release"].frames[-1].fieldOutputs["TEMP"].values.pop()
    assembly = Obj(instances=instances, datumCsyses=systems)
    if "bricks" in data:
        assembly.elementSets = {"CENTRE": Obj(instanceNames=list(instances)[::-1],
            elements=[[e for e in part.elements if e.label in (41,51)]
                      for part in reversed(list(instances.values()))])}
    if data.get("orphan"):
        assembly.nodeSets = {"TIPS": Obj(instanceNames=list(instances)[::-1],
            nodes=[[n for n in part.nodes if n.label in (101, 158)]
                   for part in reversed(list(instances.values()))]),
            "ANCHOR": Obj(instanceNames=["West-1"], nodes=instances["West-1"].nodeSets["FREE"].nodes)}
    if data.get("nodal_sets"):
        # Synthetic tensor stored in a rotated basis, independent of the
        # preprocessing directions of the same nodes.
        for i, f in enumerate(frames):
            values = []
            for part in instances.values():
                for node in part.nodes:
                    values.append(Obj(instance=part, position="NODAL", nodeLabel=node.label,
                                      precision="DOUBLE_PRECISION", localCoordSystemDouble=orientation(90),
                                      dataDouble=tuple((i+1)*v for v in (2., -4., 1., 4., 3., -1.))))
            f.fieldOutputs["NT"] = Obj(name="NT", type="TENSOR_3D_FULL", isComplex=False,
                                      values=values[::-1], isEngineeringTensor=False,
                                      locations=[Obj(position="NODAL")],
                                      componentLabels=tuple("NT"+s for s in ("11","22","33","12","13","23")))
        west, east = instances.values()
        west.localCoordSystem = ()
        east.localCoordSystem = (*orientation(90), (4.3, 0., 0.))
        for item in (west, east):
            item.nodeSets = {"TOP": Obj(nodes=item.nodes[4:6])}
        west.nodeSets["UPPER"] = Obj(nodes=west.nodes[6:])
        assembly.nodeSets = {
            "TUBE": Obj(instanceNames=(east.name, west.name),
                        nodes=(east.nodes[2:4], west.nodes[:2])),
            "BALL": Obj(instanceNames=(east.name,), nodes=east.nodes[:2]),
        }
    sections = {"Head": Obj(material="Steel"), "Tail": Obj(material="Steel"),
                "Body": Obj(material="Al"), "Unused": Obj(material="Obsolete")}
    return Obj(rootAssembly=assembly, steps=steps, sections=sections,
               close=lambda: Path("closed").write_text("readOnly", encoding="ascii"))


if __name__ == "__main__":
    assert sys.argv[1:] == ["python", "read_odb.py"]
    sys.modules["odbAccess"] = Obj(openOdb=open_odb)
    sys.modules["abaqusConstants"] = Obj(CENTROID="CENTROID", ELEMENT_NODAL="ELEMENT_NODAL",
                                         INTEGRATION_POINT="INTEGRATION_POINT")
    runpy.run_path("read_odb.py", run_name="__main__")
