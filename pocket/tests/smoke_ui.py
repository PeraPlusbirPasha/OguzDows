"""Headless Pygame render smoke; this is not a Pi/GPU/display-driver test."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from app import FEATURES, Pocket  # noqa: E402

app = Pocket()
app.page = "home"
app.draw()
for _, page in FEATURES:
    app.page = page
    app.draw()
    if page == "games":
        for game in ("Yılan", "Pong", "Hafıza", "2048"):
            app.begin_game(game)
            app.draw()
app.page = "weather"
app.draw()
app.running = False
import pygame  # noqa: E402
pygame.quit()
print("Headless SDL smoke passed (not physical hardware acceptance).")
