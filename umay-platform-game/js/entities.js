/* ============ UMAY: Virüs Avcıları — Varlıklar ============ */

/* ---------------- Mermi ---------------- */
class Bullet {
  constructor(x, y, vx, vy, friendly, dmg) {
    this.x = x; this.y = y; this.vx = vx; this.vy = vy;
    this.friendly = friendly; this.dmg = dmg;
    this.w = 4; this.h = 4; this.life = 60; this.dead = false;
    this.grav = friendly ? 0 : 0.08;
  }
  update(game) {
    this.x += this.vx; this.y += this.vy; this.vy += this.grav;
    this.life--;
    if (this.life <= 0) this.dead = true;
    const tx = Math.floor(this.x / TILE), ty = Math.floor(this.y / TILE);
    if (isSolid(tileAt(game.level, tx, ty))) {
      this.dead = true;
      Particles.spawn(this.x, this.y, 4, ['#ffe14a', '#b45ae0'], { speed: 0.7, life: 10 });
    }
  }
  draw(ctx, camX, camY) {
    const x = Math.round(this.x - camX), y = Math.round(this.y - camY);
    if (this.friendly) {
      ctx.drawImage(Sprites.bullet, x - 1, y - 2);
    } else {
      ctx.drawImage(Sprites.blob, x - 1, y - 1);
    }
  }
}

/* ---------------- Düşman (bug) ---------------- */
const ENEMY_STATS = {
  walker: { score: 100, hp: 2 },
  flyer:  { score: 150, hp: 2 },
  turret: { score: 200, hp: 3 },
  tank:   { score: 300, hp: 6 },
};

class Enemy {
  constructor(type, x, y, level) {
    const s = Sprites.enemy(type);
    this.type = type;
    this.frames = s.frames;
    this.w = s.w; this.h = s.h;
    this.x = x; this.y = y;
    this.vx = 0; this.vy = 0;
    this.dir = Math.random() < 0.5 ? -1 : 1;
    const idx = level ? level.idx : 0;
    this.hp = ENEMY_STATS[type].hp + Math.floor(idx / 7);
    this.flash = 0; this.animT = Math.random() * 100;
    this.fireT = 60 + Math.random() * 60;
    this.baseY = y;
    this.dead = false;
  }

  update(game) {
    if (this.dead) return;
    const lvl = game.level, p = Player;
    this.animT++;
    if (this.flash > 0) this.flash--;

    if (this.type === 'flyer') {
      const dx = p.x - this.x;
      if (Math.abs(dx) < 110) this.dir = dx > 0 ? 1 : -1;
      this.vx = lerp(this.vx, this.dir * 0.7, 0.05);
      this.vy = Math.sin(this.animT * 0.08) * 0.4;
      if (Math.abs(dx) < 110) this.vy += (p.y - 20 - this.y) * 0.002;
      this.x += this.vx; this.y += this.vy;
    } else {
      // yeri var olanlar
      const speed = this.type === 'tank' ? 0.3 : (this.type === 'walker' ? 0.5 : 0);
      if (this.type !== 'turret') this.vx = this.dir * speed;
      else this.vx = 0;
      this.vy += 0.3;
      if (this.vy > 6) this.vy = 6;

      // yatay
      this.x += this.vx;
      const ty = Math.floor((this.y + 2) / TILE);
      const aheadX = Math.floor((this.x + (this.dir > 0 ? this.w + 1 : -1)) / TILE);
      if (isSolid(tileAt(lvl, aheadX, ty)) || isSolid(tileAt(lvl, aheadX, ty - 1))) this.dir *= -1;
      // kenar kontrolü
      const footTx = Math.floor((this.x + (this.dir > 0 ? this.w + 1 : -1)) / TILE);
      const belowTy = Math.floor((this.y + this.h + 2) / TILE);
      if (!isSolid(tileAt(lvl, footTx, belowTy)) && tileAt(lvl, footTx, belowTy) !== '-') this.dir *= -1;

      // dikey
      this.y += this.vy;
      if (this.vy >= 0) {
        const by = Math.floor((this.y + this.h) / TILE);
        const lx = Math.floor((this.x + 1) / TILE), rx = Math.floor((this.x + this.w - 1) / TILE);
        for (let tx = lx; tx <= rx; tx++) {
          if (isSolid(tileAt(lvl, tx, by))) {
            this.y = by * TILE - this.h; this.vy = 0; break;
          }
        }
      }

      // taret ateşi
      if (this.type === 'turret') {
        this.fireT--;
        const dx = p.x - this.x, dy = p.y - this.y;
        if (this.fireT <= 0 && Math.abs(dx) < 130 && Math.abs(dy) < 90) {
          this.fireT = 95;
          this.dir = dx > 0 ? 1 : -1;
          const b = new Bullet(this.x + this.w / 2, this.y + 3, this.dir * 1.7, -0.5, false, 1);
          game.ebullets.push(b);
          AudioSys.sfx('shoot');
        }
      }
    }
  }

  hit(game, dmg, kx = 0) {
    if (this.dead) return;
    this.hp -= dmg;
    this.flash = 6;
    if (this.type !== 'tank') this.vx += kx * 0.4;
    AudioSys.sfx('bossHit');
    Particles.spawn(this.x + this.w / 2, this.y + this.h / 2, 6, ['#b45ae0', '#ffe14a'], { speed: 1.2, life: 16 });
    if (this.hp <= 0) {
      this.dead = true;
      game.onEnemyDead(this);
    }
  }

  draw(ctx, camX, camY, time) {
    if (this.dead) return;
    const f = this.frames[Math.floor(this.animT / 12) % this.frames.length];
    const x = Math.round(this.x - camX - 1), y = Math.round(this.y - camY - 2);
    ctx.save();
    if (this.flash > 0) ctx.filter = 'brightness(3)';
    if (this.dir > 0) {
      // sprite'lar sola bakıyor; sağa döndürmek için geçici döndürme
      ctx.translate(x + this.w, y);
      ctx.scale(-1, 1);
      ctx.drawImage(f, 0, 0);
    } else {
      ctx.drawImage(f, x, y);
    }
    ctx.restore();
  }
}

/* ---------------- BOSS ---------------- */
class Boss {
  constructor(theme, x, y, level) {
    const s = Sprites.boss[level.bossKey || theme];
    this.theme = theme;
    this.kind = s.kind;
    this.frames = s.frames;
    this.scale = s.scale;
    this.name = s.name;
    this.w = Math.round(s.w * this.scale);
    this.h = Math.round(s.h * this.scale);
    this.x = x; this.y = y;
    this.vx = 0; this.vy = 0; this.dir = -1;
    const bossIdx = Math.max(1, Math.round(level.idx / 4));
    this.maxHp = 12 + bossIdx * 7;
    this.hp = this.maxHp;
    this.animT = 0; this.flash = 0;
    this.atkT = 90; this.jumpT = 120; this.summonT = 400;
    this.diveT = 150; this.diving = false;
    this.dead = false;
    this.score = 1000 + bossIdx * 500;
  }

  update(game) {
    if (this.dead) return;
    const p = Player, lvl = game.level;
    this.animT++;
    if (this.flash > 0) this.flash--;

    const dx = p.x - this.x;
    if (this.kind !== 'flyer') this.dir = dx > 0 ? 1 : -1;

    // temaya göre davranış
    if (this.theme === 'forest') {
      // uçan boss
      if (this.diving) {
        this.vy = 2.4; this.vx = clamp(dx * 0.02, -1.4, 1.4);
        this.diveT--;
        if (this.diveT <= 0) { this.diving = false; this.diveT = 170; }
      } else {
        this.vy = clamp((p.y - 40 - this.y) * 0.02, -1.2, 1.2);
        this.vx = clamp(dx * 0.012, -1.1, 1.1);
        this.diveT--;
        if (this.diveT <= 0 && Math.abs(dx) < 150) this.diving = true;
      }
      this.x += this.vx; this.y += this.vy;
      this.atkT--;
      if (this.atkT <= 0) {
        this.atkT = 170;
        game.ebullets.push(new Bullet(this.x + this.w / 2, this.y + this.h, this.dir * 2, 0, false, 1));
        game.ebullets.push(new Bullet(this.x + this.w / 2, this.y + this.h, 0, 1.2, false, 1));
        AudioSys.sfx('shoot');
      }
    } else {
      // yeri yiyen boss'lar
      const speed = this.theme === 'ice' ? 2.1 : (this.theme === 'volcano' ? 0.45 : 0.7);
      this.vx = this.dir * speed;
      this.vy += 0.3;
      if (this.vy > 6) this.vy = 6;

      // zıplama desenleri
      this.jumpT--;
      if (this.theme === 'city' && this.jumpT <= 0) { this.jumpT = 95; this.vy = -6.8; AudioSys.sfx('jump'); }
      if (this.theme === 'volcano' && this.jumpT <= 0) {
        this.jumpT = 250; this.vy = -7.5; AudioSys.sfx('spring');
        setTimeout(() => {}, 0);
      }

      // yatay
      this.x += this.vx;
      const ty = Math.floor((this.y + 2) / TILE);
      const aheadX = Math.floor((this.x + (this.dir > 0 ? this.w + 1 : -1)) / TILE);
      if (isSolid(tileAt(lvl, aheadX, ty))) this.vx = -this.vx, this.dir *= -1;

      // dikey
      this.y += this.vy;
      if (this.vy >= 0) {
        const by = Math.floor((this.y + this.h) / TILE);
        const lx = Math.floor((this.x + 1) / TILE), rx = Math.floor((this.x + this.w - 1) / TILE);
        for (let tx = lx; tx <= rx; tx++) {
          if (isSolid(tileAt(lvl, tx, by))) {
            this.y = by * TILE - this.h;
            if (this.vy > 3 && this.theme === 'volcano') {
              game.shake = 8;
              Particles.spawn(this.x + this.w / 2, this.y + this.h, 16, ['#ff6a1a', '#ffd76a'], { speed: 2, life: 26 });
              AudioSys.sfx('explode');
            }
            this.vy = 0;
            break;
          }
        }
      }

      // ateş desenleri
      this.atkT--;
      if (this.atkT <= 0 && Math.abs(dx) < 200) {
        if (this.theme === 'city') {
          this.atkT = 115;
          this.fireSpread(game, 3, 2.0, 0.35);
        } else if (this.theme === 'ice') {
          this.atkT = 135;
          this.fireSpread(game, 5, 2.0, 0.28);
        } else if (this.theme === 'volcano') {
          this.atkT = 100;
          this.fireSpread(game, 3, 2.2, 0.5);
        } else {
          this.atkT = 110;
          this.fireSpread(game, 5, 2.1, 0.3);
        }
        AudioSys.sfx('shoot');
      }

      // final boss: minyon çağır
      if (this.theme === 'final') {
        this.summonT--;
        if (this.summonT <= 0 && game.enemies.length < 2) {
          this.summonT = 420;
          const kinds = ['walker', 'flyer'];
          for (let i = 0; i < 2; i++) {
            const e = new Enemy(kinds[i], this.x + this.w / 2 + (i ? 20 : -20), this.y - 10, lvl);
            game.enemies.push(e);
            Particles.spawn(e.x, e.y, 8, ['#8a2ad0', '#ff3c6a'], { speed: 1, life: 18 });
          }
          AudioSys.sfx('power');
        }
      }
    }
  }

  fireSpread(game, n, speed, arc) {
    const cx = this.x + this.w / 2, cy = this.y + this.h / 2;
    const base = Math.atan2(Player.y - cy, Player.x - cx);
    for (let i = 0; i < n; i++) {
      const a = base + (i - (n - 1) / 2) * arc;
      game.ebullets.push(new Bullet(cx, cy, Math.cos(a) * speed, Math.sin(a) * speed, false, 1));
    }
  }

  hit(game, dmg, kx = 0) {
    if (this.dead) return;
    this.hp -= dmg;
    this.flash = 5;
    AudioSys.sfx('bossHit');
    game.shake = Math.max(game.shake, 2);
    Particles.spawn(this.x + this.w / 2, this.y + this.h / 2, 8, ['#ff3c6a', '#ffd76a'], { speed: 1.4, life: 18 });
    if (this.hp <= 0) {
      this.dead = true;
      game.onBossDead(this);
    }
  }

  draw(ctx, camX, camY, time) {
    if (this.dead) return;
    const f = this.frames[Math.floor(this.animT / 10) % this.frames.length];
    const x = Math.round(this.x - camX), y = Math.round(this.y - camY);
    ctx.save();
    if (this.flash > 0) ctx.filter = 'brightness(3)';
    if (this.dir > 0) {
      ctx.translate(x + this.w, y);
      ctx.scale(-1, 1);
      ctx.drawImage(f, 0, 0, this.w, this.h);
    } else {
      ctx.drawImage(f, x, y, this.w, this.h);
    }
    ctx.restore();
    // taç
    const cw = Math.round(12 * this.scale), ch = Math.round(6 * this.scale);
    ctx.drawImage(Sprites.crown, Math.round(this.x - camX + this.w / 2 - cw / 2), y - ch + 2, cw, ch);
  }
}

/* ---------------- Eşya ---------------- */
class Pickup {
  constructor(kind, x, y) {
    this.kind = kind;
    this.x = x - 5; this.y = y - 5;
    this.w = 10; this.h = 10;
    this.t = Math.random() * 100;
    this.dead = false;
  }
  draw(ctx, camX, camY, time) {
    const bob = Math.sin((time + this.t * 10) * 0.08) * 2;
    const x = Math.round(this.x - camX), y = Math.round(this.y - camY + bob);
    if (this.kind === 'bit') {
      ctx.drawImage(Sprites.bit, x - 1, y - 1);
    } else if (this.kind === 'heart') {
      ctx.drawImage(Sprites.heart, x, y);
    } else {
      const tok = Sprites.tokens[this.kind];
      if (tok) ctx.drawImage(tok, x - 1, y - 1);
    }
  }
}

/* ---------------- Hareketli platform ---------------- */
class MovingPlat {
  constructor(o) {
    this.ox = o.x; this.oy = o.y;
    this.x = o.x; this.y = o.y;
    this.px = this.x; this.py = this.y;
    this.w = 24; this.h = 6;
    this.axis = o.axis || 'x';
    this.range = o.range || 24;
    this.speed = o.speed || 0.02;
    this.t = Math.random() * 6;
  }
  update() {
    this.px = this.x; this.py = this.y;
    this.t += this.speed;
    const off = Math.sin(this.t) * this.range;
    if (this.axis === 'x') this.x = this.ox + off;
    else this.y = this.oy + off;
  }
  draw(ctx, camX, camY) {
    const x = Math.round(this.x - camX), y = Math.round(this.y - camY);
    ctx.fillStyle = '#9aa3b2';
    ctx.fillRect(x, y, this.w, 4);
    ctx.fillStyle = '#e8ecff';
    ctx.fillRect(x, y, this.w, 1);
    ctx.fillStyle = '#5b6472';
    ctx.fillRect(x + 2, y + 4, 3, 2);
    ctx.fillRect(x + this.w - 5, y + 4, 3, 2);
  }
}
