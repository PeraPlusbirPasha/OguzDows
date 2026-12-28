/* ============ UMAY: Virüs Avcıları — Piksel sprite fabrikası ============ */
/* Tüm grafikler kodla çiziliyor: hiçbir harici resim dosyası yok. */

function makeCanvas(w, h) {
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  return c;
}

/* Satır haritası -> canvas. '.' şeffaf. */
function px(rows, pal) {
  const h = rows.length, w = rows[0].length;
  const c = makeCanvas(w, h);
  const g = c.getContext('2d');
  for (let y = 0; y < h; y++) {
    const row = rows[y];
    for (let x = 0; x < w; x++) {
      const ch = row[x];
      if (ch === '.' || ch === ' ') continue;
      g.fillStyle = pal[ch] || '#ff00ff';
      g.fillRect(x, y, 1, 1);
    }
  }
  return c;
}

function flipH(src) {
  const c = makeCanvas(src.width, src.height);
  const g = c.getContext('2d');
  g.translate(src.width, 0);
  g.scale(-1, 1);
  g.drawImage(src, 0, 0);
  return c;
}

/* Palet değiştirerek aynı sprite'dan yeni renk varyantı üret. */
function recolor(src, map) {
  const c = makeCanvas(src.width, src.height);
  const g = c.getContext('2d');
  g.drawImage(src, 0, 0);
  const img = g.getImageData(0, 0, c.width, c.height);
  const d = img.data;
  const lookup = {};
  for (const k in map) {
    lookup[parseInt(k, 16)] = [parseInt(map[k].slice(1, 3), 16), parseInt(map[k].slice(3, 5), 16), parseInt(map[k].slice(5, 7), 16)];
  }
  const cache = {};
  for (let i = 0; i < d.length; i += 4) {
    if (d[i + 3] === 0) continue;
    const key = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2];
    let nv = cache[key];
    if (!nv) {
      nv = lookup[key] || [d[i], d[i + 1], d[i + 2]];
      cache[key] = nv;
    }
    d[i] = nv[0]; d[i + 1] = nv[1]; d[i + 2] = nv[2];
  }
  g.putImageData(img, 0, 0);
  return c;
}

/* ---------------- OYUNCU ---------------- */
const HERO_ROWS = {
  idle: [
    "................",
    "....CCCCCCCC....",
    "...CHHHHHHHHC...",
    "..CHHHHHHHHHHC..",
    "..CHSSSSSSSSHC..",
    "..CHSEESSSESHC..",
    "..CHSSSSSSSSHC..",
    "...CSSSSSSSSC...",
    "....SSSSSSSS....",
    "..JJJJJJJJJJJ...",
    ".JJJJJJJJJJJJGG.",
    ".jJJJJJJJJJJGGg.",
    ".j.JJJJJJJJJ....",
    "..PPPPPPPPP.....",
    "..PPPP.PPPP.....",
    "..BBBB.BBBB.....",
  ],
  walk1: null, walk2: null, jump: null, fly: null, // asağida türetilir
};
HERO_ROWS.walk1 = HERO_ROWS.idle.slice(0, 13).concat([
  "..PPPPPPPPPP....",
  "..PPPP...PPP....",
  "..BBB....BBB....",
]);
HERO_ROWS.walk2 = HERO_ROWS.idle.slice(0, 13).concat([
  "..PPPPPPPPPP....",
  "...PPPPPPPP.....",
  "...BBB..BBB.....",
]);
HERO_ROWS.jump = HERO_ROWS.idle.slice(0, 13).concat([
  "..PPPPPPPPPP....",
  "...PPPPPPPP.....",
  "...BB....BB.....",
]);
HERO_ROWS.fly = HERO_ROWS.idle.slice(0, 13).concat([
  "..PPPPPPPPPP....",
  "...PPPPPPPP.....",
  "...PP....PP.....",
]);

const HERO_PAL = {
  C: '#3ef2e0', H: '#33245e', S: '#ffcf9e', E: '#202040',
  J: '#ff4f9a', j: '#d63d82', P: '#3b3f7a', B: '#262640',
  G: '#9aa3b2', g: '#5b6472',
};

/* ---------------- DÜŞMANLAR (fabrika) ---------------- */
function makeWalker(pal) {
  const body = [
    "................",
    "....PPPPPPPP....",
    "..PPPPPPPPPPPP..",
    "..PPEEPPPPEEPP..",
    "..PPPPPPPPPPPP..",
    "...PPPPPPPPPP...",
    "....PPPPPPPP....",
  ];
  const f1 = body.concat([
    "..K.K....K.K....",
    "..K.K....K.K....",
  ]);
  const f2 = body.concat([
    "...K.K..K.K.....",
    "...K.K..K.K.....",
  ]);
  return { frames: [px(f1, pal), px(f2, pal)], w: 14, h: 10 };
}

function makeFlyer(pal) {
  const body = [
    "...PPPPPPPPPP...",
    "..PPEEPPPPEEPP..",
    "..PPPPPPPPPPPP..",
    "...PPPPPPPPPP...",
    "....PPPPPPPP....",
    ".....PPPPPP.....",
  ];
  const f1 = [
    "..WW........WW..",
    "...WW......WW...",
  ].concat(body);
  const f2 = body.concat([
    ".WW..PPPPPP..WW.",
    ".WW........WW...",
  ]);
  return { frames: [px(f1, pal), px(f2, pal)], w: 14, h: 10 };
}

function makeTurret(pal) {
  const rows = [
    "......DD........",
    "......DD........",
    "....PPPPPP......",
    "..PPPPPPPPPP....",
    ".PPPPEPPEPPPP...",
    ".PPPPPPPPPPPP...",
    "..KKKKKKKKKK....",
    "..K.K.K.K.K.....",
  ];
  return { frames: [px(rows, pal)], w: 14, h: 12 };
}

function makeTank(pal) {
  const f1 = [
    "....................",
    ".....RRRRRRRRR......",
    "...RRRRRRRRRRRR.....",
    "..RRRRRRRRRRRRRR....",
    "..RREERRRRREERR.....",
    "..RRRDDDDDDRRR.....",
    "..RRRDDDDDDRRR.....",
    "..RRRRRRRRRRRRRR....",
    "...RRRRRRRRRRRR.....",
    "....RRRRRRRRRR......",
    "...RR.RRRRR.RR......",
    "..RR...RR...RR......",
  ];
  const f2 = [
    "....................",
    ".....RRRRRRRRR......",
    "...RRRRRRRRRRRR.....",
    "..RRRRRRRRRRRRRR....",
    "..RREERRRRREERR.....",
    "..RRRDDDDDDRRR.....",
    "..RRRDDDDDDRRR.....",
    "..RRRRRRRRRRRRRR....",
    "...RRRRRRRRRRRR.....",
    "....RRRRRRRRRR......",
    "....RR.RRRR.RR......",
    "...RR...RR...RR.....",
  ];
  return { frames: [px(f1, pal), px(f2, pal)], w: 18, h: 12 };
}

const WALKER_PAL = { P: '#a05ae0', E: '#ffe14a', K: '#5a2a90' };
const FLYER_PAL  = { P: '#e05a9a', E: '#ffe14a', W: '#cfe8ff' };
const TURRET_PAL = { P: '#ff9a3c', E: '#fff3c0', K: '#a05010', D: '#ffffff' };
const TANK_PAL   = { R: '#e04848', D: '#8a2828', E: '#ffd76a' };

const SPRITE_FACTORIES = { walker: makeWalker, flyer: makeFlyer, turret: makeTurret, tank: makeTank };
const SPRITE_PALS = {
  walker: WALKER_PAL, flyer: FLYER_PAL, turret: TURRET_PAL, tank: TANK_PAL,
  // boss varyantlari
  bossCity:    { P: '#ff5da2', E: '#ffffff', K: '#8a2a55' },
  bossIce:     { P: '#7ad9ff', E: '#ffffff', K: '#2a6a9a' },
  bossVolcano: { R: '#ff5a2a', D: '#8a2008', E: '#ffe14a' },
  bossForest:  { P: '#5ae08a', E: '#ffe14a', W: '#eaffea' },
  bossFinal:   { R: '#8a2ad0', D: '#3a0a5a', E: '#ff3c6a' },
};

/* ---------------- EŞYA SPRITE'LARI ---------------- */
const HEART_ROWS = [
  ".RR..RR.",
  "RRRRRRRR",
  "RRRRRRRR",
  ".RRRRRR.",
  "..RRRR..",
  "...RR...",
];

const BIT_ROWS = [
  "..CCCC..",
  ".CWWCCC.",
  "CWCCCCCC",
  "CCCCCCCC",
  "CCCCCCCC",
  ".CCCCCC.",
  "..CCCC..",
  "...CC...",
];

const BULLET_ROWS = [
  ".YY.",
  "YWWY",
  "YYYY",
  ".YY.",
];

const BLOB_ROWS = [
  ".PPPP.",
  "PWPPPP",
  "PPPPPP",
  "PPPPPP",
  ".PPPP.",
  "..PP..",
];

const SPRING_ROWS = [
  "..KKKKKKKKKKKK..",
  "..KWWWWWWWWWWK..",
  "..KKKKKKKKKKKK..",
  ".....K....K.....",
  ".....K....K.....",
  "..KKKKKKKKKKKK..",
];

const BOARD_ROWS = [
  "................",
  "...CCCCCCCCCC...",
  "..CWWCCCCCCWWC..",
  "..CCCCCCCCCCCC..",
  "....KK....KK....",
  "...KKK....KKK...",
];

const CROWN_ROWS = [
  ".Y...YY...Y.",
  ".YY..YY..YY.",
  ".YYYYYYYYYY.",
  "..YYYYYYYY..",
];

/* 5x5 piksel harfler (token kartları) */
const GLYPHS = {
  W: ["W...W", "W...W", "W.W.W", "WW.WW", "W...W"],
  B: ["BBBB.", "B...B", "BBBB.", "B...B", "BBBB."],
  J: ["..JJJ", "...J.", "...J.", "J..J.", ".JJ.."],
  D: ["DDD..", "D...D", "D...D", "D...D", "DDD.."],
};

function makeToken(bg, glyph) {
  const c = makeCanvas(12, 12);
  const g = c.getContext('2d');
  g.fillStyle = bg; g.fillRect(0, 0, 12, 12);
  g.fillStyle = 'rgba(255,255,255,0.18)'; g.fillRect(0, 0, 12, 3);
  g.fillStyle = 'rgba(0,0,0,0.25)'; g.fillRect(0, 9, 12, 3);
  g.fillStyle = '#ffffff';
  for (let y = 0; y < 5; y++)
    for (let x = 0; x < 5; x++)
      if (glyph[y][x] !== '.') g.fillRect(3 + x, 3 + y, 1, 1);
  return c;
}

/* ---------------- TILE'LAR ---------------- */
function hash2(x, y) {
  let h = (x * 374761393 + y * 668265263) | 0;
  h = (h ^ (h >> 13)) * 1274126177;
  h = h ^ (h >> 16);
  return (h >>> 0) / 4294967295;
}

function tileBase(g, w, h, base, top) {
  g.fillStyle = base; g.fillRect(0, 0, w, h);
  g.fillStyle = top; g.fillRect(0, 0, w, 2);
}

function makeGroundTile(theme, variant) {
  const c = makeCanvas(16, 16);
  const g = c.getContext('2d');
  const v = variant;
  switch (theme) {
    case 'city': {
      tileBase(g, 16, 16, '#3d4266', '#4a4f7a');
      g.fillStyle = '#2b2e4a'; g.fillRect(0, 14, 16, 2);
      if (v === 0) { g.fillStyle = '#ffd76a'; g.fillRect(3, 4, 2, 3); }
      else if (v === 1) { g.fillStyle = '#23263f'; g.fillRect(9, 5, 3, 4); g.fillStyle = '#4a4f7a'; g.fillRect(1, 10, 2, 2); }
      else { g.fillStyle = '#3ef2e0'; g.fillRect(11, 3, 1, 2); g.fillStyle = '#23263f'; g.fillRect(4, 8, 2, 2); }
      break;
    }
    case 'ice': {
      tileBase(g, 16, 16, '#bfe6f5', '#f2fbff');
      g.fillStyle = '#9fd0e8'; g.fillRect(0, 13, 16, 3);
      if (v === 0) { g.fillStyle = '#ffffff'; g.fillRect(5, 5, 3, 1); g.fillRect(9, 9, 2, 1); }
      else if (v === 1) { g.fillStyle = '#8fcbe8'; g.fillRect(2, 8, 6, 1); }
      else { g.fillStyle = '#ffffff'; g.fillRect(10, 4, 2, 2); }
      break;
    }
    case 'volcano': {
      tileBase(g, 16, 16, '#3a2430', '#4a2c34');
      g.fillStyle = '#2a1820'; g.fillRect(0, 14, 16, 2);
      if (v === 0) { g.fillStyle = '#ff7a2a'; g.fillRect(3, 6, 4, 1); g.fillRect(6, 7, 1, 2); }
      else if (v === 1) { g.fillStyle = '#5a3038'; g.fillRect(2, 3, 5, 4); }
      else { g.fillStyle = '#ff9a4a'; g.fillRect(9, 10, 2, 1); }
      break;
    }
    case 'forest': {
      tileBase(g, 16, 16, '#6a4a2e', '#4fc94f');
      g.fillStyle = '#3da83d'; g.fillRect(0, 2, 16, 2);
      if (v === 0) { g.fillStyle = '#8a5a38'; g.fillRect(4, 8, 2, 2); g.fillStyle = '#6fe06f'; g.fillRect(10, 0, 2, 2); }
      else if (v === 1) { g.fillStyle = '#8a8f9a'; g.fillRect(9, 9, 3, 3); }
      else { g.fillStyle = '#5ad05a'; g.fillRect(2, 0, 1, 3); g.fillStyle = '#5a3a22'; g.fillRect(12, 12, 2, 2); }
      break;
    }
    default: { // desert
      tileBase(g, 16, 16, '#e8c27a', '#f5d99a');
      g.fillStyle = '#c9a05a'; g.fillRect(0, 14, 16, 2);
      if (v === 0) { g.fillStyle = '#d9b070'; g.fillRect(3, 6, 5, 1); g.fillRect(9, 11, 4, 1); }
      else if (v === 1) { g.fillStyle = '#c9984f'; g.fillRect(8, 4, 2, 2); }
      else { g.fillStyle = '#f5e5b0'; g.fillRect(5, 9, 2, 1); }
    }
  }
  return c;
}

function makePlatTile(theme, thin) {
  const c = makeCanvas(16, 16);
  const g = c.getContext('2d');
  const topH = thin ? 5 : 8;
  let col, dark;
  switch (theme) {
    case 'city': col = '#6a7090'; dark = '#3d4266'; break;
    case 'ice': col = '#dff3ff'; dark = '#8fcbe8'; break;
    case 'volcano': col = '#6a3a3a'; dark = '#3a1c1c'; break;
    case 'forest': col = '#a06a3a'; dark = '#5a3a1e'; break;
    default: col = '#d9b070'; dark = '#a07840';
  }
  g.fillStyle = col; g.fillRect(0, 0, 16, topH);
  g.fillStyle = 'rgba(255,255,255,0.35)'; g.fillRect(0, 0, 16, 1);
  g.fillStyle = dark; g.fillRect(0, topH, 16, 2);
  if (!thin) { g.fillStyle = dark; g.fillRect(2, topH + 2, 3, 2); g.fillRect(11, topH + 2, 3, 2); }
  return c;
}

function makeSpikeTile() {
  const c = makeCanvas(16, 16);
  const g = c.getContext('2d');
  g.fillStyle = '#9aa3b2';
  for (let i = 0; i < 4; i++) {
    const bx = i * 4;
    g.fillRect(bx + 1, 12, 2, 4);
    g.fillRect(bx + 1, 8, 2, 2);
    g.fillRect(bx + 2, 4, 1, 4);
    g.fillStyle = '#e8ecff'; g.fillRect(bx + 1, 8, 1, 2); g.fillStyle = '#9aa3b2';
  }
  g.fillStyle = '#5b6472'; g.fillRect(0, 14, 16, 2);
  return c;
}

function makeLavaTile(frame) {
  const c = makeCanvas(16, 16);
  const g = c.getContext('2d');
  g.fillStyle = '#ff6a1a'; g.fillRect(0, 0, 16, 16);
  g.fillStyle = '#ffd76a';
  const off = frame ? 3 : 0;
  g.fillRect((2 + off) % 16, 3, 3, 2);
  g.fillRect((10 - off) % 16, 8, 2, 2);
  g.fillRect((6 + off) % 16, 12, 2, 1);
  g.fillStyle = '#c93a08';
  g.fillRect(0, 14, 16, 2);
  g.fillStyle = '#ff9a4a';
  g.fillRect(0, 0, 16, 2);
  return c;
}

/* Kapı: 16x32 (2 tile). open=true -> geçilebilir. */
function makeDoor(theme, open) {
  const c = makeCanvas(16, 32);
  const g = c.getContext('2d');
  let frame = '#6a7090';
  if (theme === 'ice') frame = '#dff3ff';
  if (theme === 'volcano') frame = '#6a3a3a';
  if (theme === 'forest') frame = '#a06a3a';
  if (theme === 'desert') frame = '#d9b070';
  g.fillStyle = frame; g.fillRect(0, 0, 16, 32);
  g.fillStyle = 'rgba(0,0,0,0.3)'; g.fillRect(2, 2, 12, 28);
  if (open) {
    g.fillStyle = '#3ef2e0'; g.fillRect(4, 4, 8, 24);
    g.fillStyle = '#bffef5'; g.fillRect(5, 6, 6, 20);
    g.fillStyle = '#ffffff';
    g.fillRect(6, 8, 2, 2); g.fillRect(8, 14, 1, 2); g.fillRect(6, 20, 2, 1);
  } else {
    g.fillStyle = '#12122b'; g.fillRect(4, 4, 8, 24);
    g.fillStyle = '#ff3c6a'; g.fillRect(6, 13, 4, 6); // kilit
    g.fillStyle = '#ffd76a'; g.fillRect(7, 15, 2, 2);
  }
  return c;
}

/* ---------------- SPRITES nesnesi ---------------- */
const Sprites = {
  player: {},
  heart: null, bit: null, bullet: null, blob: null, spring: null, board: null, crown: null,
  tokens: {},
  tiles: {},
  boss: {},
  enemies: {},

  init() {
    this.enemies.walker = makeWalker(SPRITE_PALS.walker);
    this.enemies.flyer = makeFlyer(SPRITE_PALS.flyer);
    this.enemies.turret = makeTurret(SPRITE_PALS.turret);
    this.enemies.tank = makeTank(SPRITE_PALS.tank);

    for (const k in HERO_ROWS) this.player[k] = px(HERO_ROWS[k], HERO_PAL);
    this.player.flip = {};
    for (const k in this.player) this.player.flip[k] = flipH(this.player[k]);

    this.heart = px(HEART_ROWS, { R: '#ff3c6a' });
    this.bit = px(BIT_ROWS, { C: '#3ef2e0', W: '#ffffff' });
    this.bullet = px(BULLET_ROWS, { Y: '#ffe14a', W: '#ffffff' });
    this.blob = px(BLOB_ROWS, { P: '#b45ae0', W: '#ffffff' });
    this.spring = px(SPRING_ROWS, { K: '#9aa3b2', W: '#ff3c6a' });
    this.board = px(BOARD_ROWS, { C: '#3ef2e0', W: '#ffffff', K: '#9aa3b2' });
    this.crown = px(CROWN_ROWS, { Y: '#ffd76a' });

    this.tokens.W = makeToken('#e04848', GLYPHS.W);
    this.tokens.B = makeToken('#2a9a8a', GLYPHS.B);
    this.tokens.J = makeToken('#e08a2a', GLYPHS.J);
    this.tokens.D = makeToken('#3a6ae0', GLYPHS.D);

    for (const theme of ['city', 'ice', 'volcano', 'forest', 'desert']) {
      this.tiles[theme] = {
        ground: [makeGroundTile(theme, 0), makeGroundTile(theme, 1), makeGroundTile(theme, 2)],
        plat: makePlatTile(theme, false),
        platThin: makePlatTile(theme, true),
        spike: makeSpikeTile(),
        lava: [makeLavaTile(0), makeLavaTile(1)],
        doorOpen: makeDoor(theme, true),
        doorClosed: makeDoor(theme, false),
      };
    }

    // Boss'lar: temel sprite'larin palet varyantlari (buyuk olacaklar)
    const w1 = makeWalker(SPRITE_PALS.bossCity);
    const w2 = makeWalker(SPRITE_PALS.bossIce);
    const t3 = makeTank(SPRITE_PALS.bossVolcano);
    const f4 = makeFlyer(SPRITE_PALS.bossForest);
    const t5 = makeTank(SPRITE_PALS.bossFinal);
    this.boss = {
      city:    { kind: 'walker', frames: w1.frames, w: 14, h: 10, scale: 2.5, crown: true,  name: 'NULL POINTER' },
      ice:     { kind: 'walker', frames: w2.frames, w: 14, h: 10, scale: 3,   crown: true,  name: 'SEGMENTASYON' },
      volcano: { kind: 'tank',   frames: t3.frames, w: 18, h: 12, scale: 2.5, crown: true,  name: 'STACK OVERFLOW' },
      forest:  { kind: 'flyer',  frames: f4.frames, w: 14, h: 10, scale: 3,   crown: true,  name: 'INFINITE LOOP' },
      final:   { kind: 'tank',   frames: t5.frames, w: 18, h: 12, scale: 3,   crown: true,  name: 'VIRÜS PRİME' },
    };
  },

  enemy(type) {
    return this.enemies[type];
  },
};

Sprites.init();
