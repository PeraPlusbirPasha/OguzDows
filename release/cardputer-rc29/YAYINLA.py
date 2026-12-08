#!/usr/bin/env python3
"""Run locally after gh auth login; never accepts or stores a pasted PAT."""
import argparse,hashlib,json,shutil,subprocess,sys,tempfile,time,urllib.request
from pathlib import Path
ROOT=Path(__file__).resolve().parent
REPO='PeraPlusbirPasha/OguzDows'
TAG='cardputer-v0.2.0-rc29'
BRANCH='cardputer-rc29-publication'
BASE='47e431040a33031b2bd9ce18f8a8678446dc95a0'
SOURCE='a4f3ff2'
TITLE='OğuzDows rc29 · Radyo Stack Düzeltmesi · Tek Dosya Yükleyici'
def run(args,cwd=None,capture=False):
 return subprocess.check_output(args,cwd=cwd,text=True).strip() if capture else subprocess.run(args,cwd=cwd,check=True)
def api(path):return json.loads(run(['gh','api',path],capture=True))
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
 parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--yayinla',action='store_true',help='Remote branch/tag/release/main writes explicitly authorized');args=parser.parse_args()
 assets=ROOT/'release-assets';bundle=ROOT/'OguzDows-rc29.bundle';manifest=ROOT/'paket-sha256.json'
 if not manifest.is_file():raise SystemExit('Bu komut, hazırlanmış yayın ZIP’i açıldıktan sonra çalıştırılır; gerekli paket-sha256.json yok.')
 expected=json.loads(manifest.read_text())
 for name,h in expected.items():
  p=ROOT/name
  if not p.is_file() or digest(p)!=h:raise SystemExit('Paket bütünlüğü geçersiz: '+name)
 print('Paket bütünlüğü geçti. Plan:')
 print('1. GitHub yazma yetkisini ve main commit’ini doğrula; var olan tag/release’i EZME.')
 print('2. Hazırlanmış kaynak+site dalını yükle; exact firmware kaynağını rc29 tag’i yap.')
 print('3. Draft prerelease aç; dosyaları tekrar indirerek baytlarını doğrula.')
 print('4. Ön sürümü yayınla (latest=false); main’i yalnız fast-forward güncelle.')
 print('5. Pages HTTPS yükleyicisinin SHA-256’sını kontrol et. Fiziksel test iddiası yok.')
 if not args.yayinla:
  print('\nHenüz GitHub’a hiçbir şey yazılmadı. Yayınlamak için: python YAYINLA.py --yayinla');return
 for tool in ['git','gh']:
  if not shutil.which(tool):raise SystemExit(tool+' gerekli; önce kur.')
 run(['gh','auth','status','--hostname','github.com'])
 meta=api('repos/'+REPO)
 if not meta.get('permissions',{}).get('push'):raise SystemExit('Bu hesap repoya yazamıyor. Yetkili hesapla gh auth login yap; token’ı sohbetle paylaşma.')
 if api('repos/'+REPO+'/git/ref/heads/main')['object']['sha']!=BASE:raise SystemExit('main hazırlıktan sonra değişmiş. Güvenlik için duruldu; main üzerine yazılmadı. Paketi yeniden bazla/PR ile incele.')
 if run(['git','ls-remote','https://github.com/'+REPO+'.git','refs/tags/'+TAG],capture=True):raise SystemExit('rc29 tag’i zaten var; mevcut yayın DEĞİŞTİRİLMEDİ.')
 work=ROOT/'work-repo'
 if work.exists():raise SystemExit('work-repo zaten var. Önce önceki işlemin remote durumunu kontrol et; bu araç var olan yayını otomatik ezmez.')
 run(['git','clone','--no-checkout','https://github.com/'+REPO+'.git',str(work)])
 run(['git','config','credential.helper',''],work);run(['git','config','--add','credential.helper','!gh auth git-credential'],work)
 run(['git','fetch',str(bundle),'HEAD:refs/heads/'+BRANCH],work)
 run(['git','checkout',BRANCH],work)
 if run(['git','rev-parse','origin/main'],work,True)!=BASE:raise SystemExit('main değişmiş; duruldu.')
 run(['git','merge-base','--is-ancestor',BASE,'HEAD'],work)
 site_head=run(['git','rev-parse','HEAD'],work,True);source=run(['git','rev-parse',SOURCE],work,True)
 # All local static tests run before any push. No firmware rebuild/repacking.
 run([sys.executable,'website/build.py','--check'],work)
 run([sys.executable,'-m','unittest','discover','-s','tests','-p','test_website_rc29.py'],work)
 run([sys.executable,'-m','unittest','discover','-s','tests','-p','test_cardputer_website.py'],work)
 if run(['git','ls-remote','origin','refs/heads/'+BRANCH],work,True):raise SystemExit('Yayın dalı zaten var; otomatik üzerine yazılmadı.')
 run(['git','push','origin','HEAD:refs/heads/'+BRANCH],work)
 run(['git','tag',TAG,source],work);run(['git','push','origin','refs/tags/'+TAG],work)
 files=sorted(p for p in assets.iterdir() if p.is_file())
 run(['gh','release','create',TAG,'--repo',REPO,'--draft','--prerelease','--latest=false','--verify-tag','--title',TITLE,'--notes-file',str(ROOT/'RELEASE-NOTES.md')]+[str(p) for p in files],work)
 receipt=api('repos/'+REPO+'/releases/tags/'+TAG)
 if not receipt.get('draft') or not receipt.get('prerelease'):raise SystemExit('Draft ön sürüm doğrulanamadı; main değiştirilmedi.')
 if {x['name'] for x in receipt['assets']}!={p.name for p in files}:raise SystemExit('Release dosya listesi farklı; draft olarak bırakıldı.')
 with tempfile.TemporaryDirectory() as tmp:
  run(['gh','release','download',TAG,'--repo',REPO,'--dir',tmp],work)
  for p in files:
   if digest(Path(tmp)/p.name)!=digest(p):raise SystemExit('İndirilen release dosyası farklı: '+p.name+'; draft olarak bırakıldı.')
 # Never promote RC over the PC/Pi/Android stable latest release.
 run(['gh','release','edit',TAG,'--repo',REPO,'--draft=false','--prerelease','--latest=false'],work)
 # Push is fast-forward only; if someone changed main, do not overwrite it.
 run(['git','push','origin','HEAD:refs/heads/main'],work)
 print('\nGitHub ön sürümü yayınlandı: https://github.com/'+REPO+'/releases/tag/'+TAG)
 print('main site commit’i:',site_head,'; Pages dağıtımı bekleniyor.')
 site='https://peraplusbirpasha.github.io/OguzDows/cardputer/rc29/kur.html';h=digest(assets/'OguzDows-Cardputer-ADV-rc29-Radyo-Stack-Duzeltme.html')
 for attempt in range(24):
  try:
   req=urllib.request.Request(site+'?v='+site_head[:12],headers={'Cache-Control':'no-cache'})
   with urllib.request.urlopen(req,timeout=15) as r:actual=hashlib.sha256(r.read()).hexdigest()
   if actual==h:
    print('Canlı Pages yükleyicisi HTTP200 ve SHA-256 ile doğrulandı:',site);return
  except Exception:pass
  time.sleep(10)
 print('Release ve main güncellendi; canlı Pages henüz doğrulanamadı. Actions / Pages deployment durumunu kontrol et; bu mesaj site yayını başarı iddiası değildir.')
if __name__=='__main__':
 try:main()
 except subprocess.CalledProcessError as e:raise SystemExit('Komut başarısız (kod '+str(e.returncode)+'). Mevcut remote durumunu incele; araç hiçbir ref’i force-push ile ezmez.')
