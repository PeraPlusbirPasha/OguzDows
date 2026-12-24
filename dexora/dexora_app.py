#!/usr/bin/env python3
"""OğuzDows Dexora — PC / Raspberry Pi / Windows bağlantı merkezi."""
import http.server, os, shutil, socket, subprocess, threading, tkinter as tk
from tkinter import ttk, messagebox

BG, CARD, ACC, FG, MUT = "#10124F", "#171C66", "#00D8FF", "#FFFFFF", "#B7C4FF"
PORT = 8090

def local_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80)); return s.getsockname()[0]
    except Exception:
        return "127.0.0.1"
    finally:
        s.close()

class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        html = f"""<!doctype html><html lang="tr"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OğuzDows Dexora</title><style>body{{margin:0;font-family:system-ui;background:#10124F;color:#fff;padding:24px}}
.c{{background:#171C66;border:1px solid #00D8FF55;border-radius:18px;padding:20px;max-width:460px;margin:auto}}
h1{{color:#00D8FF;margin-top:0}}</style><div class="c"><h1>OğuzDows Dexora</h1>
<p>Bilgisayar bağlantısı aktif ({local_ip()}:{PORT}).</p><p>Aynı Wi-Fi ağındaki Android Launcher, PC ve Raspberry Pi cihazları bu uç noktadan eşleşebilir.</p></div></html>"""
        self.send_response(200); self.send_header("Content-Type", "text/html; charset=utf-8"); self.end_headers(); self.wfile.write(html.encode())
    def log_message(self, *a): pass

class DexoraApp:
    def __init__(self, root):
        self.root, self.srv, self.ip = root, None, local_ip()
        root.title("OğuzDows Dexora"); root.geometry("560x420"); root.configure(bg=BG)
        tk.Label(root, text="OğuzDows Dexora", fg=ACC, bg=BG, font=("Segoe UI", 22, "bold")).pack(anchor="w", padx=24, pady=(20, 2))
        tk.Label(root, text="Android · OğuzDows PC · Raspberry Pi · Windows", fg=MUT, bg=BG, font=("Segoe UI", 10)).pack(anchor="w", padx=24)
        card = tk.Frame(root, bg=CARD, highlightbackground="#00D8FF", highlightthickness=1)
        card.pack(fill="x", padx=24, pady=16)
        self.status = tk.Label(card, text=f"Bağlantı sunucusu: Kapalı · Yerel IP: {self.ip}", fg=FG, bg=CARD, font=("Segoe UI", 11))
        self.status.pack(anchor="w", padx=16, pady=14)
        btns = tk.Frame(root, bg=BG); btns.pack(fill="x", padx=24)
        tk.Button(btns, text="Bağlantı Sunucusunu Aç / Kapat", command=self.toggle_srv, bg="#0D6EFD", fg=FG, relief="flat", padx=14, pady=9).pack(side="left")
        tk.Button(btns, text="Ekran Yansıt (scrcpy)", command=self.launch_scrcpy, bg="#00B4FF", fg="#07102E", relief="flat", padx=14, pady=9).pack(side="left", padx=10)
        lst = tk.Frame(root, bg=CARD); lst.pack(fill="both", expand=True, padx=24, pady=16)
        tk.Label(lst, text="Eşleştirme IP / Not (örn. telefon IP adresi)", fg=MUT, bg=CARD, font=("Segoe UI", 9)).pack(anchor="w", padx=14, pady=(10, 4))
        row = tk.Frame(lst, bg=CARD); row.pack(fill="x", padx=14)
        self.entry = ttk.Entry(row); self.entry.pack(side="left", fill="x", expand=True)
        tk.Button(row, text="Ekle", command=self.add_dev, bg="#0D6EFD", fg=FG, relief="flat", padx=10).pack(side="left", padx=(8, 0))
        self.box = tk.Listbox(lst, bg="#0D1342", fg=FG, bd=0, highlightthickness=0)
        self.box.pack(fill="both", expand=True, padx=14, pady=10)
        self.box.insert("end", f"Bu PC / Pi: http://{self.ip}:{PORT}")
    def toggle_srv(self):
        if self.srv:
            self.srv.shutdown(); self.srv.server_close(); self.srv = None
            self.status.config(text=f"Bağlantı sunucusu: Kapalı · Yerel IP: {self.ip}")
        else:
            self.srv = http.server.ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
            threading.Thread(target=self.srv.serve_forever, daemon=True).start()
            self.status.config(text=f"Açık: http://{self.ip}:{PORT}")
    def add_dev(self):
        v = self.entry.get().strip()
        if v: self.box.insert("end", f"Cihaz: {v}"); self.entry.delete(0, "end")
    def launch_scrcpy(self):
        if shutil.which("scrcpy") and shutil.which("adb"):
            subprocess.Popen(["scrcpy"]); return
        messagebox.showinfo("OğuzDows Dexora", "Canlı Android ekran yansıtma için bilgisayarda 'adb' ve 'scrcpy' kurulu olmalıdır.\n\nWindows: winget install Genymobile.scrcpy\nOğuzDows/Debian: sudo apt install adb scrcpy")

if __name__ == "__main__":
    r = tk.Tk(); DexoraApp(r); r.mainloop()
