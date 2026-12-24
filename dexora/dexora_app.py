#!/usr/bin/env python3
"""OğuzDows Dexora — Modern PC / Raspberry Pi / Windows bağlantı ve masaüstü merkezi."""
import cgi, http.server, json, os, pathlib, shutil, socket, subprocess, sys, threading, time, urllib.parse, webbrowser

PORT = 8090
SAVE_DIR = pathlib.Path.home() / "Downloads" / "OguzDexora"
SAVE_DIR.mkdir(parents=True, exist_ok=True)
CLIENTS = {}

def local_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try: s.connect(("8.8.8.8", 80)); return s.getsockname()[0]
    except Exception: return "127.0.0.1"
    finally: s.close()

def adb_devices():
    if not shutil.which("adb"): return []
    try:
        out = subprocess.check_output(["adb", "devices"], text=True, timeout=3, stderr=subprocess.DEVNULL)
        return [l.split()[0] for l in out.splitlines()[1:] if l.strip().endswith("\tdevice")]
    except Exception: return []

HTML = r"""<!doctype html><html lang="tr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OğuzDows Dexora</title>
<style>
:root{--bg:#090c2e;--navy:#10124F;--card:rgba(255,255,255,.06);--line:rgba(0,216,255,.24);--acc:#00D8FF;--blue:#0D6EFD;--txt:#f4f7ff;--mut:#9fb0e8}
*{box-sizing:border-box}body{margin:0;min-height:100vh;font-family:"Segoe UI",system-ui,sans-serif;color:var(--txt);
background:radial-gradient(900px 500px at 15% -10%,#19318c55,transparent),radial-gradient(700px 450px at 90% 100%,#00d8ff22,transparent),linear-gradient(160deg,#080a26,#10124F 55%,#0b1442);padding:26px}
.wrap{max-width:960px;margin:auto}.top{display:flex;align-items:center;justify-content:space-between;gap:16px;margin-bottom:22px}
.brand{display:flex;align-items:center;gap:14px}.brand h1{margin:0;font-size:22px;letter-spacing:-.2px}.brand p{margin:2px 0 0;color:var(--mut);font-size:12px}
.pill{padding:6px 12px;border-radius:999px;font-size:12px;border:1px solid var(--line);background:rgba(0,216,255,.1);color:var(--acc)}
.grid{display:grid;grid-template-columns:1.25fr 1fr;gap:16px}@media(max-width:740px){.grid{grid-template-columns:1fr}}
.card{background:var(--card);backdrop-filter:blur(16px);border:1px solid rgba(255,255,255,.12);border-radius:20px;padding:20px}
.card h2{margin:0 0 8px;font-size:15px;color:#fff}.sub{color:var(--mut);font-size:12.5px;line-height:1.5;margin:0 0 14px}
.url{font-family:ui-monospace,monospace;font-size:15px;padding:12px 14px;border-radius:12px;background:rgba(0,0,0,.32);border:1px solid var(--line);color:var(--acc);display:flex;justify-content:space-between;align-items:center}
.row{display:flex;gap:10px;flex-wrap:wrap;margin-top:14px}
button,a.btn{cursor:pointer;border:0;border-radius:12px;padding:10px 16px;font-weight:600;font-size:13px;color:#fff;background:linear-gradient(135deg,var(--blue),#00a6ff);text-decoration:none}
button.sec{background:rgba(255,255,255,.1);border:1px solid rgba(255,255,255,.16)}button:disabled{opacity:.45;cursor:not-allowed}
.list{display:flex;flex-direction:column;gap:8px;margin-top:10px}.item{display:flex;justify-content:space-between;align-items:center;padding:10px 12px;border-radius:12px;background:rgba(0,0,0,.25);font-size:13px}
.ok{color:#5ef2b6}.warn{color:#ffd166}.drop{margin-top:12px;border:1px dashed var(--line);border-radius:14px;padding:14px;text-align:center;font-size:13px;color:var(--mut)}
input[type=file]{color:var(--mut);font-size:12px;margin-top:8px}
</style></head><body><div class="wrap">
<div class="top"><div class="brand">
<svg width="44" height="44" viewBox="0 0 96 96"><path fill="#10124F" d="M18,0 H78 A18,18 0 0 1 96,18 V78 A18,18 0 0 1 78,96 H18 A18,18 0 0 1 0,78 V18 A18,18 0 0 1 18,0 Z"/><path fill="#0D6EFD" d="M24,20 H30 V22 H24 Z M24,24 H30 V26 H24 Z M24,28 H30 V30 H24 Z M24,32 H30 V34 H24 Z M24,62 H30 V64 H24 Z M24,66 H30 V68 H24 Z M24,70 H30 V72 H24 Z M24,74 H30 V76 H24 Z"/><path fill="#00B4FF" d="M33,20 L45,32 V64 L33,76 Z"/><path fill="#00C8FF" d="M35,20 H58 V22 H37 Z M39,24 H58 V26 H41 Z M43,28 H58 V30 H45 Z M47,32 H58 V34 H47 Z"/><path fill="#00E5FF" d="M61,20 L73,34 V62 H61 Z"/><path fill="#00B4FF" d="M47,62 H73 L71,64 H47 Z M47,66 H69 L67,68 H47 Z M47,70 H65 L63,72 H47 Z M47,74 H61 L59,76 H47 Z"/></svg>
<div><h1>OğuzDows Dexora</h1><p>Android · OğuzDows PC · Raspberry Pi · Windows</p></div></div>
<span class="pill" id="badge">Başlatılıyor…</span></div>
<div class="grid">
<div class="card"><h2>Telefon / Cihaz Bağlantısı</h2>
<p class="sub">Aynı Wi-Fi ağındaki telefonundan bu adresi açarak anında bağlanabilir ve dosya gönderebilirsin. Kablolu USB-C bağlandığında Android tarafında Dexora otomatik önerilir.</p>
<div class="url"><span id="u">http://…:8090</span><button class="sec" onclick="navigator.clipboard.writeText(document.getElementById('u').textContent)">Kopyala</button></div>
<div class="row"><button id="scrcpyBtn" onclick="mirror()">Canlı Ekran Yansıt</button><button class="sec" id="installBtn" onclick="installScrcpy()" style="display:none">adb/scrcpy Kur</button></div>
<p class="sub" id="scrcpyMsg" style="margin-top:10px"></p>
<h2 style="margin-top:18px">Bağlı Cihazlar</h2><div class="list" id="devs"></div></div>
<div class="card"><h2>Hızlı Dosya Aktarımı</h2><p class="sub">Dosyalar <code>Downloads/OguzDexora</code> klasörüne kaydedilir.</p>
<form class="drop" method="post" action="/upload" enctype="multipart/form-data"><div>Telefondan veya PC’den dosya seç</div><input type="file" name="file" required><div class="row" style="justify-content:center"><button type="submit">Gönder</button></div></form>
<div class="list" id="files"></div></div></div></div>
<script>
async function refresh(){
  try{
    await fetch('/api/ping');
    const s = await (await fetch('/api/status')).json();
    document.getElementById('u').textContent = 'http://' + s.ip + ':' + s.port;
    document.getElementById('badge').textContent = (s.clients.length + s.adb.length) + ' cihaz aktif';
    const d = document.getElementById('devs'); d.innerHTML = '';
    s.adb.forEach(x => d.innerHTML += '<div class="item"><span>USB/ADB · ' + x + '</span><span class="ok">Hazır</span></div>');
    s.clients.forEach(x => d.innerHTML += '<div class="item"><span>Ağ · ' + x + '</span><span class="ok">Bağlı</span></div>');
    if(!s.adb.length && !s.clients.length) d.innerHTML = '<div class="item"><span class="warn">Henüz bağlı cihaz yok</span><span></span></div>';
    document.getElementById('scrcpyBtn').disabled = !(s.has_adb && s.has_scrcpy);
    document.getElementById('installBtn').style.display = (s.has_adb && s.has_scrcpy) ? 'none' : 'inline-block';
    document.getElementById('scrcpyMsg').textContent = (s.has_adb && s.has_scrcpy)
      ? 'adb ve scrcpy hazır. USB-C ile bağlayıp yansıtabilirsin.'
      : 'Ekran yansıtma için adb + scrcpy gerekli (Dosya aktarımı ve ağ bağlantısı şu an çalışıyor).';
    const f = document.getElementById('files'); f.innerHTML = '';
    s.files.forEach(n => f.innerHTML += '<div class="item"><span>' + n + '</span><a class="btn" href="/files/' + encodeURIComponent(n) + '">İndir</a></div>');
  }catch(e){}
}
async function mirror(){ await fetch('/api/mirror', {method:'POST'}); }
async function installScrcpy(){ const r = await (await fetch('/api/install-scrcpy', {method:'POST'})).json(); document.getElementById('scrcpyMsg').textContent = r.msg; }
refresh(); setInterval(refresh, 3000);
</script></body></html>"""

class Handler(http.server.BaseHTTPRequestHandler):
    def _json(self, obj, code=200):
        b = json.dumps(obj).encode()
        self.send_response(code); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        p = urllib.parse.urlparse(self.path).path
        ip = self.client_address[0]
        if p == "/":
            b = HTML.encode()
            self.send_response(200); self.send_header("Content-Type", "text/html; charset=utf-8"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
        elif p == "/api/ping":
            CLIENTS[ip] = time.time(); self._json({"ok": True})
        elif p == "/api/status":
            now = time.time()
            active = sorted([k for k, v in CLIENTS.items() if now - v < 20])
            files = sorted([f.name for f in SAVE_DIR.iterdir() if f.is_file()])[:12]
            self._json({"ip": local_ip(), "port": PORT, "clients": active, "adb": adb_devices(),
                        "has_adb": bool(shutil.which("adb")), "has_scrcpy": bool(shutil.which("scrcpy")), "files": files})
        elif p.startswith("/files/"):
            name = pathlib.Path(urllib.parse.unquote(p[7:])).name
            fp = SAVE_DIR / name
            if fp.is_file():
                data = fp.read_bytes()
                self.send_response(200); self.send_header("Content-Disposition", f'attachment; filename="{name}"'); self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
            else: self.send_error(404)
        else: self.send_error(404)
    def do_POST(self):
        if self.path == "/upload":
            form = cgi.FieldStorage(fp=self.rfile, headers=self.headers, environ={"REQUEST_METHOD": "POST", "CONTENT_TYPE": self.headers.get("Content-Type", "")})
            item = form["file"] if "file" in form else None
            if item is not None and item.filename:
                (SAVE_DIR / pathlib.Path(item.filename).name).write_bytes(item.file.read())
            self.send_response(303); self.send_header("Location", "/"); self.end_headers()
        elif self.path == "/api/mirror":
            if shutil.which("scrcpy"): subprocess.Popen(["scrcpy"])
            self._json({"ok": bool(shutil.which("scrcpy"))})
        elif self.path == "/api/install-scrcpy":
            if sys.platform.startswith("win") and shutil.which("winget"):
                subprocess.Popen(["cmd", "/c", "start", "winget", "install", "-e", "--id", "Genymobile.scrcpy"])
                self._json({"msg": "winget kurulum penceresi açıldı. Bitince Dexora'yı yenile."})
            else:
                self._json({"msg": "OğuzDows/Debian: sudo apt install adb scrcpy"})
        else: self.send_error(404)
    def log_message(self, *a): pass

def open_ui(url):
    time.sleep(0.6)
    for exe in (shutil.which("msedge"), r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
                r"C:\Program Files\Microsoft\Edge\Application\msedge.exe", shutil.which("chromium"), shutil.which("google-chrome")):
        if exe and os.path.exists(exe):
            subprocess.Popen([exe, f"--app={url}", "--window-size=1020,680"]); return
    webbrowser.open(url)

if __name__ == "__main__":
    srv = http.server.ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
    threading.Thread(target=open_ui, args=(f"http://127.0.0.1:{PORT}",), daemon=True).start()
    srv.serve_forever()
