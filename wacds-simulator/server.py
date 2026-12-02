import os
import json
import subprocess
import tempfile
from flask import Flask, request, jsonify, send_from_directory

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
SIM_EXE = os.path.join(BASE_DIR, "wacds_sim.exe")

app = Flask(__name__, static_folder=BASE_DIR)


@app.route("/")
def index():
    return send_from_directory(BASE_DIR, "dashboard.html")


@app.route("/view_dashboard.html")
def view_dashboard():
    return send_from_directory(BASE_DIR, "view_dashboard.html")


@app.route("/results/<path:filename>")
def serve_results(filename):
    return send_from_directory(os.path.join(BASE_DIR, "results"), filename)


@app.route("/api/health", methods=["GET"])
def health():
    return jsonify({
        "status": "ok",
        "cpp_engine_available": os.path.exists(SIM_EXE),
        "engine_path": SIM_EXE
    })


@app.route("/api/simulate", methods=["POST"])
def simulate():
    data = request.get_json(silent=True) or {}
    storage = data.get("storage", "hdd").lower()
    processes = data.get("processes", [])

    if not processes:
        return jsonify({"error": "No processes provided"}), 400

    if not os.path.exists(SIM_EXE):
        return jsonify({"error": "wacds_sim.exe not found. Please compile first."}), 500

    lines = ["ssd" if storage == "ssd" else "hdd"]
    for p in processes:
        pid = int(p.get("pid", 1))
        name = str(p.get("name", f"P{pid}")).replace("|", "-")
        arrival = float(p.get("arrival", 0.0))
        cpu_burst = max(0.1, float(p.get("cpuBurst", 1.0)))
        priority = int(p.get("priority", 3))
        has_io = 1 if p.get("hasIO", False) else 0
        track = int(p.get("track", -1)) if has_io else -1
        io_burst = max(0.0, float(p.get("ioBurst", 0.0))) if has_io else 0.0
        interactive = 1 if p.get("interactive", False) else 0
        lines.append(f"{pid}|{name}|{arrival}|{cpu_burst}|{priority}|{has_io}|{track}|{io_burst}|{interactive}")

    tmp_path = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", suffix=".txt", delete=False, encoding="utf-8") as tmp:
            tmp.write("\n".join(lines) + "\n")
            tmp_path = tmp.name

        proc = subprocess.run(
            [SIM_EXE, "--input", tmp_path, "--json"],
            cwd=BASE_DIR,
            capture_output=True,
            text=True,
            timeout=15
        )
        if proc.returncode != 0:
            return jsonify({"error": "Simulation failed", "stderr": proc.stderr}), 500

        result = json.loads(proc.stdout)
        return jsonify(result)
    except Exception as exc:
        return jsonify({"error": str(exc)}), 500
    finally:
        if tmp_path and os.path.exists(tmp_path):
            try:
                os.remove(tmp_path)
            except OSError:
                pass


if __name__ == "__main__":
    port = int(os.environ.get("PORT", 5000))
    print(f"Starting WACDS Localhost Server at http://127.0.0.1:{port}")
    app.run(host="127.0.0.1", port=port, debug=False)
