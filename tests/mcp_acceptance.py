"""Reproducible stdio contract tests in an empty workspace. No production submissions."""

import hashlib
import argparse
import json
import math
from pathlib import Path
import subprocess
import tempfile


def samples(root):
    tensile = root / "tensile.csv"
    loop = root / "cycle.csv"
    for path in (tensile, loop):
        with path.open("w") as f:
            print(
                "time,crosshead_disp,extensometer_strain,load_cell_force,engineering_stress_MPa",
                file=f,
            )
            for i in range(51):
                phase = i * math.pi / 25
                if path == loop:
                    e, s = 0.008 * math.sin(phase), 420 * math.sin(phase + 0.45)
                else:
                    e = 0.00015 * i if i <= 10 else 0.0015 + 0.002 * (i - 10)
                    s = (
                        195000 * e
                        if e <= 250 / 195000
                        else 250 + 320 * (1 - math.exp(-18 * (e - 250 / 195000)))
                    )
                print(i / 4, e * 0.05, e, 50 * s, s, sep=",", file=f)
    return str(tensile), str(loop)


def cases(root, job, lims):
    tensile, loop = samples(root)
    dog = dict(template_id="tensile_dogbone", material_id="steel_45")
    ct = dict(
        template_id="ct_fracture",
        dim=3,
        mesh_size=0.004,
        refined_mesh_size=0.0009,
        geometry=dict(
            width_W=0.05, thickness_B=0.012, crack_length_a=0.025, pin_diameter=0.012
        ),
    )
    remote = dict(job_id=job, lims_base_url=lims)
    return {
        "list_specimen_templates": {},
        "list_material_presets": {},
        "check_simulation_backend": {"lims_base_url": lims},
        "estimate_virtual_specimen": dog,
        "create_specimen_simulation": dict(
            **ct, case_name="CT-25", sync_gui=False, export_snapshot=True
        ),
        "get_moose_input_preview": {},
        "validate_simulation_workflow": {},
        "export_job_snapshot": dict(dest_parent=str(root / "export")),
        "submit_remote_job": dict(confirm_submit=False),
        "run_local_moose_job": dict(
            solver_executable=str(root / "absent"), check_only=True
        ),
        "get_job_status": remote,
        "fetch_job_results": dict(
            **remote, dest_dir=str(root / "fetched"), sync_gui=False
        ),
        "export_fmu_hsrc_package": dict(case_name="CT25"),
        "build_specimen_mesh": dict(
            template_id="tensile_dogbone", dim=2, sync_gui=False
        ),
        "extract_test_metrics": dict(csv_path=tensile),
        "compare_with_experiment_csv": dict(
            simulation_csv_path=tensile, experiment_csv_path=tensile
        ),
        "capture_viewport_snapshot": {},
        "analyze_specimen_identifiability": dog,
        "calibrate_material_from_csv": dict(
            experiment_csv_path=tensile, hardening_model="voce"
        ),
        "create_fracture_propagation_simulation": dict(
            template_id="ct_fracture",
            dim=2,
            fracture_model="phase_field",
            sync_gui=False,
        ),
        "compute_virtual_allowables": dict(
            template_id="tensile_dogbone",
            material_id="ti6al4v",
            monte_carlo_samples=1500,
        ),
        "interact_live_moose_control": dict(
            base_url="http://127.0.0.1:0",
            action="get_postprocessors",
            postprocessor_names=["test"],
        ),
        "generate_test_report": dict(
            title="CT-25",
            include_live_viewport=False,
            output_html_path=str(root / "report.html"),
        ),
        "control_gui_viewport": dict(azimuth=20),
        "record_gui_video": dict(action="stop"),
        "correct_machine_compliance": dict(
            csv_path=tensile,
            frame_stiffness_kn_per_mm=200,
            mode="simulate_crosshead",
            output_csv_path=str(root / "machine.csv"),
        ),
        "run_specimen_doe_sweep": dict(
            **dog,
            sweep_param="thickness",
            values=[0.004, 0.006, 0.008],
            mode="analytical",
        ),
        "analyze_cyclic_fatigue_hysteresis": dict(
            csv_path=loop, youngs_modulus_gpa=210
        ),
        "recommend_testing_machine": dog,
        "generate_test_procedure": dict(**dog, output_dir=str(root / "sop")),
        "simulate_servo_pid_tracking": dict(**dog, frequency_hz=1, sync_gui=False),
        "auto_calibrate_digital_twin": dict(
            experiment_csv_path=tensile,
            template_id="tensile_dogbone",
            initial_material_id="steel_45",
            hardening_model="voce",
            output_dir=str(root / "twin"),
            sync_gui=False,
        ),
        "compute_biaxial_yield_locus": dict(material_id="ss304", sync_gui=False),
        "export_sinomach_lims_bundle": dict(
            **dog, include_live_viewport=False, output_dir=str(root / "bundle")
        ),
        "simulate_creep_rupture": dict(
            material_id="inconel_718",
            temperature_c=650,
            applied_stress_mpa=520,
            sync_gui=False,
        ),
        "simulate_hydrogen_embrittlement": dict(
            material_id="steel_45",
            hydrogen_pressure_mpa=35,
            strain_rate_per_s=0.00001,
            sync_gui=False,
        ),
        "simulate_chaboche_ratcheting": dict(
            material_id="ss304",
            num_cycles=8,
            mean_stress_mpa=95,
            stress_amplitude_mpa=235,
            sync_gui=False,
        ),
        "update_bayesian_allowables_active_learning": dict(
            material_id="ti6al4v",
            observed_batches=[
                dict(batch_id="B" + str(i + 1), yield_mpa=y, temp_c=25)
                for i, y in enumerate([888, 879, 894, 884, 891])
            ],
        ),
        "run_hsrc_hybrid_iteration": dict(
            **dog,
            max_iterations=8,
            rms_tolerance_pct=1.5,
            enable_mac_compensator=True,
            sync_gui=False,
        ),
    }


# Stable tool names serve as keys so list order is not part of the protocol.
FIELDS = {
    "list_specimen_templates": "count templates",
    "list_material_presets": "count materials",
    "check_simulation_backend": "gmsh_available lims_reachable gui_bridge_online",
    "estimate_virtual_specimen": "cross_section_area_mm2 elastic_stiffness_kn_per_mm",
    "create_specimen_simulation": "node_count element_count physical_groups",
    "get_moose_input_preview": "line_count input_sha256",
    "validate_simulation_workflow": "errors object_count mesh_dim",
    "export_job_snapshot": "input_file input_sha256",
    "get_job_status": "job_id",
    "fetch_job_results": "job_id downloaded_files",
    "export_fmu_hsrc_package": "generated_files",
    "build_specimen_mesh": "node_count element_count mesh_dim",
    "extract_test_metrics": "sample_count peak_force_kn",
    "compare_with_experiment_csv": "aligned_points curve_rmse_kn",
    "analyze_specimen_identifiability": "condition_number parameter_diagnostics",
    "calibrate_material_from_csv": "sample_count r_squared stress_rmse_mpa",
    "create_fracture_propagation_simulation": "fracture_model node_count element_count",
    "compute_virtual_allowables": "sample_count reliability_pct",
    "generate_test_report": "file_size_bytes html_path",
    "correct_machine_compliance": "apparent_modulus_gpa corrected_modulus_gpa",
    "run_specimen_doe_sweep": "point_count min_peak_force_kn max_peak_force_kn",
    "analyze_cyclic_fatigue_hysteresis": "hysteresis_energy_mj_per_mm3 max_strain_pct",
    "recommend_testing_machine": "recommended_capacity_kn recommended_model_id",
    "generate_test_procedure": "control_method steps",
    "simulate_servo_pid_tracking": "overshoot_pct max_tracking_error_mm",
    "auto_calibrate_digital_twin": "baseline_rmse_mpa calibrated_rmse_mpa",
    "compute_biaxial_yield_locus": "equibiaxial_ratio hill48_locus",
    "export_sinomach_lims_bundle": "file_count files",
    "simulate_creep_rupture": "applied_stress_mpa larson_miller_p",
    "simulate_hydrogen_embrittlement": "air_uts_mpa h2_uts_mpa",
    "simulate_chaboche_ratcheting": "num_cycles final_peak_strain_pct",
    "update_bayesian_allowables_active_learning": "observed_count posterior_mean_mpa",
    "run_hsrc_hybrid_iteration": "converged iterations_run final_rms_error_pct",
}
EXPECTED_ERRORS = {
    "submit_remote_job": "confirm_submit",
    "run_local_moose_job": "solver not found",
    "capture_viewport_snapshot": "bridge",
    "control_gui_viewport": "bridge",
    "record_gui_video": "bridge",
    "interact_live_moose_control": "waiting",
}


def verify(name, req, result, data):
    if name in EXPECTED_ERRORS:
        assert data["ok"] is False and result["isError"] is True
        assert EXPECTED_ERRORS[name] in data["error"].lower(), name
        return
    assert data["ok"] is True and not result.get("isError"), name
    for key in FIELDS[name].split():
        assert key in data and data[key] is not None, (name, key)
        if isinstance(data[key], list) and key != "errors":
            assert data[key], (name, key)
    for key in [
        "mesh_path",
        "input_path",
        "html_path",
        "procedure_json_path",
        "csv_file",
        "exodus_file",
        "corrected_csv_path",
        "manifest_json_path",
        "calibrated_card_json_path",
    ]:
        if data.get(key):
            assert Path(data[key]).stat().st_size > 0, (name, key)
    for key in [
        "node_count",
        "element_count",
        "sample_count",
        "line_count",
        "file_size_bytes",
        "recommended_capacity_kn",
        "hysteresis_energy_mj_per_mm3",
    ]:
        if key in data:
            assert data[key] > 0, (name, key)
    if name == "list_specimen_templates":
        assert "ct_fracture" in {v["id"] for v in data["templates"]}
    if name == "list_material_presets":
        assert {"steel_45", "ti6al4v"}.issubset(v["id"] for v in data["materials"])
    if name == "export_sinomach_lims_bundle":
        assert data["file_count"] == len(data["files"])
        for f in data["files"]:
            assert (
                hashlib.sha256(Path(f["path"]).read_bytes()).hexdigest() == f["sha256"]
            )
    if name == "export_job_snapshot":
        assert Path(data["snapshot_dir"]).is_dir()
    if name == "generate_test_procedure":
        assert Path(data["procedure_md_path"]).stat().st_size > 0
    if name == "export_fmu_hsrc_package":
        assert all(Path(f).is_file() for f in data["generated_files"])
    if name == "get_moose_input_preview":
        assert len(data["input_sha256"]) == 64 and data["input_text"].strip()
    if name == "extract_test_metrics":
        assert data["sample_count"] == 51 and data["peak_force_kn"] > 0
    if name == "validate_simulation_workflow":
        assert data["mesh_dim"] == 3
    if name == "build_specimen_mesh":
        assert data["mesh_dim"] == 2
    if name == "run_hsrc_hybrid_iteration":
        assert (
            data["iterations_run"] <= req["max_iterations"]
            and data["final_rms_error_pct"] <= req["rms_tolerance_pct"]
        )
    if name == "create_specimen_simulation":
        assert {"crack_front", "pin_top", "pin_bottom"}.issubset(
            data["physical_groups"]
        )
        assert abs(data["resolved_geometry"]["a_over_W"] - 0.5) < 1e-8
    if name in ("get_job_status", "fetch_job_results"):
        assert data["job_id"] == req["job_id"]
    if name == "get_job_status":
        assert data["job"]["state"] == "succeeded"
    if name == "fetch_job_results":
        assert Path(data["csv_file"]).is_file() and Path(data["exodus_file"]).is_file()
    if name == "auto_calibrate_digital_twin":
        assert data["calibrated_rmse_mpa"] < data["baseline_rmse_mpa"]
    if name == "correct_machine_compliance":
        assert abs(data["corrected_modulus_gpa"] - 195) < 1e-4
    if name == "calibrate_material_from_csv":
        assert data["r_squared"] > 0.999
    if name == "simulate_hydrogen_embrittlement":
        assert data["air_uts_mpa"] > data["h2_uts_mpa"]
    if name == "estimate_virtual_specimen":
        assert data["elastic_stiffness_kn_per_mm"] > 0
    if name == "check_simulation_backend":
        assert data["gmsh_available"] and not data["gui_bridge_online"]
    for key, value in {
        "list_specimen_templates": ("count", 7),
        "list_material_presets": ("count", 6),
        "compute_virtual_allowables": ("sample_count", 1500),
        "validate_simulation_workflow": ("errors", []),
        "run_specimen_doe_sweep": ("point_count", 3),
        "compare_with_experiment_csv": ("curve_rmse_kn", 0),
        "simulate_chaboche_ratcheting": ("num_cycles", 8),
        "run_hsrc_hybrid_iteration": ("converged", True),
        "update_bayesian_allowables_active_learning": ("observed_count", 5),
        "create_fracture_propagation_simulation": ("fracture_model", "phase_field"),
    }.items():
        if name == key:
            assert data[value[0]] == value[1], name


def isolated_paths(root, rpc):
    """Only the embedded loopback receiver can accept this submission."""
    import csv
    import shutil
    from http.server import BaseHTTPRequestHandler, HTTPServer
    from threading import Thread

    snap = next((root / "export").glob("*/manifest.json")).parent
    received = []

    class Receiver(BaseHTTPRequestHandler):
        def reply(self, payload, status=200):
            body = json.dumps(payload).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/waiting":
                self.reply(dict(waiting=True, execute_on_flag="TIMESTEP_END"))
            else:
                self.send_error(404)

        def do_POST(self):
            body = self.rfile.read(int(self.headers["Content-Length"]))
            if self.path == "/api/sim/jobs":
                if not all(x in body for x in [b'name="manifest"', b"test-loopback",
                        (snap / "CT-25.i").read_bytes(), (snap / "CT-25.msh").read_bytes()]):
                    return self.send_error(400)
                received.append(self.path)
                self.reply(dict(job_id="mock-ct25"), 201)
            elif self.path == "/get/postprocessor" and json.loads(body)["name"] == "load_cell_force":
                received.append(self.path)
                self.reply(dict(value=18450.5))
            else:
                self.send_error(404)

    records = {}

    def positive(name, **params):
        res = rpc("tools/call", dict(name=name, arguments=params))
        data = json.loads(res["content"][0]["text"])
        assert not res.get("isError") and data["ok"], data
        records[name] = dict(params=params)
        return data

    with HTTPServer(("127.0.0.1", 0), Receiver) as server:
        url = f"http://127.0.0.1:{server.server_port}"
        worker = Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            name = "submit_remote_job"
            job = positive(name, confirm_submit=True, project_id="test-loopback",
                           snapshot_dir=str(snap), lims_base_url=url)
            assert job["job_id"] == "mock-ct25"
            records[name]["actual"] = dict(job_id=job["job_id"], files=["CT-25.i", "CT-25.msh"])
            name = "interact_live_moose_control"
            control = positive(name, base_url=url, action="get_postprocessors",
                               postprocessor_names=["load_cell_force"])
            assert control["waiting"] and control["postprocessors"]["load_cell_force"] == 18450.5
            assert received == ["/api/sim/jobs", "/get/postprocessor"]
            records[name]["actual"] = dict(waiting=True, load_cell_force=18450.5)
        finally:
            server.shutdown()
            worker.join()

    base = Path(__file__).resolve().parents[1]
    target = root / "thermal"
    target.mkdir()
    for f in ("Heat-40.i", "bar.msh"):
        shutil.copyfile(base / "docs/p0-r11" / f, target / f)
    name = "run_local_moose_job"
    result = positive(name, solver_executable=str(base / "tests/r11_prism_solver.py"),
                      input_path=str(target / "Heat-40.i"), sync_gui=False)
    assert result["exit_code"] == 0 and Path(result["exodus_file"]).stat().st_size > 0
    with Path(result["csv_file"]).open() as f:
        series = list(csv.DictReader(f))
    assert len(series) == 9
    end = series[-1]
    assert math.isclose(float(end["T_mean"]), 333.15)
    assert math.isclose(float(end["ux_right"]), 0.0004)
    records[name]["actual"] = dict(exit_code=result["exit_code"], frames=len(series),
                                    T_K=float(end["T_mean"]), ux_mm=round(float(end["ux_right"])*1000, 6))
    safe = json.dumps(records, indent=2).replace(url, "$LOOPBACK").replace(str(root), "$WORK").replace(str(base), "$REPO")
    (root / "isolated.json").write_text(safe + "\n")
    for tool in records:
        print("PASS", tool, "isolated")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--job", default="")
    p.add_argument("--lims", default="http://127.0.0.1:8200")
    p.add_argument("--server", default="build/gmp_mcp")
    p.add_argument("--isolated", action="store_true", help="Also test loopback upload, control and local reference solve")
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(dir=args.output.resolve()))
    print(root, flush=True)
    seq = 0

    def rpc(method, params):
        nonlocal seq
        seq += 1
        request = dict(jsonrpc="2.0", id=seq, method=method, params=params)
        proc.stdin.write(json.dumps(request) + "\n")
        proc.stdin.flush()
        res = json.loads(proc.stdout.readline())
        assert res["id"] == seq and "result" in res, res
        return res["result"]

    with subprocess.Popen(
        [
            str(Path(args.server).resolve()),
            "--stdio",
            "--headless",
            "--workspace",
            str(root),
            "--lims-url",
            args.lims,
        ],
        text=True,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        cwd=root,
    ) as proc:
        rpc(
            "initialize",
            dict(
                protocolVersion="2025-03-26",
                capabilities={},
                clientInfo=dict(name="acceptance", version="1"),
            ),
        )
        tools = rpc("tools/list", {})["tools"]
        (root / "tools.json").write_text(
            json.dumps(tools, ensure_ascii=False, indent=2)
        )
        inputs = cases(root, args.job, args.lims)
        assert len(tools) == 49 and set(inputs) == {
            t["name"] for t in tools if not t["name"].startswith("cae_")
        }
        for name, params in inputs.items():
            if name in ("get_job_status", "fetch_job_results") and not args.job:
                print("SKIP", name, "supply --job for a completed thermal case")
                continue
            result = rpc("tools/call", dict(name=name, arguments=params))
            data = json.loads(result["content"][0]["text"])
            (root / (name + ".json")).write_text(
                json.dumps(
                    dict(request=params, response=data), ensure_ascii=False, indent=2
                )
            )
            verify(name, params, result, data)
            with (root / "passed.txt").open("a") as passed:
                print(name, file=passed)
            print(
                "PASS",
                name,
                "negative" if name in EXPECTED_ERRORS else "positive",
                flush=True,
            )
        if args.isolated:
            isolated_paths(root, rpc)
        proc.stdin.close()


if __name__ == "__main__":
    main()
