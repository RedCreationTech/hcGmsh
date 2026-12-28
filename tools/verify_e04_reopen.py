"""Check E04G saved projects and recalculate the bore deviation. Needs PyYAML."""
import hashlib
import json
import tempfile
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

import yaml

from verify_e04_deviation import verify


def check(folder):
    with ZipFile(folder / "projects.zip") as archive, tempfile.TemporaryDirectory() as tmp:
        previous = None
        for stem, name in (("Plate", "deviation.json"), ("PlateCopy", "reopened.json")):
            project = yaml.safe_load(archive.read(f"{stem}/{stem}.gmp.yaml"))
            mesh, = project["model"]["Mesh"]
            params = mesh["params"]
            files = {}
            for key, digest in (("path", "sha256"), ("parent_brep", "parent_brep_sha256")):
                path = PurePosixPath(params[key])
                assert path.parent == PurePosixPath(".work/case") / stem
                files[key] = archive.read(f"{stem}/{path}")
                assert hashlib.sha256(files[key]).hexdigest() == params[digest]
            assert files["parent_brep"].startswith(b"CASCADE Topology ")
            report = (folder / name).read_bytes()
            values = json.loads(report)
            labels = params["verification_sets"]["BoreGap"]
            assert sorted(map(int, labels)) == sorted(map(int, values["tags"]))
            if previous is None:
                previous = files, values
                (Path(tmp) / "deviation.msh").write_bytes(files["path"])
                (Path(tmp) / "deviation.json").write_bytes(report)
                verify(Path(tmp))
            else:
                assert previous == (files, values)
    print(f"E04G PASS two independent workspaces, MSH and BREP hashes, "
          f"{len(labels)} saved labels, both reports identical")


if __name__ == "__main__":
    check(Path(__file__).resolve().parents[1] / "docs/p0-e04g")
