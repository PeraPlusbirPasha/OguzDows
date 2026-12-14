"""Small, offline-first data layer for OğuzDows Pocket (Python stdlib only)."""
from __future__ import annotations

import json
import math
import urllib.parse
import urllib.request
from datetime import date
from pathlib import Path

APP_DIR = Path.home() / ".local/share/oguzdows-pocket"
NOTES_FILE = APP_DIR / "notes.txt"
EVENTS_FILE = APP_DIR / "events.json"
WEATHER_FILE = APP_DIR / "weather.json"


def ensure_data_dir() -> Path:
    APP_DIR.mkdir(parents=True, exist_ok=True)
    return APP_DIR


def save_note(text: str, path: Path = NOTES_FILE) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(text, encoding="utf-8")
    temporary.replace(path)


def load_note(path: Path = NOTES_FILE) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except FileNotFoundError:
        return ""


def add_event(day: str, title: str, path: Path = EVENTS_FILE) -> None:
    """Append a local event (day must be ISO YYYY-MM-DD)."""
    parsed = date.fromisoformat(day)
    title = title.strip()
    if not title or len(title) > 120:
        raise ValueError("Etkinlik adı 1–120 karakter olmalı.")
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        events = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        events = []
    events.append({"date": parsed.isoformat(), "title": title})
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(events, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    temporary.replace(path)


def list_events(path: Path = EVENTS_FILE) -> list[dict[str, str]]:
    try:
        result = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return []
    if not isinstance(result, list):
        raise ValueError("Etkinlik dosyası biçimi bozuk.")
    return sorted(result, key=lambda item: item["date"])


def safe_calculate(expression: str) -> float:
    """A deliberately small calculator: arithmetic only, no eval or imports."""
    allowed = set("0123456789+-*/(). %")
    if not expression or len(expression) > 80 or any(ch not in allowed for ch in expression):
        raise ValueError("Yalnızca sayı ve + − × ÷ ( ) % kullan.")
    # Parse with Python's AST and permit only numeric constants and arithmetic nodes.
    import ast
    import operator
    ops = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul,
           ast.Div: operator.truediv, ast.Mod: operator.mod, ast.USub: operator.neg,
           ast.UAdd: operator.pos}
    tree = ast.parse(expression, mode="eval")
    def visit(node):
        if isinstance(node, ast.Expression):
            return visit(node.body)
        if isinstance(node, ast.Constant) and type(node.value) in (int, float):
            return node.value
        if isinstance(node, ast.UnaryOp) and type(node.op) in ops:
            return ops[type(node.op)](visit(node.operand))
        if isinstance(node, ast.BinOp) and type(node.op) in ops:
            return ops[type(node.op)](visit(node.left), visit(node.right))
        raise ValueError("Bu işlem desteklenmiyor.")
    answer = visit(tree)
    if not math.isfinite(answer) or abs(answer) > 1e15:
        raise ValueError("Sonuç aralık dışında.")
    return answer


def merge_2048_line(line: list[int]) -> list[int]:
    """Merge one 2048 row to the left, returning a new four-cell row."""
    compact = [value for value in line if value]
    merged: list[int] = []
    index = 0
    while index < len(compact):
        if index + 1 < len(compact) and compact[index] == compact[index + 1]:
            merged.append(compact[index] * 2)
            index += 2
        else:
            merged.append(compact[index])
            index += 1
    return merged + [0] * (len(line) - len(merged))


def fetch_rss(url: str = "https://feeds.bbci.co.uk/turkce/rss.xml", timeout: float = 6.0) -> list[dict[str, str]]:
    """Fetch a small RSS feed; external links are displayed, never opened automatically."""
    import xml.etree.ElementTree as ET
    if not url.startswith("https://") or len(url) > 500:
        raise ValueError("RSS yalnız HTTPS adresinden alınır.")
    request = urllib.request.Request(url, headers={"User-Agent": "OguzDows-Pocket/0.1"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        body = response.read(256_000)
    root = ET.fromstring(body)
    items = []
    for item in root.findall(".//item")[:12]:
        title = (item.findtext("title") or "").strip()
        link = (item.findtext("link") or "").strip()
        if title:
            items.append({"title": title[:180], "link": link[:500]})
    return items


def fetch_weather(latitude: float = 41.0082, longitude: float = 28.9784, timeout: float = 5.0) -> dict:
    """Fetch current conditions from keyless Open-Meteo; caller handles offline cache."""
    query = urllib.parse.urlencode({"latitude": latitude, "longitude": longitude,
                                    "current": "temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m",
                                    "timezone": "Europe/Istanbul"})
    request = urllib.request.Request("https://api.open-meteo.com/v1/forecast?" + query,
                                     headers={"User-Agent": "OguzDows-Pocket/0.1"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        payload = json.loads(response.read(128_000).decode("utf-8"))
    current = payload.get("current")
    if not isinstance(current, dict) or "temperature_2m" not in current:
        raise ValueError("Hava durumu yanıtı beklenen biçimde değil.")
    return current
