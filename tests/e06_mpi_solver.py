#!/usr/bin/env python3
"""Opt-in two-rank MOOSE fault injection for CAE checkpoint recovery tests."""
import os
import subprocess
import sys


def interrupt_checkpoint(command, mesh, step=5, batch=None):
    """Linux fixture. Block a mesh split or header write in a small pipe."""
    import fcntl
    from pathlib import Path
    import select

    folder = Path(f"model_out_cp/{step:04d}-mesh.cpa.gz/2" if mesh
                  else f"model_out_cp/{step:04d}-restart-0.rd")
    folder.mkdir(parents=True, exist_ok=False)
    path = folder / ("split-2-0.gz" if mesh else "header")
    magic = b"\x1f\x8b" if mesh else b"RD"
    os.mkfifo(path, 0o600)
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
    try:
        if fcntl.fcntl(fd, fcntl.F_SETPIPE_SZ, 4096) != 4096:
            raise RuntimeError("Expected a 4 KiB pipe")
        with subprocess.Popen(command, close_fds=False) as child:
            try:
                ready, _, _ = select.select([fd], [], [], 45)
            finally:
                child.kill()
                status = child.wait()
            prefix = os.read(fd, 4096) if ready else b""
            if status != -9 or not prefix.startswith(magic) or len(prefix) != 4096:
                raise RuntimeError("Did not interrupt the intended checkpoint write")
    finally:
        os.close(fd)
        path.unlink()
    # Keep exactly the bytes produced before SIGKILL for inspection.
    with path.open("xb") as output:
        output.write(prefix)
    batch = batch or ("E06BE" if mesh else "E06BD")
    kind = "mesh" if mesh else "header"
    print(f"{batch} SIGKILL rank 0 writing {step:04d} {kind}, 4096 bytes", flush=True)
    return 75


def main(args):
    solver = os.environ.get("GMP_E06_NATIVE")
    rank = os.environ.get("PMI_RANK", os.environ.get("OMPI_COMM_WORLD_RANK"))
    if not solver or rank not in ("0", "1"):
        raise SystemExit("Run under MPI with GMP_E06_NATIVE set to a MOOSE executable")
    step = 7 if "--gmp-stop-step7" in args else 5
    flag = f"--gmp-stop-step{step}"
    inject = flag in args
    if inject:
        args.remove(flag)
    repeat = "--gmp-stop-steps7-11" in args
    if repeat:
        args.remove("--gmp-stop-steps7-11")
        checkpoint = args[args.index("--recover") + 1] if "--recover" in args else None
        step = {None: 7, "model_out_cp/0006": 11, "model_out_cp/0010": None}[checkpoint]
        inject = step is not None
    writing = "--gmp-stop-writing" in args
    if writing:
        args.remove("--gmp-stop-writing")
    mesh = "--gmp-stop-mesh" in args
    if mesh:
        args.remove("--gmp-stop-mesh")
    if "--gmp-stop-mesh-twice" in args:
        args.remove("--gmp-stop-mesh-twice")
        checkpoint = args[args.index("--recover") + 1] if "--recover" in args else None
        target = {None: 5, "model_out_cp/0004": 6, "model_out_cp/0005": None}[checkpoint]
        if target and rank == "0":
            return interrupt_checkpoint([solver, *args], True, target, "E06BF")
    if "--gmp-stop-headers7-11" in args:
        args.remove("--gmp-stop-headers7-11")
        checkpoint = args[args.index("--recover") + 1] if "--recover" in args else None
        target = {None: 7, "model_out_cp/0006": 11, "model_out_cp/0010": None}[checkpoint]
        if target and rank == "0":
            return interrupt_checkpoint([solver, *args], False, target, "E06BH")
    command = [solver, *args]
    if (writing or mesh) and rank == "0" and "--recover" not in args:
        return interrupt_checkpoint(command, mesh)
    if not inject or ("--recover" in args and not repeat) or rank != "0":
        os.execv(solver, command)

    # Preserve the MPI launcher's PMI descriptor. Only this invocation's
    # solver child is interrupted. The launcher handles the other rank.
    with subprocess.Popen(command, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, close_fds=False) as child:
        for line in child.stdout:
            if f"Time Step {step},".encode() in line:
                child.kill()
                status = child.wait()
                sys.stdout.buffer.write(line)
                if status != -9:
                    raise SystemExit("Missed the intended interruption")
                batch = "E05BE" if repeat else ("E05BD" if step == 7 else "E06BC")
                print(f"{batch} SIGKILL rank 0 at step {step}", flush=True)
                return 75
            sys.stdout.buffer.write(line)
            sys.stdout.buffer.flush()
        raise SystemExit(f"No step {step} marker in MOOSE output")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
