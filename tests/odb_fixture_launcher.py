#!/usr/bin/env python3
"""Synthetic odbAccess boundary for the targeted GUI test only."""
import json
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


def frame(t, amplitude, instances):
    u, temp, pressure = [], [], []
    for i, part in enumerate(instances.values(), 1):
        for j, n in enumerate(part.nodes):
            state = dict(instance=part, nodeLabel=n.label, position="NODAL")
            u.append(Obj(**state, precision="DOUBLE_PRECISION",
                         dataDouble=(0., 0., amplitude * i * (j + 1) / 80)))
            temp.append(Obj(**state, precision="SINGLE_PRECISION",
                            data=290. + amplitude * i * (j + 1)))
        pressure.append(Obj(instance=part, position="CENTROID", elementLabel=31,
                            precision="DOUBLE_PRECISION", dataDouble=amplitude * 10 * i))

    def subset(position, readOnly):
        assert position == "CENTROID" and readOnly is True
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
    instances = {k: instance(k, i, data["labels"]) for i, k in enumerate(data["instances"])}
    steps = {k: Obj(description="模拟接口", domain="TIME", timePeriod=1.,
                    frames=[frame(t, a, instances) for t, a in rows])
             for k, rows in data["steps"].items()}
    if "Broken" in source.name:
        steps["Release"].frames[-1].fieldOutputs["TEMP"].values.pop()
    return Obj(rootAssembly=Obj(instances=instances), steps=steps,
               close=lambda: Path("closed").write_text("readOnly", encoding="ascii"))


if __name__ == "__main__":
    assert sys.argv[1:] == ["python", "read_odb.py"]
    sys.modules["odbAccess"] = Obj(openOdb=open_odb)
    sys.modules["abaqusConstants"] = Obj(CENTROID="CENTROID")
    runpy.run_path("read_odb.py", run_name="__main__")
