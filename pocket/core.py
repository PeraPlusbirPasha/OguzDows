"""OğuzDows Cep (Pocket) — offline-first data layer (Python stdlib only).

This module is deliberately small and dependency-free so it can be audited and
unit-tested on a host without a display. All on-disk writes are atomic
(temp file + fsync + rename) so an SD-card removal or power cut cannot leave a
half-written note, event list or weather cache behind.
"""
from __future__ import annotations

import json
import math
import os
import platform
import tempfile
import urllib.parse
import urllib.request
from datetime import date, datetime, timedelta
from pathlib import Path

APP_DIR = Path.home() / ".local/share/oguzdows-pocket"
NOTES_FILE = APP_DIR / "notes.txt"
EVENTS_FILE = APP_DIR / "events.json"
WEATHER_FILE = APP_DIR / "weather.json"
NEWS_FILE = APP_DIR / "news.json"

VERSION = "0.2.0"

TURKISH_MONTHS = (
    "Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran",
    "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık",
)
TURKISH_WEEKDAYS = ("Pzt", "Sal", "Çar", "Per", "Cum", "Cmt", "Paz")
TURKISH_DAYS = (
    "Pazartesi", "Salı", "Çarşamba", "Perşembe", "Cuma", "Cumartesi", "Pazar",
)

# A short, explicit city list. Users can still pass any coordinate to
# fetch_weather(); the UI cycles through these presets only.
CITIES = (
    ("İstanbul", 41.0082, 28.9784),
    ("Ankara", 39.9334, 32.8597),
    ("İzmir", 38.4237, 27.1428),
    ("Trabzon", 41.0027, 39.7168),
    ("Antalya", 36.8969, 30.7133),
)

# WMO weather interpretation codes used by Open-Meteo.
WMO_LABELS = {
    0: "Açık",
    1: "Az bulutlu",
    2: "Parçalı bulutlu",
    3: "Kapalı",
    45: "Sisli",
    48: "Kırağılı sis",
    51: "Hafif çisenti",
    53: "Çisenti",
    55: "Yoğun çisenti",
    56: "Dondurucu çisenti",
    57: "Yoğun dondurucu çisenti",
    61: "Hafif yağmur",
    63: "Yağmur",
    65: "Şiddetli yağmur",
    66: "Dondurucu yağmur",
    67: "Şiddetli dondurucu yağmur",
    71: "Hafif kar",
    73: "Kar",
    75: "Yoğun kar",
    77: "Kar taneleri",
    80: "Hafif sağanak",
    81: "Sağanak",
    82: "Şiddetli sağanak",
    85: "Hafif kar sağanağı",
    86: "Yoğun kar sağanağı",
    95: "Gök gürültülü fırtına",
    96: "Dolulu fırtına",
    99: "Şiddetli dolulu fırtına",
}


# --------------------------------------------------------------------------- #
# Atomic file helpers
# --------------------------------------------------------------------------- #
def ensure_data_dir() -> Path:
    APP_DIR.mkdir(parents=True, exist_ok=True)
    return APP_DIR


def _fsync_dir(directory: Path) -> None:
    """Best-effort directory fsync; silently skipped where unsupported."""
    try:
        fd = os.open(str(directory), os.O_RDONLY)
    except OSError:
        return
    try:
        os.fsync(fd)
    except OSError:
        pass
    finally:
        os.close(fd)


def atomic_write_bytes(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(
        prefix=path.name + ".", suffix=".tmp", dir=str(path.parent)
    )
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(temporary, path)
        _fsync_dir(path.parent)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def atomic_write_text(path: Path, text: str) -> None:
    atomic_write_bytes(path, text.encode("utf-8"))


def atomic_write_json(path: Path, value: object) -> None:
    atomic_write_text(path, json.dumps(value, ensure_ascii=False, indent=2) + "\n")


# --------------------------------------------------------------------------- #
# Notes
# --------------------------------------------------------------------------- #
def save_note(text: str, path: Path = NOTES_FILE) -> None:
    atomic_write_text(path, text)


def load_note(path: Path = NOTES_FILE) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except FileNotFoundError:
        return ""


# --------------------------------------------------------------------------- #
# Calendar
# --------------------------------------------------------------------------- #
def _load_events(path: Path) -> list[dict[str, str]]:
    try:
        raw = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return []
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError("Etkinlik dosyası okunamadı.") from exc
    if not isinstance(raw, list):
        raise ValueError("Etkinlik dosyası biçimi bozuk.")
    events: list[dict[str, str]] = []
    for item in raw:
        if not isinstance(item, dict):
            continue
        day = item.get("date")
        title = item.get("title")
        if not isinstance(day, str) or not isinstance(title, str):
            continue
        try:
            date.fromisoformat(day)
        except ValueError:
            continue
        events.append({"date": day, "title": title})
    return events


def add_event(day: str, title: str, path: Path = EVENTS_FILE) -> None:
    """Append a local event; day must be an ISO ``YYYY-MM-DD`` date."""
    parsed = date.fromisoformat(day)
    title = title.strip()
    if not title or len(title) > 120:
        raise ValueError("Etkinlik adı 1–120 karakter olmalı.")
    events = _load_events(path)
    events.append({"date": parsed.isoformat(), "title": title})
    events.sort(key=lambda item: (item["date"], item["title"]))
    atomic_write_json(path, events)


def remove_event(day: str, title: str | None = None, *, path: Path = EVENTS_FILE) -> int:
    """Remove one event for ``day`` (the last match) and return how many went."""
    parsed = date.fromisoformat(day).isoformat()
    events = _load_events(path)
    kept: list[dict[str, str]] = []
    removed = 0
    for item in reversed(events):
        if removed == 0 and item["date"] == parsed and (title is None or item["title"] == title.strip()):
            removed = 1
            continue
        kept.append(item)
    if removed:
        kept.reverse()
        atomic_write_json(path, kept)
    return removed


def list_events(path: Path = EVENTS_FILE) -> list[dict[str, str]]:
    return sorted(_load_events(path), key=lambda item: (item["date"], item["title"]))


def events_for_day(day: str, path: Path = EVENTS_FILE) -> list[dict[str, str]]:
    parsed = date.fromisoformat(day).isoformat()
    return [item for item in list_events(path) if item["date"] == parsed]


def events_between(start: str, end: str, path: Path = EVENTS_FILE) -> list[dict[str, str]]:
    low = date.fromisoformat(start).isoformat()
    high = date.fromisoformat(end).isoformat()
    return [item for item in list_events(path) if low <= item["date"] <= high]


def month_matrix(year: int, month: int) -> list[list[date]]:
    """Return Monday-first weeks covering the whole month (4–6 rows)."""
    if not 1 <= month <= 12:
        raise ValueError("Ay 1–12 aralığında olmalı.")
    first = date(year, month, 1)
    last = date(year, month, days_in_month(year, month))
    cursor = first - timedelta(days=first.weekday())
    weeks: list[list[date]] = []
    while cursor <= last:
        weeks.append([cursor + timedelta(days=offset) for offset in range(7)])
        cursor += timedelta(days=7)
    return weeks


def days_in_month(year: int, month: int) -> int:
    if month == 12:
        return 31
    return (date(year, month + 1, 1) - timedelta(days=1)).day


def add_months(year: int, month: int, delta: int) -> tuple[int, int]:
    total = year * 12 + (month - 1) + delta
    return total // 12, total % 12 + 1


def month_label(year: int, month: int) -> str:
    if not 1 <= month <= 12:
        raise ValueError("Ay 1–12 aralığında olmalı.")
    return f"{TURKISH_MONTHS[month - 1]} {year}"


def day_label(value: date) -> str:
    return f"{value.day} {TURKISH_MONTHS[value.month - 1]} {value.year}, {TURKISH_DAYS[value.weekday()]}"


def iso_today() -> str:
    return date.today().isoformat()


# --------------------------------------------------------------------------- #
# Calculator (no eval)
# --------------------------------------------------------------------------- #
def safe_calculate(expression: str) -> float:
    """A deliberately small calculator: arithmetic only, no eval or imports."""
    allowed = set("0123456789+-*/(). %")
    if not expression or len(expression) > 80 or any(ch not in allowed for ch in expression):
        raise ValueError("Yalnızca sayı ve + − × ÷ ( ) % kullan.")
    import ast
    import operator

    ops = {
        ast.Add: operator.add,
        ast.Sub: operator.sub,
        ast.Mult: operator.mul,
        ast.Div: operator.truediv,
        ast.Mod: operator.mod,
        ast.USub: operator.neg,
        ast.UAdd: operator.pos,
    }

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

    answer = visit(ast.parse(expression, mode="eval"))
    if not math.isfinite(answer) or abs(answer) > 1e15:
        raise ValueError("Sonuç aralık dışında.")
    return answer


# --------------------------------------------------------------------------- #
# 2048 helper
# --------------------------------------------------------------------------- #
def merge_2048_line(line: list[int]) -> list[int]:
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


# --------------------------------------------------------------------------- #
# Weather
# --------------------------------------------------------------------------- #
def weather_code_label(code) -> str:
    try:
        code = int(code)
    except (TypeError, ValueError):
        return "Bilinmiyor"
    if code in WMO_LABELS:
        return WMO_LABELS[code]
    if 50 <= code <= 59:
        return "Çisenti"
    if 60 <= code <= 69:
        return "Yağmur"
    if 70 <= code <= 79:
        return "Kar"
    if 80 <= code <= 89:
        return "Sağanak"
    if 90 <= code <= 99:
        return "Fırtına"
    return "Bilinmiyor"


def _list_at(container: dict, key: str) -> list:
    value = container.get(key)
    return value if isinstance(value, list) else []


def _at(values: list, index: int):
    if 0 <= index < len(values):
        return values[index]
    return None


def parse_weather(payload: dict, fetched_at: str | None = None) -> dict:
    """Normalise an Open-Meteo response into the shape the shell expects."""
    if not isinstance(payload, dict):
        raise ValueError("Hava durumu yanıtı beklenen biçimde değil.")
    current = payload.get("current")
    if not isinstance(current, dict) or "temperature_2m" not in current:
        raise ValueError("Hava durumu yanıtında güncel sıcaklık yok.")
    daily = payload.get("daily") if isinstance(payload.get("daily"), dict) else {}
    code = current.get("weather_code")
    normalised = {
        "latitude": payload.get("latitude"),
        "longitude": payload.get("longitude"),
        "timezone": payload.get("timezone"),
        "fetched_at": fetched_at or datetime.now().astimezone().isoformat(timespec="seconds"),
        "current": {
            "time": current.get("time", ""),
            "temperature": current.get("temperature_2m"),
            "apparent": current.get("apparent_temperature"),
            "humidity": current.get("relative_humidity_2m"),
            "wind": current.get("wind_speed_10m"),
            "code": code,
            "label": weather_code_label(code),
        },
        "daily": [],
    }
    dates = _list_at(daily, "time")
    maxes = _list_at(daily, "temperature_2m_max")
    mins = _list_at(daily, "temperature_2m_min")
    codes = _list_at(daily, "weather_code")
    precip = _list_at(daily, "precipitation_probability_max")
    for index, day in enumerate(dates[:5]):
        day_code = _at(codes, index)
        normalised["daily"].append(
            {
                "date": day,
                "code": day_code,
                "label": weather_code_label(day_code),
                "tmax": _at(maxes, index),
                "tmin": _at(mins, index),
                "precip": _at(precip, index),
            }
        )
    return normalised


def fetch_weather(
    latitude: float = 41.0082,
    longitude: float = 28.9784,
    timeout: float = 6.0,
    days: int = 3,
) -> dict:
    """Fetch current conditions + a short daily forecast from keyless Open-Meteo."""
    days = max(1, min(5, int(days)))
    query = urllib.parse.urlencode(
        {
            "latitude": latitude,
            "longitude": longitude,
            "current": "temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m",
            "daily": "weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max",
            "timezone": "Europe/Istanbul",
            "forecast_days": days,
        }
    )
    request = urllib.request.Request(
        "https://api.open-meteo.com/v1/forecast?" + query,
        headers={"User-Agent": "OguzDows-Pocket/0.2"},
    )
    with urllib.request.urlopen(request, timeout=timeout) as response:
        payload = json.loads(response.read(128_000).decode("utf-8"))
    return parse_weather(payload)


def save_weather_cache(data: dict, path: Path = WEATHER_FILE) -> None:
    atomic_write_json(path, data)


def load_weather_cache(path: Path = WEATHER_FILE) -> dict | None:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (FileNotFoundError, OSError, json.JSONDecodeError):
        return None
    if not isinstance(data, dict) or not isinstance(data.get("current"), dict):
        return None
    return data


# --------------------------------------------------------------------------- #
# News / RSS
# --------------------------------------------------------------------------- #
def fetch_rss(url: str = "https://feeds.bbci.co.uk/turkce/rss.xml", timeout: float = 6.0) -> list[dict[str, str]]:
    """Fetch a small RSS feed; external links are displayed, never opened automatically."""
    import xml.etree.ElementTree as ET

    if not url.startswith("https://") or len(url) > 500:
        raise ValueError("RSS yalnız HTTPS adresinden alınır.")
    request = urllib.request.Request(url, headers={"User-Agent": "OguzDows-Pocket/0.2"})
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


def save_news_cache(items: list[dict[str, str]], path: Path = NEWS_FILE) -> None:
    atomic_write_json(path, items[:12])


def load_news_cache(path: Path = NEWS_FILE) -> list[dict[str, str]]:
    try:
        raw = json.loads(path.read_text(encoding="utf-8"))
    except (FileNotFoundError, OSError, json.JSONDecodeError):
        return []
    if not isinstance(raw, list):
        return []
    return [item for item in raw if isinstance(item, dict) and isinstance(item.get("title"), str)]


# --------------------------------------------------------------------------- #
# System status (best effort; never raises)
# --------------------------------------------------------------------------- #
def _read_first_int(candidates: list[str]) -> int | None:
    for candidate in candidates:
        try:
            return int(Path(candidate).read_text(encoding="utf-8").strip())
        except (OSError, ValueError):
            continue
    return None


def system_status() -> dict:
    status = {
        "host": platform.node() or "pi",
        "machine": platform.machine() or "?",
        "sd": False,
        "net": False,
        "battery": None,
        "ram_free": None,
        "ram_total": None,
        "time": datetime.now().strftime("%H:%M:%S"),
    }
    try:
        status["sd"] = Path("/sys/block/mmcblk0").exists() or os.access(str(Path.home()), os.W_OK)
    except OSError:
        status["sd"] = False
    try:
        for entry in Path("/sys/class/net").iterdir():
            if entry.name == "lo":
                continue
            try:
                state = (entry / "operstate").read_text(encoding="utf-8").strip()
            except OSError:
                continue
            if state == "up":
                status["net"] = True
                break
    except OSError:
        pass
    try:
        for supply in Path("/sys/class/power_supply").iterdir():
            try:
                kind = (supply / "type").read_text(encoding="utf-8").strip()
            except OSError:
                kind = ""
            if kind and kind != "Battery":
                continue
            capacity = _read_first_int([str(supply / "capacity")])
            if capacity is not None:
                status["battery"] = max(0, min(100, capacity))
                break
    except OSError:
        pass
    try:
        for line in Path("/proc/meminfo").read_text(encoding="utf-8").splitlines():
            key, _, rest = line.partition(":")
            value = rest.strip().split()
            if not value:
                continue
            kib = int(value[0])
            if key == "MemTotal":
                status["ram_total"] = kib // 1024
            elif key == "MemAvailable":
                status["ram_free"] = kib // 1024
    except (OSError, ValueError):
        pass
    return status
