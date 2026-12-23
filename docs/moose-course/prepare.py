"""Prepare teaching inputs through the local MCP server. Never run or submit a solve."""
import hashlib
import itertools
import json
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_snapshot(directory):
    case = Path(directory)
    manifest = json.loads((case / "manifest.json").read_text(encoding="utf-8"))
    files = manifest["input_snapshot"]
    mesh, = files["mesh_files"]
    for name, digest in [(files["input_file"], files["input_sha256"]),
                         (mesh["name"], mesh["sha256"])]:
        require(hashlib.sha256((case / name).read_bytes()).hexdigest() == digest,
                f"File differs from manifest: {case / name}")
    require(manifest["contract_version"] == "2.0.0", "Review snapshot version")
    print(case, files["input_sha256"][:12], mesh["sha256"][:12])
    return mesh["sha256"]


def prepare(server, work):
    ids = itertools.count(1)

    def rpc(method, **params):
        seq = next(ids)
        request = dict(jsonrpc="2.0", id=seq, method=method, params=params)
        print(json.dumps(request), file=server.stdin, flush=True)
        reply = json.loads(server.stdout.readline())
        require(reply.get("id") == seq and "result" in reply, reply)
        return reply["result"]

    def call(name, **args):
        result = rpc("tools/call", name=name, arguments=args)
        data = json.loads(result["content"][0]["text"])
        require(not result["isError"] and data.get("ok", True), (name, data))
        return data

    info = rpc("initialize", protocolVersion="2025-03-26", capabilities={},
               clientInfo={"name": "moose-course", "version": "1"})
    print('{"jsonrpc":"2.0","method":"notifications/initialized"}', file=server.stdin, flush=True)
    print(info["serverInfo"], len(rpc("tools/list")["tools"]), "tools")
    print("Templates", [x["id"] for x in call("list_specimen_templates")["templates"]])
    print("Materials", [x["id"] for x in call("list_material_presets")["materials"]])
    archive = ROOT / "examples/hcMooseApp/qualification"
    for path in sorted(archive.glob("MC0[12]/*.i")):
        preview = call("get_moose_input_preview", input_path=str(path))
        print(path.name, preview["input_sha256"][:12])

    mesh = work / "bar.msh"
    subprocess.run(["gmsh", "-3", str(HERE / "bar.geo"), "-format", "msh2",
                    "-o", str(mesh), "-v", "2"], check=True)
    base = (HERE / "bar.i").read_text(encoding="utf-8")
    active = "active = 'left_x sym_y sym_z'"
    require(base.count(active) == base.count("file = bar.msh") == 1, "Check bar.i")
    cases = {"free": base, "restrained": base.replace(active, "active = 'left_x sym_y sym_z right_x'")}
    for name, text in cases.items():
        path = work / (name + ".i")
        # Supply an absolute source so SnapshotService can copy the mesh into each package.
        path.write_text(text.replace("file = bar.msh", f"file = '{mesh}'"), encoding="utf-8")
        preview = call("get_moose_input_preview", input_path=str(path))
        require(preview["input_text"] == path.read_text(encoding="utf-8"), "Preview mismatch")
        snap = call("export_job_snapshot", input_path=str(path), mesh_path=str(mesh),
                    application_profile_id="hc_moose-opt", dest_parent=str(work / "snapshots"))
        call("validate_simulation_workflow", snapshot_dir=snap["snapshot_dir"])
        groups = {(g["dim"], g["name"]) for g in snap["manifest"]["traceability"]["physical_groups"]}
        require(groups == {(3, "concrete"), (2, "left"), (2, "right"), (2, "ysym"), (2, "zsym")},
                groups)
        require(verify_snapshot(snap["snapshot_dir"]) == hashlib.sha256(mesh.read_bytes()).hexdigest(),
                "Mesh mismatch")

    tmf = call("create_specimen_simulation", case_name="tmf_lesson", template_id="tmf_high_temp",
               material_id="ss304", dim=3, mesh_size=0.004, refined_mesh_size=0.002,
               elastic_only=True, target_displacement_mm=0, furnace_temp_c=60, grip_temp_c=20,
               tmf_phase="isothermal", end_time=60, num_steps=12, sync_gui=False,
               export_snapshot=True, application_profile_id="hc_moose-opt")
    project = call("validate_simulation_workflow", project_path=tmf["project_path"],
                   snapshot_dir=tmf["snapshot_dir"])
    print("TMF", tmf["node_count"], project["physical_groups"], project["warnings"])
    verify_snapshot(tmf["snapshot_dir"])


if __name__ == "__main__":
    (ROOT / "out").mkdir(exist_ok=True)
    workdir = Path(tempfile.mkdtemp(prefix="moose-course-", dir=str(ROOT / "out")))
    print(workdir, flush=True)
    with subprocess.Popen([str(ROOT / "build/gmp_mcp"), "--stdio", "--headless",
                           "--workspace", str(workdir)], cwd=ROOT,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as process:
        prepare(process, workdir)
