"""Opt-in GUI test: one real LIMS job, two outages confined to a loopback relay."""
from http.client import HTTPConnection
from http.server import HTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

from r23_recovery_tour import Relay, jobs


class Outage(Relay):
    def do_POST(self):
        run = self.server
        if self.path != jobs or run.submits:
            run.invalid = True
            self.send_error(409)
            return
        run.submits += 1
        self.forward()
        self.log_message("submitted %s", run.job)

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
        if (run.root / "offline").exists() and not (run.root / "online").exists():
            run.dropped += 1
            if not run.outage_start:
                run.outage_start = time.monotonic()
            self.close_connection = True
            return
        if run.outage_start and not run.outage_end:
            run.outage_end = time.monotonic()
        if self.path == base + "/files":
            run.lists += 1
        if self.path == base + "/files/logs/solve.log":
            if not run.lists:
                run.snapshots += 1
            elif not (run.root / "download-again").exists():
                # Interrupt the real final download after some bytes arrive.
                conn = HTTPConnection("127.0.0.1", 8200, timeout=60)
                try:
                    conn.request("GET", self.path)
                    response = conn.getresponse()
                    data = response.read()
                finally:
                    conn.close()
                assert response.status == 200 and len(data) > 1024
                (run.root / "interrupted").touch()
                run.truncated += 1
                self.send_response(200)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data[:len(data) // 2])
                self.close_connection = True
                return
        self.forward()


def main(folder):
    folder.mkdir(parents=True, exist_ok=False)
    step = "cae_ui_e06_offline_monitor"
    with HTTPServer(("127.0.0.1", 0), Outage) as run:
        run.root = folder
        run.job = ""
        run.invalid = False
        run.submits = run.dropped = run.truncated = run.snapshots = run.lists = 0
        run.outage_start = run.outage_end = 0
        threading.Thread(target=run.serve_forever, daemon=True).start()
        env = dict(os.environ, GMP_TOUR_REAL_CLICKS="1", GMP_TOUR_STEP_FILTER=step,
                   GMP_E06_OUTAGE=f"http://127.0.0.1:{run.server_port}",
                   GMP_SCREENSHOT_DIR=str(folder),
                   QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        log = folder / "tour.log"
        with log.open("wb") as out:
            subprocess.run(["./build/gmp_ise"], env=env, stdout=out,
                           stderr=subprocess.STDOUT, check=True, timeout=450)
        assert step + " PASS" in log.read_text()
        assert not run.invalid and run.job and run.submits == 1
        assert run.dropped >= 6 and run.truncated and run.lists == 2 and run.snapshots >= 1
        result = dict(job_id=run.job, submissions=run.submits, dropped=run.dropped,
                      seconds=round(run.outage_end - run.outage_start, 2),
                      snapshots=run.snapshots, manifests=run.lists, truncated=run.truncated)
        (folder / "relay.json").write_text(json.dumps(result, indent=2) + "\n")
        print("E06BL PASS relay", result)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
