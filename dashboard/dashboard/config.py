"""Dashboard settings (N06). Use the environment variables below to override connection and runtime settings."""
import os

# Primary source: The gateway combines data from the Sensor Node and the Desk Node.
GATEWAY_URL = os.getenv("GATEWAY_URL", "http://localhost:8080")
# Fallback: Read the Desk Node web server directly when the gateway is unavailable.
DESK_URL = os.getenv("DESK_URL", "http://smartdesk.local")

# Simulation mode:  MOCK=1 python app.py
MOCK = os.getenv("MOCK", "0") == "1"

DB_PATH = os.getenv("DB_PATH", "smartdesk_events.db")
WEB_HOST = "0.0.0.0"
WEB_PORT = int(os.getenv("WEB_PORT", "8090"))

POLL_SEC = 2          # Polling interval for event detection
SAMPLE_SEC = 10       # Interval for saving chart samples

# Event detection thresholds
TEMP_HIGH = 30.0      # At or above this value: HIGH_TEMP
TEMP_OK = 28.5        # At or below this value: TEMP_NORMAL (hysteresis)
DARK_LIGHT = 20       # < 20 %: DARK
BRIGHT_LIGHT = 30     # >= 30 %: BRIGHT
