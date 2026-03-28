import os
import json
import time
from datetime import datetime, timezone
from flask import Flask, request, jsonify, render_template

app = Flask(__name__)

DATA_FILE = "data.json"
MAX_READINGS = 2880  # ~24h at 30s intervals

# ── Default config ──────────────────────────────────────────
DEFAULT_CONFIG = {
    "humidity_low": 40,
    "humidity_high": 55,
    "pump_max_seconds": 60,
    "pump_cooldown_seconds": 300,
    "api_key": os.environ.get("COMPOST_API_KEY", "compost-secret-2026"),
}

# ── In-memory state ─────────────────────────────────────────
state = {
    "readings": [],
    "pump_on": False,
    "pump_mode": "auto",  # "auto" | "manual"
    "pump_last_on": 0,
    "pump_last_off": 0,
    "config": dict(DEFAULT_CONFIG),
}

# ── Composting phases ───────────────────────────────────────
PHASES = [
    {"id": "mesofila", "name": "Mesófila inicial", "temp_min": 25, "temp_max": 45,
     "description": "Bactérias mesófilas iniciam a decomposição da matéria orgânica.",
     "color": "#5DCAA5", "icon": "🌱"},
    {"id": "termofila", "name": "Termófila", "temp_min": 45, "temp_max": 70,
     "description": "Pico de atividade microbiana. Eliminação de patógenos e sementes de ervas daninhas.",
     "color": "#EF9F27", "icon": "🔥"},
    {"id": "resfriamento", "name": "Resfriamento", "temp_min": 25, "temp_max": 45,
     "description": "Fungos e actinomicetos atuam. Temperatura diminui gradualmente.",
     "color": "#85B7EB", "icon": "❄️"},
    {"id": "maturacao", "name": "Maturação", "temp_min": 0, "temp_max": 25,
     "description": "Humificação completa. Composto pronto para uso.",
     "color": "#97C459", "icon": "✅"},
]


def load_data():
    """Load persisted readings from JSON file."""
    if os.path.exists(DATA_FILE):
        try:
            with open(DATA_FILE, "r") as f:
                saved = json.load(f)
                state["readings"] = saved.get("readings", [])[-MAX_READINGS:]
                state["config"].update(saved.get("config", {}))
        except (json.JSONDecodeError, IOError):
            pass


def save_data():
    """Persist readings and config to JSON file."""
    try:
        with open(DATA_FILE, "w") as f:
            json.dump({
                "readings": state["readings"][-MAX_READINGS:],
                "config": {k: v for k, v in state["config"].items() if k != "api_key"},
            }, f, indent=2)
    except IOError:
        pass


def detect_phase(temperature):
    """Detect composting phase based on current temperature."""
    if temperature >= 45:
        return PHASES[1]  # Termófila
    elif temperature >= 25:
        # Could be mesófila or resfriamento — use trend if available
        if len(state["readings"]) >= 10:
            recent_temps = [r["temperature"] for r in state["readings"][-10:]]
            trend = recent_temps[-1] - recent_temps[0]
            if trend < -2:
                return PHASES[2]  # Resfriamento (cooling trend)
        return PHASES[0]  # Mesófila
    else:
        return PHASES[3]  # Maturação


def evaluate_pump(humidity):
    """Auto-pump logic with hysteresis and cooldown."""
    cfg = state["config"]
    now = time.time()

    if state["pump_mode"] != "auto":
        return state["pump_on"]

    if state["pump_on"]:
        # Turn off if humidity recovered or max duration exceeded
        on_duration = now - state["pump_last_on"]
        if humidity >= cfg["humidity_high"] or on_duration >= cfg["pump_max_seconds"]:
            state["pump_on"] = False
            state["pump_last_off"] = now
            return False
        return True
    else:
        # Turn on if too dry and cooldown elapsed
        cooldown_ok = (now - state["pump_last_off"]) >= cfg["pump_cooldown_seconds"]
        if humidity < cfg["humidity_low"] and cooldown_ok:
            state["pump_on"] = True
            state["pump_last_on"] = now
            return True
        return False


def check_api_key():
    """Simple API key auth for ESP8266 requests."""
    key = request.headers.get("X-API-Key", "")
    return key == state["config"]["api_key"]


# ── Routes ──────────────────────────────────────────────────

@app.route("/")
def index():
    return render_template("index.html")


@app.route("/api/data", methods=["POST"])
def receive_data():
    """Receive sensor reading from ESP8266."""
    if not check_api_key():
        return jsonify({"error": "unauthorized"}), 401

    data = request.get_json(silent=True)
    if not data or "temperature" not in data or "humidity" not in data:
        return jsonify({"error": "missing temperature or humidity"}), 400

    temp = float(data["temperature"])
    hum = float(data["humidity"])
    ts = datetime.now(timezone.utc).isoformat()

    reading = {
        "temperature": round(temp, 1),
        "humidity": round(hum, 1),
        "timestamp": ts,
        "device_id": data.get("device_id", "composteira-01"),
    }

    state["readings"].append(reading)
    if len(state["readings"]) > MAX_READINGS:
        state["readings"] = state["readings"][-MAX_READINGS:]

    pump_should_be_on = evaluate_pump(hum)
    reading["pump_on"] = pump_should_be_on

    save_data()

    return jsonify({
        "status": "ok",
        "pump_command": "ON" if pump_should_be_on else "OFF",
        "timestamp": ts,
    })


@app.route("/api/data", methods=["GET"])
def get_data():
    """Return historical readings."""
    limit = request.args.get("limit", 200, type=int)
    limit = min(limit, MAX_READINGS)
    return jsonify({
        "readings": state["readings"][-limit:],
        "total": len(state["readings"]),
    })


@app.route("/api/status", methods=["GET"])
def get_status():
    """Return current status."""
    last = state["readings"][-1] if state["readings"] else None
    phase = detect_phase(last["temperature"]) if last else None

    return jsonify({
        "last_reading": last,
        "phase": phase,
        "pump_on": state["pump_on"],
        "pump_mode": state["pump_mode"],
        "config": {k: v for k, v in state["config"].items() if k != "api_key"},
        "total_readings": len(state["readings"]),
        "phases": PHASES,
    })


@app.route("/api/pump", methods=["POST"])
def control_pump():
    """Manual pump control."""
    data = request.get_json(silent=True) or {}
    action = data.get("action", "").upper()
    mode = data.get("mode", "").lower()

    if mode in ("auto", "manual"):
        state["pump_mode"] = mode

    if state["pump_mode"] == "manual":
        if action == "ON":
            state["pump_on"] = True
            state["pump_last_on"] = time.time()
        elif action == "OFF":
            state["pump_on"] = False
            state["pump_last_off"] = time.time()

    return jsonify({
        "pump_on": state["pump_on"],
        "pump_mode": state["pump_mode"],
    })


@app.route("/api/config", methods=["POST"])
def update_config():
    """Update configuration thresholds."""
    data = request.get_json(silent=True) or {}
    allowed = ["humidity_low", "humidity_high", "pump_max_seconds", "pump_cooldown_seconds"]
    for key in allowed:
        if key in data:
            state["config"][key] = data[key]
    save_data()
    return jsonify({"config": {k: v for k, v in state["config"].items() if k != "api_key"}})


# ── Startup ─────────────────────────────────────────────────
load_data()

if __name__ == "__main__":
    port = int(os.environ.get("PORT", 5000))
    app.run(host="0.0.0.0", port=port, debug=False)
