import base64,hashlib,re,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Rc29Site(unittest.TestCase):
 def test_frozen_installer(self):
  p=ROOT/'docs/cardputer/rc29/kur.html';s=p.read_text();b=base64.b64decode(re.search('id="fw-b64">(.*?)</script>',s,re.S)[1]);self.assertEqual(hashlib.sha256(b).hexdigest(),'55f519fd63eedd219000c82a4fc04d8313838ad82459a0ab888eae84d9bb6b56');self.assertIn('id="consent"',s);self.assertIn('Fiziksel Cardputer testi yok',s)
 def test_integrated_installer(self):
  s=(ROOT/'docs/cardputer/index.html').read_text(encoding='utf-8');self.assertIn('id="rc29"',s);self.assertIn('id="flashBtn"',s);self.assertIn('id="fw-b64"',s);self.assertIn('id="consent"',s);self.assertNotIn('data-local-flasher',s);self.assertNotIn('Otomatik doğrulanmış kurulum',s);self.assertNotIn('<iframe',s)
 def test_guide_and_limits(self):
  md=(ROOT/'release/cardputer-rc29/KURULUM-VE-TUSLAR.md').read_text();self.assertEqual(md,(ROOT/'docs/cardputer/rc29/KURULUM-VE-TUSLAR.md').read_text())
  for key in ['Ctrl+S','Ctrl+Q','Ctrl+Backspace','Alt','Opt','G0','0x0','NVS','6144','352','16.256']:self.assertIn(key,md)
  s=(ROOT/'docs/cardputer/rc29/rehber.html').read_text();self.assertIn('lang="tr"',s);self.assertIn('kur.html',s);self.assertNotIn('<script',s)
