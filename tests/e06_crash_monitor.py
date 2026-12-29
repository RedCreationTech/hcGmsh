"""Opt-in LIMS test: kill only the child we launch after a real server acknowledgement."""
from http.server import HTTPServer
from http.client import HTTPConnection
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import threading
import time

from r23_recovery_tour import Relay, jobs


class CrashRelay(Relay):
    def do_POST(self):
        if self.path != jobs or self.server.submits:
            self.server.invalid = True
            self.send_error(409)
            return
        self.server.submits += 1
        self.forward()

    def do_GET(self):
        run = self.server
        if self.path == "/api/sim/health":
            self.forward()
            return
        base = f"{jobs}/{run.job}"
        if not run.job or not (self.path == base or self.path.startswith(base + "/")):
            run.invalid = True
            self.send_error(404)
            return
        if run.reopening and not (run.root / "restore/reconnect").exists():
            run.invalid = True
            self.send_error(409)
            return
        self.forward()


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main(root):
    root.mkdir(parents=True, exist_ok=False)
    project = root / "dispatch/Balance.gmp.yaml"
    with HTTPServer(("127.0.0.1", 0), CrashRelay) as run:
        run.root = root
        run.job = ""
        run.invalid = run.reopening = False
        run.submits = 0
        threading.Thread(target=run.serve_forever, daemon=True).start()
        for stage in ("dispatch", "restore"):
            out = root / stage
            out.mkdir()
            step = "cae_ui_e06_crash_" + stage
            env = dict(os.environ, GMP_TOUR_REAL_CLICKS="1", GMP_TOUR_STEP_FILTER=step,
                       GMP_E06_CRASH=f"http://127.0.0.1:{run.server_port}",
                       GMP_E06_REOPEN=str(project), GMP_SCREENSHOT_DIR=str(out),
                       QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
            log = out / "tour.log"
            with log.open("wb") as stream:
                proc = subprocess.Popen(["./build/gmp_ise"], env=env, stdout=stream,
                                        stderr=subprocess.STDOUT)
                try:
                    if stage == "dispatch":
                        ready = out / "ready.txt"
                        deadline = time.monotonic() + 210
                        while not ready.exists() or not ready.stat().st_size:
                            assert proc.poll() is None, log.read_text()[-650:]
                            assert time.monotonic() < deadline, "No acknowledgement"
                            time.sleep(.08)
                        assert run.job and ready.read_text() == run.job
                        assert run.job not in project.read_text()
                        before = digest(project)
                        proc.kill()
                        code = proc.wait(timeout=30)
                        assert code == (-signal.SIGKILL if os.name == "posix" else 1)
                        assert digest(project) == before
                        conn = HTTPConnection("127.0.0.1", 8200, timeout=10)
                        try:
                            conn.request("GET", f"{jobs}/{run.job}")
                            state = json.loads(conn.getresponse().read())
                        finally:
                            conn.close()
                        assert state["job_id"] == run.job and state["state"] == "running"
                        run.reopening = True
                        stream.write(f"{step} PASS child exit {code}, unchanged project, server running {run.job}\n".encode())
                    else:
                        assert proc.wait(timeout=290) == 0, log.read_text()[-700:]
                        assert step + " PASS" in log.read_text()
                finally:
                    if proc.poll() is None:
                        proc.kill()
                        proc.wait()
        assert not run.invalid and run.submits == 1 and run.job in project.read_text()
        result = dict(job_id=run.job, submissions=run.submits, exit_code=code,
                      state_after_exit=state["state"], project_before=before,
                      project_after_exit=before, project_after_save=digest(project))
        (root / "relay.json").write_text(json.dumps(result, indent=2) + "\n")
        print("E06BM PASS relay", result)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
