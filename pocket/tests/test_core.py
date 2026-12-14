import json
import tempfile
import unittest
from datetime import date
from pathlib import Path

import core


SAMPLE_WEATHER = {
    "latitude": 41.0,
    "longitude": 29.0,
    "timezone": "Europe/Istanbul",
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


class PocketCoreTests(unittest.TestCase):
    def test_notes_atomic_roundtrip(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "notes.txt"
            core.save_note("çay ve merak", path)
            self.assertEqual(core.load_note(path), "çay ve merak")
            self.assertFalse(path.with_suffix(".txt.tmp").exists())
            self.assertFalse(list(Path(directory).glob("*.tmp")))

    def test_events_validate_sort_and_remove(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "events.json"
            core.add_event("2027-01-02", "Yeni yıl", path)
            core.add_event("2026-12-31", "Yıl sonu", path)
            core.add_event("2026-12-31", "Aile", path)
            self.assertEqual([e["date"] for e in core.list_events(path)],
                             ["2026-12-31", "2026-12-31", "2027-01-02"])
            self.assertEqual(len(core.events_for_day("2026-12-31", path)), 2)
            self.assertEqual(core.remove_event("2026-12-31", path=path), 1)
            self.assertEqual(len(core.events_for_day("2026-12-31", path)), 1)
            self.assertEqual(core.remove_event("2020-01-01", path=path), 0)
            with self.assertRaises(ValueError):
                core.add_event("not-a-date", "Hata", path)

    def test_month_matrix_monday_first(self):
        weeks = core.month_matrix(2026, 12)
        self.assertGreaterEqual(len(weeks), 4)
        self.assertTrue(all(len(week) == 7 for week in weeks))
        self.assertEqual(weeks[0][0], date(2026, 11, 30))
        self.assertTrue(any(day == date(2026, 12, 31) for week in weeks for day in week))
        self.assertEqual(weeks[0][1], date(2026, 12, 1))
        with self.assertRaises(ValueError):
            core.month_matrix(2026, 13)

    def test_month_math_and_labels(self):
        self.assertEqual(core.add_months(2026, 12, 1), (2027, 1))
        self.assertEqual(core.add_months(2026, 1, -1), (2025, 12))
        self.assertEqual(core.days_in_month(2024, 2), 29)
        self.assertEqual(core.days_in_month(2026, 2), 28)
        self.assertEqual(core.month_label(2026, 12), "Aralık 2026")
        self.assertEqual(len(core.TURKISH_WEEKDAYS), 7)

    def test_weather_code_labels(self):
        self.assertEqual(core.weather_code_label(0), "Açık")
        self.assertEqual(core.weather_code_label(61), "Hafif yağmur")
        self.assertEqual(core.weather_code_label(95), "Gök gürültülü fırtına")
        self.assertEqual(core.weather_code_label("bad"), "Bilinmiyor")
        self.assertIn("sağanak", core.weather_code_label(82))

    def test_parse_weather_normalises_forecast(self):
        data = core.parse_weather(SAMPLE_WEATHER, fetched_at="2026-12-14T21:05:00+03:00")
        self.assertEqual(data["current"]["temperature"], 9.4)
        self.assertEqual(data["current"]["label"], "Hafif yağmur")
        self.assertEqual(data["fetched_at"], "2026-12-14T21:05:00+03:00")
        self.assertEqual(len(data["daily"]), 3)
        self.assertEqual(data["daily"][1]["code"], 3)
        self.assertEqual(data["daily"][2]["tmax"], 13.0)
        with self.assertRaises(ValueError):
            core.parse_weather({"current": {}})

    def test_weather_and_news_cache_roundtrip(self):
        with tempfile.TemporaryDirectory() as directory:
            weather_path = Path(directory) / "weather.json"
            data = core.parse_weather(SAMPLE_WEATHER)
            core.save_weather_cache(data, weather_path)
            self.assertEqual(core.load_weather_cache(weather_path)["current"]["temperature"], 9.4)
            self.assertIsNone(core.load_weather_cache(Path(directory) / "missing.json"))
            news_path = Path(directory) / "news.json"
            core.save_news_cache([{"title": "Başlık", "link": "https://example.invalid"}], news_path)
            self.assertEqual(core.load_news_cache(news_path)[0]["title"], "Başlık")
            bad = Path(directory) / "bad.json"
            bad.write_text("{not json", encoding="utf-8")
            self.assertIsNone(core.load_weather_cache(bad))
            self.assertEqual(core.load_news_cache(bad), [])

    def test_calculator_only_arithmetic(self):
        self.assertEqual(core.safe_calculate("(2 + 3) * 4"), 20)
        with self.assertRaises(ValueError):
            core.safe_calculate("__import__('os').system('id')")

    def test_2048_merge_once_per_pair(self):
        self.assertEqual(core.merge_2048_line([2, 2, 2, 2]), [4, 4, 0, 0])
        self.assertEqual(core.merge_2048_line([2, 2, 4, 0]), [4, 4, 0, 0])

    def test_system_status_shape(self):
        status = core.system_status()
        for key in ("host", "machine", "sd", "net", "battery", "ram_free", "ram_total", "time"):
            self.assertIn(key, status)


if __name__ == "__main__":
    unittest.main()
