#!/usr/bin/env python3
"""OğuzDows Cep (Pocket) — direct-boot touch/keyboard shell for Pi displays.

The shell draws itself with SDL and does not require a desktop environment or an
X11 session. On a Raspberry Pi it runs on KMS/DRM (``SDL_VIDEODRIVER=kmsdrm``)
from a systemd unit on tty1; see ``run-pocket.sh`` and ``install.sh``. It is
offline-first: notes, calendar and the last good weather/news payload live on
disk, and network requests only happen on an explicit refresh action.
"""
from __future__ import annotations

import json
import os
import platform
import shutil
import subprocess
import sys
import threading
import time
from datetime import date, datetime, timedelta
from pathlib import Path

import pygame

import core

# Cardputer ADV-inspired palette: deep olive, metal frame, amber selection.
BG = (17, 23, 20)
FRAME = (64, 74, 58)
FRAME_HI = (104, 116, 90)
PANEL = (28, 38, 32)
CARD = (37, 50, 42)
CARD_HI = (46, 62, 51)
INK = (238, 234, 207)
MUTED = (150, 168, 150)
DIM = (96, 112, 98)
AMBER = (244, 178, 70)
GREEN = (122, 201, 134)
RED = (235, 110, 93)
BLUE = (122, 170, 220)
LINE = (70, 88, 72)

FEATURES = [
    ("weather", "Hava"),
    ("calendar", "Takvim"),
    ("notes", "Notlar"),
    ("games", "Oyunlar"),
    ("calculator", "Hesap"),
    ("timer", "Pomodoro"),
    ("files", "Dosyalar"),
    ("music", "Müzik"),
    ("network", "Ağ"),
    ("system", "Sistem"),
    ("rss", "Haber"),
    ("gpio", "GPIO"),
]

TITLES = {
    "weather": "Hava Durumu",
    "calendar": "Takvim",
    "notes": "Not Defteri",
    "games": "Oyun Salonu",
    "calculator": "Hesap Makinesi",
    "timer": "Pomodoro",
    "files": "Dosyalar",
    "music": "Müzik",
    "network": "Ağ Durumu",
    "system": "Sistem Bilgisi",
    "rss": "Haber Akışı",
    "gpio": "GPIO Rehberi",
}

HINTS = {
    "home": "Ok tuşları: seç · Enter: aç · F12: ekran görüntüsü",
    "weather": "R: yenile · C: şehir değiştir · Esc: menü",
    "calendar": "Ok: gün · PgUp/PgDn: ay · +: ekle · Del: sil · T: bugün",
    "notes": "Yaz · Enter: satır · Ctrl+S: kaydet · Esc: menü",
    "games": "Ok/WASD: oyna · Esc: menü",
    "calculator": "Sayı/işlem yaz · Enter: hesapla · Esc: menü",
    "timer": "Space: başlat/duraklat · R: sıfırla · Esc: menü",
    "files": "Dokun: aç · Backspace: üst klasör · Esc: menü",
    "music": "Parçaya dokun · Esc: menü",
    "network": "Durumu yenile · Esc: menü",
    "system": "Sistem bilgisi · Esc: menü",
    "rss": "R: yenile · Esc: menü",
    "gpio": "Pinleri bağlamadan önce kart revizyonunu doğrula",
}


class Pocket:
    def __init__(self) -> None:
        pygame.init()
        try:
            pygame.mixer.init()
        except pygame.error:
            pass
        info = pygame.display.Info()
        self.windowed = os.environ.get("OGUZDOWS_POCKET_WINDOWED") == "1"
        self.w = max(480, info.current_w or 800)
        self.h = max(320, info.current_h or 480)
        flags = pygame.SCALED
        if not self.windowed:
            flags |= pygame.FULLSCREEN
        self.screen = pygame.display.set_mode((self.w, self.h), flags)
        pygame.display.set_caption("OğuzDows Cep")
        self.clock = pygame.time.Clock()
        self._fonts: dict[tuple[int, bool], pygame.font.Font] = {}
        self.header_h = 70
        self.footer_h = 46
        self.page = "splash"
        self.page_started = time.monotonic()
        self.message = ""
        self._last_message = ""
        self.message_at = 0.0
        self.running = True
        self.buttons: list[tuple[pygame.Rect, tuple]] = []
        self.selected = 0
        self.generation = 0

        self.note = core.load_note()
        self.note_dirty = False
        self.note_saved_at = 0.0

        self.weather: dict | None = core.load_weather_cache()
        self.weather_busy = False
        self.weather_error = ""
        self.weather_stale = bool(self.weather)
        self.city_index = 0

        self.news = core.load_news_cache()
        self.news_busy = False
        self.news_error = ""

        self.calc_input = ""
        self.calc_result = ""
        self.timer_start: float | None = None
        self.timer_seconds = 25 * 60

        self.calendar_day = date.today()
        self.calendar_mode = False
        self.calendar_entry = ""

        self.files_path = Path.home()
        self.file_preview: str | None = None
        self.audio_message = ""
        self.net_info = "Ağ bilgisi için yenilemeye bas."
        self.game: dict = {}
        self.status = core.system_status()
        self.status_at = time.monotonic()

    # ------------------------------------------------------------------ text
    def font(self, size: int, bold: bool = False) -> pygame.font.Font:
        size = max(10, int(size))
        key = (size, bold)
        if key not in self._fonts:
            self._fonts[key] = pygame.font.SysFont("DejaVu Sans", size, bold=bold)
        return self._fonts[key]

    def small(self) -> pygame.font.Font:
        return self.font(max(12, self.h // 38))

    def tiny(self) -> pygame.font.Font:
        return self.font(max(10, self.h // 46))

    def base(self) -> pygame.font.Font:
        return self.font(max(14, self.h // 30))

    def big(self) -> pygame.font.Font:
        return self.font(max(22, self.h // 16), bold=True)

    def huge(self) -> pygame.font.Font:
        return self.font(max(30, self.h // 9), bold=True)

    def text(self, value, x, y, font=None, color=INK) -> pygame.Rect:
        surface = (font or self.base()).render(str(value), True, color)
        rect = surface.get_rect(topleft=(int(x), int(y)))
        self.screen.blit(surface, rect)
        return rect

    def text_center(self, value, cx, y, font=None, color=INK) -> pygame.Rect:
        surface = (font or self.base()).render(str(value), True, color)
        rect = surface.get_rect(midtop=(int(cx), int(y)))
        self.screen.blit(surface, rect)
        return rect

    def text_right(self, value, right, y, font=None, color=INK) -> pygame.Rect:
        surface = (font or self.base()).render(str(value), True, color)
        rect = surface.get_rect(topright=(int(right), int(y)))
        self.screen.blit(surface, rect)
        return rect

    def fit(self, value, font, max_w) -> str:
        value = str(value)
        if font.size(value)[0] <= max_w:
            return value
        ellipsis = "…"
        while value and font.size(value + ellipsis)[0] > max_w:
            value = value[:-1]
        return value + ellipsis

    # --------------------------------------------------------------- widgets
    def corner_brackets(self, rect, color=AMBER, length=11, width=3) -> None:
        r = pygame.Rect(rect)
        for cx, cy, dx, dy in (
            (r.left, r.top, 1, 1),
            (r.right - 1, r.top, -1, 1),
            (r.left, r.bottom - 1, 1, -1),
            (r.right - 1, r.bottom - 1, -1, -1),
        ):
            pygame.draw.line(self.screen, color, (cx, cy), (cx + dx * length, cy), width)
            pygame.draw.line(self.screen, color, (cx, cy), (cx, cy + dy * length), width)

    def button(self, label, rect, action, color=CARD, fg=INK, font=None, selected=False, radius=10) -> pygame.Rect:
        r = pygame.Rect(rect)
        pygame.draw.rect(self.screen, color, r, border_radius=radius)
        pygame.draw.rect(self.screen, LINE, r, 1, border_radius=radius)
        if selected:
            self.corner_brackets(r)
        text_font = font or self.small()
        label = self.fit(label, text_font, r.width - 14)
        surface = text_font.render(label, True, fg)
        self.screen.blit(surface, surface.get_rect(center=r.center))
        self.buttons.append((r, action))
        return r

    def chip(self, x, y, label, ok=True, color=None) -> int:
        font = self.tiny()
        dot = 7
        text_w = font.size(label)[0]
        width = dot + 6 + text_w + 16
        rect = pygame.Rect(int(x), int(y), width, 20)
        pygame.draw.rect(self.screen, CARD, rect, border_radius=10)
        pygame.draw.rect(self.screen, LINE, rect, 1, border_radius=10)
        pygame.draw.circle(self.screen, color or (GREEN if ok else RED), (rect.left + 10, rect.centery), dot // 2 + 1)
        self.text(label, rect.left + 19, rect.centery - font.get_height() // 2 - 1, font, MUTED if ok else RED)
        return width

    def draw_icon(self, key, box, color=INK, accent=AMBER) -> None:
        x, y, w, h = box
        size = min(w, h)
        ox = x + (w - size) // 2
        oy = y + (h - size) // 2

        def pt(fx, fy):
            return int(ox + fx * size), int(oy + fy * size)

        def rct(fx, fy, fw, fh, c=color, width=0, br=0):
            pygame.draw.rect(
                self.screen,
                c,
                (int(ox + fx * size), int(oy + fy * size), max(1, int(fw * size)), max(1, int(fh * size))),
                width,
                border_radius=br,
            )

        if key == "weather":
            pygame.draw.circle(self.screen, accent, pt(0.36, 0.34), int(0.16 * size))
            pygame.draw.circle(self.screen, color, pt(0.38, 0.64), int(0.13 * size))
            pygame.draw.circle(self.screen, color, pt(0.54, 0.58), int(0.16 * size))
            pygame.draw.circle(self.screen, color, pt(0.70, 0.66), int(0.11 * size))
            rct(0.30, 0.64, 0.50, 0.13, color)
        elif key == "calendar":
            rct(0.14, 0.16, 0.72, 0.70, color, 2, 5)
            rct(0.14, 0.16, 0.72, 0.16, accent)
            for fx in (0.28, 0.50, 0.72):
                pygame.draw.circle(self.screen, color, pt(fx, 0.50), max(1, int(0.035 * size)))
                pygame.draw.circle(self.screen, color, pt(fx, 0.70), max(1, int(0.035 * size)))
        elif key == "notes":
            rct(0.22, 0.12, 0.56, 0.76, color, 2, 4)
            for fy in (0.30, 0.44, 0.58, 0.72):
                rct(0.32, fy, 0.36, 0.05, accent if fy == 0.30 else MUTED)
        elif key == "games":
            rct(0.40, 0.16, 0.20, 0.68, color, br=4)
            rct(0.16, 0.40, 0.68, 0.20, color, br=4)
            pygame.draw.circle(self.screen, accent, pt(0.50, 0.50), int(0.06 * size))
        elif key == "calculator":
            rct(0.22, 0.12, 0.56, 0.76, color, 2, 5)
            rct(0.30, 0.20, 0.40, 0.16, accent)
            for fy in (0.48, 0.66):
                for fx in (0.32, 0.50, 0.68):
                    pygame.draw.circle(self.screen, color, pt(fx, fy), max(1, int(0.035 * size)))
        elif key == "timer":
            pygame.draw.circle(self.screen, color, pt(0.50, 0.56), int(0.34 * size), 2)
            pygame.draw.line(self.screen, accent, pt(0.50, 0.56), pt(0.50, 0.34), 3)
            pygame.draw.line(self.screen, accent, pt(0.50, 0.56), pt(0.64, 0.62), 3)
            rct(0.42, 0.12, 0.16, 0.08, color)
        elif key == "files":
            rct(0.14, 0.26, 0.34, 0.16, color, br=3)
            rct(0.14, 0.34, 0.72, 0.48, color, br=4)
            rct(0.24, 0.46, 0.30, 0.06, accent)
        elif key == "music":
            pygame.draw.circle(self.screen, color, pt(0.38, 0.72), int(0.10 * size))
            pygame.draw.circle(self.screen, color, pt(0.68, 0.64), int(0.10 * size))
            pygame.draw.line(self.screen, accent, pt(0.46, 0.70), pt(0.46, 0.24), 3)
            pygame.draw.line(self.screen, accent, pt(0.76, 0.62), pt(0.76, 0.18), 3)
            pygame.draw.line(self.screen, accent, pt(0.46, 0.24), pt(0.76, 0.18), 3)
        elif key == "network":
            for radius, alpha in ((0.36, 1.0), (0.24, 0.85), (0.12, 0.7)):
                pygame.draw.arc(
                    self.screen,
                    accent if alpha == 1.0 else color,
                    pygame.Rect(int(ox + (0.5 - radius) * size), int(oy + (0.60 - radius) * size),
                                int(2 * radius * size), int(2 * radius * size)),
                    3.6, 5.8, 3,
                )
            pygame.draw.circle(self.screen, color, pt(0.50, 0.72), int(0.05 * size))
        elif key == "system":
            rct(0.28, 0.28, 0.44, 0.44, color, 2, 3)
            rct(0.40, 0.40, 0.20, 0.20, accent)
            for fx in (0.36, 0.50, 0.64):
                pygame.draw.line(self.screen, color, pt(fx, 0.20), pt(fx, 0.28), 2)
                pygame.draw.line(self.screen, color, pt(fx, 0.72), pt(fx, 0.80), 2)
            for fy in (0.36, 0.50, 0.64):
                pygame.draw.line(self.screen, color, pt(0.20, fy), pt(0.28, fy), 2)
                pygame.draw.line(self.screen, color, pt(0.72, fy), pt(0.80, fy), 2)
        elif key == "rss":
            rct(0.14, 0.22, 0.72, 0.56, color, 2, 3)
            rct(0.22, 0.32, 0.24, 0.16, accent)
            for fy in (0.34, 0.46, 0.58):
                rct(0.52, fy, 0.26, 0.05, MUTED)
            for fy in (0.58, 0.68):
                rct(0.22, fy, 0.22, 0.05, MUTED)
        elif key == "gpio":
            rct(0.22, 0.20, 0.56, 0.60, color, 2, 3)
            for fy in (0.32, 0.46, 0.60):
                pygame.draw.rect(self.screen, accent, (int(ox + 0.10 * size), int(oy + (fy - 0.03) * size),
                                                       int(0.12 * size), int(0.06 * size)))
                pygame.draw.rect(self.screen, accent, (int(ox + 0.78 * size), int(oy + (fy - 0.03) * size),
                                                       int(0.12 * size), int(0.06 * size)))
        else:
            pygame.draw.circle(self.screen, accent, pt(0.50, 0.50), int(0.30 * size), 3)

    # ----------------------------------------------------------------- chrome
    def chrome(self, title: str, hint: str = "") -> pygame.Rect:
        self.screen.fill(BG)
        pygame.draw.rect(self.screen, FRAME, (0, 0, self.w, self.h), 3)
        pygame.draw.rect(self.screen, PANEL, (3, 3, self.w - 6, self.header_h - 3))
        pygame.draw.line(self.screen, FRAME_HI, (3, self.header_h), (self.w - 3, self.header_h), 2)

        # Brand block (Cardputer ADV metal frame language).
        for row in range(3):
            for col in range(3):
                pygame.draw.rect(self.screen, AMBER, (12 + col * 8, 10 + row * 8, 6, 6))
        self.text("OĞUZDOWS", 40, 6, self.font(max(15, self.h // 30), bold=True))
        self.text("CEP · PI", 40, 30, self.tiny(), GREEN)

        now = datetime.now()
        self.text_center(now.strftime("%H:%M"), self.w // 2, 4, self.font(max(18, self.h // 24), bold=True))
        self.text_center(f"{now.day} {core.TURKISH_MONTHS[now.month - 1]} · {core.TURKISH_DAYS[now.weekday()]}",
                         self.w // 2, 30, self.tiny(), MUTED)

        x = self.w - 12
        battery = self.status.get("battery")
        if battery is not None:
            label = f"%{battery}"
            x -= self.chip(x - 0, 12, label, True, GREEN if battery > 20 else RED) + 4
        x -= self.chip(x, 12, "SD" if self.status.get("sd") else "SD?", bool(self.status.get("sd"))) + 4
        self.chip(x, 12, "NET" if self.status.get("net") else "NET?", bool(self.status.get("net")))

        self.text(self.fit(title, self.small(), self.w * 0.7), 14, 44, self.small(), AMBER)

        content = pygame.Rect(12, self.header_h + 8, self.w - 24, self.h - self.header_h - 8 - self.footer_h)
        return content

    def footer(self, hint: str = "", action: tuple | None = None) -> None:
        top = self.h - self.footer_h + 2
        pygame.draw.rect(self.screen, PANEL, (3, top, self.w - 6, self.footer_h - 5))
        pygame.draw.line(self.screen, FRAME_HI, (3, top), (self.w - 3, top), 2)
        if self.page != "home":
            self.button("‹ MENÜ", (12, top + 7, 96, 30), ("home",), PANEL, AMBER, self.small())
        self.text(self.fit(hint, self.small(), self.w - 260), 120, top + 12, self.small(), MUTED)
        if action:
            label, act = action
            width = min(200, max(120, self.small().size(label)[0] + 28))
            self.button(label, (self.w - width - 12, top + 7, width, 30), act, AMBER, BG, self.small())

    # ---------------------------------------------------------------- screens
    def splash(self) -> None:
        cell = max(7, min(self.w, self.h) // 45)
        pattern = [
            "1111011110111011111",
            "1000010000101010000",
            "1111011100101011100",
            "0001010000101010000",
            "1111011110111011111",
        ]
        x0 = (self.w - len(pattern[0]) * cell) // 2
        y0 = self.h // 2 - 100
        for y, row in enumerate(pattern):
            for x, bit in enumerate(row):
                if bit == "1":
                    pygame.draw.rect(self.screen, AMBER, (x0 + x * cell, y0 + y * cell, cell - 1, cell - 1))
        self.text_center("OĞUZDOWS", self.w // 2, y0 + 70, self.big(), INK)
        self.text_center("CEP · PI EDITION", self.w // 2, y0 + 108, self.small(), GREEN)
        self.text_center("kendi arayüzü · doğrudan açılış", self.w // 2, y0 + 136, self.tiny(), DIM)
        if time.monotonic() - self.page_started > 1.8:
            self.page = "home"

    def home(self) -> None:
        content = self.chrome("Ana Menü", "")
        cols = 4 if self.w >= 720 else 3
        gap = 10
        rows = (len(FEATURES) + cols - 1) // cols
        tile_w = (content.width - (cols - 1) * gap) // cols
        tile_h = (content.height - (rows - 1) * gap) // rows
        label_h = self.small().get_height() + 4
        for index, (key, label) in enumerate(FEATURES):
            row, col = divmod(index, cols)
            rect = pygame.Rect(
                content.left + col * (tile_w + gap),
                content.top + row * (tile_h + gap),
                tile_w,
                tile_h,
            )
            selected = index == self.selected
            pygame.draw.rect(self.screen, CARD_HI if selected else CARD, rect, border_radius=12)
            pygame.draw.rect(self.screen, LINE, rect, 1, border_radius=12)
            if selected:
                self.corner_brackets(rect)
            icon_area_h = max(12, tile_h - label_h - 10)
            icon_size = max(14, min(tile_w - 16, icon_area_h))
            icon_box = (rect.centerx - icon_size // 2,
                        rect.top + 5 + max(0, (icon_area_h - icon_size) // 2),
                        icon_size, icon_size)
            self.draw_icon(key, icon_box, AMBER if selected else INK, AMBER)
            self.text_center(label, rect.centerx, rect.bottom - label_h, self.small(), INK if selected else MUTED)
            self.buttons.append((rect, ("page", key)))
        self.footer(HINTS["home"])

    def page_view(self) -> None:
        title = TITLES.get(self.page, self.page.title())
        hint = HINTS.get(self.page, "")
        if self.page == "weather":
            self.view_weather(title, hint)
        elif self.page == "calendar":
            self.view_calendar(title, hint)
        elif self.page == "notes":
            self.view_notes(title, hint)
        elif self.page == "games":
            self.view_games(title, hint)
        elif self.page.startswith("game:"):
            self.view_game(title, hint)
        elif self.page == "calculator":
            self.view_calculator(title, hint)
        elif self.page == "timer":
            self.view_timer(title, hint)
        elif self.page == "files":
            self.view_files(title, hint)
        elif self.page == "music":
            self.view_music(title, hint)
        elif self.page == "network":
            self.view_network(title, hint)
        elif self.page == "system":
            self.view_system(title, hint)
        elif self.page == "rss":
            self.view_rss(title, hint)
        elif self.page == "gpio":
            self.view_gpio(title, hint)
        else:
            self.chrome(title, hint)
            self.footer(hint)

    # --------------------------------------------------------------- weather
    def view_weather(self, title, hint) -> None:
        content = self.chrome(title, hint)
        city = core.CITIES[self.city_index][0]
        self.text(f"{city} · Open-Meteo (anahtarsız)", content.left, content.top, self.small(), MUTED)
        current = (self.weather or {}).get("current") if self.weather else None
        if self.weather_busy:
            self.text_center("Güncel hava alınıyor…", content.centerx, content.top + 60, self.base(), AMBER)
        elif current:
            temp = current.get("temperature", "—")
            self.text(f"{temp}°", content.left, content.top + 28, self.huge(), AMBER)
            self.text(current.get("label", "—"), content.left, content.top + 96, self.base(), INK)
            details = (
                f"Hissedilen {current.get('apparent', '—')}°   "
                f"Nem %{current.get('humidity', '—')}   "
                f"Rüzgâr {current.get('wind', '—')} km/sa"
            )
            self.text(details, content.left, content.top + 128, self.small(), MUTED)
            fetched = self.weather.get("fetched_at", "") if self.weather else ""
            stamp = fetched[11:16] if len(fetched) >= 16 else "—"
            badge = "ÖNBELLEK" if self.weather_stale else "CANLI"
            self.text(f"Güncelleme {stamp} · {badge}", content.left, content.top + 156, self.tiny(),
                      RED if self.weather_stale else GREEN)
            daily = self.weather.get("daily", []) if self.weather else []
            if daily:
                top = content.top + 186
                gap = 10
                card_w = (content.width - gap * (len(daily[:3]) - 1)) // max(1, len(daily[:3]))
                card_h = max(74, content.height - 196)
                for index, day in enumerate(daily[:3]):
                    rect = pygame.Rect(content.left + index * (card_w + gap), top, card_w, card_h)
                    pygame.draw.rect(self.screen, CARD, rect, border_radius=10)
                    pygame.draw.rect(self.screen, LINE, rect, 1, border_radius=10)
                    try:
                        day_date = datetime.strptime(day["date"], "%Y-%m-%d")
                        label = f"{day_date.day} {core.TURKISH_MONTHS[day_date.month - 1][:3]}"
                    except (ValueError, KeyError):
                        label = day.get("date", "")
                    self.text_center(label, rect.centerx, rect.top + 8, self.small(), AMBER)
                    self.text_center(day.get("label", "—"), rect.centerx, rect.top + 30, self.tiny(), INK)
                    self.text_center(f"{day.get('tmax', '—')}° / {day.get('tmin', '—')}°",
                                     rect.centerx, rect.top + 50, self.small(), MUTED)
                    if day.get("precip") is not None:
                        self.text_center(f"Yağış %{day.get('precip')}", rect.centerx, rect.top + 70, self.tiny(), BLUE)
        else:
            self.text_center("Henüz veri alınmadı.", content.centerx, content.top + 60, self.base(), MUTED)
            self.text_center("Bağlantı gerekebilir; R ile yenile.", content.centerx, content.top + 90, self.small(), DIM)
        if self.weather_error:
            self.text(self.fit("Bağlantı: " + self.weather_error, self.tiny(), content.width),
                      content.left, content.bottom - 18, self.tiny(), RED)
        self.footer(hint, ("YENİLE", ("weather-refresh",)))

    # -------------------------------------------------------------- calendar
    def view_calendar(self, title, hint) -> None:
        content = self.chrome(title, hint)
        side_by_side = content.width >= 640
        cal_rect = pygame.Rect(content.left, content.top, int(content.width * 0.60) if side_by_side else content.width,
                               content.height if side_by_side else int(content.height * 0.66))
        events_rect = pygame.Rect(
            cal_rect.right + 10 if side_by_side else content.left,
            content.top if side_by_side else cal_rect.bottom + 8,
            content.width - cal_rect.width - 10 if side_by_side else content.width,
            content.height if side_by_side else content.bottom - cal_rect.bottom - 8,
        )
        self.draw_month(cal_rect, {item["date"] for item in core.list_events()})
        self.draw_events(events_rect, core.events_for_day(self.calendar_day.isoformat()))
        if self.calendar_mode:
            self.draw_calendar_editor(content)
        self.footer(hint, ("+ EKLE", ("calendar-add",)))

    def draw_month(self, rect: pygame.Rect, event_days: set[str]) -> None:
        year, month = self.calendar_day.year, self.calendar_day.month
        head_h = 38
        self.button("‹", (rect.left, rect.top, 38, head_h - 6), ("calendar-month", -1), PANEL, AMBER, self.base())
        self.button("›", (rect.right - 38, rect.top, 38, head_h - 6), ("calendar-month", 1), PANEL, AMBER, self.base())
        self.text_center(core.month_label(year, month), rect.centerx, rect.top + 6, self.font(max(16, self.h // 26), bold=True), AMBER)
        self.button("BUGÜN", (rect.centerx - 34, rect.top + head_h + 2, 68, 22), ("calendar-today",), PANEL, GREEN, self.tiny())

        grid_top = rect.top + head_h + 30
        cell_w = rect.width // 7
        weekday_font = self.tiny()
        for index, label in enumerate(core.TURKISH_WEEKDAYS):
            self.text_center(label, rect.left + index * cell_w + cell_w // 2, grid_top, weekday_font,
                             RED if index >= 5 else MUTED)
        weeks = core.month_matrix(year, month)
        grid_top += 22
        available = rect.bottom - grid_top
        cell_h = max(30, min(58, available // max(1, len(weeks))))
        today = date.today()
        for row, week in enumerate(weeks):
            for col, day in enumerate(week):
                cell = pygame.Rect(rect.left + col * cell_w + 2, grid_top + row * cell_h + 2, cell_w - 4, cell_h - 4)
                in_month = day.month == month
                selected = day == self.calendar_day
                if selected:
                    pygame.draw.rect(self.screen, AMBER, cell, border_radius=8)
                    number_color = BG
                elif day == today:
                    pygame.draw.rect(self.screen, CARD_HI, cell, border_radius=8)
                    pygame.draw.rect(self.screen, AMBER, cell, 1, border_radius=8)
                    number_color = INK
                else:
                    number_color = INK if in_month else DIM
                self.text_center(day.day, cell.centerx, cell.centery - self.base().get_height() // 2, self.base(), number_color)
                if day.isoformat() in event_days:
                    pygame.draw.circle(self.screen, GREEN if not selected else BG, (cell.centerx, cell.bottom - 6), 3)
                self.buttons.append((cell, ("calendar-day", day.isoformat())))

    def draw_events(self, rect: pygame.Rect, events: list[dict[str, str]]) -> None:
        pygame.draw.rect(self.screen, CARD, rect, border_radius=10)
        pygame.draw.rect(self.screen, LINE, rect, 1, border_radius=10)
        self.text(self.fit(core.day_label(self.calendar_day), self.small(), rect.width - 20),
                  rect.left + 10, rect.top + 8, self.small(), AMBER)
        line_h = max(24, self.small().get_height() + 8)
        y = rect.top + 34
        if not events:
            self.text("Etkinlik yok.", rect.left + 10, y, self.small(), MUTED)
            self.text("+ ile ekle.", rect.left + 10, y + line_h, self.tiny(), DIM)
        limit = max(1, (rect.bottom - y - 40) // line_h)
        for event in events[:limit]:
            row = pygame.Rect(rect.left + 6, y, rect.width - 12, line_h - 4)
            pygame.draw.rect(self.screen, PANEL, row, border_radius=6)
            self.text(self.fit("• " + event["title"], self.small(), row.width - 40), row.left + 8,
                      row.top + (row.height - self.small().get_height()) // 2, self.small(), INK)
            self.button("×", (row.right - 26, row.top + 1, 24, row.height - 2),
                        ("calendar-delete", event["date"], event["title"]), PANEL, RED, self.small())
            y += line_h
        if len(events) > limit:
            self.text(f"+{len(events) - limit} etkinlik daha", rect.left + 10, rect.bottom - 34, self.tiny(), DIM)

    def draw_calendar_editor(self, content: pygame.Rect) -> None:
        width = min(520, content.width - 20)
        box = pygame.Rect(content.centerx - width // 2, content.centery - 62, width, 124)
        pygame.draw.rect(self.screen, PANEL, box, border_radius=12)
        pygame.draw.rect(self.screen, AMBER, box, 2, border_radius=12)
        self.text("Yeni etkinlik", box.left + 14, box.top + 10, self.small(), AMBER)
        self.text("YYYY-AA-GG Başlık · Enter: kaydet · Esc: iptal", box.left + 14, box.top + 34, self.tiny(), MUTED)
        field = pygame.Rect(box.left + 14, box.top + 60, box.width - 28, 38)
        pygame.draw.rect(self.screen, BG, field, border_radius=8)
        pygame.draw.rect(self.screen, LINE, field, 1, border_radius=8)
        self.text(self.fit(self.calendar_entry, self.base(), field.width - 16), field.left + 8,
                  field.top + (field.height - self.base().get_height()) // 2, self.base(), INK)
        if int(time.monotonic() * 2) % 2 == 0:
            caret_x = field.left + 8 + min(field.width - 18, self.base().size(self.calendar_entry)[0])
            pygame.draw.line(self.screen, AMBER, (caret_x, field.top + 8), (caret_x, field.bottom - 8), 2)

    def open_calendar_editor(self) -> None:
        self.calendar_mode = True
        self.calendar_entry = self.calendar_day.isoformat() + " "

    def commit_calendar_entry(self) -> None:
        try:
            day, title = self.calendar_entry.split(maxsplit=1)
            core.add_event(day, title)
            self.calendar_day = date.fromisoformat(day)
            self.calendar_mode = False
            self.message = "Etkinlik kaydedildi."
        except (ValueError, IndexError) as exc:
            self.message = str(exc) or "YYYY-AA-GG Başlık biçiminde yaz."

    def shift_month(self, delta: int) -> None:
        year, month = core.add_months(self.calendar_day.year, self.calendar_day.month, delta)
        day = min(self.calendar_day.day, core.days_in_month(year, month))
        self.calendar_day = date(year, month, day)

    # ----------------------------------------------------------------- notes
    def view_notes(self, title, hint) -> None:
        content = self.chrome(title, hint)
        pygame.draw.rect(self.screen, CARD, content, border_radius=10)
        pygame.draw.rect(self.screen, LINE, content, 1, border_radius=10)
        lines = self.note.splitlines()[-14:] if self.note else []
        y = content.top + 8
        line_h = self.small().get_height() + 6
        for line in lines:
            self.text(self.fit(line, self.small(), content.width - 20), content.left + 10, y, self.small(), INK)
            y += line_h
        if not lines:
            self.text("Yazmaya başla…", content.left + 10, content.top + 10, self.small(), MUTED)
        if int(time.monotonic() * 2) % 2 == 0:
            caret_x = content.left + 10 + min(content.width - 20, self.small().size(lines[-1] if lines else "")[0])
            pygame.draw.line(self.screen, AMBER, (caret_x, y + 2), (caret_x, y + line_h - 2), 2)
        state = "kaydedildi" if not self.note_dirty else "yazılıyor…"
        self.text(state, content.left + 10, content.bottom - 20, self.tiny(), GREEN if not self.note_dirty else AMBER)
        self.footer(hint)

    def flush_note(self) -> None:
        if self.note_dirty:
            core.save_note(self.note)
            self.note_dirty = False
            self.note_saved_at = time.monotonic()

    # ---------------------------------------------------------------- games
    def view_games(self, title, hint) -> None:
        content = self.chrome(title, hint)
        self.text("Hafif mini oyunlar", content.left, content.top, self.big(), AMBER)
        labels = ("Yılan", "Pong", "Hafıza", "2048")
        gap = 10
        cols = 2
        tile_w = (content.width - gap) // cols
        tile_h = max(54, min(84, (content.height - 60 - gap) // 2))
        for index, label in enumerate(labels):
            row, col = divmod(index, cols)
            rect = pygame.Rect(content.left + col * (tile_w + gap), content.top + 50 + row * (tile_h + gap), tile_w, tile_h)
            self.button(label, rect, ("game", label), CARD, INK, self.font(max(16, self.h // 26), bold=True))
        self.footer(hint)

    def begin_game(self, label: str) -> None:
        import random

        self.page = "game:" + label
        if label == "Yılan":
            self.game = {"snake": [(5, 5), (4, 5), (3, 5)], "direction": (1, 0),
                         "food": (10, 7), "last": time.monotonic(), "score": 0}
        elif label == "Pong":
            self.game = {"ball": [self.w / 2, self.h / 2], "vel": [4.0, 3.0], "paddle": self.h / 2, "score": 0}
        elif label == "Hafıza":
            cards = [1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8]
            random.shuffle(cards)
            self.game = {"cards": cards, "open": [], "matched": set(), "lock": 0}
        else:
            grid = [[0] * 4 for _ in range(4)]
            grid[1][1] = 2
            grid[2][2] = 2
            self.game = {"grid": grid, "score": 0}

    def view_game(self, title, hint) -> None:
        content = self.chrome(title, hint)
        label = self.page.split(":", 1)[1]
        if not self.game:
            self.begin_game(label)
        if label == "Yılan":
            self.draw_snake(content)
        elif label == "Pong":
            self.draw_pong(content)
        elif label == "Hafıza":
            self.draw_memory(content)
        else:
            self.draw_2048(content)
        self.footer(hint)

    def draw_snake(self, content: pygame.Rect) -> None:
        import random

        game = self.game
        cell = max(12, min(28, min((content.width - 10) // 20, (content.height - 40) // 12)))
        ox = content.left + (content.width - 20 * cell) // 2
        oy = content.top + 6
        if time.monotonic() - game["last"] > 0.16:
            dx, dy = game["direction"]
            head = game["snake"][0]
            new = (head[0] + dx, head[1] + dy)
            if new in game["snake"] or not (0 <= new[0] < 20 and 0 <= new[1] < 12):
                game["snake"] = [(5, 5), (4, 5), (3, 5)]
                game["direction"] = (1, 0)
                game["score"] = 0
            else:
                game["snake"].insert(0, new)
                if new == game["food"]:
                    game["score"] += 1
                    game["food"] = (random.randrange(20), random.randrange(12))
                else:
                    game["snake"].pop()
            game["last"] = time.monotonic()
        pygame.draw.rect(self.screen, PANEL, (ox - 2, oy - 2, 20 * cell + 4, 12 * cell + 4), border_radius=8)
        for sx, sy in game["snake"]:
            pygame.draw.rect(self.screen, GREEN, (ox + sx * cell, oy + sy * cell, cell - 2, cell - 2))
        fx, fy = game["food"]
        pygame.draw.rect(self.screen, AMBER, (ox + fx * cell, oy + fy * cell, cell - 2, cell - 2))
        self.text(f"Puan {game['score']} · yön tuşları", content.left, content.bottom - 22, self.small(), MUTED)

    def draw_pong(self, content: pygame.Rect) -> None:
        game = self.game
        left = content.left + 6
        right = content.right - 6
        top = content.top + 6
        bottom = content.bottom - 30
        bx, by = game["ball"]
        bx += game["vel"][0]
        by += game["vel"][1]
        if by < top or by > bottom:
            game["vel"][1] *= -1
        if bx < left + 45 and abs(by - game["paddle"]) < 70:
            game["vel"][0] = abs(game["vel"][0])
            game["score"] += 1
        if bx > right - 45:
            game["vel"][0] = -abs(game["vel"][0])
        if bx < left or bx > right:
            game["ball"] = [self.w / 2, self.h / 2]
            game["score"] = 0
            bx, by = game["ball"]
        game["ball"] = [bx, by]
        pygame.draw.line(self.screen, MUTED, (content.centerx, top), (content.centerx, bottom), 2)
        pygame.draw.rect(self.screen, GREEN, (left, int(game["paddle"]) - 35, 12, 70), border_radius=5)
        pygame.draw.rect(self.screen, AMBER, (right - 12, int(by) - 35, 12, 70), border_radius=5)
        pygame.draw.circle(self.screen, INK, (int(bx), int(by)), 9)
        self.text(f"Puan {game['score']} · ↑ ↓ ile raketi oynat", content.left, content.bottom - 22, self.small(), MUTED)

    def draw_memory(self, content: pygame.Rect) -> None:
        game = self.game
        size = min(72, (content.height - 40) // 4, (content.width - 40) // 4)
        gap = 8
        ox = content.left + (content.width - (4 * size + 3 * gap)) // 2
        oy = content.top + 6
        for index, value in enumerate(game["cards"]):
            row, col = divmod(index, 4)
            rect = pygame.Rect(ox + col * (size + gap), oy + row * (size + gap), size, size)
            visible = index in game["open"] or index in game["matched"]
            self.button(str(value) if visible else "?",
                        rect, ("memory", index), GREEN if index in game["matched"] else CARD,
                        INK, self.font(max(16, size // 3), bold=True))
        if len(game["open"]) == 2 and time.monotonic() - game.get("opened_at", 0) > 0.75:
            if game["cards"][game["open"][0]] == game["cards"][game["open"][1]]:
                game["matched"].update(game["open"])
            game["open"] = []
        self.text(f"Eşleşen {len(game['matched']) // 2}/8", content.left, content.bottom - 22, self.small(), MUTED)

    def draw_2048(self, content: pygame.Rect) -> None:
        grid = self.game["grid"]
        cell = min(85, (content.height - 40) // 4, (content.width - 40) // 4)
        gap = 7
        ox = content.left + (content.width - (4 * cell + 3 * gap)) // 2
        oy = content.top + 6
        font = self.font(max(16, cell // 3), bold=True)
        for r in range(4):
            for c in range(4):
                rect = pygame.Rect(ox + c * (cell + gap), oy + r * (cell + gap), cell, cell)
                value = grid[r][c]
                color = (70, 90, 78) if value == 0 else (
                    int(min(240, 90 + value * 5)), min(205, 110 + value * 3), 92)
                pygame.draw.rect(self.screen, color, rect, border_radius=9)
                if value:
                    surface = font.render(str(value), True, INK)
                    self.screen.blit(surface, surface.get_rect(center=rect.center))
        self.text(f"Puan {self.game['score']} · ok tuşları", content.left, content.bottom - 22, self.small(), MUTED)

    def move_2048(self, key) -> None:
        import random

        grid = self.game["grid"]
        if key not in (pygame.K_LEFT, pygame.K_RIGHT, pygame.K_UP, pygame.K_DOWN):
            return
        old = [row[:] for row in grid]
        if key in (pygame.K_UP, pygame.K_DOWN):
            grid = [list(row) for row in zip(*grid)]
        if key in (pygame.K_RIGHT, pygame.K_DOWN):
            grid = [list(reversed(row)) for row in grid]
        moved = [core.merge_2048_line(row) for row in grid]
        if key in (pygame.K_RIGHT, pygame.K_DOWN):
            moved = [list(reversed(row)) for row in moved]
        if key in (pygame.K_UP, pygame.K_DOWN):
            moved = [list(row) for row in zip(*moved)]
        if moved != old:
            self.game["grid"] = moved
            empty = [(r, c) for r in range(4) for c in range(4) if moved[r][c] == 0]
            if empty:
                r, c = random.choice(empty)
                moved[r][c] = 2 if random.random() < 0.9 else 4

    # ------------------------------------------------------------ calculator
    def view_calculator(self, title, hint) -> None:
        content = self.chrome(title, hint)
        pygame.draw.rect(self.screen, CARD, content, border_radius=10)
        pygame.draw.rect(self.screen, LINE, content, 1, border_radius=10)
        self.text("İfade", content.left + 14, content.top + 12, self.small(), MUTED)
        self.text(self.fit(self.calc_input or "0", self.big(), content.width - 28),
                  content.left + 14, content.top + 34, self.big(), INK)
        self.text("Sonuç", content.left + 14, content.top + 86, self.small(), MUTED)
        self.text(self.fit(self.calc_result or "—", self.big(), content.width - 28),
                  content.left + 14, content.top + 108, self.big(), GREEN)
        self.footer(hint)

    # ----------------------------------------------------------------- timer
    def view_timer(self, title, hint) -> None:
        content = self.chrome(title, hint)
        if self.timer_start:
            left = max(0, self.timer_seconds - int(time.monotonic() - self.timer_start))
        else:
            left = self.timer_seconds
        self.text_center(f"{left // 60:02d}:{left % 60:02d}", content.centerx, content.top + 30, self.huge(), AMBER)
        state = "çalışıyor" if self.timer_start else "duraklatıldı"
        self.text_center(state, content.centerx, content.top + 110, self.base(), GREEN if self.timer_start else MUTED)
        self.footer(hint)

    # ----------------------------------------------------------------- files
    def view_files(self, title, hint) -> None:
        content = self.chrome(title, hint)
        self.text(self.fit("Kullanıcı klasörü · " + str(self.files_path), self.small(), content.width),
                  content.left, content.top, self.small(), MUTED)
        if self.file_preview is not None:
            y = content.top + 26
            for line in self.file_preview.splitlines()[:12]:
                self.text(self.fit(line, self.tiny(), content.width), content.left, y, self.tiny(), INK)
                y += self.tiny().get_height() + 3
            self.text("Metin önizlemesi · Backspace ile listeye dön", content.left, content.bottom - 20, self.tiny(), MUTED)
        else:
            try:
                limit = max(1, min(9, (content.height - 40) // 34))
                entries = sorted(self.files_path.iterdir(), key=lambda p: (not p.is_dir(), p.name.lower()))[:limit]
                for index, entry in enumerate(entries):
                    rect = pygame.Rect(content.left, content.top + 26 + index * 34, content.width, 30)
                    label = ("▸ " if entry.is_dir() else "· ") + entry.name
                    self.button(label, rect, ("browse", entry), CARD, INK, self.small())
            except OSError as exc:
                self.text(str(exc), content.left, content.top + 30, self.small(), RED)
            self.text("Klasöre dokunarak gir · Backspace ile üst klasöre çık",
                      content.left, content.bottom - 20, self.tiny(), MUTED)
        self.footer(hint)

    # ----------------------------------------------------------------- music
    def view_music(self, title, hint) -> None:
        content = self.chrome(title, hint)
        tracks: list[Path] = []
        for root in (Path.home() / "Müzik", Path.home() / "Music"):
            if root.exists():
                tracks.extend(root.glob("*.mp3"))
                tracks.extend(root.glob("*.ogg"))
                tracks.extend(root.glob("*.wav"))
        self.text("Müzik klasöründeki parçayı seçerek çal.", content.left, content.top, self.small(), MUTED)
        limit = max(1, min(8, (content.height - 60) // 38))
        for index, track in enumerate(tracks[:limit]):
            rect = pygame.Rect(content.left, content.top + 26 + index * 38, content.width, 34)
            self.button("▶ " + track.name, rect, ("play", track), CARD, INK, self.small())
        if not tracks:
            self.text("Henüz parça yok. Müzik / Music klasörüne MP3, OGG veya WAV ekle.",
                      content.left, content.top + 40, self.small(), MUTED)
        if self.audio_message:
            self.text(self.fit(self.audio_message, self.tiny(), content.width),
                      content.left, content.bottom - 20, self.tiny(), AMBER)
        self.footer(hint)

    def play_track(self, path: Path) -> None:
        try:
            pygame.mixer.music.load(str(path))
            pygame.mixer.music.play()
            self.audio_message = "Çalıyor: " + path.name
        except (pygame.error, OSError) as exc:
            self.audio_message = "Ses açılamadı: " + str(exc)[:70]

    # --------------------------------------------------------------- network
    def view_network(self, title, hint) -> None:
        content = self.chrome(title, hint)
        self.text("Ağ bağlantı durumu", content.left, content.top, self.big(), AMBER)
        y = content.top + 44
        for line in self.net_info.splitlines():
            self.text(self.fit(line, self.small(), content.width), content.left, y, self.small(), INK)
            y += self.small().get_height() + 6
        self.footer(hint, ("YENİLE", ("network-refresh",)))

    def refresh_network(self) -> None:
        try:
            status = subprocess.run(
                ["nmcli", "-t", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device", "status"],
                capture_output=True, text=True, timeout=3, check=False)
            address = subprocess.run(["hostname", "-I"], capture_output=True, text=True, timeout=2, check=False)
            rows = [line.replace(":", " · ", 2) for line in status.stdout.splitlines() if line.strip()]
            self.net_info = "\n".join(rows[:4]) + "\nIP: " + (address.stdout.strip() or "yok")
        except (OSError, subprocess.TimeoutExpired) as exc:
            self.net_info = "Ağ aracı çalışmıyor: " + str(exc)[:70]

    # ---------------------------------------------------------------- system
    def view_system(self, title, hint) -> None:
        content = self.chrome(title, hint)
        usage = shutil.disk_usage(Path.home())
        status = self.status
        ram = "RAM bilgisi yok"
        if status.get("ram_total"):
            ram = f"RAM: {status.get('ram_free')} MiB boş / {status.get('ram_total')} MiB"
        lines = [
            f"Kart: {status.get('machine')} · {status.get('host')}",
            f"Python: {platform.python_version()}",
            f"Sürüm: OğuzDows Cep {core.VERSION}",
            ram,
            f"SD: {usage.free // (1024 ** 2)} MiB boş / {usage.total // (1024 ** 2)} MiB",
            f"Wi-Fi: {'bağlı' if status.get('net') else 'yok'} · Saat: {status.get('time')}",
        ]
        y = content.top
        for line in lines:
            self.text(self.fit(line, self.small(), content.width), content.left, y, self.small(), INK)
            y += self.small().get_height() + 8
        self.footer(hint)

    # ------------------------------------------------------------------- rss
    def view_rss(self, title, hint) -> None:
        content = self.chrome(title, hint)
        self.text("BBC Türkçe RSS · son başarılı başlıklar yerel önbellekte", content.left, content.top, self.small(), MUTED)
        y = content.top + 24
        for index, item in enumerate(self.news[:8]):
            self.text(self.fit(f"{index + 1}. {item['title']}", self.small(), content.width),
                      content.left, y, self.small(), INK)
            y += self.small().get_height() + 6
        if self.news_error:
            self.text(self.fit(self.news_error, self.tiny(), content.width),
                      content.left, content.bottom - 40, self.tiny(), RED)
        if not self.news:
            self.text("Henüz haber önbelleği yok; R ile yenile.", content.left, content.top + 40, self.small(), MUTED)
        self.footer(hint, ("YENİLE", ("rss-refresh",)))

    def start_rss(self) -> None:
        if self.news_busy:
            return
        self.news_busy = True

        def worker():
            try:
                items = core.fetch_rss()
                core.save_news_cache(items)
                self.news, self.news_error = items, ""
            except Exception as exc:  # noqa: BLE001 - surfaced to the user
                self.news_error = "Haber yenilenemedi: " + str(exc)[:80]
            finally:
                self.news_busy = False

        threading.Thread(target=worker, daemon=True).start()

    # ------------------------------------------------------------------ gpio
    def view_gpio(self, title, hint) -> None:
        content = self.chrome(title, hint)
        self.text("Raspberry Pi 40-pin başlık rehberi", content.left, content.top, self.big(), AMBER)
        lines = [
            "3V3: 1/17 · 5V: 2/4 · GND: 6/9/14/20/25/30/34/39",
            "I²C: GPIO2/3 · SPI0: GPIO10–11 · UART: GPIO14–15",
            "Pinleri bağlamadan önce kart revizyonunu ve ekran kılavuzunu doğrula.",
        ]
        y = content.top + 44
        for index, line in enumerate(lines):
            self.text(self.fit(line, self.small(), content.width), content.left, y,
                      self.small(), AMBER if index == 2 else INK)
            y += self.small().get_height() + 10
        self.footer(hint)

    # ---------------------------------------------------------------- actions
    def start_weather(self) -> None:
        if self.weather_busy:
            return
        self.weather_busy = True
        name, latitude, longitude = core.CITIES[self.city_index]

        def worker():
            try:
                data = core.fetch_weather(latitude, longitude)
                data["city"] = name
                core.save_weather_cache(data)
                self.weather, self.weather_error, self.weather_stale = data, "", False
            except Exception as exc:  # noqa: BLE001 - surfaced to the user
                cached = core.load_weather_cache()
                if cached:
                    self.weather = cached
                    self.weather_stale = True
                self.weather_error = str(exc)[:120]
            finally:
                self.weather_busy = False

        threading.Thread(target=worker, daemon=True).start()

    def cycle_city(self) -> None:
        self.city_index = (self.city_index + 1) % len(core.CITIES)
        self.weather = None
        self.weather_stale = False
        self.weather_error = ""
        self.start_weather()

    def refresh_status(self) -> None:
        if time.monotonic() - self.status_at > 3:
            self.status = core.system_status()
            self.status_at = time.monotonic()

    # ------------------------------------------------------------------ draw
    def draw(self) -> None:
        self.buttons = []
        self.refresh_status()
        if self.page == "splash":
            self.screen.fill(BG)
            self.splash()
        elif self.page == "home":
            self.home()
        else:
            self.page_view()
        self.toast()
        pygame.display.flip()

    def toast(self) -> None:
        if self.message != self._last_message:
            self._last_message = self.message
            self.message_at = time.monotonic()
        if not self.message or time.monotonic() - self.message_at > 4:
            return
        font = self.small()
        text = self.fit(self.message, font, self.w - 80)
        surface = font.render(text, True, BG)
        width = min(self.w - 40, surface.get_width() + 32)
        rect = pygame.Rect(self.w // 2 - width // 2, self.h - self.footer_h - 48, width, 34)
        pygame.draw.rect(self.screen, AMBER, rect, border_radius=10)
        self.screen.blit(surface, surface.get_rect(center=rect.center))

    # ---------------------------------------------------------------- events
    def handle(self, event) -> None:
        if event.type == pygame.QUIT:
            self.flush_note()
            self.running = False
        elif event.type == pygame.MOUSEMOTION and self.page == "home":
            for index, (rect, action) in enumerate(self.buttons):
                if action[0] == "page" and rect.collidepoint(event.pos):
                    self.selected = index
                    break
        elif event.type == pygame.MOUSEBUTTONDOWN:
            for rect, action in reversed(self.buttons):
                if rect.collidepoint(event.pos):
                    self.dispatch(action)
                    break
        elif event.type == pygame.KEYDOWN:
            self.on_key(event)

    def dispatch(self, action: tuple) -> None:
        kind = action[0]
        if kind == "home":
            self.flush_note()
            self.calendar_mode = False
            self.page = "home"
        elif kind == "page":
            self.page = action[1]
        elif kind == "weather-refresh":
            self.start_weather()
        elif kind == "game":
            self.begin_game(action[1])
        elif kind == "memory":
            opened = self.game.setdefault("open", [])
            if action[1] not in opened and action[1] not in self.game.setdefault("matched", set()) and len(opened) < 2:
                if not opened:
                    self.game["opened_at"] = time.monotonic()
                opened.append(action[1])
        elif kind == "browse":
            self.browse(Path(action[1]))
        elif kind == "play":
            self.play_track(Path(action[1]))
        elif kind == "network-refresh":
            self.refresh_network()
        elif kind == "rss-refresh":
            self.start_rss()
        elif kind == "calendar-day":
            self.calendar_day = date.fromisoformat(action[1])
        elif kind == "calendar-month":
            self.shift_month(action[1])
        elif kind == "calendar-today":
            self.calendar_day = date.today()
        elif kind == "calendar-add":
            self.open_calendar_editor()
        elif kind == "calendar-delete":
            if core.remove_event(action[1], action[2]):
                self.message = "Etkinlik silindi."

    def browse(self, entry: Path) -> None:
        if entry.is_dir():
            self.files_path = entry
            self.file_preview = None
        elif entry.suffix.lower() in (".txt", ".md", ".log"):
            try:
                self.file_preview = entry.read_text(encoding="utf-8", errors="replace")[:12000]
            except OSError as exc:
                self.message = str(exc)
        else:
            self.message = f"Bu dosya türünün önizlemesi yok: {entry.name}"

    def on_key(self, event) -> None:
        if event.key == pygame.K_F12:
            self.screenshot()
            return
        if self.page == "home":
            self.on_key_home(event)
        elif self.page == "calendar":
            self.on_key_calendar(event)
        elif self.page == "weather":
            if event.key == pygame.K_ESCAPE:
                self.page = "home"
            elif event.key == pygame.K_r:
                self.start_weather()
            elif event.key == pygame.K_c:
                self.cycle_city()
        elif self.page == "notes":
            self.on_key_notes(event)
        elif self.page == "calculator":
            self.on_key_calculator(event)
        elif self.page == "timer":
            if event.key == pygame.K_ESCAPE:
                self.page = "home"
            elif event.key == pygame.K_SPACE:
                self.timer_start = None if self.timer_start else time.monotonic()
            elif event.key == pygame.K_r:
                self.timer_start, self.timer_seconds = None, 25 * 60
        elif self.page.startswith("game:"):
            self.on_key_game(event)
        elif self.page == "files":
            if event.key == pygame.K_ESCAPE:
                self.page = "home"
            elif event.key == pygame.K_BACKSPACE:
                if self.file_preview is not None:
                    self.file_preview = None
                else:
                    self.files_path = self.files_path.parent if self.files_path != Path.home() else Path.home()
        elif self.page == "rss":
            if event.key == pygame.K_ESCAPE:
                self.page = "home"
            elif event.key == pygame.K_r:
                self.start_rss()
        elif event.key == pygame.K_ESCAPE:
            self.page = "home"

    def on_key_home(self, event) -> None:
        cols = 4 if self.w >= 720 else 3
        if event.key == pygame.K_F11:
            pygame.display.toggle_fullscreen()
        elif event.key in (pygame.K_LEFT, pygame.K_a):
            self.selected = max(0, self.selected - 1)
        elif event.key in (pygame.K_RIGHT, pygame.K_d):
            self.selected = min(len(FEATURES) - 1, self.selected + 1)
        elif event.key in (pygame.K_UP, pygame.K_w):
            self.selected = max(0, self.selected - cols)
        elif event.key in (pygame.K_DOWN, pygame.K_s):
            self.selected = min(len(FEATURES) - 1, self.selected + cols)
        elif event.key in (pygame.K_RETURN, pygame.K_KP_ENTER, pygame.K_SPACE):
            self.page = FEATURES[self.selected][0]

    def on_key_calendar(self, event) -> None:
        if self.calendar_mode:
            if event.key == pygame.K_ESCAPE:
                self.calendar_mode = False
            elif event.key == pygame.K_RETURN:
                self.commit_calendar_entry()
            elif event.key == pygame.K_BACKSPACE:
                self.calendar_entry = self.calendar_entry[:-1]
            elif event.unicode and event.unicode.isprintable():
                self.calendar_entry += event.unicode
            return
        if event.key == pygame.K_ESCAPE:
            self.page = "home"
        elif event.key in (pygame.K_LEFT, pygame.K_a):
            self.calendar_day -= timedelta(days=1)
        elif event.key in (pygame.K_RIGHT, pygame.K_d):
            self.calendar_day += timedelta(days=1)
        elif event.key in (pygame.K_UP, pygame.K_w):
            self.calendar_day -= timedelta(days=7)
        elif event.key in (pygame.K_DOWN, pygame.K_s):
            self.calendar_day += timedelta(days=7)
        elif event.key in (pygame.K_PAGEUP, pygame.K_LEFTBRACKET):
            self.shift_month(-1)
        elif event.key in (pygame.K_PAGEDOWN, pygame.K_RIGHTBRACKET):
            self.shift_month(1)
        elif event.key == pygame.K_t:
            self.calendar_day = date.today()
        elif event.key in (pygame.K_PLUS, pygame.K_KP_PLUS, pygame.K_EQUALS):
            self.open_calendar_editor()
        elif event.key in (pygame.K_DELETE, pygame.K_BACKSPACE):
            if core.remove_event(self.calendar_day.isoformat()):
                self.message = "Etkinlik silindi."

    def on_key_notes(self, event) -> None:
        if event.key == pygame.K_ESCAPE:
            self.flush_note()
            self.page = "home"
        elif event.key == pygame.K_s and (event.mod & pygame.KMOD_CTRL):
            self.flush_note()
        elif event.key == pygame.K_RETURN:
            self.note += "\n"
            self.note_dirty = True
        elif event.key == pygame.K_BACKSPACE:
            self.note = self.note[:-1]
            self.note_dirty = True
        elif event.unicode and event.unicode.isprintable():
            self.note += event.unicode
            self.note_dirty = True
        if self.note_dirty and time.monotonic() - self.note_saved_at > 1.5:
            self.flush_note()

    def on_key_calculator(self, event) -> None:
        if event.key == pygame.K_ESCAPE:
            self.page = "home"
        elif event.key == pygame.K_RETURN:
            try:
                self.calc_result = str(core.safe_calculate(self.calc_input))
            except Exception as exc:  # noqa: BLE001 - shown to the user
                self.calc_result = str(exc)
        elif event.key == pygame.K_BACKSPACE:
            self.calc_input = self.calc_input[:-1]
        elif event.unicode and event.unicode in "0123456789+-*/(). %":
            self.calc_input += event.unicode

    def on_key_game(self, event) -> None:
        label = self.page.split(":", 1)[1]
        if event.key == pygame.K_ESCAPE:
            self.page = "home"
            return
        if label == "Yılan":
            directions = {
                pygame.K_LEFT: (-1, 0), pygame.K_RIGHT: (1, 0),
                pygame.K_UP: (0, -1), pygame.K_DOWN: (0, 1),
            }
            if event.key in directions:
                dx, dy = directions[event.key]
                current = self.game.get("direction", (1, 0))
                if (dx, dy) != (-current[0], -current[1]):
                    self.game["direction"] = (dx, dy)
        elif label == "Pong":
            if event.key == pygame.K_UP:
                self.game["paddle"] -= 28
            if event.key == pygame.K_DOWN:
                self.game["paddle"] += 28
            self.game["paddle"] = max(100, min(self.h - 70, self.game["paddle"]))
        elif label == "2048":
            self.move_2048(event.key)

    def screenshot(self) -> None:
        try:
            folder = core.ensure_data_dir() / "screenshots"
            folder.mkdir(exist_ok=True)
            target = folder / (datetime.now().strftime("%Y%m%d-%H%M%S") + ".png")
            pygame.image.save(self.screen, target)
            self.message = "Ekran görüntüsü: " + str(target)
        except OSError as exc:
            self.message = "Ekran görüntüsü alınamadı: " + str(exc)

    # ------------------------------------------------------------------- run
    def run(self) -> None:
        while self.running:
            for event in pygame.event.get():
                self.handle(event)
            self.draw()
            self.clock.tick(24)
        self.flush_note()
        pygame.quit()


if __name__ == "__main__":
    try:
        Pocket().run()
    except KeyboardInterrupt:
        sys.exit(0)
