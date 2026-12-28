/* ============ UMAY: Virüs Avcıları — Ana oyun: döngü, render, durum, UI ============ */

const canvas = document.getElementById('game');
const ctx = canvas.getContext('2d');
ctx.imageSmoothingEnabled = false;

/* ---------------- Kayıt ---------------- */
const Save = {
  data: { unlocked: 1, best: 0 },
  load() {
    try {
      const d = JSON.parse(localStorage.getItem('umay_save_v1'));
      if (d) this.data = Object.assign(this.data, d);
    } catch (e) {}
    this.data.unlocked = clamp(this.data.unlocked || 1, 1, 20);
  },
  save() {
    try { localStorage.setItem('umay_save_v1', JSON.stringify(this.data)); } catch (e) {}
  },
};

/* ---------------- UI ---------------- */
const UI = {
  screens: {},
  init() {
    document.querySelectorAll('.screen').forEach(s => {
      this.screens[s.id.replace('screen-', '')] = s;
    });
  },
  show(name) {
    for (const k in this.screens) this.screens[k].classList.toggle('active', k === name);
  },
};

function fmtTime(frames) {
  const s = Math.floor(frames / 60);
  return String(Math.floor(s / 60)).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0');
}

/* ---------------- Oyun ---------------- */
const Game = {
  state: 'menu',
  level: null, levelIdx: 0,
  boss: null, goalOpen: false,
  enemies: [], bullets: [], ebullets: [], pickups: [], plats: [], springs: [],
  camX: 0, camY: 0,
  time: 0, levelTime: 0, runTime: 0,
  score: 0, bits: 0, levelStartScore: 0,
  shake: 0, flash: 0,
  onKey: null,
};

window.Game = Game;

/* ---- seviye yükleme (story ekranı olmadan) ---- */
function loadLevel(idx) {
  Game.levelIdx = idx;
  const level = buildLevel(idx);
  Game.level = level;
  Game.enemies = level.spawns.map(s => new Enemy(s.type, s.x, s.y, level));
  Game.pickups = level.pickups.map(p => new Pickup(p.kind, p.x, p.y));
  Game.plats = level.plats.map(p => new MovingPlat(p));
  Game.springs = level.springs;
  Game.boss = level.bossSpawn ? new Boss(level.theme, level.bossSpawn.x, level.bossSpawn.y, level) : null;
  Game.goalOpen = !Game.boss;
  Game.bullets = []; Game.ebullets = [];
  Particles.clear(); FloatTexts.clear();
  Player.reset(level.player.x, level.player.y);
  Game.camX = clamp(Player.x - 150, 0, level.W * TILE - VIEW_W);
  Game.camY = clamp(level.GY * TILE - 170, 0, level.H * TILE - VIEW_H);
  Game.levelTime = 0;
  Game.levelStartScore = Game.score;
}

function startLevel(idx) {
  loadLevel(idx);
  Game.state = 'story';
  const cfg = LEVELS[idx];
  const card = document.getElementById('screen-story');
  card.classList.toggle('boss', !!cfg.boss);
  document.getElementById('story-level').textContent = 'BÖLÜM ' + (idx + 1) + (cfg.boss ? ' — BOSS SAVAŞI' : '');
  document.getElementById('story-name').textContent = cfg.name;
  document.getElementById('story-text').textContent = cfg.intro;
  document.getElementById('story-who').textContent = cfg.boss
    ? '⚠ ' + Sprites.boss[cfg.bossKey || cfg.theme].name + ' seni bekliyor ⚠'
    : 'Bit-Bot: "Hazır mısın? Tıkla ve başla!"';
  UI.show('story');
  AudioSys.music('menu');
}

function beginPlay() {
  Game.state = 'play';
  UI.show(null);
  AudioSys.music(Game.level.theme);
}

function retryLevel() {
  Game.score = Game.levelStartScore;
  loadLevel(Game.levelIdx);
  beginPlay();
}

function nextLevel() {
  startLevel(Game.levelIdx + 1);
}

function levelComplete() {
  if (Game.state !== 'play') return;
  const timeBonus = Math.max(0, 900 - Math.floor(Game.levelTime / 60)) * 5;
  const hpBonus = Player.hp * 200;
  Game.score += timeBonus + hpBonus;
  Game.runTime += Game.levelTime;
  Game.state = 'complete';
  AudioSys.sfx('door');
  Save.data.unlocked = Math.max(Save.data.unlocked, Math.min(20, Game.levelIdx + 2));
  Save.data.best = Math.max(Save.data.best, Game.score);
  Save.save();

  if (Game.levelIdx >= 19) { winGame(); return; }

  const stars = Player.hp >= 3 ? '★★★' : (Player.hp === 2 ? '★★☆' : '★☆☆');
  document.getElementById('complete-stars').textContent = stars;
  document.getElementById('complete-stats').innerHTML =
    'SÜRE: ' + fmtTime(Game.levelTime) + ' &nbsp;+&nbsp; ' + timeBonus + ' bonus<br>' +
    'CAN: ' + Player.hp + ' &nbsp;+&nbsp; ' + hpBonus + ' bonus<br>' +
    'TOPLAM SKOR: ' + Game.score;
  UI.show('complete');
  AudioSys.music('menu');
}

function winGame() {
  Game.state = 'win';
  document.getElementById('win-text').textContent = WIN_TEXT;
  document.getElementById('win-stats').innerHTML =
    'SKOR: ' + Game.score + ' &nbsp; BEST: ' + Math.max(Save.data.best, Game.score) + '<br>' +
    'SÜRE: ' + fmtTime(Game.runTime + Game.levelTime) + ' &nbsp; TOPLANAN BİT: ' + Game.bits;
  const winScreen = document.getElementById('screen-win');
  winScreen.classList.add('plain');
  UI.show('win');
  AudioSys.music('menu');
  AudioSys.sfx('win');
}

function gameOver() {
  if (Game.state === 'menu') { loadLevel(Game.levelIdx); return; } // attract botu respawn
  Game.state = 'over';
  AudioSys.sfx('over');
  Particles.spawn(Player.x + 5, Player.y + 7, 30, ['#ff4f9a', '#ffffff', '#ff3c6a'], { speed: 2.4, life: 50 });
  UI.show('over');
}
Game.gameOver = gameOver;

/* ---- olaylar ---- */
Game.onEnemyDead = function (e) {
  const sc = ENEMY_STATS[e.type].score;
  Game.score += sc;
  FloatTexts.add(e.x, e.y, '+' + sc, '#ffe14a');
  Particles.spawn(e.x + e.w / 2, e.y + e.h / 2, 16, ['#b45ae0', '#ffe14a', '#5ae08a'], { speed: 1.8, life: 26 });
  AudioSys.sfx('enemyDie');
  if (Math.random() < 0.16) Game.pickups.push(new Pickup('heart', e.x, e.y));
  for (let i = 0; i < 2; i++) Game.pickups.push(new Pickup('bit', e.x + (i ? 8 : -8), e.y));
};

Game.onBossDead = function (b) {
  Game.score += b.score;
  Game.shake = 10; Game.flash = 10;
  FloatTexts.add(b.x, b.y, '+' + b.score, '#ff5da2');
  Particles.spawn(b.x + b.w / 2, b.y + b.h / 2, 40, ['#ff3c6a', '#ffd76a', '#ffffff', '#8a2ad0'], { speed: 2.6, life: 60 });
  for (const e of Game.enemies) {
    if (!e.dead) {
      e.dead = true;
      Particles.spawn(e.x + e.w / 2, e.y + e.h / 2, 10, ['#b45ae0', '#ffe14a'], { speed: 1.5, life: 24 });
    }
  }
  Game.goalOpen = true;
  AudioSys.sfx('explode');
  AudioSys.sfx('win');
  FloatTexts.add(b.x, b.y - 14, 'KAPI AÇILDI!', '#3ef2e0');
};


/* ---- menü attract botu: karakter kendi kendine koşar, zıplar, ateş eder ---- */
function attractStep() {
  const lvl = Game.level;
  if (!lvl) return;
  const p = Player;

  // platformlar + taşıma
  for (const pl of Game.plats) {
    pl.update();
    if (p.onGround && Math.abs(p.y + p.h - pl.y) < 2 && p.x + p.w > pl.x && p.x < pl.x + pl.w) {
      p.x += pl.x - pl.px;
    }
  }

  // bot girdisi (touch üzerinden — gerçek tuşlara dokunulmaz)
  Input.touch.left = false;
  Input.touch.right = true;
  Input.touch.fire = (Game.time % 46) < 24;
  Input.touch.jump = false;
  if (Game._botJump > 0) { Game._botJump--; Input.touch.jump = Game._botJump > 0; }
  if (p.onGround) {
    const feetTy = Math.floor((p.y + p.h + 2) / TILE);
    const aheadTx = Math.floor((p.x + p.w + 8) / TILE);
    const tGround = tileAt(lvl, aheadTx, feetTy);
    const groundAhead = isSolid(tGround) || tGround === '-';
    const tWall = tileAt(lvl, aheadTx, Math.floor((p.y + 4) / TILE));
    const tBody = tileAt(lvl, aheadTx, Math.floor((p.y + p.h - 2) / TILE));
    if (!groundAhead || tWall === '#' || tBody === '^') {
      Input.touch.jump = true;
      Game._botJump = 9; // yüksek zıplama için basılı tut
    }
  }
  // yakındaki düşmana durup ateş et
  for (const e of Game.enemies) {
    if (!e.dead && e.x > p.x && e.x - p.x < 64 && Math.abs(e.y - p.y) < 20) {
      Input.touch.right = false;
      Input.touch.fire = true;
      break;
    }
  }

  p.update(lvl, Game);

  for (const e of Game.enemies) e.update(Game);
  Game.enemies = Game.enemies.filter(e => !e.dead);
  if (Game.boss) Game.boss.update(Game);

  for (const b of Game.bullets) {
    b.update(Game);
    if (b.dead) continue;
    if (Game.boss && !Game.boss.dead && overlap(b, Game.boss)) {
      Game.boss.hit(Game, b.dmg, b.vx > 0 ? 1 : -1);
      b.dead = true;
      continue;
    }
    for (const e of Game.enemies) {
      if (!e.dead && overlap(b, e)) {
        e.hit(Game, b.dmg, b.vx > 0 ? 1 : -1);
        b.dead = true;
        break;
      }
    }
  }
  Game.bullets = Game.bullets.filter(b => !b.dead);

  for (const b of Game.ebullets) {
    b.update(Game);
    if (!b.dead && overlap(b, p)) {
      p.hurt(Game, 1, b.vx > 0 ? 2 : -2);
      b.dead = true;
    }
  }
  Game.ebullets = Game.ebullets.filter(b => !b.dead);

  if (!p.dead) {
    for (const e of Game.enemies) {
      if (e.dead || !overlap(p, e)) continue;
      if (p.vy > 0.5 && p.y + p.h - e.y < 8 && e.type !== 'tank') {
        e.hit(Game, 1, p.dir);
      } else {
        p.hurt(Game, 1, p.x < e.x ? -2 : 2);
      }
    }
    if (Game.boss && !Game.boss.dead && overlap(p, Game.boss)) {
      p.hurt(Game, 1, p.x < Game.boss.x ? -2.5 : 2.5);
    }
  }

  Particles.update();
  FloatTexts.update();
  if (Game.shake > 0) Game.shake *= 0.85;
  if (Game.flash > 0) Game.flash--;

  // kamera botu takip etsin
  Game.camX = clamp(p.x + p.w / 2 - VIEW_W * 0.42, 0, lvl.W * TILE - VIEW_W);
  Game.camY = clamp(p.y - 140, 0, lvl.H * TILE - VIEW_H);

  // ölüm ya da kapıya varış → sahneyi baştan kur (menü sonsuz döner)
  if (p.dead || p.x > lvl.goal.x - 20) loadLevel(Game.levelIdx);
}

/* ---- adım ---- */
function step() {
  Game.time++;
  Input.postStep();
  if (Game.state === 'menu') { attractStep(); return; }
  if (Game.state !== 'play') return;
  Game.levelTime++;

  // platformlar + oyuncu taşıma
  for (const p of Game.plats) {
    p.update();
    if (Player.onGround && Math.abs(Player.y + Player.h - p.y) < 2 &&
        Player.x + Player.w > p.x && Player.x < p.x + p.w) {
      Player.x += p.x - p.px;
    }
  }

  Player.update(Game.level, Game);

  // düşmanlar
  for (const e of Game.enemies) e.update(Game);
  Game.enemies = Game.enemies.filter(e => !e.dead);
  if (Game.boss) Game.boss.update(Game);

  // oyuncu mermileri
  for (const b of Game.bullets) {
    b.update(Game);
    if (b.dead) continue;
    if (Game.boss && !Game.boss.dead && overlap(b, Game.boss)) {
      Game.boss.hit(Game, b.dmg, b.vx > 0 ? 1 : -1);
      b.dead = true;
      continue;
    }
    for (const e of Game.enemies) {
      if (!e.dead && overlap(b, e)) {
        e.hit(Game, b.dmg, b.vx > 0 ? 1 : -1);
        b.dead = true;
        break;
      }
    }
  }
  Game.bullets = Game.bullets.filter(b => !b.dead);

  // düşman mermileri
  for (const b of Game.ebullets) {
    b.update(Game);
    if (!b.dead && overlap(b, Player)) {
      Player.hurt(Game, 1, b.vx > 0 ? 2 : -2);
      b.dead = true;
    }
  }
  Game.ebullets = Game.ebullets.filter(b => !b.dead);

  // oyuncu <-> düşman
  if (!Player.dead) {
    for (const e of Game.enemies) {
      if (e.dead) continue;
      if (overlap(Player, e)) {
        if (Player.vy > 0.5 && Player.y + Player.h - e.y < 8 && e.type !== 'tank') {
          e.hit(Game, 1, Player.dir);
          Player.vy = -4;
          AudioSys.sfx('hit');
        } else {
          Player.hurt(Game, 1, Player.x < e.x ? -2 : 2);
        }
      }
    }
    if (Game.boss && !Game.boss.dead && overlap(Player, Game.boss)) {
      Player.hurt(Game, 1, Player.x < Game.boss.x ? -2.5 : 2.5);
    }
  }

  // eşyalar
  for (const p of Game.pickups) {
    if (p.dead || !overlap(Player, p)) continue;
    p.dead = true;
    if (p.kind === 'bit') {
      Game.bits++; Game.score += 10;
      FloatTexts.add(p.x, p.y, '+10', '#3ef2e0');
      AudioSys.sfx('coin');
      Particles.spawn(p.x + 5, p.y + 5, 5, ['#3ef2e0', '#ffffff'], { speed: 0.8, life: 14 });
    } else if (p.kind === 'heart') {
      Player.hp = Math.min(3, Player.hp + 1);
      FloatTexts.add(p.x, p.y, '+CAN', '#ff3c6a');
      AudioSys.sfx('oneUp');
    } else if (p.kind === 'W') {
      Player.weapon = Math.min(3, Player.weapon + 1);
      FloatTexts.add(p.x, p.y, 'SİLAH SV.' + Player.weapon, '#ffd76a');
      AudioSys.sfx('power');
    } else if (p.kind === 'B') {
      Player.hover = 720;
      FloatTexts.add(p.x, p.y, 'HOVERBOARD!', '#3ef2e0');
      AudioSys.sfx('power');
    } else if (p.kind === 'J') {
      Player.jet = 300;
      FloatTexts.add(p.x, p.y, 'JETPACK!', '#ff9a3c');
      AudioSys.sfx('power');
    } else if (p.kind === 'D') {
      Player.shield = 900;
      FloatTexts.add(p.x, p.y, 'KALKAN!', '#3a6ae0');
      AudioSys.sfx('power');
    }
  }

  // hedef
  if (Game.goalOpen && overlap(Player, { x: Game.level.goal.x, y: Game.level.goal.y, w: 16, h: 32 })) {
    levelComplete();
  }

  // kamera
  const tx = clamp(Player.x + Player.w / 2 - VIEW_W * 0.42, 0, Game.level.W * TILE - VIEW_W);
  Game.camX = lerp(Game.camX, tx, 0.12);
  const ty = clamp(Player.y - 140, 0, Game.level.H * TILE - VIEW_H);
  Game.camY = lerp(Game.camY, ty, 0.12);

  Particles.update();
  FloatTexts.update();
  if (Game.shake > 0) Game.shake *= 0.85;
  if (Game.flash > 0) Game.flash--;
}

/* ---- çizim ---- */
function drawWrapped(img, offX, offY) {
  let x = -Math.round(offX % img.width);
  if (x > 0) x -= img.width;
  let y = -Math.round(offY % img.height);
  if (y > 0) y -= img.height;
  for (let ix = x; ix < VIEW_W; ix += img.width)
    for (let iy = y; iy < VIEW_H; iy += img.height)
      ctx.drawImage(img, ix, iy);
}

function render() {
  const level = Game.level;
  if (!level) return;

  let cx = Game.camX, cy = Game.camY;
  if (Game.shake > 0) {
    cx += (Math.random() * 2 - 1) * Game.shake;
    cy += (Math.random() * 2 - 1) * Game.shake;
  }
  cx = Math.round(cx); cy = Math.round(cy);

  const bg = Backgrounds.get(level.theme);
  drawWrapped(bg.far, cx * 0.3, cy * 0.15);
  drawWrapped(bg.near, cx * 0.55, cy * 0.3);
  Backgrounds.drawAmbient(ctx, level.theme, Game.time, cx);

  const tiles = Sprites.tiles[level.theme];
  const tx0 = Math.max(0, Math.floor(cx / 16) - 1);
  const tx1 = Math.min(level.W - 1, Math.floor((cx + VIEW_W) / 16) + 1);
  for (let ty = 0; ty < level.H; ty++) {
    for (let tx = tx0; tx <= tx1; tx++) {
      const ch = level.grid[ty][tx];
      if (ch === '.') continue;
      const X = tx * 16 - cx, Y = ty * 16 - cy;
      if (ch === '#') ctx.drawImage(tiles.ground[Math.floor(hash2(tx, ty) * 3)], X, Y);
      else if (ch === '-') ctx.drawImage(tiles.platThin, X, Y);
      else if (ch === '^') ctx.drawImage(tiles.spike, X, Y);
      else if (ch === '~') ctx.drawImage(tiles.lava[Math.floor(Game.time / 18) % 2], X, Y);
    }
  }

  for (const s of Game.springs) ctx.drawImage(Sprites.spring, Math.round(s.x - cx), Math.round(s.y + 4 - cy));
  for (const p of Game.plats) p.draw(ctx, cx, cy);

  const door = Game.goalOpen ? tiles.doorOpen : tiles.doorClosed;
  ctx.drawImage(door, level.goal.x - cx, level.goal.y - cy);
  if (Game.goalOpen && Game.time % 5 === 0)
    Particles.spawn(level.goal.x + 8, level.goal.y + Math.random() * 24, 1, ['#3ef2e0', '#ffffff'], { speed: 0.5, life: 22, grav: -0.02 });

  for (const p of Game.pickups) if (!p.dead) p.draw(ctx, cx, cy, Game.time);
  for (const e of Game.enemies) e.draw(ctx, cx, cy, Game.time);
  if (Game.boss) Game.boss.draw(ctx, cx, cy, Game.time);

  for (const b of Game.bullets) b.draw(ctx, cx, cy);
  for (const b of Game.ebullets) b.draw(ctx, cx, cy);

  Player.draw(ctx, cx, cy, Game);

  Particles.draw(ctx, cx, cy);
  FloatTexts.draw(ctx, cx, cy);

  if (Game.flash > 0) {
    ctx.globalAlpha = Game.flash / 10 * 0.4;
    ctx.fillStyle = '#ffffff';
    ctx.fillRect(0, 0, VIEW_W, VIEW_H);
    ctx.globalAlpha = 1;
  }

  if (Game.state === 'play' || Game.state === 'pause') drawHUD(level);
}

function drawHUD(level) {
  // kalpler
  for (let i = 0; i < 3; i++) {
    ctx.globalAlpha = i < Player.hp ? 1 : 0.22;
    ctx.drawImage(Sprites.heart, 4 + i * 10, 4);
  }
  ctx.globalAlpha = 1;
  ctx.font = '7px "Press Start 2P", monospace';
  ctx.fillStyle = '#ffd76a';
  ctx.fillText('SKOR ' + Game.score, 4, 20);
  ctx.drawImage(Sprites.bit, 4, 25);
  ctx.fillStyle = '#3ef2e0';
  ctx.fillText('x' + Game.bits, 13, 31);
  ctx.fillStyle = '#e8ecff';
  ctx.fillText('SILAH ' + Player.weapon, 4, 42);

  // bölüm adı
  ctx.textAlign = 'right';
  ctx.fillStyle = THEME_COLORS[level.theme];
  ctx.fillText((Game.levelIdx + 1) + ':' + level.name, VIEW_W - 4, 11);
  ctx.fillStyle = '#8f95c9';
  ctx.fillText(fmtTime(Game.levelTime), VIEW_W - 4, 22);
  ctx.textAlign = 'left';

  // boost barları
  let by = VIEW_H - 8;
  const bar = (label, val, max, col) => {
    if (val <= 0) return;
    const w = 40;
    ctx.fillStyle = 'rgba(10,10,30,0.7)';
    ctx.fillRect(4, by - 6, w + 22, 8);
    ctx.fillStyle = col;
    ctx.fillRect(20, by - 4, Math.round(w * clamp(val / max, 0, 1)), 4);
    ctx.fillStyle = '#fff';
    ctx.fillText(label, 4, by + 1);
    by -= 12;
  };
  bar('K', Player.shield, 900, '#3a6ae0');
  bar('J', Player.jet, 300, '#ff9a3c');
  bar('B', Player.hover, 720, '#3ef2e0');

  // boss barı
  if (Game.boss && !Game.boss.dead) {
    const b = Game.boss;
    const bw = 180, bx = (VIEW_W - bw) / 2;
    ctx.font = '7px "Press Start 2P", monospace';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#ff5577';
    ctx.fillText(b.name, VIEW_W / 2, 20);
    ctx.fillStyle = 'rgba(10,10,30,0.75)';
    ctx.fillRect(bx - 2, 25, bw + 4, 8);
    ctx.fillStyle = '#3a0d1e';
    ctx.fillRect(bx, 27, bw, 4);
    ctx.fillStyle = '#ff3c6a';
    ctx.fillRect(bx, 27, Math.round(bw * clamp(b.hp / b.maxHp, 0, 1)), 4);
    ctx.textAlign = 'left';
  }
}

/* ---- tuş / buton bağları ---- */
function toggleMute() {
  AudioSys.setMuted(!AudioSys.muted);
  document.getElementById('btn-mute').textContent = AudioSys.muted ? '🔇 SES: KAPALI' : '🔊 SES: AÇIK';
}

function buildLevelGrid() {
  const grid = document.getElementById('level-grid');
  grid.innerHTML = '';
  for (let i = 0; i < 20; i++) {
    const b = document.createElement('button');
    b.className = 'lvl' + (LEVELS[i].boss ? ' boss' : '');
    b.disabled = i >= Save.data.unlocked;
    const theme = LEVELS[i].theme;
    b.innerHTML = (i + 1) + '<small>' + (LEVELS[i].boss ? 'BOSS' : THEME_NAMES[theme].split(' ')[0]) + '</small>';
    b.addEventListener('click', () => { AudioSys.sfx('click'); startLevel(i); });
    grid.appendChild(b);
  }
}

function goMenu() {
  Game.state = 'menu';
  document.getElementById('screen-win').classList.remove('plain');
  buildLevelGrid();
  loadLevel(Math.min(Save.data.unlocked - 1, 19));
  UI.show('menu');
  AudioSys.music('menu');
}

function bind(id, fn) { document.getElementById(id).addEventListener('click', () => { AudioSys.ensure(); AudioSys.sfx('click'); fn(); }); }

function initUI() {
  UI.init();
  Save.load();
  buildLevelGrid();
  fit();
  loadLevel(Math.min(Save.data.unlocked - 1, 19));
  UI.show('menu');
  AudioSys.music('menu');

  bind('btn-start', () => startLevel(Math.min(Save.data.unlocked - 1, 19)));
  bind('btn-levels', () => { buildLevelGrid(); UI.show('levels'); });
  bind('btn-help', () => UI.show('help'));
  bind('btn-mute', toggleMute);
  bind('btn-play', beginPlay);
  bind('btn-next', nextLevel);
  bind('btn-retry', retryLevel);
  bind('btn-resume', () => { Game.state = 'play'; UI.show(null); });
  bind('btn-quit', goMenu);
  bind('btn-again', () => { Game.score = 0; Game.bits = 0; Game.runTime = 0; startLevel(0); });
  bind('btn-menu2', goMenu);
  bind('btn-menu3', goMenu);
  document.querySelectorAll('[data-back]').forEach(b =>
    b.addEventListener('click', () => { AudioSys.sfx('click'); UI.show('menu'); }));

  // dokunmatik
  const bindTouch = (id, key) => {
    const el = document.getElementById(id);
    const on = (e) => { e.preventDefault(); AudioSys.ensure(); Input.touch[key] = true; };
    const off = (e) => { e.preventDefault(); Input.touch[key] = false; };
    el.addEventListener('pointerdown', on);
    el.addEventListener('pointerup', off);
    el.addEventListener('pointercancel', off);
    el.addEventListener('pointerleave', off);
  };
  bindTouch('t-left', 'left'); bindTouch('t-right', 'right');
  bindTouch('t-jump', 'jump'); bindTouch('t-fire', 'fire');

  // ses kilidini aç
  const unlock = () => AudioSys.ensure();
  window.addEventListener('pointerdown', unlock);
  window.addEventListener('keydown', unlock);
}

function fit() {
  const s = Math.min(window.innerWidth / VIEW_W, window.innerHeight / VIEW_H);
  canvas.style.width = Math.floor(VIEW_W * s) + 'px';
  canvas.style.height = Math.floor(VIEW_H * s) + 'px';
}
window.addEventListener('resize', fit);

/* ---- tuş yöneticisi ---- */
Game.onKey = function (code) {
  if (code === 'KeyM') { toggleMute(); return; }
  if (code === 'Escape' || code === 'KeyP') {
    if (Game.state === 'play') { Game.state = 'pause'; UI.show('pause'); }
    else if (Game.state === 'pause') { Game.state = 'play'; UI.show(null); }
    return;
  }
  if (code === 'Enter') {
    if (Game.state === 'story') beginPlay();
    else if (Game.state === 'complete') nextLevel();
    else if (Game.state === 'over') retryLevel();
    else if (Game.state === 'win') goMenu();
    else if (Game.state === 'menu') startLevel(Math.min(Save.data.unlocked - 1, 19));
  }
};

/* ---- ana döngü ---- */
let lastT = performance.now(), acc = 0;
function frame(now) {
  acc += Math.min(100, now - lastT);
  lastT = now;
  while (acc >= 1000 / 60) { step(); acc -= 1000 / 60; }
  // win ekranında konfeti
  if (Game.state === 'win') {
    if (Game.time % 2 === 0) {
      Particles.spawn(Game.camX + Math.random() * VIEW_W, Game.camY - 4, 2,
        ['#ff4f9a', '#3ef2e0', '#ffd76a', '#5ae08a', '#ffffff'], { speed: 1, life: 90, grav: 0.05 });
    }
    Particles.update();
  }
  render();
  requestAnimationFrame(frame);
}

initUI();
requestAnimationFrame(frame);
