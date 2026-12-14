#!/usr/bin/env python3
"""OğuzDows Pocket: compact touch/keyboard shell for Raspberry Pi displays."""
from __future__ import annotations

import os
import platform
import shutil
import subprocess
import sys
import threading
import time
from datetime import date, datetime
from pathlib import Path

import pygame

import core

BG = (18, 25, 24)
PANEL = (31, 43, 40)
CARD = (39, 54, 49)
INK = (238, 234, 207)
MUTED = (157, 177, 160)
AMBER = (244, 178, 70)
GREEN = (122, 201, 134)
RED = (235, 110, 93)

FEATURES = [
    ("Hava", "weather"), ("Takvim", "calendar"), ("Notlar", "notes"),
    ("Oyunlar", "games"), ("Hesap", "calculator"), ("Pomodoro", "timer"),
    ("Dosyalar", "files"), ("Müzik", "music"), ("Ağ", "network"),
    ("Sistem", "system"), ("RSS Haber", "rss"), ("GPIO Rehberi", "gpio"),
]

class Pocket:
    def __init__(self):
        pygame.init()
        try:
            pygame.mixer.init()
        except pygame.error:
            pass
        info = pygame.display.Info()
        self.w = max(480, info.current_w or 800)
        self.h = max(320, info.current_h or 480)
        self.screen = pygame.display.set_mode((self.w, self.h), pygame.FULLSCREEN | pygame.SCALED)
        pygame.display.set_caption("OğuzDows Cep")
        self.clock = pygame.time.Clock()
        self.font = pygame.font.SysFont("DejaVu Sans", max(16, self.h // 29))
        self.small = pygame.font.SysFont("DejaVu Sans", max(12, self.h // 40))
        self.big = pygame.font.SysFont("DejaVu Sans", max(25, self.h // 16), bold=True)
        self.page = "splash"
        self.page_started = time.monotonic()
        self.message = ""
        self.note = core.load_note()
        self.weather = None
        self.weather_busy = False
        self.weather_error = ""
        self.calc_input = ""
        self.calc_result = ""
        self.timer_start = None
        self.timer_seconds = 25 * 60
        self.running = True
        self.buttons = []
        self.generation = 0
        self.game = {}
        self.calendar_entry = ""
        self.calendar_mode = False
        self.files_path = Path.home()
        self.file_preview = None
        self.news = []
        self.news_busy = False
        self.news_error = ""
        try: self.news=__import__('json').loads(core.APP_DIR.joinpath("news.json").read_text(encoding="utf-8"))
        except Exception: self.news=[]
        self.net_info = "Ağ bilgisi için yenilemeye bas."
        self.audio_message = ""

    def text(self, value, x, y, font=None, color=INK):
        surf = (font or self.font).render(str(value), True, color)
        self.screen.blit(surf, (int(x), int(y)))

    def button(self, label, rect, action, color=CARD):
        pygame.draw.rect(self.screen, color, rect, border_radius=12)
        pygame.draw.rect(self.screen, (70, 91, 79), rect, 1, border_radius=12)
        surf = self.font.render(label, True, INK)
        self.screen.blit(surf, surf.get_rect(center=rect.center))
        self.buttons.append((pygame.Rect(rect), action))

    def header(self, title):
        pygame.draw.rect(self.screen, PANEL, (0, 0, self.w, 62))
        self.text("‹  ANA MENÜ", 18, 18, self.small, AMBER)
        self.text(title, self.w * .32, 14, self.big)
        self.text(datetime.now().strftime("%H:%M"), self.w - 80, 19, self.small, MUTED)

    def splash(self):
        # Logo is rendered from block cells so it remains pixel-like at every resolution.
        cell = max(7, min(self.w, self.h) // 45)
        pattern = ["1111011110111011111", "1000010000101010000", "1111011100101011100",
                   "0001010000101010000", "1111011110111011111"]
        x0 = (self.w - len(pattern[0]) * cell) // 2
        y0 = self.h // 2 - 100
        for y, row in enumerate(pattern):
            for x, bit in enumerate(row):
                if bit == "1":
                    pygame.draw.rect(self.screen, AMBER, (x0 + x*cell, y0 + y*cell, cell-1, cell-1))
        # center the wordmark labels
        for y, label in ((y0 + 70, "OĞUZDOWS"), (y0 + 112, "CEP  ·  PI EDITION")):
            surf = (self.big if y == y0 + 70 else self.small).render(label, True, INK if y == y0 + 70 else GREEN)
            self.screen.blit(surf, surf.get_rect(center=(self.w//2, y + 8)))
        if time.monotonic() - self.page_started > 2.0:
            self.page = "home"

    def home(self):
        pygame.draw.rect(self.screen, PANEL, (0, 0, self.w, 66))
        self.text("OĞUZDOWS", 20, 14, self.big)
        self.text(datetime.now().strftime("%A  ·  %d.%m.%Y  ·  %H:%M"), self.w - 310, 22, self.small, MUTED)
        cols = 4 if self.w >= 760 else 3
        margin, gap, top = 18, 12, 82
        tile_w = (self.w - 2*margin - (cols-1)*gap) // cols
        rows = (len(FEATURES) + cols - 1) // cols
        tile_h = max(54, min(100, (self.h-top-26-(rows-1)*gap)//rows))
        for index, (name, key) in enumerate(FEATURES):
            row, col = divmod(index, cols)
            rect = pygame.Rect(margin+col*(tile_w+gap), top+row*(tile_h+gap), tile_w, tile_h)
            self.button(name, rect, ("page", key), CARD if index % 2 else (44, 59, 51))
        self.text("ÇEVRİMDIŞI ÖNCELİKLİ  ·  SD KARTA KAYIT", 20, self.h-25, self.small, MUTED)

    def page_view(self):
        titles = {"weather":"Hava Durumu", "calendar":"Takvim", "notes":"Not Defteri", "games":"Oyun Salonu",
                  "calculator":"Hesap Makinesi", "timer":"Pomodoro", "files":"Dosyalar", "music":"Müzik",
                  "network":"Ağ Durumu", "system":"Sistem Bilgisi", "rss":"Haber Akışı", "gpio":"GPIO Rehberi"}
        self.header(titles.get(self.page, self.page.title()))
        y = 86
        if self.page == "weather":
            self.text("İstanbul · Open-Meteo (anahtarsız)", 24, y, self.small, MUTED)
            if self.weather_busy:
                self.text("Güncel hava alınıyor…", 24, y+55)
            elif self.weather:
                self.text(f"{self.weather.get('temperature_2m', '—')} °C", 24, y+48, self.big, AMBER)
                self.text(f"Hissedilen {self.weather.get('apparent_temperature','—')} °C  ·  Nem {self.weather.get('relative_humidity_2m','—')}%", 24, y+104)
                self.text(f"Rüzgâr {self.weather.get('wind_speed_10m','—')} km/sa  ·  {self.weather.get('time','')}", 24, y+140, self.small, MUTED)
            else:
                self.text(self.weather_error or "Henüz veri alınmadı; bağlantı gerekebilir.", 24, y+55)
            self.button("YENİLE", pygame.Rect(24, self.h-86, 150, 54), ("weather",))
        elif self.page == "calendar":
            today = date.today()
            self.text(today.strftime("%B %Y"), 24, y, self.big, AMBER)
            events = core.list_events()
            if not events:
                self.text("Yerel etkinlik yok. Etkinlik eklemek için klavyeden + tuşla.", 24, y+58, self.small)
            for i, event in enumerate(events[-5:]):
                self.text(f"{event['date']}   {event['title']}", 24, y+64+i*32)
            if self.calendar_mode:
                self.text("Tarih başlık biçiminde yaz; Enter ile kaydet:", 24, self.h-78, self.small, AMBER)
                self.text(self.calendar_entry[-62:], 24, self.h-48, self.small)
            else:
                self.text("+ tuşu: etkinlik ekle (YYYY-MM-DD başlık biçiminde)", 24, self.h-52, self.small, MUTED)
        elif self.page == "notes":
            self.text("Notlarını yaz; her tuş vuruşu yerel dosyaya kaydedilir. ESC: geri.", 24, y, self.small, MUTED)
            lines = self.note.splitlines()[-12:]
            for i, line in enumerate(lines):
                self.text(line[:75], 24, y+48+i*28)
            self.text("Yazmaya başla…", 24, self.h-54, self.small, AMBER)
        elif self.page == "calculator":
            self.text("İfade: " + self.calc_input, 24, y+30, self.big)
            self.text("Sonuç: " + self.calc_result, 24, y+92, self.font, GREEN)
            self.text("Klavyeyle sayı/işlem yaz · Enter hesapla · Backspace sil", 24, self.h-54, self.small, MUTED)
        elif self.page == "timer":
            if self.timer_start:
                left = max(0, self.timer_seconds - int(time.monotonic()-self.timer_start))
            else:
                left = self.timer_seconds
            self.text(f"{left//60:02d}:{left%60:02d}", self.w//2, y+55, self.big, AMBER)
            self.text("Space: başlat/duraklat  ·  R: 25 dakikaya sıfırla", self.w//2, y+115, self.small, MUTED)
        elif self.page == "system":
            usage = shutil.disk_usage(Path.home())
            memory="RAM bilgisi kullanılamıyor"
            try:
                info=Path("/proc/meminfo").read_text().splitlines()
                total=int(info[0].split()[1])//1024; available=int(next(x for x in info if x.startswith("MemAvailable:")).split()[1])//1024
                memory=f"RAM: {available} MiB boş / {total} MiB"
            except Exception: pass
            lines = [f"Kart: {platform.machine()}  ·  {platform.node()}", f"Python: {platform.python_version()}", memory,
                     f"SD: {usage.free//(1024**2)} MiB boş / {usage.total//(1024**2)} MiB", f"Saat: {datetime.now().strftime('%H:%M:%S')}"]
            for i, line in enumerate(lines): self.text(line, 24, y+i*38)
        elif self.page == "network":
            self.text("Ağ bağlantı durumu", 24, y, self.big)
            self.text(self.net_info,24,y+58,self.small,MUTED)
            self.button("DURUMU YENİLE",pygame.Rect(24,self.h-86,210,54),("network-refresh",))
        elif self.page == "files":
            self.text("Kullanıcı klasörü · " + str(self.files_path), 24, y, self.small, MUTED)
            if self.file_preview is not None:
                for i,line in enumerate(self.file_preview.splitlines()[:10]): self.text(line[:82],24,y+42+i*26,self.small)
                self.text("Metin önizlemesi · Backspace ile klasör listesine dön",24,self.h-105,self.small,MUTED)
            else:
                try:
                    limit=max(1,min(8,(self.h-y-145)//38))
                    entries = sorted(self.files_path.iterdir(), key=lambda p: (not p.is_dir(), p.name.lower()))[:limit]
                    for i, entry in enumerate(entries):
                        rect=pygame.Rect(24,y+32+i*38,min(self.w-48,650),34)
                        label=("▸ " if entry.is_dir() else "· ")+entry.name[:45]
                        self.button(label,rect,("browse",entry))
                except OSError as exc: self.text(str(exc), 24, y+45)
                self.text("Klasöre dokunarak gir · Backspace ile üst klasöre çık",24,self.h-105,self.small,MUTED)
        elif self.page == "music":
            tracks = []
            for root in (Path.home()/"Müzik", Path.home()/"Music"):
                if root.exists(): tracks.extend(root.glob("*.mp3")); tracks.extend(root.glob("*.ogg")); tracks.extend(root.glob("*.wav"))
            self.text("Müzik klasöründeki parçayı seçerek çal.", 24, y, self.small, MUTED)
            limit=max(1,min(7,(self.h-y-145)//42))
            for i, track in enumerate(tracks[:limit]):
                self.button("▶  "+track.name[:38],pygame.Rect(24,y+36+i*42,min(self.w-48,650),38),("play",track))
            if not tracks: self.text("Henüz parça yok. Müzik / Music klasörüne MP3, OGG veya WAV ekle.", 24, y+54)
            if self.audio_message: self.text(self.audio_message[:75],24,self.h-105,self.small,AMBER)
        elif self.page == "games":
            self.text("Hafif mini oyunlar", 24, y, self.big, AMBER)
            for i, label in enumerate(("Yılan", "Pong", "Hafıza", "2048")):
                self.button(label, pygame.Rect(24+(i%2)*(self.w//2), y+65+(i//2)*78, self.w//2-38, 58), ("game", label))
            self.text("Kontrol: ok tuşları / WASD / dokunmatik", 24, self.h-54, self.small, MUTED)
        elif self.page.startswith("game:"):
            self.draw_game(y)
        elif self.page == "rss":
            self.text("BBC Türkçe RSS · son başarılı başlıklar yerel önbellekte", 24, y, self.small, MUTED)
            for i, item in enumerate(self.news[:7]): self.text(f"{i+1}. {item['title'][:75]}",24,y+38+i*36,self.small)
            if self.news_error: self.text(self.news_error[:90],24,y+45,self.small,RED)
            if not self.news: self.text("Henüz haber önbelleği yok; internetle yenile.",24,y+58)
            self.button("YENİLE",pygame.Rect(24,self.h-86,150,54),("rss-refresh",))
        elif self.page == "gpio":
            self.text("Raspberry Pi 40-pin başlık rehberi", 24, y, self.big)
            self.text("3V3: 1/17  ·  5V: 2/4  ·  GND: 6/9/14/20/25/30/34/39", 24, y+55, self.small)
            self.text("I²C: GPIO2/3  ·  SPI0: GPIO10–11  ·  UART: GPIO14–15", 24, y+95, self.small)
            self.text("Pinleri bağlamadan önce kart revizyonunu ve ekran kılavuzunu doğrula.", 24, y+135, self.small, AMBER)
        self.button("ANA MENÜ", pygame.Rect(18, self.h-74, 138, 52), ("home",), PANEL)

    def begin_game(self, label):
        import random
        self.page = "game:" + label
        if label == "Yılan":
            self.game = {"snake": [(5, 5), (4, 5), (3, 5)], "direction": (1, 0),
                         "food": (10, 7), "last": time.monotonic(), "score": 0}
        elif label == "Pong":
            self.game = {"ball": [self.w/2, self.h/2], "vel": [4.0, 3.0], "paddle": self.h/2, "score": 0}
        elif label == "Hafıza":
            cards = [1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8]
            random.shuffle(cards)
            self.game = {"cards": cards, "open": [], "matched": set(), "lock": 0}
        else:
            grid = [[0]*4 for _ in range(4)]
            grid[1][1] = 2
            grid[2][2] = 2
            self.game = {"grid": grid, "score": 0}

    def draw_game(self, y):
        label = self.page.split(":", 1)[1]
        if not self.game:
            self.begin_game(label)
        if label == "Yılan":
            cell = max(14, min(30, (self.h-150)//14))
            ox, oy = (self.w-20*cell)//2, 92
            game = self.game
            if time.monotonic()-game["last"] > .16:
                dx,dy=game["direction"]; head=game["snake"][0]; new=(head[0]+dx,head[1]+dy)
                if new in game["snake"] or not (0 <= new[0] < 20 and 0 <= new[1] < 12):
                    game["snake"]=[(5,5),(4,5),(3,5)]; game["direction"]=(1,0); game["score"]=0
                else:
                    game["snake"].insert(0,new)
                    if new == game["food"]:
                        import random
                        game["score"] += 1; game["food"]=(random.randrange(20),random.randrange(12))
                    else: game["snake"].pop()
                game["last"]=time.monotonic()
            pygame.draw.rect(self.screen, PANEL, (ox-2,oy-2,20*cell+4,12*cell+4), border_radius=8)
            for sx,sy in game["snake"]: pygame.draw.rect(self.screen,GREEN,(ox+sx*cell,oy+sy*cell,cell-2,cell-2))
            fx,fy=game["food"]; pygame.draw.rect(self.screen,AMBER,(ox+fx*cell,oy+fy*cell,cell-2,cell-2))
            self.text(f"Puan {game['score']}  ·  yön tuşları", 20, self.h-53, self.small, MUTED)
        elif label == "Pong":
            game=self.game; bx,by=game["ball"]
            bx+=game["vel"][0]; by+=game["vel"][1]
            if by < 75 or by > self.h-30: game["vel"][1]*=-1
            if bx < 45 and abs(by-game["paddle"])<70: game["vel"][0]=abs(game["vel"][0]); game["score"]+=1
            if bx > self.w-45:
                game["vel"][0]*=-1
            if bx < 0 or bx > self.w: game["ball"]=[self.w/2,self.h/2]; game["score"]=0
            game["ball"]=[bx,by]
            pygame.draw.line(self.screen,MUTED,(self.w//2,75),(self.w//2,self.h-26),2)
            pygame.draw.rect(self.screen,GREEN,(22,int(game["paddle"])-35,12,70),border_radius=5)
            pygame.draw.rect(self.screen,AMBER,(self.w-34,int(by)-35,12,70),border_radius=5)
            pygame.draw.circle(self.screen,INK,(int(bx),int(by)),9)
            self.text(f"Puan {game['score']}  ·  ↑ ↓ ile raketi oynat",20,self.h-53,self.small,MUTED)
        elif label == "Hafıza":
            game=self.game; size=min(72,(self.h-190)//4,(self.w-80)//4); gap=8
            ox=(self.w-(4*size+3*gap))//2; oy=96
            for i,value in enumerate(game["cards"]):
                row,col=divmod(i,4); rect=pygame.Rect(ox+col*(size+gap),oy+row*(size+gap),size,size)
                visible=i in game["open"] or i in game["matched"]
                self.button(str(value) if visible else "?",rect,("memory",i),GREEN if i in game["matched"] else CARD)
            if len(game["open"])==2 and time.monotonic()-game.get("opened_at",0)>.75:
                if game["cards"][game["open"][0]]==game["cards"][game["open"][1]]: game["matched"].update(game["open"])
                game["open"]=[]
            self.text(f"Eşleşen {len(game['matched'])//2}/8",20,self.h-53,self.small,MUTED)
        else:
            grid=self.game["grid"]; cell=min(85,(self.h-190)//4,(self.w-100)//4); gap=7
            ox=(self.w-(4*cell+3*gap))//2; oy=100
            for r in range(4):
                for c in range(4):
                    rect=pygame.Rect(ox+c*(cell+gap),oy+r*(cell+gap),cell,cell)
                    value=grid[r][c]
                    color=(70,90,78) if value==0 else (int(min(240,90+value*5)), min(205,110+value*3), 92)
                    pygame.draw.rect(self.screen,color,rect,border_radius=9)
                    if value: self.screen.blit(self.font.render(str(value),True,INK),self.font.render(str(value),True,INK).get_rect(center=rect.center))
            self.text(f"Puan {self.game['score']}  ·  ok tuşları",20,self.h-53,self.small,MUTED)

    def move_2048(self, key):
        import random
        grid=self.game["grid"]
        if key not in (pygame.K_LEFT,pygame.K_RIGHT,pygame.K_UP,pygame.K_DOWN): return
        old=[row[:] for row in grid]
        # Rotate/transposition reduces all four directions to a left merge.
        if key in (pygame.K_UP,pygame.K_DOWN): grid=[list(row) for row in zip(*grid)]
        if key in (pygame.K_RIGHT,pygame.K_DOWN): grid=[list(reversed(row)) for row in grid]
        moved=[core.merge_2048_line(row) for row in grid]
        if key in (pygame.K_RIGHT,pygame.K_DOWN): moved=[list(reversed(row)) for row in moved]
        if key in (pygame.K_UP,pygame.K_DOWN): moved=[list(row) for row in zip(*moved)]
        if moved != old:
            self.game["grid"]=moved
            empty=[(r,c) for r in range(4) for c in range(4) if moved[r][c]==0]
            if empty:
                r,c=random.choice(empty); moved[r][c]=2 if random.random()<.9 else 4

    def play_track(self, path):
        try:
            pygame.mixer.music.load(str(path))
            pygame.mixer.music.play()
            self.audio_message="Çalıyor: "+path.name
        except (pygame.error, OSError) as exc:
            self.audio_message="Ses açılamadı: "+str(exc)[:70]

    def refresh_network(self):
        try:
            status=subprocess.run(["nmcli","-t","-f","DEVICE,TYPE,STATE,CONNECTION","device","status"],
                                  capture_output=True,text=True,timeout=3,check=False)
            address=subprocess.run(["hostname","-I"],capture_output=True,text=True,timeout=2,check=False)
            rows=[line.replace(":", " · ", 2) for line in status.stdout.splitlines() if line.strip()]
            self.net_info="\n".join(rows[:4])+"\nIP: "+(address.stdout.strip() or "yok")
        except (OSError,subprocess.TimeoutExpired) as exc: self.net_info="Ağ aracı çalışmıyor: "+str(exc)[:70]

    def start_rss(self):
        if self.news_busy: return
        self.news_busy=True
        def worker():
            try:
                items=core.fetch_rss()
                core.ensure_data_dir()
                core.WEATHER_FILE.parent.joinpath("news.json").write_text(__import__('json').dumps(items,ensure_ascii=False),encoding="utf-8")
                self.news,self.news_error=items,""
            except Exception as exc: self.news_error="Haber yenilenemedi: "+str(exc)[:80]
            finally: self.news_busy=False
        threading.Thread(target=worker,daemon=True).start()

    def start_weather(self):
        if self.weather_busy: return
        self.weather_busy = True
        def worker():
            try:
                data = core.fetch_weather()
                core.ensure_data_dir()
                core.WEATHER_FILE.write_text(__import__('json').dumps(data), encoding="utf-8")
                self.weather, self.weather_error = data, ""
            except Exception as exc:
                self.weather_error = "Bağlantı yok. " + str(exc)[:90]
                try:
                    self.weather = __import__('json').loads(core.WEATHER_FILE.read_text(encoding="utf-8"))
                except Exception: pass
            finally: self.weather_busy = False
        threading.Thread(target=worker, daemon=True).start()

    def draw(self):
        self.screen.fill(BG)
        self.buttons = []
        if self.page == "splash": self.splash()
        elif self.page == "home": self.home()
        else: self.page_view()
        pygame.display.flip()

    def handle(self, event):
        if event.type == pygame.QUIT: self.running = False
        if event.type == pygame.MOUSEBUTTONDOWN:
            for rect, action in reversed(self.buttons):
                if rect.collidepoint(event.pos):
                    if action[0] == "home": self.page = "home"
                    elif action[0] == "page": self.page = action[1]
                    elif action[0] == "weather": self.start_weather()
                    elif action[0] == "game": self.begin_game(action[1])
                    elif action[0] == "memory":
                        opened = self.game.setdefault("open", [])
                        if action[1] not in opened and action[1] not in self.game.setdefault("matched", set()) and len(opened) < 2:
                            if not opened: self.game["opened_at"]=time.monotonic()
                            opened.append(action[1])
                    elif action[0] == "browse":
                        entry=Path(action[1])
                        if entry.is_dir(): self.files_path=entry; self.file_preview=None
                        elif entry.suffix.lower() in (".txt",".md",".log"):
                            try: self.file_preview=entry.read_text(encoding="utf-8",errors="replace")[:12000]
                            except OSError as exc: self.message=str(exc)
                        else: self.message=f"Bu dosya türünün önizlemesi yok: {entry.name}"
                    elif action[0] == "play": self.play_track(Path(action[1]))
                    elif action[0] == "network-refresh": self.refresh_network()
                    elif action[0] == "rss-refresh": self.start_rss()
                    break
        if event.type == pygame.KEYDOWN:
            if event.key == pygame.K_F12:
                try:
                    folder=core.ensure_data_dir()/"screenshots"; folder.mkdir(exist_ok=True)
                    target=folder/(datetime.now().strftime("%Y%m%d-%H%M%S")+".png")
                    pygame.image.save(self.screen,target); self.message="Ekran görüntüsü: "+str(target)
                except OSError as exc: self.message="Ekran görüntüsü alınamadı: "+str(exc)
            elif event.key == pygame.K_ESCAPE or event.key == pygame.K_BACKSPACE and self.page not in ("notes","files"):
                self.page = "home"
            elif self.page == "files" and event.key == pygame.K_BACKSPACE:
                if self.file_preview is not None: self.file_preview=None
                else: self.files_path=self.files_path.parent if self.files_path != Path.home() else Path.home()
            elif self.page == "notes":
                if event.key == pygame.K_RETURN: self.note += "\n"
                elif event.key == pygame.K_BACKSPACE: self.note = self.note[:-1]
                elif event.unicode and event.unicode.isprintable(): self.note += event.unicode
                core.save_note(self.note)
            elif self.page == "calendar":
                if event.unicode == "+": self.calendar_mode, self.calendar_entry = True, ""
                elif self.calendar_mode and event.key == pygame.K_RETURN:
                    try:
                        day, title = self.calendar_entry.split(maxsplit=1)
                        core.add_event(day, title)
                        self.calendar_mode, self.calendar_entry, self.message = False, "", "Etkinlik kaydedildi."
                    except Exception as exc: self.message = str(exc)
                elif self.calendar_mode and event.key == pygame.K_BACKSPACE: self.calendar_entry = self.calendar_entry[:-1]
                elif self.calendar_mode and event.unicode and event.unicode.isprintable(): self.calendar_entry += event.unicode
            elif self.page.startswith("game:"):
                label = self.page.split(":",1)[1]
                if label == "Yılan":
                    directions={pygame.K_LEFT:(-1,0),pygame.K_RIGHT:(1,0),pygame.K_UP:(0,-1),pygame.K_DOWN:(0,1)}
                    if event.key in directions:
                        dx,dy=directions[event.key]; current=self.game.get("direction",(1,0))
                        if (dx,dy) != (-current[0],-current[1]): self.game["direction"]=(dx,dy)
                elif label == "Pong":
                    if event.key == pygame.K_UP: self.game["paddle"]-=28
                    if event.key == pygame.K_DOWN: self.game["paddle"]+=28
                    self.game["paddle"] = max(100,min(self.h-70,self.game["paddle"]))
                elif label == "2048":
                    self.move_2048(event.key)
            elif self.page == "calculator":
                if event.key == pygame.K_RETURN:
                    try: self.calc_result = str(core.safe_calculate(self.calc_input))
                    except Exception as exc: self.calc_result = str(exc)
                elif event.key == pygame.K_BACKSPACE: self.calc_input = self.calc_input[:-1]
                elif event.unicode and event.unicode in "0123456789+-*/(). %": self.calc_input += event.unicode
            elif self.page == "timer":
                if event.key == pygame.K_SPACE: self.timer_start = None if self.timer_start else time.monotonic()
                elif event.key == pygame.K_r: self.timer_start, self.timer_seconds = None, 25*60
            elif self.page == "home" and event.key == pygame.K_F11:
                pygame.display.toggle_fullscreen()

    def run(self):
        while self.running:
            for event in pygame.event.get(): self.handle(event)
            self.draw()
            self.clock.tick(30)
        pygame.quit()

if __name__ == "__main__":
    try: Pocket().run()
    except KeyboardInterrupt: sys.exit(0)
