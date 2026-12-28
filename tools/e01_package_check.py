"""Read-only stdio smoke test for the two executables extracted together."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


def probe(folder):
    suffix = ".exe" if os.name == "nt" else ""
    binaries = [folder / (name + suffix) for name in ("gmp_ise", "gmp_mcp")]
    for path in binaries:
        if not path.is_file():
            raise FileNotFoundError(path)
    messages = [
        dict(id=1, method="initialize", params=dict(protocolVersion="2025-03-26",
             capabilities={}, clientInfo=dict(name="E01", version="1"))),
        dict(method="notifications/initialized", params={}),
        dict(id=2, method="tools/list", params={}),
    ]
    wire = "".join(json.dumps(dict(jsonrpc="2.0", **msg)) + "\n" for msg in messages)
    with tempfile.TemporaryDirectory(prefix="gmp-e01-") as work:
        proc = subprocess.run([str(binaries[1]), "--stdio", "--headless", "--workspace", work],
                              input=wire.encode(), cwd=work, stdout=subprocess.PIPE, timeout=30, check=True)
    replies = [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]
    if [r.get("id") for r in replies] != [1, 2] or not replies[0]["result"]["protocolVersion"]:
        raise RuntimeError("Invalid initialize or tools/list reply")
    names = sorted(t["name"] for t in replies[1]["result"]["tools"])
    required = {"cae_part_revolve", "cae_part_sweep", "cae_part_faces", "cae_part_machine", "cae_sketch_edit", "cae_sketch_draw", "cae_part_extrude",
                "cae_project_create", "cae_project_save_as",
                "cae_model_read", "cae_session_get", "cae_model_apply", "cae_input",
                "cae_thermal_prism", "cae_mesh_generate", "record_gui_video"}
    if required.difference(names) or len(set(names)) != len(names) or len(names) < 54:
        raise RuntimeError(f"Unexpected tools/list: {names}")
    return dict(platform=os.name, version=replies[0]["result"]["protocolVersion"],
                sha256={p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in binaries},
                tool_count=len(names), names=names)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Directory containing both executables")
    args = parser.parse_args()
    print(json.dumps(probe(args.folder.resolve()), indent=2))
