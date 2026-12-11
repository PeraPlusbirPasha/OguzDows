import base64,hashlib,re,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Rc29Site(unittest.TestCase):
 def test_frozen_installer(self):
  p=ROOT/'website/assets/rc29-installer.html';s=p.read_text();b=base64.b64decode(re.search('id="fw-b64">(.*?)</script>',s,re.S)[1]);self.assertEqual(hashlib.sha256(b).hexdigest(),'55f519fd63eedd219000c82a4fc04d8313838ad82459a0ab888eae84d9bb6b56');self.assertIn('id="consent"',s);self.assertIn('Fiziksel Cardputer testi yok',s)
 def test_integrated_installer(self):
  s=(ROOT/'docs/cardputer/index.html').read_text(encoding='utf-8');self.assertIn('id="rc41"',s);self.assertIn('id="flashBtn"',s);self.assertIn('id="fw-b64"',s);self.assertIn('id="consent"',s);self.assertNotIn('data-local-flasher',s);self.assertNotIn('Otomatik doğrulanmış kurulum',s);self.assertNotIn('<iframe',s)
 def test_one_install_target_everywhere(self):
  page=(ROOT/'docs/cardputer/index.html').read_text(encoding='utf-8')
  self.assertEqual(page.count('id="flashBtn"'),1);self.assertEqual(page.count('id="kurulum"'),1)
  self.assertNotIn('rc29 yükleyicisini aç',page)
  self.assertIn('id="rehber"',page);self.assertIn('id="teknik"',page)
  legacy=(ROOT/'docs/cardputer/rc29/kur.html').read_text(encoding='utf-8');self.assertNotIn('fw-b64',legacy);self.assertIn('/OguzDows/cardputer/#kurulum',legacy)
  for name in ['index.html','indir/index.html','pc/index.html','raspberry-pi/index.html','telefon/index.html','oguzkopru/index.html','sss/index.html']:
   html=(ROOT/'docs'/name).read_text(encoding='utf-8');self.assertIn('aria-label="Cihaza göre indirme"',html);self.assertIn('/OguzDows/cardputer/#kurulum',html)
  self.assertEqual((ROOT/'docs/indir/index.html').read_text(encoding='utf-8').count('data-cardputer-download'),1)
 def test_current_rc41_firmware(self):
  s=(ROOT/'docs/cardputer/index.html').read_text(encoding='utf-8')
  data=base64.b64decode(re.search('id="fw-b64">(.*?)</script>',s,re.S)[1])
  self.assertEqual(hashlib.sha256(data).hexdigest(),'7b24df10f7f4fe5ce3205e84ee0d34c99e3b0c23cf0aa144f16020f12704de22')
  self.assertIn('Cardputer ADV’ye rc41 yükle',s)
  self.assertIn('Tek adımda indir + kur',s)
  self.assertNotIn('id="source-b64"',s)
  asset=(ROOT/'website/assets/rc41-installer.html').read_text(encoding='utf-8')
  self.assertEqual(hashlib.sha256(base64.b64decode(re.search('id="fw-b64">(.*?)</script>',asset,re.S)[1])).hexdigest(),hashlib.sha256(data).hexdigest())
  # The flasher script's integrity constant must equal the blob the page
  # embeds, otherwise the browser refuses the image before it can flash it.
  js=(ROOT/'docs/web/rc41-integrated.js').read_text(encoding='utf-8')
  fw_sha=re.search(r'const FW_SHA = "([0-9a-f]{64})"',js)[1]
  self.assertEqual(fw_sha,hashlib.sha256(data).hexdigest())
  self.assertNotIn('fwBytes.length !== ',js)
 def test_guide_and_limits(self):
  md=(ROOT/'release/cardputer-rc29/KURULUM-VE-TUSLAR.md').read_text();self.assertEqual(md,(ROOT/'docs/cardputer/rc29/KURULUM-VE-TUSLAR.md').read_text())
  for key in ['Ctrl+S','Ctrl+Q','Ctrl+Backspace','Alt','Opt','G0','0x0','NVS','6144','352','16.256']:self.assertIn(key,md)
  s=(ROOT/'docs/cardputer/rc29/rehber.html').read_text();self.assertIn('lang="tr"',s);self.assertIn('kur.html',s);self.assertNotIn('<script',s)
