"""Read the three archived verification jobs and compare the packaged inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
from urllib.error import URLError
from urllib.parse import urlsplit
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
BAR = ROOT / "tests/fixtures/cae/bar.msh"
RUNS = (
    ("e05b", "job_20261227_091143_ng3w2k", BAR),
    ("e05c", "job_20261227_091642_wn6urh", BAR),
    ("e07d", "job_20261227_102200_nplhgo", ROOT / "docs/p0-e07d/mesh.msh"),
)
SOLVER = "hc_moose-opt"


def endpoint(value):
    url = urlsplit(value)
    if (url.scheme not in {"http", "https"} or not url.hostname or url.username is not None
            or url.path not in {"", "/"} or url.query or url.fragment):
        raise argparse.ArgumentTypeError("Use a service root URL without credentials or path")
    return value.rstrip("/")


def get(url):
    with urlopen(url, timeout=10) as response:
        return json.load(response)


def health(url):
    data = get(url)
    if data["status"] != "ok":
        raise ValueError("Service unhealthy")
    binary = data["solvers"][SOLVER]["binary_sha256"]
    if not binary:
        raise ValueError("Solver binary hash missing")
    return binary


def verify_job(job, label, expected_id, mesh):
    if job["job_id"] != expected_id or job["state"] != "succeeded":
        raise ValueError(f"Unexpected job {job['job_id']} ({job['state']})")
    solver = job["solver_identity"]
    if solver["id"] != SOLVER or not solver["binary_sha256"]:
        raise ValueError("Unexpected solver identity")
    snapshot = job["input_snapshot"]
    model = ROOT / f"docs/p0-{label}/model.i"
    if snapshot["input_file"] != model.name or snapshot["extra_files"] or len(snapshot["mesh_files"]) != 1:
        raise ValueError("Unexpected input file list")
    remote = snapshot["mesh_files"][0]
    if remote["name"] != mesh.name:
        raise ValueError("Unexpected mesh name")
    for local, expected in ((model, snapshot["input_sha256"]), (mesh, remote["sha256"])):
        if hashlib.sha256(local.read_bytes()).hexdigest() != expected:
            raise ValueError(f"SHA-256 mismatch: {local.name}")
    return solver["binary_sha256"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lims", required=True, type=endpoint)
    parser.add_argument("--agent", type=endpoint, help="Optional direct C06 health check")
    args = parser.parse_args()
    api = args.lims + "/api/sim"
    current = health(api + "/health")
    print("LIMS health OK", SOLVER, current)
    if args.agent:
        if current != health(args.agent + "/healthz"):
            raise ValueError("Agent and LIMS report different solver binaries")
        print("Agent health OK, matching solver binary")
    errors = 0
    for label, expected_id, mesh in RUNS:
        try:
            job = get(api + "/jobs/" + expected_id)
            binary = verify_job(job, label, expected_id, mesh)
            print(label.upper(), expected_id, "succeeded, input and mesh SHA-256 match", binary)
            if current != binary:
                print("WARNING: installed solver changed since this job")
        except (OSError, URLError, ValueError, KeyError, TypeError) as exc:
            errors += 1
            print(label.upper(), expected_id, "UNVERIFIED", exc, file=sys.stderr)
    return int(errors > 0)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, URLError, ValueError, KeyError, TypeError) as exc:
        sys.exit(f"Health check failed: {exc}")
