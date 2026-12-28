/* ============ UMAY: Virüs Avcıları — Motor: girdi, fizik, oyuncu ============ */

const TILE = 16;
const VIEW_W = 384, VIEW_H = 216;

const clamp = (v, a, b) => v < a ? a : (v > b ? b : v);
const lerp = (a, b, t) => a + (b - a) * t;
const overlap = (a, b) => a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;

/* ---------------- Girdi ---------------- */
const Input = {
  keys: {},
  touch: { left: false, right: false, jump: false, fire: false },
  prevJump: false,
  prevFire: false,

  get left()  { return this.keys['ArrowLeft'] || this.keys['KeyA'] || this.touch.left; },
  get right() { return this.keys['ArrowRight'] || this.keys['KeyD'] || this.touch.right; },
  get jumpHeld() { return this.keys['KeyZ'] || this.keys['KeyK'] || this.keys['ArrowUp'] || this.keys['Space'] || this.touch.jump; },
  get fireHeld() { return this.keys['KeyX'] || this.keys['KeyJ'] || this.touch.fire; },

  // step sonunda çağrılarak edge durumları üretilir
  postStep() {
    this.jumpPressed = this.jumpHeld && !this.prevJump;
    this.firePressed = this.fireHeld && !this.prevFire;
    this.jumpReleased = !this.jumpHeld && this.prevJump;
    this.prevJump = this.jumpHeld;
    this.prevFire = this.fireHeld;
  },
  jumpPressed: false, firePressed: false, jumpReleased: false,
};

window.addEventListener('keydown', (e) => {
  Input.keys[e.code] = true;
  if (['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Space'].includes(e.code)) e.preventDefault();
  const G = window.Game;
  if (G) G.onKey(e.code);
});
window.addEventListener('keyup', (e) => { Input.keys[e.code] = false; });

/* ---------------- Parçacıklar ---------------- */
const Particles = {
  list: [],
  spawn(x, y, n, colors, opts = {}) {
    for (let i = 0; i < n; i++) {
      const a = Math.random() * Math.PI * 2;
      const sp = (opts.speed || 1.5) * (0.4 + Math.random());
      this.list.push({
        x, y,
        vx: Math.cos(a) * sp + (opts.vx || 0),
        vy: Math.sin(a) * sp * (opts.up ? -1 : 1) + (opts.vy || 0),
        life: (opts.life || 30) * (0.6 + Math.random() * 0.7),
        maxLife: opts.life || 30,
        col: colors[Math.floor(Math.random() * colors.length)],
        size: opts.size || 2,
        grav: opts.grav !== undefined ? opts.grav : 0.12,
      });
    }
  },
  update() {
    for (let i = this.list.length - 1; i >= 0; i--) {
      const p = this.list[i];
      p.x += p.vx; p.y += p.vy; p.vy += p.grav;
      p.life--;
      if (p.life <= 0) this.list.splice(i, 1);
    }
  },
  draw(ctx, camX, camY) {
    for (const p of this.list) {
      ctx.globalAlpha = clamp(p.life / p.maxLife, 0, 1);
      ctx.fillStyle = p.col;
      ctx.fillRect(Math.round(p.x - camX), Math.round(p.y - camY), p.size, p.size);
    }
    ctx.globalAlpha = 1;
  },
  clear() { this.list.length = 0; },
};

/* ---------------- Uçan yazılar ---------------- */
const FloatTexts = {
  list: [],
  add(x, y, text, col = '#ffffff') {
    this.list.push({ x, y, text, col, life: 50 });
  },
  update() {
    for (let i = this.list.length - 1; i >= 0; i--) {
      const t = this.list[i];
      t.y -= 0.4; t.life--;
      if (t.life <= 0) this.list.splice(i, 1);
    }
  },
  draw(ctx, camX, camY) {
    ctx.font = '7px "Press Start 2P", monospace';
    for (const t of this.list) {
      ctx.globalAlpha = clamp(t.life / 20, 0, 1);
      ctx.fillStyle = '#12122b';
      ctx.fillText(t.text, Math.round(t.x - camX) + 1, Math.round(t.y - camY) + 1);
      ctx.fillStyle = t.col;
      ctx.fillText(t.text, Math.round(t.x - camX), Math.round(t.y - camY));
    }
    ctx.globalAlpha = 1;
  },
  clear() { this.list.length = 0; },
};

/* ---------------- Tile yardımcıları ---------------- */
function tileAt(level, tx, ty) {
  if (tx < 0 || tx >= level.W) return '#';
  if (ty < 0 || ty >= level.H) return '.';
  return level.grid[ty][tx];
}
function isSolid(ch) { return ch === '#' || ch === 'S'; }

/* ---------------- OYUNCU ---------------- */
const Player = {
  x: 0, y: 0, w: 10, h: 14,
  vx: 0, vy: 0, dir: 1,
  onGround: false, coyote: 0, jbuf: 0, jumpCut: false,
  hp: 3, weapon: 1, iframes: 0, fireCd: 0,
  hover: 0, jet: 0, shield: 0,
  animT: 0, dead: false,
  lastSafe: { x: 0, y: 0 },
  baseY: 0,

  reset(x, y) {
    this.x = x; this.y = y;
    this.vx = 0; this.vy = 0; this.dir = 1;
    this.hp = 3; this.weapon = 1;
    this.hover = 0; this.jet = 0; this.shield = 0;
    this.iframes = 0; this.dead = false; this.fireCd = 0;
    this.lastSafe = { x, y };
    this.animT = 0;
  },

  update(level, game) {
    if (this.dead) return;
    const onIce = level.theme === 'ice';
    const speed = this.hover > 0 ? 2.5 : 1.7;

    // --- yatay ---
    let move = 0;
    if (Input.left) move -= 1;
    if (Input.right) move += 1;
    if (move !== 0) this.dir = move;
    const accel = this.onGround ? (onIce ? 0.07 : 0.3) : 0.22;
    const target = move * speed;
    if (this.vx < target) this.vx = Math.min(target, this.vx + accel);
    else if (this.vx > target) this.vx = Math.max(target, this.vx - (this.onGround && onIce ? 0.05 : 0.3));

    // --- zıplama ---
    if (this.onGround) this.coyote = 7; else if (this.coyote > 0) this.coyote--;
    if (Input.jumpPressed) this.jbuf = 7; else if (this.jbuf > 0) this.jbuf--;
    if (this.jbuf > 0 && (this.onGround || this.coyote > 0)) {
      this.vy = -(this.hover > 0 ? 7.2 : 6.2);
      this.jbuf = 0; this.coyote = 0; this.jumpCut = false;
      this.onGround = false;
      AudioSys.sfx('jump');
      Particles.spawn(this.x + 5, this.y + 14, 4, ['#ffffff', '#cfe8ff'], { speed: 0.8, life: 15 });
    }
    if (Input.jumpReleased && this.vy < -2.2) { this.vy = -2.2; }

    // --- jetpack ---
    if (this.jet > 0 && Input.jumpHeld && this.vy > -2.3) {
      this.vy -= 0.5; this.jet--;
      if (game.time % 3 === 0)
        Particles.spawn(this.x + 5, this.y + 15, 2, ['#ff9a3c', '#ffd76a', '#ff6a1a'], { speed: 0.6, life: 14, up: false });
    }

    // --- yerçekimi ---
    this.vy += 0.32;
    if (this.vy > 7) this.vy = 7;

    // --- hareket + çarpışma ---
    this.moveX(level, this.vx);
    this.moveY(level, this.vy, game.plats);

    // --- tehlikeler ---
    const feetTx = Math.floor((this.x + this.w / 2) / TILE);
    const feetTy = Math.floor((this.y + this.h - 2) / TILE);
    const under = tileAt(level, feetTx, feetTy);
    // yaylar (trampolin)
    for (const s of game.springs) {
      const sb = { x: s.x, y: s.y + 4, w: 16, h: 8 };
      if (this.vy >= 0 && this.y + this.h <= sb.y + 6 && overlap(this, sb)) {
        this.vy = -9.5; this.jumpCut = false;
        AudioSys.sfx('spring');
        game.shake = 4;
        Particles.spawn(this.x + 5, this.y + 14, 6, ['#ff3c6a', '#ffffff'], { speed: 1.2, life: 18 });
      }
    }
    // diken / lav (dar kutu)
    const feetBox = { x: this.x + 1, y: this.y + this.h - 6, w: this.w - 2, h: 6 };
    const tx0 = Math.floor(feetBox.x / TILE), tx1 = Math.floor((feetBox.x + feetBox.w) / TILE);
    const ty0 = Math.floor(feetBox.y / TILE), ty1 = Math.floor((feetBox.y + feetBox.h) / TILE);
    for (let ty = ty0; ty <= ty1; ty++) {
      for (let tx = tx0; tx <= tx1; tx++) {
        const ch = tileAt(level, tx, ty);
        if (ch === '^') {
          const spikeBox = { x: tx * TILE + 2, y: ty * TILE + 8, w: 12, h: 8 };
          if (overlap(feetBox, spikeBox)) this.hurt(game, 1, this.dir * 2);
        } else if (ch === '~') {
          const lavaBox = { x: tx * TILE, y: ty * TILE + 4, w: 16, h: 12 };
          if (overlap(this, lavaBox)) {
            this.hurt(game, 1, 0);
            if (!this.dead) { this.x = this.lastSafe.x; this.y = this.lastSafe.y; this.vx = 0; this.vy = 0; }
          }
        }
      }
    }
    // düşme
    if (this.y > level.H * TILE + 20) {
      this.hurt(game, 1, 0);
      if (!this.dead) { this.x = this.lastSafe.x; this.y = this.lastSafe.y; this.vx = 0; this.vy = 0; }
    }

    // --- güvenli nokta ---
    if (this.onGround && under === '#' && !this.dead) {
      this.lastSafe.x = this.x; this.lastSafe.y = this.y;
    }

    // --- hareket animasyonu ---
    this.animT += Math.abs(this.vx) > 0.2 && this.onGround ? 1 : 0;

    // --- ateş ---
    this.fireCd--;
    if (Input.fireHeld && this.fireCd <= 0) this.shoot(game);

    // --- süreler ---
    if (this.iframes > 0) this.iframes--;
    if (this.hover > 0) this.hover--;
    if (this.shield > 0) this.shield--;
  },

  moveX(level, dx) {
    this.x += dx;
    const top = Math.floor((this.y + 1) / TILE);
    const bot = Math.floor((this.y + this.h - 1) / TILE);
    if (dx > 0) {
      const tx = Math.floor((this.x + this.w) / TILE);
      for (let ty = top; ty <= bot; ty++) {
        if (isSolid(tileAt(level, tx, ty))) {
          this.x = tx * TILE - this.w - 0.01;
          this.vx = 0;
          break;
        }
      }
    } else if (dx < 0) {
      const tx = Math.floor(this.x / TILE);
      for (let ty = top; ty <= bot; ty++) {
        if (isSolid(tileAt(level, tx, ty))) {
          this.x = (tx + 1) * TILE + 0.01;
          this.vx = 0;
          break;
        }
      }
    }
  },

  moveY(level, dy, plats) {
    const prevBottom = this.y + this.h;
    this.y += dy;
    this.onGround = false;
    const left = Math.floor((this.x + 1) / TILE);
    const right = Math.floor((this.x + this.w - 1) / TILE);
    if (dy >= 0) {
      const ty = Math.floor((this.y + this.h) / TILE);
      for (let tx = left; tx <= right; tx++) {
        const ch = tileAt(level, tx, ty);
        const solid = isSolid(ch) || (ch === '-' && prevBottom <= ty * TILE + 4);
        if (solid) {
          this.y = ty * TILE - this.h;
          this.vy = 0;
          this.onGround = true;
          break;
        }
      }
      // hareketli platformlar
      if (plats) {
        for (const p of plats) {
          const ox = this.x + this.w > p.x && this.x < p.x + p.w;
          if (ox && prevBottom <= p.y + 2 && this.y + this.h >= p.y && this.y + this.h <= p.y + 14) {
            this.y = p.y - this.h;
            this.vy = 0;
            this.onGround = true;
          }
        }
      }
    } else {
      const ty = Math.floor(this.y / TILE);
      for (let tx = left; tx <= right; tx++) {
        if (isSolid(tileAt(level, tx, ty))) {
          this.y = (ty + 1) * TILE + 0.01;
          this.vy = 0;
          break;
        }
      }
    }
  },

  shoot(game) {
    this.fireCd = this.weapon === 1 ? 13 : this.weapon === 2 ? 15 : 17;
    const bx = this.x + (this.dir > 0 ? this.w + 1 : -4);
    const by = this.y + 5;
    const mk = (vx, vy) => game.bullets.push(new Bullet(bx, by, vx, vy, true, 1));
    if (this.weapon === 1) mk(this.dir * 4, 0);
    else if (this.weapon === 2) { mk(this.dir * 4, 0); game.bullets.push(new Bullet(bx, by - 3, this.dir * 4, 0, true, 1)); }
    else { mk(this.dir * 4, -1.2); mk(this.dir * 4, 0); mk(this.dir * 4, 1.2); }
    AudioSys.sfx('shoot');
    Particles.spawn(bx, by, 3, ['#ffe14a', '#ffffff'], { speed: 0.5, life: 8 });
  },

  hurt(game, n, kx) {
    if (this.iframes > 0 || this.dead) return;
    if (this.shield > 0) {
      this.shield = 0;
      this.iframes = 40;
      AudioSys.sfx('hit');
      game.shake = 3;
      Particles.spawn(this.x + 5, this.y + 7, 10, ['#3a6ae0', '#ffffff'], { speed: 1.5, life: 20 });
      return;
    }
    this.hp -= n;
    this.iframes = 70;
    game.shake = 6;
    game.flash = 8;
    AudioSys.sfx('hit');
    this.vx = kx; this.vy = -3;
    Particles.spawn(this.x + 5, this.y + 7, 12, ['#ff3c6a', '#ffffff'], { speed: 1.6, life: 24 });
    if (this.hp <= 0) {
      this.dead = true;
      game.gameOver();
    }
  },

  draw(ctx, camX, camY, game) {
    if (this.dead) return;
    if (this.iframes > 0 && Math.floor(game.time / 4) % 2 === 0) return; // yanıp sönme

    const sx = Math.round(this.x - camX - 3);
    const sy = Math.round(this.y - camY - 2);

    // hoverboard
    if (this.hover > 0) {
      const b = Sprites.board;
      ctx.drawImage(b, sx - 1, sy + 13, 16, 8);
      if (game.time % 3 === 0)
        Particles.spawn(this.x + 8 - this.dir * 6, this.y + 15, 1, ['#3ef2e0', '#ffffff'], { speed: 0.5, life: 12 });
    }
    // jetpack alevi
    if (this.jet > 0 && Input.jumpHeld) {
      ctx.fillStyle = game.time % 4 < 2 ? '#ff9a3c' : '#ffd76a';
      ctx.fillRect(sx + 3, sy + 15, 4, 3 + (game.time % 3));
    }

    let img, key;
    if (this.jet > 0 && !this.onGround) { img = Sprites.player.fly; key = 'fly'; }
    else if (!this.onGround) { img = Sprites.player.jump; key = 'jump'; }
    else if (Math.abs(this.vx) > 0.3) {
      const k = Math.floor(this.animT / 8) % 2 === 0 ? 'walk1' : 'walk2';
      img = Sprites.player[k]; key = k;
    } else { img = Sprites.player.idle; key = 'idle'; }

    ctx.drawImage(this.dir > 0 ? img : Sprites.player.flip[key], sx, sy);

    // kalkan halkası
    if (this.shield > 0) {
      ctx.globalAlpha = 0.5 + 0.3 * Math.sin(game.time * 0.15);
      ctx.strokeStyle = '#3a6ae0';
      ctx.lineWidth = 1;
      ctx.strokeRect(sx - 3, sy - 3, 16, 18);
      ctx.globalAlpha = 1;
    }
  },
};
