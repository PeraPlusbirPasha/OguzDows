/* ============ UMAY: Virüs Avcıları — Temalı arka planlar + canlı ortam ============ */
/* Uzak (0.3x) ve yakin (0.6x) paralaks katmanlari, ekran-uzayi canlı parçaciklar. */

function vgrad(g, w, h, stops) {
  const grad = g.createLinearGradient(0, 0, 0, h);
  for (const [p, col] of stops) grad.addColorStop(p, col);
  g.fillStyle = grad;
  g.fillRect(0, 0, w, h);
}

const Backgrounds = (() => {
  const W = 384, H = 216;
  const cache = {};

  function skyLine(g, y, col) { g.fillStyle = col; g.fillRect(0, y, W, H - y); }

  function makeFar(theme) {
    const c = makeCanvas(W, H);
    const g = c.getContext('2d');
    const R = (a, b) => a + Math.random() * (b - a);

    if (theme === 'city') {
      vgrad(g, W, H, [[0, '#0b0b26'], [0.6, '#1c1c48'], [1, '#2c2c5e']]);
      // yıldızlar
      g.fillStyle = '#ffffff';
      for (let i = 0; i < 40; i++) { const x = Math.random() * W, y = Math.random() * 120; g.globalAlpha = 0.3 + Math.random() * 0.7; g.fillRect(x, y, 1, 1); }
      g.globalAlpha = 1;
      // ay
      g.fillStyle = '#f5f0d8'; g.fillRect(310, 24, 22, 22);
      g.fillStyle = '#d8d0b0'; g.fillRect(316, 28, 5, 5); g.fillRect(322, 36, 4, 4); g.fillRect(312, 38, 3, 3);
      // uzak binalar
      for (let x = 0; x < W;) {
        const bw = 18 + Math.floor(Math.random() * 22);
        const bh = 40 + Math.random() * 70;
        g.fillStyle = '#191938'; g.fillRect(x, H - bh, bw, bh);
        for (let wy = H - bh + 4; wy < H - 6; wy += 7)
          for (let wx = x + 3; wx < x + bw - 4; wx += 6)
            if (Math.random() < 0.4) { g.fillStyle = Math.random() < 0.7 ? '#ffd76a' : '#3ef2e0'; g.fillRect(wx, wy, 3, 4); }
        x += bw + 2;
      }
    }

    if (theme === 'ice') {
      vgrad(g, W, H, [[0, '#8fd4f2'], [0.55, '#cfeefb'], [1, '#f2fbff']]);
      // aurora
      g.globalAlpha = 0.35;
      for (let i = 0; i < 4; i++) {
        g.fillStyle = ['#5ae08a', '#3ef2e0', '#b45ae0', '#ff8ad0'][i];
        g.beginPath();
        g.moveTo(0, 18 + i * 12);
        for (let x = 0; x <= W; x += 24) g.lineTo(x, 18 + i * 12 + Math.sin(x / 40 + i) * 8);
        g.lineTo(W, 34 + i * 12); g.lineTo(0, 34 + i * 12);
        g.fill();
      }
      g.globalAlpha = 1;
      // günes + kar dağları
      g.fillStyle = '#ffffff'; g.fillRect(330, 26, 26, 26);
      g.fillStyle = '#bfe0f0';
      g.beginPath(); g.moveTo(0, 130); g.lineTo(70, 60); g.lineTo(150, 130); g.fill();
      g.beginPath(); g.moveTo(100, 130); g.lineTo(190, 45); g.lineTo(290, 130); g.fill();
      g.fillStyle = '#ffffff';
      g.beginPath(); g.moveTo(60, 70); g.lineTo(70, 60); g.lineTo(82, 72); g.lineTo(74, 70); g.fill();
      g.beginPath(); g.moveTo(178, 58); g.lineTo(190, 45); g.lineTo(204, 60); g.lineTo(192, 57); g.fill();
      skyLine(g, 130, '#dff3ff');
    }

    if (theme === 'volcano') {
      vgrad(g, W, H, [[0, '#1a0a14'], [0.5, '#3a1020'], [1, '#5a1820']]);
      // yıldızlar
      g.fillStyle = '#ffb0a0';
      for (let i = 0; i < 30; i++) { g.globalAlpha = 0.2 + Math.random() * 0.5; g.fillRect(Math.random() * W, Math.random() * 90, 1, 1); }
      g.globalAlpha = 1;
      // yanardağ
      g.fillStyle = '#2a1018';
      g.beginPath(); g.moveTo(220, 160); g.lineTo(290, 40); g.lineTo(330, 40); g.lineTo(400, 160); g.fill();
      g.fillStyle = '#ff6a1a'; g.fillRect(288, 42, 44, 6);
      g.fillStyle = '#ffd76a'; g.fillRect(296, 42, 28, 4);
      // lav akmasi
      g.fillStyle = 'rgba(255,106,26,0.7)';
      g.fillRect(302, 48, 6, 30); g.fillRect(316, 48, 4, 22);
      // uzak kayalıklar
      g.fillStyle = '#241018';
      g.beginPath(); g.moveTo(0, 160); g.lineTo(40, 110); g.lineTo(90, 160); g.fill();
      g.beginPath(); g.moveTo(90, 160); g.lineTo(140, 120); g.lineTo(200, 160); g.fill();
      skyLine(g, 160, '#331420');
    }

    if (theme === 'forest') {
      vgrad(g, W, H, [[0, '#0e4a4a'], [0.5, '#1e7a6a'], [1, '#3aa87a']]);
      // günes
      g.fillStyle = '#fff3c0'; g.fillRect(40, 26, 24, 24);
      g.fillStyle = 'rgba(255,243,192,0.3)'; g.fillRect(34, 20, 36, 36);
      // uzak agaç katmanı
      g.fillStyle = '#14483e';
      for (let x = 0; x < W; x += 14) {
        const th = 50 + ((x * 37) % 30);
        g.beginPath(); g.moveTo(x, 150); g.lineTo(x + 7, 150 - th); g.lineTo(x + 14, 150); g.fill();
      }
      skyLine(g, 150, '#1e5a48');
    }

    // desert
    if (theme === 'desert') {
      vgrad(g, W, H, [[0, '#2a1440'], [0.45, '#8a3a5a'], [0.75, '#e07a4a'], [1, '#f5c070']]);
      // günes
      g.fillStyle = '#ffd76a'; g.fillRect(300, 60, 34, 34);
      g.fillStyle = 'rgba(255,215,106,0.35)'; g.fillRect(292, 52, 50, 50);
      // uzak kum tepeleri
      g.fillStyle = '#b06a3a';
      g.beginPath(); g.moveTo(0, 170); g.quadraticCurveTo(60, 120, 140, 165); g.quadraticCurveTo(210, 200, 300, 150); g.lineTo(384, 175); g.lineTo(384, 216); g.lineTo(0, 216); g.fill();
      g.fillStyle = '#8a4a28';
      g.beginPath(); g.moveTo(40, 190); g.quadraticCurveTo(140, 150, 230, 185); g.quadraticCurveTo(310, 210, 384, 180); g.lineTo(384, 216); g.lineTo(40, 216); g.fill();
      skyLine(g, 170, '#c98a4a');
    }

    return c;
  }

  function makeNear(theme) {
    const c = makeCanvas(W, H);
    const g = c.getContext('2d');

    if (theme === 'city') {
      g.fillStyle = '#12122e';
      for (let x = 4; x < W; x += 42) {
        const bw = 26, bh = 60 + ((x * 53) % 50);
        g.fillRect(x, H - bh, bw, bh);
        // anten
        g.fillRect(x + bw / 2 - 1, H - bh - 10, 2, 10);
        g.fillStyle = '#ff3c6a'; g.fillRect(x + bw / 2 - 1, H - bh - 12, 2, 2);
        g.fillStyle = '#12122e';
        // pencere siralari
        for (let wy = H - bh + 8; wy < H - 8; wy += 12) {
          g.fillStyle = 'rgba(255,215,106,0.5)';
          for (let wx = x + 4; wx < x + bw - 4; wx += 7) if ((wx + wy) % 3 === 0) g.fillRect(wx, wy, 3, 5);
          g.fillStyle = '#12122e';
        }
      }
    }

    if (theme === 'ice') {
      g.fillStyle = '#a8d8ec';
      for (let x = 0; x < W; x += 60) {
        const hh = 30 + ((x * 31) % 26);
        g.beginPath(); g.moveTo(x, H); g.lineTo(x + 20, H - hh); g.lineTo(x + 44, H); g.fill();
      }
      g.fillStyle = '#ffffff';
      for (let x = 0; x < W; x += 60) { g.beginPath(); g.moveTo(x + 16, H - (30 + ((x * 31) % 26)) + 8); g.lineTo(x + 20, H - (30 + ((x * 31) % 26))); g.lineTo(x + 25, H - (30 + ((x * 31) % 26)) + 8); g.fill(); }
      // buglas misirse
      g.fillStyle = '#8fcbe8';
      for (let x = 30; x < W; x += 90) { g.fillRect(x, H - 26, 3, 26); g.fillRect(x - 2, H - 30, 7, 4); g.fillRect(x - 2, H - 22, 7, 3); }
    }

    if (theme === 'volcano') {
      g.fillStyle = '#1c0a12';
      for (let x = 0; x < W; x += 70) {
        const hh = 40 + ((x * 47) % 40);
        g.beginPath(); g.moveTo(x, H); g.lineTo(x + 30, H - hh); g.lineTo(x + 60, H); g.fill();
        // iç lav sizzması
        if ((x * 7) % 3 === 0) { g.fillStyle = '#ff6a1a'; g.fillRect(x + 26, H - 8, 8, 8); g.fillStyle = '#1c0a12'; }
      }
    }

    if (theme === 'forest') {
      g.fillStyle = '#0e3a30';
      for (let x = 8; x < W; x += 52) {
        const th = 60 + ((x * 41) % 40);
        g.fillRect(x + 12, H - th * 0.5, 8, th * 0.5); // govde
        g.beginPath(); g.arc(x + 16, H - th * 0.6, 22, 0, 7); g.fill();
        g.beginPath(); g.arc(x + 4, H - th * 0.5, 14, 0, 7); g.fill();
        g.beginPath(); g.arc(x + 28, H - th * 0.5, 14, 0, 7); g.fill();
      }
    }

    if (theme === 'desert') {
      g.fillStyle = '#9a5a2e';
      for (let x = 20; x < W; x += 84) {
        const hh = 24 + ((x * 29) % 20);
        g.fillRect(x, H - hh, 5, hh); // kaktüs
        g.fillRect(x - 4, H - hh + 6, 4, 3); g.fillRect(x - 4, H - hh + 6, 2, 7);
        g.fillRect(x + 5, H - hh + 10, 4, 3); g.fillRect(x + 7, H - hh + 10, 2, 6);
      }
      g.fillStyle = 'rgba(245,192,112,0.5)';
      for (let i = 0; i < 8; i++) g.fillRect((i * 53) % W, H - 14 - ((i * 29) % 40), 2, 1);
    }

    return c;
  }

  function get(theme) {
    if (!cache[theme]) cache[theme] = { far: makeFar(theme), near: makeNear(theme) };
    return cache[theme];
  }

  /* ---- Canli ortam parçaclklari (ekran uzayi, camX'e göre kintar) ---- */
  function drawAmbient(ctx, theme, t, camX) {
    ctx.save();
    if (theme === 'city') {
      ctx.font = '8px monospace';
      for (let i = 0; i < 18; i++) {
        const x = ((i * 97 + t * 12) % (W + 20)) - 10;
        const y = ((i * 61 + t * 20) % (H + 10)) - 5;
        ctx.fillStyle = i % 2 ? 'rgba(62,242,224,0.5)' : 'rgba(255,79,154,0.5)';
        ctx.fillText(i % 3 === 0 ? '1' : (i % 3 === 1 ? '0' : '{ }'), x, y);
      }
    }
    if (theme === 'ice') {
      for (let i = 0; i < 26; i++) {
        const x = ((i * 83 - t * (14 + (i % 5) * 6)) % (W + 10));
        const y = ((i * 47 + t * (10 + (i % 3) * 8)) % (H + 10));
        ctx.fillStyle = 'rgba(255,255,255,0.8)';
        ctx.fillRect(x < 0 ? x + W + 10 : x, y, 1, 2);
      }
    }
    if (theme === 'volcano') {
      for (let i = 0; i < 22; i++) {
        const x = ((i * 71 + Math.sin(t * 0.02 + i) * 12) % (W + 10));
        const y = H - ((i * 53 + t * (18 + (i % 4) * 8)) % (H + 10));
        ctx.fillStyle = i % 3 ? 'rgba(255,106,26,0.8)' : 'rgba(255,215,106,0.9)';
        ctx.fillRect(x < 0 ? x + W + 10 : x, y, 1, 2);
      }
    }
    if (theme === 'forest') {
      for (let i = 0; i < 16; i++) {
        const x = (i * 61 + Math.sin(t * 0.01 + i * 2) * 20 + W) % W;
        const y = 60 + ((i * 43) % 120) + Math.sin(t * 0.03 + i) * 8;
        const a = 0.3 + 0.7 * Math.abs(Math.sin(t * 0.04 + i * 1.7));
        ctx.fillStyle = 'rgba(255,240,160,' + a.toFixed(2) + ')';
        ctx.fillRect(x, y, 1, 2);
        ctx.fillStyle = 'rgba(255,240,160,' + (a * 0.3).toFixed(2) + ')';
        ctx.fillRect(x - 1, y - 1, 3, 3);
      }
    }
    if (theme === 'desert') {
      for (let i = 0; i < 20; i++) {
        const x = W - ((i * 89 + t * (30 + (i % 4) * 14)) % (W + 20));
        const y = 40 + ((i * 37) % 150);
        ctx.fillStyle = 'rgba(245,215,154,0.45)';
        ctx.fillRect(x, y, 6, 1);
      }
    }
    ctx.restore();
  }

  return { get, drawAmbient, W, H };
})();
