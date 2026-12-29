"""Opt-in two-submission LIMS test. Only the first job of this run may be stopped."""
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


def status(job_id):
    conn = HTTPConnection("127.0.0.1", 8200, timeout=10)
    try:
        conn.request("GET", f"{jobs}/{job_id}")
        response = conn.getresponse()
        result = json.loads(response.read())
        assert response.status == 200 and result["job_id"] == job_id
        return result["state"]
    finally:
        conn.close()


class ScheduleRelay(Relay):
    def reject(self):
        self.server.invalid = True
        self.send_error(409)

    def do_GET(self):
        known = self.server.submissions
        if self.path == "/api/sim/health" or any(
            self.path == f"{jobs}/{key}" or self.path.startswith(f"{jobs}/{key}/")
            for key in known
        ):
            self.forward()
        else:
            self.reject()

    def do_POST(self):
        run = self.server
        ids = list(run.submissions)
        if self.path == jobs and len(ids) < 2 and not run.invalid:
            stamp = time.time_ns() // 1_000_000
            run.job = ""
            self.forward()
            if not run.job or run.job in ids:
                run.invalid = True
                return
            run.submissions[run.job] = stamp
        elif (len(ids) == 2 and self.path == f"{jobs}/{ids[0]}/cancel" and
              not run.cancel and not run.invalid and status(ids[0]) == "running"):
            run.cancel = ids[0]
            self.forward()
        else:
            self.reject()


def main(root):
    root.mkdir(parents=True, exist_ok=False)
    with HTTPServer(("127.0.0.1", 0), ScheduleRelay) as run:
        run.submissions = {}
        run.cancel = ""
        run.invalid = False
        threading.Thread(target=run.serve_forever, daemon=True).start()
        step = "cae_ui_e06_multi_schedule"
        env = dict(os.environ, GMP_TOUR_REAL_CLICKS="1", GMP_TOUR_STEP_FILTER=step,
                   GMP_E06_SCHEDULE=f"http://127.0.0.1:{run.server_port}",
                   GMP_SCREENSHOT_DIR=str(root),
                   QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        log = root / "tour.log"
        with log.open("wb") as stream:
            subprocess.run(["./build/gmp_ise"], env=env, stdout=stream,
                           stderr=subprocess.STDOUT, check=True, timeout=390)
        assert not run.invalid and len(run.submissions) == 2
        first, second = run.submissions
        assert run.cancel == first and step + " PASS" in log.read_text()
        assert status(first) in ("cancelled", "canceled") and status(second) == "succeeded"
        evidence = dict(submitted_ms=run.submissions, cancel=run.cancel)
        (root / "relay.json").write_text(json.dumps(evidence, indent=2) + "\n")
        print("E06BO PASS relay", evidence)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
