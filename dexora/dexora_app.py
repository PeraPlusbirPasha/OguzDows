#!/usr/bin/env python3
"""OğuzDows Dexora — Tam ekran cam masaüstü, canlı ses/görüntü, analog saat, medya ve pil widget'lı PC/Pi/Windows istemcisi."""
import http.server, json, os, pathlib, re, shutil, subprocess, sys, threading, time, urllib.parse, webbrowser

PORT = 8090
BASE = pathlib.Path(sys.executable).parent if getattr(sys, "frozen", False) else pathlib.Path(__file__).parent
ENG = BASE / "engine"
FLAGS = getattr(subprocess, "CREATE_NO_WINDOW", 0)

def bin_path(name):
    for c in (ENG / f"{name}.exe", ENG / name, shutil.which(name)):
        if c and pathlib.Path(str(c)).is_file(): return str(c)
    return None

def adb(args, timeout=4):
    exe = bin_path("adb")
    if not exe: return ""
    try: return subprocess.check_output([exe] + args, text=True, timeout=timeout, stderr=subprocess.DEVNULL, creationflags=FLAGS).strip()
    except Exception: return ""

def get_dev():
    for l in adb(["devices"]).splitlines()[1:]:
        p = l.split()
        if len(p) >= 2 and p[1] == "device": return p[0]
    return ""

def battery_pct(serial):
    if not serial: return None
    out = adb(["-s", serial, "shell", "dumpsys", "battery"], 3)
    m = re.search(r"level:\s*(\d+)", out)
    return int(m.group(1)) if m else None

def launch_engine(mode):
    s = get_dev()
    scr = bin_path("scrcpy")
    if not (s and scr): return False, "USB bağlı telefon bulunamadı"
    cmd = [scr, "-s", s, "--window-title=OğuzDows Dexora", "--stay-awake"]
    if mode == "audio": cmd += ["--no-video"]
    elif mode == "virtual": cmd += ["--new-display=1920x1080"]
    elif mode == "off": cmd += ["--turn-screen-off"]
    elif mode == "dexora":
        for pkg in ("org.oguzdows.launcher.debug", "org.oguzdows.launcher"):
            adb(["-s", s, "shell", "am", "start", "-n", f"{pkg}/org.oguzdows.launcher.DesktopModeActivity"], 3)
    subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=FLAGS)
    return True, f"Başlatıldı ({mode})"

HTML = r"""<!doctype html><html lang="tr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OğuzDows Dexora</title><style>
*{box-sizing:border-box}html,body{margin:0;height:100%;overflow:hidden;font-family:"Segoe UI",system-ui,sans-serif;color:#f5f7ff;
background:radial-gradient(600px 480px at 78% 72%,#7c4dff88,transparent 65%),radial-gradient(520px 420px at 45% 88%,#00b8ff55,transparent 65%),radial-gradient(700px 500px at 20% 25%,#eef1ff,transparent 75%),linear-gradient(135deg,#c9d3ee,#5a4fb8 55%,#131852)}
.top{height:38px;display:flex;align-items:center;justify-content:space-between;padding:0 14px;background:rgba(10,14,38,.78);backdrop-filter:blur(14px);font-size:13px}
.brand{display:flex;align-items:center;gap:8px;font-weight:600}.tr{padding:2px 8px;border-radius:6px;background:rgba(255,255,255,.14);font-size:11px}
.desk{position:relative;height:calc(100vh - 38px);padding:20px 22px}
.search{width:290px;display:flex;align-items:center;gap:10px;padding:10px 16px;margin-bottom:10px;border-radius:999px;background:rgba(18,22,48,.58);border:1px solid rgba(255,255,255,.2);backdrop-filter:blur(18px);color:#fff}
.search input{flex:1;background:0;border:0;outline:0;color:#fff;font-size:13px}.search input::placeholder{color:#cdd6ff}
.icons{position:absolute;left:22px;top:150px;display:grid;grid-template-columns:repeat(2,78px);gap:14px}
.ico{display:flex;flex-direction:column;align-items:center;gap:5px;cursor:pointer;font-size:11.5px;text-shadow:0 1px 4px rgba(0,0,0,.65)}
.ico b{width:46px;height:46px;border-radius:14px;display:flex;align-items:center;justify-content:center;font-size:20px;background:linear-gradient(135deg,#0D6EFD,#00c8ff);box-shadow:0 8px 20px rgba(0,0,0,.28)}
.ico.p b{background:linear-gradient(135deg,#6c5ce7,#a29bfe)}.ico.g b{background:linear-gradient(135deg,#00b894,#00cec9)}.ico.d b{background:linear-gradient(135deg,#10124F,#0D6EFD)}
.widgets{position:absolute;right:8%;top:28px;display:flex;flex-direction:column;align-items:center;gap:18px}
.clock{width:146px;height:146px;border-radius:50%;position:relative;background:radial-gradient(circle,#151a3a,#090c1f);border:2px solid rgba(255,255,255,.18);box-shadow:0 18px 40px rgba(0,0,0,.4)}
.hand{position:absolute;left:50%;bottom:50%;transform-origin:bottom center;border-radius:4px}
.hh{width:4px;height:38px;background:#fff;margin-left:-2px}.mh{width:3px;height:52px;background:#dbe6ff;margin-left:-1.5px}.sh{width:1.5px;height:58px;background:#00D8FF;margin-left:-.75px}
.dot{position:absolute;left:50%;top:50%;width:9px;height:9px;border-radius:50%;background:#00D8FF;transform:translate(-50%,-50%)}
.media{display:flex;align-items:center;gap:14px;padding:14px 18px;border-radius:22px;background:rgba(15,18,40,.72);border:1px solid rgba(255,255,255,.16);backdrop-filter:blur(20px);min-width:255px}
.art{width:56px;height:56px;border-radius:14px;display:flex;align-items:center;justify-content:center;font-size:26px;background:linear-gradient(135deg,#7c4dff,#00b8ff)}
.mbtns button{background:0;border:0;color:#fff;font-size:17px;cursor:pointer;padding:4px 8px}.mbtns .play{background:#b9a4ff;color:#121330;border-radius:50%;width:34px;height:34px;padding:0}
.bar{position:absolute;left:14px;right:14px;bottom:12px;height:48px;display:flex;align-items:center;justify-content:space-between;padding:0 14px;border-radius:16px;background:rgba(14,18,44,.68);border:1px solid rgba(255,255,255,.16);backdrop-filter:blur(20px)}
.grp{display:flex;align-items:center;gap:8px}.tb{cursor:pointer;border:0;border-radius:10px;padding:7px 10px;background:rgba(255,255,255,.1);color:#fff;font-size:13px}
.toast{position:absolute;left:50%;bottom:74px;transform:translateX(-50%);padding:9px 18px;border-radius:999px;background:rgba(10,14,38,.84);border:1px solid rgba(0,216,255,.35);font-size:12.5px;color:#00D8FF}
</style></head><body>
<div class="top"><div class="brand">
<svg width="20" height="20" viewBox="0 0 96 96"><path fill="#10124F" d="M18,0 H78 A18,18 0 0 1 96,18 V78 A18,18 0 0 1 78,96 H18 A18,18 0 0 1 0,78 V18 A18,18 0 0 1 18,0 Z"/><path fill="#00D8FF" d="M33,20 L45,32 V64 L33,76 Z M61,20 L73,34 V62 H61 Z"/></svg>
<span>OğuzDows Dexora</span></div><span class="tr">TR</span></div>
<div class="desk">
<form class="search" onsubmit="window.open('https://www.google.com/search?q='+encodeURIComponent(this.q.value));return false"><span>G</span><input name="q" placeholder="Google'da Ara"></form>
<form class="search" onsubmit="window.open('https://www.perplexity.ai/search?q='+encodeURIComponent(this.q.value));return false"><span>✦</span><input name="q" placeholder="AI'ya Sor"></form>
<div class="icons">
<div class="ico" onclick="go('mirror')"><b>▣</b><span>Yansıtma</span></div>
<div class="ico p" onclick="go('audio')"><b>♪</b><span>Ses PC</span></div>
<div class="ico d" onclick="go('dexora')"><b>D</b><span>Dexora</span></div>
<div class="ico g" onclick="go('virtual')"><b>⧉</b><span>Masaüstü</span></div>
</div>
<div class="widgets">
<div class="clock"><div class="hand hh" id="hh"></div><div class="hand mh" id="mh"></div><div class="hand sh" id="sh"></div><div class="dot"></div></div>
<div class="media"><div class="art">♫</div><div><b style="font-size:13.5px">Android Medya</b><div style="font-size:11.5px;color:#b8c6f2;margin-bottom:4px" id="devlbl">Telefon bekleniyor…</div>
<div class="mbtns"><button onclick="key(88)">⏮</button><button class="play" onclick="key(85)">▶</button><button onclick="key(87)">⏭</button></div></div></div>
</div>
<div class="toast" id="toast">Telefonu USB ile bağla · Ses &amp; Görüntü gömülü motorla hazır</div>
<div class="bar">
<div class="grp"><button class="tb" onclick="key(3)" title="Ana Ekran">⌂</button><button class="tb" onclick="key(4)" title="Geri">‹</button><button class="tb" onclick="key(187)" title="Son Uygulamalar">▢</button><button class="tb" onclick="go('off')" title="Ekranı Kapat">⏻</button></div>
<button class="tb" onclick="go('dexora')" style="background:linear-gradient(135deg,#0D6EFD,#00b4ff);padding:8px 16px">⊞ Uygulamalar</button>
<div class="grp"><span class="tb" id="bat">🔋 --%</span><span class="tb" id="clk" style="font-size:11.5px">--:--</span><button class="tb" onclick="document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen()">⛶</button></div>
</div></div>
<script>
function hands(){const d=new Date(),s=d.getSeconds(),m=d.getMinutes()+s/60,h=(d.getHours()%12)+m/60;
hh.style.transform=`rotate(${h*30}deg)`;mh.style.transform=`rotate(${m*6}deg)`;sh.style.transform=`rotate(${s*6}deg)`;
clk.textContent=d.toLocaleTimeString('tr-TR',{hour:'2-digit',minute:'2-digit'});}
hands();setInterval(hands,1000);
async function tick(){const x=await (await fetch('/api/state')).json();
bat.textContent='🔋 '+(x.battery!==null?x.battery+'%':'--%');
devlbl.textContent=x.serial?('Bağlı: '+x.serial):'USB telefon bekleniyor…';}
async function go(m){const r=await (await fetch('/api/start?m='+m,{method:'POST'})).json();toast.textContent=r.msg;}
async function key(k){await fetch('/api/key?k='+k,{method:'POST'});}
tick();setInterval(tick,3000);
</script></body></html>"""

class H(http.server.BaseHTTPRequestHandler):
    def _j(self,o):
        b=json.dumps(o).encode();self.send_response(200);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
    def do_GET(self):
        if self.path=="/":
            b=HTML.encode();self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8");self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
        elif self.path=="/api/state":
            s=get_dev();self._j({"serial":s,"battery":battery_pct(s)})
        else: self.send_error(404)
    def do_POST(self):
        u=urllib.parse.urlparse(self.path);q=urllib.parse.parse_qs(u.query)
        if u.path=="/api/start": ok,msg=launch_engine(q.get("m",["mirror"])[0]);self._j({"ok":ok,"msg":msg})
        elif u.path=="/api/key":
            s=get_dev()
            if s: adb(["-s",s,"shell","input","keyevent",q.get("k",["85"])[0]],2)
            self._j({"ok":bool(s)})
        else: self.send_error(404)
    def log_message(self,*a): pass

def open_win(url):
    time.sleep(0.5)
    for exe in (shutil.which("msedge"),r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",shutil.which("chromium"),shutil.which("google-chrome")):
        if exe and os.path.exists(exe): subprocess.Popen([exe,f"--app={url}","--window-size=1200,720"]); return
    webbrowser.open(url)

if __name__=="__main__":
    srv=http.server.ThreadingHTTPServer(("127.0.0.1",PORT),H)
    threading.Thread(target=open_win,args=(f"http://127.0.0.1:{PORT}",),daemon=True).start()
    srv.serve_forever()
