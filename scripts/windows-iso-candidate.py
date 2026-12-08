"""User-side gh authentication; build test images only, never publishes a release."""
import argparse,hashlib,json,os,subprocess,sys,tempfile,time
from pathlib import Path
ROOT=Path(__file__).resolve().parent
REPO='PeraPlusbirPasha/OguzDows';BRANCH='oguzkopru-v23-sd31-aday'
STATE=ROOT/'DERLEME-DURUMU.json'
def run(args,cwd=None,capture=False,env=None):
 p=subprocess.run(args,cwd=cwd,env=env,check=True,stdout=subprocess.PIPE if capture else None)
 return p.stdout.decode('utf-8').strip() if capture else None
def file_sha(path):
 h=hashlib.sha256()
 with path.open('rb') as f:
  for part in iter(lambda:f.read(1024*1024),b''):h.update(part)
 return h.hexdigest()
def api(path,env):return json.loads(run(['gh','api',path],capture=True,env=env))
def main():
 parser=argparse.ArgumentParser();g=parser.add_mutually_exclusive_group(required=True)
 for option in ['baslat','durum','indir','kontrol']:g.add_argument('--'+option,action='store_true')
 args=parser.parse_args();manifest=json.loads((ROOT/'paket.json').read_text(encoding='utf-8'))
 for name,digest in manifest['files'].items():
  if file_sha(ROOT/name)!=digest:raise SystemExit('Paket bozuk: '+name)
 env=os.environ.copy();env.update(PYTHONUTF8='1',PYTHONIOENCODING='utf-8',GIT_CONFIG_COUNT='1',GIT_CONFIG_KEY_0='core.autocrlf',GIT_CONFIG_VALUE_0='false')
 if args.kontrol:
  print('Paket butunlugu dogru; kaynak:',manifest['source_revision']);return
 run(['gh','auth','status'],env=env)
 revision=manifest['source_revision']
 if args.baslat:
  print('Bu kaynak, SD duzeltmesi ve DEVAM EDEN OguzKopru calismasidir. Tam 2.3 degildir. Mevcut urun kimligi 2.2; aday imajlar AYRI BRANCH/ARTIFACT olarak derlenir. Release, main ve site degismez.')
  if not api('repos/'+REPO,env).get('permissions',{}).get('push'):raise SystemExit('Repo yazma yetkisi gerekli.')
  with tempfile.TemporaryDirectory(prefix='oguzdows-sd31-',ignore_cleanup_errors=True) as work:
   run(['git','clone','--no-checkout','https://github.com/'+REPO+'.git',work],env=env)
   run(['git','fetch',str(ROOT/'OguzDows-sd31.bundle'),'HEAD:refs/heads/'+BRANCH],work,env=env)
   run(['git','checkout',BRANCH],work,env=env)
   if run(['git','rev-parse','HEAD'],work,True,env)!=revision:raise SystemExit('Kaynak kimligi farkli.')
   run(['git','-c','credential.helper=','-c','credential.helper=!gh auth git-credential','push','origin','HEAD:refs/heads/'+BRANCH],work,env=env)
  state={'source_revision':revision,'branch':BRANCH,'runs':{}}
  if STATE.exists():
   state=json.loads(STATE.read_text(encoding='utf-8'))
   if state['source_revision']!=revision:raise SystemExit('Durum dosyasi baska kaynaga ait; uzerine yazilmadi.')
  for workflow,fields in [('main.yml',['target=pc']),('raspberrypi.yml',['architecture=both'])]:
   # Reuse a same-source run, including a failed one, rather than silently
   # dispatching expensive duplicate builds on every retry.
   existing=api('repos/'+REPO+'/actions/workflows/'+workflow+'/runs?branch='+BRANCH+'&event=workflow_dispatch&per_page=50',env)['workflow_runs']
   found=next((r for r in existing if r['head_sha']==revision),None)
   if found is None:
    command=['gh','workflow','run',workflow,'--repo',REPO,'--ref',BRANCH]
    for field in fields:command+=['-f',field]
    run(command,env=env)
    for attempt in range(15):
     runs=api('repos/'+REPO+'/actions/workflows/'+workflow+'/runs?branch='+BRANCH+'&event=workflow_dispatch&per_page=50',env)['workflow_runs']
     found=next((r for r in runs if r['head_sha']==revision),None)
     if found:break
     time.sleep(2)
   if found is None:raise SystemExit('Dispatch gonderildi fakat run henuz listelenmedi. Ayni komutu tekrar calistir; kaynak eslesirse tekrar derleme baslatilmaz.')
   state['runs'][workflow]={'id':found['id'],'url':found['html_url']};STATE.write_text(json.dumps(state,indent=2),encoding='utf-8')
   print(workflow,found['html_url'],flush=True)
  print('PC amd64/i386 ISO ve Pi armhf/arm64 IMG isleri GitHub Actions tarafinda. Durum: python .\\ISO-DERLE.py --durum')
  return
 if not STATE.exists():raise SystemExit('Once --baslat calistir.')
 state=json.loads(STATE.read_text(encoding='utf-8'))
 for name,item in state['runs'].items():
  value=api('repos/'+REPO+'/actions/runs/'+str(item['id']),env)
  if value['head_sha']!=revision:raise SystemExit('Run kaynak kimligi uyusmuyor.')
  print(name,value['status'],value.get('conclusion'),value['html_url'])
  if args.indir:
   if value['status']!='completed' or value.get('conclusion')!='success':raise SystemExit('Basarili bitmemis run indirilmedi. --durum ile takip et.')
   out=ROOT/'ISO-VE-IMG-SONUCLARI'/str(item['id']);out.mkdir(parents=True,exist_ok=True)
   run(['gh','run','download',str(item['id']),'--repo',REPO,'--dir',str(out)],env=env)
   records={str(p.relative_to(out)):file_sha(p) for p in out.rglob('*') if p.is_file()}
   (out/'INDIRILEN-SHA256.json').write_text(json.dumps(records,indent=2,ensure_ascii=False),encoding='utf-8')
   print('Artifact dosyalari indirildi:',out)
if __name__=='__main__':
 try:main()
 except FileNotFoundError as e:raise SystemExit('Gerekli program/dosya yok: '+str(e)+'. Git, GitHub CLI (gh), Python kurulu olmali.')
 except subprocess.CalledProcessError as e:raise SystemExit('Komut durdu; kod '+str(e.returncode)+'. Force push/yayin yapilmadi; hata ciktisini paylas.')
