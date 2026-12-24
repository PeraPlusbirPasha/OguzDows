#!/usr/bin/env python3
"""OğuzDows Dexora — Android-Dex mimarisinde gömülü ADB/scrcpy masaüstü merkezi (Android 8.0+)."""
import http.server, json, os, pathlib, shutil, socket, subprocess, sys, threading, time, urllib.parse, webbrowser

PORT = 8090
BASE = pathlib.Path(sys.executable).parent if getattr(sys, "frozen", False) else pathlib.Path(__file__).parent
ENG = BASE / "engine"
FLAGS = getattr(subprocess, "CREATE_NO_WINDOW", 0)

def bin_path(name):
    for c in (ENG / f"{name}.exe", ENG / name, shutil.which(name)):
        if c and pathlib.Path(str(c)).is_file(): return str(c)
    return None

def run_adb(args, timeout=4):
    adb = bin_path("adb")
    if not adb: return ""
    try: return subprocess.check_output([adb] + args, text=True, timeout=timeout, stderr=subprocess.DEVNULL, creationflags=FLAGS).strip()
    except Exception: return ""

def list_devices():
    devs = []
    for line in run_adb(["devices"]).splitlines()[1:]:
        parts = line.split()
        if len(parts) >= 2 and parts[1] == "device":
            s = parts[0]
            model = run_adb(["-s", s, "shell", "getprop", "ro.product.model"], 2) or s
            ver = run_adb(["-s", s, "shell", "getprop", "ro.build.version.release"], 2) or "?"
            devs.append({"serial": s, "model": model, "android": ver, "wifi": ":" in s})
    return devs

def start_session(serial, mode, screen_off):
    adb, scr = bin_path("adb"), bin_path("scrcpy")
    if not (adb and scr): return False, "Gömülü motor (engine/) eksik."
    if not serial:
        ds = list_devices()
        if not ds: return False, "Telefon bağlı değil."
        serial = ds[0]["serial"]
    if mode in ("dexora", "virtual"):
        for pkg in ("org.oguzdows.launcher.debug", "org.oguzdows.launcher"):
            subprocess.run([adb, "-s", serial, "shell", "am", "start", "-n", f"{pkg}/org.oguzdows.launcher.DesktopModeActivity"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=FLAGS, timeout=4)
    cmd = [scr, "-s", serial, "--window-title=OğuzDows Dexora", "--stay-awake", "--max-size=1920"]
    if screen_off: cmd.append("--turn-screen-off")
    if mode == "virtual": cmd.append("--new-display=1920x1080")
    subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=FLAGS)
    return True, f"Başlatıldı: {serial} ({mode})"

HTML = r"""<!doctype html><html lang="tr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OğuzDows Dexora</title><style>
*{box-sizing:border-box}body{margin:0;min-height:100vh;font-family:"Segoe UI",system-ui,sans-serif;color:#f4f7ff;
background:radial-gradient(900px 520px at 10% -10%,#1b3bb555,transparent),linear-gradient(160deg,#080a26,#10124F 58%,#09123a);padding:24px}
.app{max-width:860px;margin:auto}.hdr{display:flex;align-items:center;justify-content:space-between;margin-bottom:20px}
.br{display:flex;align-items:center;gap:12px}.br h1{margin:0;font-size:21px}.br small{color:#96a9e6}
.pill{padding:6px 12px;border-radius:999px;font-size:12px;background:rgba(0,216,255,.12);border:1px solid rgba(0,216,255,.3);color:#00D8FF}
.grid{display:grid;grid-template-columns:1.2fr 1fr;gap:14px}@media(max-width:720px){.grid{grid-template-columns:1fr}}
.card{background:rgba(255,255,255,.06);border:1px solid rgba(255,255,255,.13);border-radius:20px;padding:18px;backdrop-filter:blur(16px)}
h2{margin:0 0 10px;font-size:14.5px}p{margin:0 0 12px;font-size:12.5px;color:#9eb0eb;line-height:1.45}
.dev{display:flex;justify-content:space-between;align-items:center;padding:10px 12px;border-radius:12px;background:rgba(0,0,0,.28);margin-bottom:8px;cursor:pointer;border:1px solid transparent}
.dev.sel{border-color:#00D8FF;background:rgba(0,216,255,.1)}.ok{color:#5ef2b6;font-size:12px}
button{cursor:pointer;border:0;border-radius:12px;padding:10px 14px;font-size:13px;font-weight:600;color:#fff;background:linear-gradient(135deg,#0D6EFD,#00b4ff)}
button.sec{background:rgba(255,255,255,.1);border:1px solid rgba(255,255,255,.18)}
.row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}input{flex:1;min-width:140px;padding:9px 11px;border-radius:10px;border:1px solid rgba(255,255,255,.2);background:rgba(0,0,0,.3);color:#fff}
label{display:flex;align-items:center;gap:6px;font-size:12.5px;color:#b8c6f2;margin-top:10px}
.msg{margin-top:12px;font-size:12px;color:#00D8FF}
</style></head><body><div class="app">
<div class="hdr"><div class="br">
<svg width="42" height="42" viewBox="0 0 96 96"><path fill="#10124F" d="M18,0 H78 A18,18 0 0 1 96,18 V78 A18,18 0 0 1 78,96 H18 A18,18 0 0 1 0,78 V18 A18,18 0 0 1 18,0 Z"/><path fill="#0D6EFD" d="M24,20 H30 V22 H24 Z M24,24 H30 V26 H24 Z M24,28 H30 V30 H24 Z M24,32 H30 V34 H24 Z M24,62 H30 V64 H24 Z M24,66 H30 V68 H24 Z M24,70 H30 V72 H24 Z M24,74 H30 V76 H24 Z"/><path fill="#00B4FF" d="M33,20 L45,32 V64 L33,76 Z"/><path fill="#00C8FF" d="M35,20 H58 V22 H37 Z M39,24 H58 V26 H41 Z M43,28 H58 V30 H45 Z M47,32 H58 V34 H47 Z"/><path fill="#00E5FF" d="M61,20 L73,34 V62 H61 Z"/><path fill="#00B4FF" d="M47,62 H73 L71,64 H47 Z M47,66 H69 L67,68 H47 Z M47,70 H65 L63,72 H47 Z M47,74 H61 L59,76 H47 Z"/></svg>
<div><h1>OğuzDows Dexora</h1><small>Android 8.0+ · USB &amp; Kablosuz Masaüstü</small></div></div>
<span class="pill" id="cnt">Taranıyor…</span></div>
<div class="grid">
<div class="card"><h2>Bağlı Cihazlar</h2><div id="devs"></div>
<h2 style="margin-top:16px">Kablosuz Bağlan (Wi-Fi ADB)</h2>
<div class="row"><input id="ip" placeholder="192.168.1.42:5555"><button class="sec" onclick="wifi()">Bağlan</button></div>
<div class="msg" id="msg"></div></div>
<div class="card"><h2>Başlatma Modu</h2><p>Gömülü motor hazırdır; ekstra kurulum gerekmez.</p>
<div class="row"><button onclick="go('dexora')">Dexora Masaüstü (8.0+)</button><button class="sec" onclick="go('mirror')">Ekran Yansıt</button><button class="sec" onclick="go('virtual')">Sanal Ekran (10+)</button></div>
<label><input type="checkbox" id="off"> Bağlıyken telefon ekranını kapat</label>
<p style="margin-top:14px">Kısayol: <b>Ctrl+F</b> tam ekran · <b>Ctrl+H</b> ana ekran · <b>Ctrl+Backspace</b> geri</p></div></div></div>
<script>
let sel='';
async function tick(){
  const s=await (await fetch('/api/state')).json();
  document.getElementById('cnt').textContent=s.devices.length+' cihaz bağlı';
  const el=document.getElementById('devs'); el.innerHTML='';
  if(s.devices.length && !s.devices.some(d=>d.serial===sel)) sel=s.devices[0].serial;
  s.devices.forEach(d=>{el.innerHTML+=`<div class="dev ${d.serial===sel?'sel':''}" onclick="sel='${d.serial}';tick()"><div><b>${d.model}</b><br><small style="color:#8da0e0">${d.serial} · Android ${d.android}</small></div><span class="ok">${d.wifi?'Wi-Fi':'USB'}</span></div>`;});
  if(!s.devices.length) el.innerHTML='<p>USB kablosuyla bağla veya soldan Wi-Fi IP gir.</p>';
}
async function go(mode){const off=document.getElementById('off').checked?1:0;const r=await (await fetch(`/api/start?s=${encodeURIComponent(sel)}&m=${mode}&o=${off}`,{method:'POST'})).json();document.getElementById('msg').textContent=r.msg;}
async function wifi(){const ip=document.getElementById('ip').value.trim();if(!ip)return;const r=await (await fetch('/api/wifi?a='+encodeURIComponent(ip),{method:'POST'})).json();document.getElementById('msg').textContent=r.msg;tick();}
tick();setInterval(tick,2500);
</script></body></html>"""

class H(http.server.BaseHTTPRequestHandler):
    def _j(self,o):
        b=json.dumps(o).encode();self.send_response(200);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
    def do_GET(self):
        p=urllib.parse.urlparse(self.path).path
        if p=="/":
            b=HTML.encode();self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
        elif p=="/api/state": self._j({"devices":list_devices()})
        else: self.send_error(404)
    def do_POST(self):
        u=urllib.parse.urlparse(self.path); q=urllib.parse.parse_qs(u.query)
        if u.path=="/api/start":
            ok,msg=start_session(q.get("s",[""])[0], q.get("m",["dexora"])[0], q.get("o",["0"])[0]=="1")
            self._j({"ok":ok,"msg":msg})
        elif u.path=="/api/wifi":
            addr=q.get("a",[""])[0]
            out=run_adb(["connect", addr], 6)
            self._j({"msg":out or "Bağlantı denendi."})
        else: self.send_error(404)
    def log_message(self,*a): pass

def open_win(url):
    time.sleep(0.5)
    for exe in (shutil.which("msedge"),r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",shutil.which("chromium"),shutil.which("google-chrome")):
        if exe and os.path.exists(exe): subprocess.Popen([exe,f"--app={url}","--window-size=900,520"]); return
    webbrowser.open(url)

if __name__=="__main__":
    srv=http.server.ThreadingHTTPServer(("127.0.0.1",PORT),H)
    threading.Thread(target=open_win,args=(f"http://127.0.0.1:{PORT}",),daemon=True).start()
    srv.serve_forever()
