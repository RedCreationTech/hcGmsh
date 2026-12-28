#!/usr/bin/env python3
"""Exercise a real MOOSE application with its TestHarness half-transient option.

Only for the opt-in cae_ui_e06_checkpoint regression. The solver normally
exits successfully at half time. Return a nonzero status to the job monitor
for this intentional stop so the submitted job can be recovered in the UI.
"""
import os
from pathlib import Path
import subprocess
import sys


def main(args):
    solver = os.environ.get("GMP_E06_NATIVE")
    if not solver or not Path(solver).is_file():
        raise SystemExit("GMP_E06_NATIVE must name a MOOSE executable")
    half = "--gmp-half" in args
    if half:
        args.remove("--gmp-half")
    stopping = half and "--recover" not in args
    if stopping:
        args.append("--test-checkpoint-half-transient")
    print("MOOSE", *args, flush=True)
    status = subprocess.run([solver, *args], check=False).returncode
    if not status and stopping:
        print("MOOSE half transient completed. Intentional test stop at 50%.", flush=True)
        return 75
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
