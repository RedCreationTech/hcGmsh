#!/usr/bin/env python3
"""Opt-in two-rank MOOSE fault injection for cae_ui_e06_mpi_checkpoint."""
import os
import subprocess
import sys


def main(args):
    solver = os.environ.get("GMP_E06_NATIVE")
    rank = os.environ.get("PMI_RANK", os.environ.get("OMPI_COMM_WORLD_RANK"))
    if not solver or rank not in ("0", "1"):
        raise SystemExit("Run under MPI with GMP_E06_NATIVE set to a MOOSE executable")
    inject = "--gmp-stop-step5" in args
    if inject:
        args.remove("--gmp-stop-step5")
    command = [solver, *args]
    if not inject or "--recover" in args or rank != "0":
        os.execv(solver, command)

    # Preserve the MPI launcher's PMI descriptor. Only this invocation's
    # solver child is interrupted. The launcher handles the other rank.
    with subprocess.Popen(command, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, close_fds=False) as child:
        for line in child.stdout:
            if b"Time Step 5," in line:
                child.kill()
                status = child.wait()
                sys.stdout.buffer.write(line)
                if status != -9:
                    raise SystemExit("Missed the intended interruption")
                print("E06BC SIGKILL rank 0 at step 5", flush=True)
                return 75
            sys.stdout.buffer.write(line)
            sys.stdout.buffer.flush()
        raise SystemExit("No step 5 marker in MOOSE output")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
