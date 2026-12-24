#!/usr/bin/env python3
"""OğuzDows Dexora — Gömülü motorlu, sıfır kurulumlu masaüstü bağlantı uygulaması (Android 8.0+ / PC / Pi / Windows)."""
import http.server, json, os, pathlib, shutil, socket, subprocess, sys, threading, time, webbrowser

PORT = 8090
BASE = pathlib.Path(sys.executable).parent if getattr(sys, "frozen", False) else pathlib.Path(__file__).parent
ENG = BASE / "engine"

def bin_path(name):
    for cand in (ENG / f"{name}.exe", ENG / name, shutil.which(name)):
        if cand and pathlib.Path(str(cand)).is_file(): return str(cand)
    return None

def connected_serials():
    adb = bin_path("adb")
    if not adb: return []
    try:
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        out = subprocess.check_output([adb, "devices"], text=True, timeout=4, stderr=subprocess.DEVNULL, creationflags=flags)
        return [l.split()[0] for l in out.splitlines()[1:] if l.strip().endswith("\tdevice")]
    except Exception: return []

def launch_dexora(virtual_display=False):
    adb, scr = bin_path("adb"), bin_path("scrcpy")
    if not (adb and scr): return False, "Gömülü motor klasörü (engine/) eksik."
    serials = connected_serials()
    if not serials: return False, "Telefon algılanmadı. USB kablosunu takıp telefonda USB Hata Ayıklamayı onayla."
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    for pkg in ("org.oguzdows.launcher.debug", "org.oguzdows.launcher"):
        subprocess.run([adb, "-s", serials[0], "shell", "am", "start", "-n", f"{pkg}/org.oguzdows.launcher.DesktopModeActivity"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=flags, timeout=5)
    cmd = [scr, "-s", serials[0], "--window-title=OğuzDows Dexora", "--stay-awake", "--max-size=1920"]
    if virtual_display: cmd.append("--new-display=1920x1080")
    subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=flags)
    return True, f"Bağlandı: {serials[0]}"

HTML = r"""<!doctype html><html lang="tr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OğuzDows Dexora</title><style>
*{box-sizing:border-box}body{margin:0;height:100vh;display:flex;align-items:center;justify-content:center;
font-family:"Segoe UI",system-ui,sans-serif;color:#f4f7ff;background:radial-gradient(800px 500px at 50% -10%,#1d3eb866,transparent),linear-gradient(160deg,#080a26,#10124F 60%,#0a1340)}
.box{width:460px;max-width:92vw;text-align:center;padding:34px 28px;border-radius:26px;background:rgba(255,255,255,.06);border:1px solid rgba(0,216,255,.26);backdrop-filter:blur(18px)}
h1{margin:14px 0 6px;font-size:26px;letter-spacing:-.3px}.sub{margin:0 0 22px;color:#a5b6ee;font-size:13.5px;line-height:1.5}
.state{padding:12px 14px;border-radius:14px;background:rgba(0,0,0,.28);border:1px solid rgba(255,255,255,.1);font-size:13px;margin-bottom:18px;color:#ffd166}
.state.ok{color:#5ef2b6;border-color:rgba(94,242,182,.35)}
.row{display:flex;gap:10px;justify-content:center;flex-wrap:wrap}
button{cursor:pointer;border:0;border-radius:14px;padding:12px 20px;font-size:14px;font-weight:600;color:#fff;background:linear-gradient(135deg,#0D6EFD,#00b4ff)}
button.sec{background:rgba(255,255,255,.11);border:1px solid rgba(255,255,255,.18)}
.foot{margin-top:16px;font-size:11.5px;color:#7e92d4}
</style></head><body><div class="box">
<svg width="72" height="72" viewBox="0 0 96 96"><path fill="#10124F" d="M18,0 H78 A18,18 0 0 1 96,18 V78 A18,18 0 0 1 78,96 H18 A18,18 0 0 1 0,78 V18 A18,18 0 0 1 18,0 Z"/><path fill="#0D6EFD" d="M24,20 H30 V22 H24 Z M24,24 H30 V26 H24 Z M24,28 H30 V30 H24 Z M24,32 H30 V34 H24 Z M24,62 H30 V64 H24 Z M24,66 H30 V68 H24 Z M24,70 H30 V72 H24 Z M24,74 H30 V76 H24 Z"/><path fill="#00B4FF" d="M33,20 L45,32 V64 L33,76 Z"/><path fill="#00C8FF" d="M35,20 H58 V22 H37 Z M39,24 H58 V26 H41 Z M43,28 H58 V30 H45 Z M47,32 H58 V34 H47 Z"/><path fill="#00E5FF" d="M61,20 L73,34 V62 H61 Z"/><path fill="#00B4FF" d="M47,62 H73 L71,64 H47 Z M47,66 H69 L67,68 H47 Z M47,70 H65 L63,72 H47 Z M47,74 H61 L59,76 H47 Z"/></svg>
<h1>OğuzDows Dexora</h1><p class="sub">Android 8.0+ telefonunu USB kablosuyla bağla; Dexora masaüstü otomatik hazır olur.</p>
<div class="state" id="st">Telefon bekleniyor…</div>
<div class="row"><button onclick="go(false)">Dexora Masaüstünü Aç</button><button class="sec" onclick="go(true)">Sanal Ekran (10+)</button></div>
<div class="foot" id="msg">Kurulum gerekmez · Tüm bileşenler pakete gömülüdür</div></div>
<script>
let autoOpened=false;
async function tick(){
  const s=await (await fetch('/api/state')).json();
  const el=document.getElementById('st');
  if(s.devices.length){el.className='state ok';el.textContent='Bağlı: '+s.devices[0];if(!autoOpened){autoOpened=true;go(false);}}
  else{el.className='state';el.textContent=s.engine?'Telefon bekleniyor (USB bağla)…':'Gömülü motor bulunamadı';autoOpened=false;}
}
async function go(v){const r=await (await fetch('/api/start?v='+(v?1:0),{method:'POST'})).json();document.getElementById('msg').textContent=r.msg;}
tick();setInterval(tick,2000);
</script></body></html>"""

class H(http.server.BaseHTTPRequestHandler):
    def _j(self,o):
        b=json.dumps(o).encode();self.send_response(200);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
    def do_GET(self):
        if self.path=="/":
            b=HTML.encode();self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
        elif self.path=="/api/state":
            self._j({"devices":connected_serials(),"engine":bool(bin_path("adb") and bin_path("scrcpy"))})
        else: self.send_error(404)
    def do_POST(self):
        if self.path.startswith("/api/start"):
            ok,msg=launch_dexora("v=1" in self.path);self._j({"ok":ok,"msg":msg})
        else: self.send_error(404)
    def log_message(self,*a): pass

def open_win(url):
    time.sleep(0.5)
    for exe in (shutil.which("msedge"),r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",shutil.which("chromium"),shutil.which("google-chrome")):
        if exe and os.path.exists(exe): subprocess.Popen([exe,f"--app={url}","--window-size=540,480"]); return
    webbrowser.open(url)

if __name__=="__main__":
    srv=http.server.ThreadingHTTPServer(("127.0.0.1",PORT),H)
    threading.Thread(target=open_win,args=(f"http://127.0.0.1:{PORT}",),daemon=True).start()
    srv.serve_forever()
