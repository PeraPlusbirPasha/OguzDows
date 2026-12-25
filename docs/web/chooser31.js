document.addEventListener('DOMContentLoaded', () => {
  const m = document.getElementById('dx-modal');
  if (!m) return;
  const title = m.querySelector('[data-dx-title]');
  const body = m.querySelector('[data-dx-opts]');
  const DATA = {
    pc: ['PC / Laptop — Ne indirmek istiyorsun?', [
      ['OğuzDows 3.1.2 amd64 ISO (Dexora gömülü)', 'https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v3.1.2-devrim/OguzDows-amd64.iso'],
      ['OğuzDows 3.1.2 i386 ISO (32 bit)', 'https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v3.1.2-devrim/OguzDows-i386.iso'],
      ['Dexora v1.0.0 — Windows x64 (.zip)', 'https://github.com/PeraPlusbirPasha/OguzDows/releases/download/dexora-v1.0.0/OguzDows-Dexora-Windows-x64.zip'],
      ['Dexora v1.0.0 — Linux x64 (.deb)', 'https://github.com/PeraPlusbirPasha/OguzDows/releases/download/dexora-v1.0.0/oguzdows-dexora_1.0.0_amd64.deb']
    ]],
    phone: ['Mobil / Android — Ne indirmek istiyorsun?', [
      ['Native Launcher v3.1.2 (8.4 MiB · 5 izin)', 'https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v3.1.2-devrim/app-debug.apk'],
      ['Dexora v1.0.0 Masaüstü İstemcisi', '/OguzDows/dexora/']
    ]],
    pi: ['Raspberry Pi — Ne indirmek istiyorsun?', [
      ['Pi armhf (Zero / Pi 1 / 2)', '/OguzDows/indir/'],
      ['Pi arm64 (Pi 3 / 4 / 400 / 5)', '/OguzDows/indir/'],
      ['Dexora Linux & Terminal Rehberi', '/OguzDows/dexora/']
    ]],
    cep: ['Cardputer ADV — Ne indirmek istiyorsun?', [
      ['OğuzDows Cep Firmware & Yükleyici', '/OguzDows/cardputer/#kurulum']
    ]]
  };
  document.querySelectorAll('[data-dx-open]').forEach(btn => {
    btn.addEventListener('click', () => {
      const item = DATA[btn.dataset.dxOpen];
      if (!item) return;
      title.textContent = item[0];
      body.innerHTML = item[1].map(([t, h]) => `<a href="${h}"><strong>${t}</strong><span>→</span></a>`).join('');
      m.showModal();
    });
  });
  m.querySelector('[data-dx-close]')?.addEventListener('click', () => m.close());
  m.addEventListener('click', e => { if (e.target === m) m.close(); });
});
