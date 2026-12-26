"""Opt-in schedule tour. Two jobs on one local LIMS, only the second is cancelled."""
from http.server import HTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import threading

from r23_recovery_tour import Relay


class StopQueue(Relay):
    def do_POST(self):
        # Retain the per-job guard and running-phase synchronization from R23,
        # but keep polling connected after the cancellation request.
        super().do_POST()
        self.server.offline = False

    def do_GET(self):
        if self.path == "/api/sim/health":
            self.forward()
        else:
            super().do_GET()


def main():
    root = Path(sys.argv[1]).resolve()
    root.mkdir(parents=True, exist_ok=True)
    if any(root.iterdir()):
        raise ValueError("Select a new, empty recording directory")
    with HTTPServer(("127.0.0.1", 0), StopQueue) as relay:
        relay.job = ""
        relay.submits = relay.cancels = relay.dropped = 0
        relay.invalid = relay.offline = False
        threading.Thread(target=relay.serve_forever, daemon=True).start()
        local = "http://127.0.0.1:8200"
        stop = f"http://127.0.0.1:{relay.server_port}"
        queues = {"C06": local, "Cancel-Test": {"url": stop},
                  "Cloud-Test": {"url": "https://example.invalid", "cloud": True}}
        env = dict(os.environ, GMP_R13_LIMS=local, GMP_R24_STOP=stop,
                   GMP_CAE_QUEUES=json.dumps(queues),
                   GMP_R13_SOLVER=str(Path(__file__).with_name("r11_prism_solver.py").resolve()),
                   GMP_TOUR_REAL_CLICKS="1", GMP_SCREENSHOT_DIR=str(root),
                   QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM="1",
                   GMP_TOUR_STEP_FILTER="cae_ui_r13_schedule")
        log = root / "tour.log"
        with log.open("wb") as out:
            subprocess.run(["./build/gmp_ise"], env=env, stdout=out,
                           stderr=subprocess.STDOUT, timeout=300, check=True)
        assert "cae_ui_r13_schedule PASS" in log.read_text()
        assert relay.job and relay.submits == relay.cancels == 1
        assert not relay.invalid and not relay.dropped
        print(f"R24 PASS {relay.job} submits=1 cancels=1")


if __name__ == "__main__":
    main()
