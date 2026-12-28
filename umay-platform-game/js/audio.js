/* ============ UMAY: Virüs Avcıları — Ses (WebAudio chiptune) ============ */
/* Harici ses dosyası yok: her şey canlı sentezleniyor. */

const AudioSys = (() => {
  let ctx = null;
  let master = null;
  let musicGain = null;
  let muted = false;
  let musicTimer = null;
  let nextNoteTime = 0;
  let step = 0;
  let currentSong = null;

  function ensure() {
    if (ctx) { if (ctx.state === 'suspended') ctx.resume(); return true; }
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return false;
    ctx = new AC();
    master = ctx.createGain();
    master.gain.value = muted ? 0 : 1;
    master.connect(ctx.destination);
    musicGain = ctx.createGain();
    musicGain.gain.value = 0.16;
    musicGain.connect(master);
    return true;
  }

  function setMuted(m) {
    muted = m;
    if (master) master.gain.value = m ? 0 : 1;
  }

  function tone(freq, dur, type = 'square', vol = 0.18, when = 0, slideTo = null) {
    if (!ctx) return;
    const t = when || ctx.currentTime;
    const o = ctx.createOscillator();
    const g = ctx.createGain();
    o.type = type;
    o.frequency.setValueAtTime(freq, t);
    if (slideTo) o.frequency.exponentialRampToValueAtTime(Math.max(20, slideTo), t + dur);
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    o.connect(g); g.connect(master);
    o.start(t); o.stop(t + dur + 0.02);
  }

  function noise(dur, vol = 0.12, when = 0, hp = 800) {
    if (!ctx) return;
    const t = when || ctx.currentTime;
    const len = Math.floor(ctx.sampleRate * dur);
    const buf = ctx.createBuffer(1, len, ctx.sampleRate);
    const d = buf.getChannelData(0);
    for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / len);
    const src = ctx.createBufferSource(); src.buffer = buf;
    const g = ctx.createGain(); g.gain.value = vol;
    const f = ctx.createBiquadFilter(); f.type = 'highpass'; f.frequency.value = hp;
    src.connect(f); f.connect(g); g.connect(master);
    src.start(t);
  }

  const SFX = {
    shoot()   { tone(880, 0.08, 'square', 0.10, 0, 440); },
    jump()    { tone(220, 0.12, 'square', 0.12, 0, 520); },
    spring()  { tone(180, 0.2, 'square', 0.14, 0, 900); },
    hit()     { noise(0.15, 0.2, 0, 300); tone(160, 0.15, 'sawtooth', 0.14, 0, 60); },
    enemyDie(){ noise(0.2, 0.16, 0, 500); tone(500, 0.18, 'square', 0.12, 0, 90); },
    coin()    { tone(1040, 0.06, 'square', 0.10); tone(1560, 0.1, 'square', 0.10, ctx ? ctx.currentTime - (ctx.currentTime - 0.06) : 0); },
    pickup()  { tone(520, 0.08, 'square', 0.12); tone(660, 0.08, 'square', 0.12, 0.07); tone(880, 0.14, 'square', 0.12, 0.14); },
    power()   { [440, 550, 660, 880].forEach((f, i) => tone(f, 0.1, 'square', 0.11, i * 0.07)); },
    bossHit() { tone(140, 0.1, 'sawtooth', 0.16, 0, 70); },
    explode() { noise(0.5, 0.3, 0, 150); tone(90, 0.4, 'sawtooth', 0.2, 0, 30); },
    door()    { [523, 659, 784, 1046].forEach((f, i) => tone(f, 0.12, 'square', 0.11, i * 0.09)); },
    click()   { tone(660, 0.05, 'square', 0.08); },
    over()    { [392, 330, 262, 196].forEach((f, i) => tone(f, 0.22, 'sawtooth', 0.12, i * 0.18)); },
    win()     { [523, 659, 784, 1046, 784, 1046, 1318].forEach((f, i) => tone(f, 0.16, 'square', 0.12, i * 0.12)); },
    oneUp()   { tone(880, 0.08, 'square', 0.1); tone(1174, 0.2, 'square', 0.1, 0.08); },
  };

  function sfx(name) {
    if (!ensure() || muted) return;
    const f = SFX[name];
    if (f) f();
  }

  /* ---------- Müzik: küçük bir chiptune sequencer ---------- */
  // Her biyomun kendi ritmi ve yeri var. Basit ama neşeli.
  const SONGS = {
    city:    { bpm: 128, lead: [0, null, 7, null, 5, null, 7, null,  9, null, 7, null, 5, 4, 5, null],
                        bass: [0, null, null, null, 5, null, null, null, 7, null, null, null, 4, null, null, null], base: 220 },
    ice:     { bpm: 100, lead: [7, null, 9, null, 12, null, 9, null, 11, null, 9, null, 7, null, 4, null],
                        bass: [0, null, null, null, null, null, 3, null, 5, null, null, null, null, null, null, null], base: 196 },
    volcano: { bpm: 148, lead: [0, 0, null, 3, null, 0, null, 5, 0, null, 6, null, 5, 3, null, null],
                        bass: [0, null, 0, null, 3, null, 3, null, 5, null, 5, null, 6, null, 6, null], base: 174 },
    forest:  { bpm: 132, lead: [4, null, 7, null, 9, null, 7, 4, 5, null, 9, null, 12, null, 9, null],
                        bass: [0, null, null, null, 7, null, null, null, 5, null, null, null, 7, null, null, null], base: 246 },
    desert:  { bpm: 116, lead: [0, null, null, 2, null, null, 3, null, 5, null, 3, null, 2, null, null, null],
                        bass: [0, null, null, null, null, null, null, null, 5, null, null, null, 3, null, null, null], base: 207 },
    menu:    { bpm: 108, lead: [0, null, 4, null, 7, null, 9, null, 7, null, 4, null, 5, null, 7, null],
                        bass: [0, null, null, null, 4, null, null, null, 5, null, null, null, 7, null, null, null], base: 220 },
  };

  const SEMI = Math.pow(2, 1 / 12);

  function scheduleStep(song, time, st) {
    const L = song.lead[st % song.lead.length];
    const B = song.bass[st % song.bass.length];
    if (L !== null && L !== undefined) {
      const f = song.base * Math.pow(SEMI, L);
      toneAt(f, 0.11, 'square', 0.10, time);
      toneAt(f * 2, 0.06, 'square', 0.035, time); // parlaklik
    }
    if (B !== null && B !== undefined) {
      toneAt(song.base / 2 * Math.pow(SEMI, B), 0.16, 'triangle', 0.16, time);
    }
    // hafif ruido "hat" her 2 adimda
    if (st % 2 === 0) noiseAt(0.03, 0.02, time, 6000);
  }

  function toneAt(freq, dur, type, vol, time) {
    const o = ctx.createOscillator();
    const g = ctx.createGain();
    o.type = type; o.frequency.value = freq;
    g.gain.setValueAtTime(vol, time);
    g.gain.exponentialRampToValueAtTime(0.001, time + dur);
    o.connect(g); g.connect(musicGain);
    o.start(time); o.stop(time + dur + 0.02);
  }
  function noiseAt(dur, vol, time, hp) {
    const len = Math.floor(ctx.sampleRate * dur);
    const buf = ctx.createBuffer(1, len, ctx.sampleRate);
    const d = buf.getChannelData(0);
    for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / len);
    const src = ctx.createBufferSource(); src.buffer = buf;
    const g = ctx.createGain(); g.gain.value = vol;
    const f = ctx.createBiquadFilter(); f.type = 'highpass'; f.frequency.value = hp;
    src.connect(f); f.connect(g); g.connect(musicGain);
    src.start(time);
  }

  function musicLoop() {
    if (!ctx || !currentSong) return;
    const song = SONGS[currentSong] || SONGS.menu;
    const spb = 60 / song.bpm / 2; // 8'lik adimlar
    while (nextNoteTime < ctx.currentTime + 0.15) {
      scheduleStep(song, nextNoteTime, step);
      nextNoteTime += spb;
      step++;
    }
  }

  function music(name) {
    if (!ensure()) return;
    if (currentSong === name && musicTimer) return;
    stopMusic();
    currentSong = name;
    step = 0;
    nextNoteTime = ctx.currentTime + 0.06;
    musicTimer = setInterval(musicLoop, 40);
  }

  function stopMusic() {
    if (musicTimer) { clearInterval(musicTimer); musicTimer = null; }
    currentSong = null;
  }

  return { ensure, sfx, music, stopMusic, setMuted,
    get muted() { return muted; } };
})();
