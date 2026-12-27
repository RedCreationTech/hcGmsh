"""Run only the schedule GUI tour. Two loopback services accept health GETs only."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import json
import os
import subprocess
import sys
import threading
import time


class Health(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/api/sim/health":
            return self.send_error(404)
        self.server.hits += 1
        if self.server.label == "Slow":
            time.sleep(2)
        key = self.server.label + "-solver"
        data = json.dumps(dict(status="ok", default_solver_id=key, solvers={key: {}})).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def main(folder):
    root = Path(__file__).resolve().parents[1]
    folder.mkdir(parents=True, exist_ok=True)
    queues = dict(Cloud=dict(url="https://example.invalid", cloud=True),
                  Local=dict(url="https://example.invalid"))
    with ExitStack() as stack:
        servers = []
        for name in ["Slow", "Fast"]:
            server = stack.enter_context(ThreadingHTTPServer(("127.0.0.1", 0), Health))
            server.label = name
            server.hits = 0
            servers.append(server)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
            queues[name] = dict(url=f"http://127.0.0.1:{server.server_port}")
        env = {k: v for k, v in os.environ.items() if k not in ("GMP_R13_LIMS", "GMP_R24_STOP")}
        env.update(GMP_CAE_QUEUES=json.dumps(queues), GMP_TEST_QUEUE_SWITCH="1",
                   GMP_E07_QUEUES="1", GMP_R13_SOLVER=str(root / "tests/r11_prism_solver.py"),
                   GMP_TOUR_REAL_CLICKS="1", GMP_TOUR_STEP_FILTER="cae_ui_r13_schedule",
                   GMP_SCREENSHOT_DIR=str(folder.resolve()),
                   QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1")
        with (folder / "tour.log").open("w") as log:
            subprocess.run([str(root / "build/gmp_ise")], env=env, cwd=root, stdout=log,
                           stderr=subprocess.STDOUT, timeout=360, check=True)
        if [s.hits for s in servers] != [1, 1]:
            raise RuntimeError("expected one independent probe per endpoint")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
