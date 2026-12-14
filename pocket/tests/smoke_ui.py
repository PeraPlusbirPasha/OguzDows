"""Headless SDL render smoke.

This only proves the shell imports and draws under SDL's dummy driver on a
host. It is not a Raspberry Pi, GPU, KMS/DRM, touch or memory acceptance test.
"""
import sys
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

import pygame  # noqa: E402

import core  # noqa: E402
from app import FEATURES, Pocket  # noqa: E402

SAMPLE = {
    "current": {
        "time": "2026-12-14T21:00",
        "temperature_2m": 9.4,
        "relative_humidity_2m": 71,
        "apparent_temperature": 7.1,
        "weather_code": 61,
        "wind_speed_10m": 12.3,
    },
    "daily": {
        "time": ["2026-12-14", "2026-12-15", "2026-12-16"],
        "weather_code": [61, 3, 0],
        "temperature_2m_max": [11.0, 12.5, 13.0],
        "temperature_2m_min": [6.0, 5.5, 4.0],
        "precipitation_probability_max": [70, 20, 0],
    },
}

app = Pocket()
app.page = "home"
app.draw()

for _, page in FEATURES:
    app.page = page
    app.draw()

app.selected = len(FEATURES) - 1
app.draw()

app.weather = core.parse_weather(SAMPLE)
app.weather_stale = False
app.page = "weather"
app.draw()

app.calendar_day = date(2026, 12, 14)
app.page = "calendar"
app.draw()
app.shift_month(1)
app.draw()
app.shift_month(-1)
app.open_calendar_editor()
app.calendar_entry = "2026-12-15 Test etkinliği"
app.draw()
app.calendar_mode = False

app.page = "notes"
app.note = "deneme"
app.page = "calculator"
app.calc_input = "2+3"
app.calc_result = str(core.safe_calculate(app.calc_input))
app.draw()

for game in ("Yılan", "Pong", "Hafıza", "2048"):
    app.begin_game(game)
    app.draw()

app.page = "games"
app.draw()
app.running = False
pygame.quit()
print("Headless SDL smoke passed (not physical hardware acceptance).")
