"""Opt-in two-process GUI test. Submits two solves and one cancellation to local LIMS."""
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

jobs = "/api/sim/jobs"


class Relay(BaseHTTPRequestHandler):
    """Only forward this run's third submission and its own status/cancel requests."""

    def do_POST(self):
        run = self.server
        if self.path == jobs and not run.job:
            run.submits += 1
        elif run.job and self.path == f"{jobs}/{run.job}/cancel" and not run.cancels:
            # This solver rejects cancellation in the preparing state. Synchronize
            # delivery with the running phase of this tiny steady-state case.
            for _ in range(60):
                conn = HTTPConnection("127.0.0.1", 8200, timeout=5)
                try:
                    conn.request("GET", f"{jobs}/{run.job}")
                    state = json.loads(conn.getresponse().read())["state"]
                finally:
                    conn.close()
                if state != "preparing":
                    break
                time.sleep(.08)
            self.log_message("state at cancellation: %s", state)
            run.cancels += 1
            run.offline = True
        else:
            self.send_error(409)
            run.invalid = True
            return
        self.forward()

    def do_GET(self):
        run = self.server
        if not run.job or self.path.split("/")[:5] != ["", "api", "sim", "jobs", run.job]:
            self.send_error(404)
            return
        if run.offline:
            run.dropped += 1
            self.log_message("dropping TCP connection for %s", run.job)
            self.close_connection = True
            return
        self.forward()

    def forward(self):
        conn = HTTPConnection("127.0.0.1", 8200, timeout=55)
        try:
            if self.command == "GET":
                # Even b"" emits Content-Length: 0, which Sanic treats as
                # a request body that a status/file GET never consumes.
                conn.request("GET", self.path)
            else:
                body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
                headers = {"Content-Type": self.headers.get("Content-Type", "application/json")}
                conn.request(self.command, self.path, body, headers)
            response = conn.getresponse()
            data = response.read()
            if self.path == jobs and 200 <= response.status < 300:
                self.server.job = json.loads(data)["job_id"]
            if self.path.endswith("/cancel"):
                self.log_message("cancel status %d", response.status)
            self.send_response(response.status)
            self.send_header("Content-Type", response.getheader("Content-Type", "application/json"))
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        finally:
            conn.close()


def main():
    root = Path(sys.argv[1]).resolve()
    root.mkdir(parents=True, exist_ok=False)
    with HTTPServer(("127.0.0.1", 0), Relay) as relay:
        relay.job = ""
        relay.submits = relay.cancels = relay.dropped = 0
        relay.invalid = relay.offline = False
        threading.Thread(target=relay.serve_forever, daemon=True).start()
        for stage in ("dispatch", "post"):
            relay.offline = False
            step = "cae_ui_r11_" + stage
            env = dict(os.environ, GMP_R11_LIMS="http://127.0.0.1:8200",
                       GMP_R11_SOLVER=str(Path(__file__).with_name("r11_prism_solver.py").resolve()),
                       GMP_R23_RELAY=f"http://127.0.0.1:{relay.server_port}",
                       GMP_R11_PROJECT=str(root / "R11.gmp.yaml"),
                       GMP_TOUR_REAL_CLICKS="1", GMP_SCREENSHOT_DIR=str(root),
                       QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1",
                       GMP_TOUR_STEP_FILTER=step)
            log = root / f"{stage}.log"
            with log.open("wb") as out:
                subprocess.run(["./build/gmp_ise"], env=env, stdout=out,
                               stderr=subprocess.STDOUT, check=True, timeout=300)
            assert step + " PASS" in log.read_text()
        assert relay.job and relay.submits == relay.cancels == 1
        assert not relay.invalid and relay.dropped >= 3
        print(f"R23 PASS {relay.job} submits=1 cancels=1 dropped={relay.dropped}")


if __name__ == "__main__":
    main()
