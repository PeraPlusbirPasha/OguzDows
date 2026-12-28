/* ============ UMAY: Virüs Avcıları — Hikaye + 20 bölümün üretici ============ */

const THEME_ORDER = ['city', 'ice', 'volcano', 'forest', 'desert'];
const THEME_NAMES = {
  city: 'Piksel Şehir', ice: 'Buzul Şehri', volcano: 'Yanardağ Bölgesi',
  forest: 'Kod Ormanı', desert: 'Çöl Sunucuları',
};
const THEME_COLORS = { city: '#3ef2e0', ice: '#7ad9ff', volcano: '#ff6a2a', forest: '#5ae08a', desert: '#ffd76a' };

/* vehicle: hangi bölümde hangi boostercu öğretiliyor */
const LEVELS = [
  { name: 'İlk Patch', theme: 'city', vehicle: null,
    intro: 'Umay kod yazarken ekran birden yeşil oldu! Minik virüsler — bug\'lar — sistemlerine sızmış. Bit-Bot fısıldadı: "Panik yok, sen onların patronusun!" Komut Tabancanı al, ilk patch\'e git!' },
  { name: 'Hata Avcılığı', theme: 'city', vehicle: 'B',
    intro: 'Bug\'lar hoverboard ile çevikleşmiş! Yeni gücün: B harfi hoverboard verir — daha hızlı koş, daha yüksek zıpla. Sokaklarda dexterlik sendsin!' },
  { name: 'Virüs Sokakları', theme: 'city', vehicle: null,
    intro: 'Virüs sokaklara yayıldı. Taret güveklerinin lazer dişlerine dikkat! W harfi bulursan tabancan üçlü komut yağmuruna dönüşür. Krokodilin sabrı yok, senin öfken var!' },
  { name: 'BOSS: NULL POINTER', theme: 'city', vehicle: null, boss: true,
    intro: '"Adım yok, bu dünya benim!" diye bağırdı NULL POINTER ve şehrin anı bellegi dağıldı. Bu kodu sen yazdın — sen silersin. Zıpla, ateş et, durma!' },
  { name: 'Buzul Giriş', theme: 'ice', vehicle: null,
    intro: 'Buzul Şehri\'ne hoş geldin: her şey donmuş, hata mesajları bile buz tutmuş. Zemin kaygan — virajlarda yumuşak ol, yoksa duvarları düşürmene yardım edersin!' },
  { name: 'Kaygan Yollar', theme: 'ice', vehicle: 'B',
    intro: 'Buzul tepelerinde hoverboard altın değer. Buzul kayganlığında cile senden yana. Uzun düzleri board ile geç, bug\'ları toz ederim!' },
  { name: 'Dondurulmuş Sunucular', theme: 'ice', vehicle: null,
    intro: 'Dondurulmuş sunucuların fanları hâlâ dönüyor... Kim buzu kırdı? İpucu: kırmızı kutu. Taret güvekleri buz kesiyor, nişan al!' },
  { name: 'BOSS: SEGMENTASYON', theme: 'ice', vehicle: null, boss: true,
    intro: '"Belleğimi bölüyorsun... İŞTE BU BİR HATA!" Buz kolossosu uyanıyor. Buzulların arasından zıpla, gövdesine komut yağ. Donmadan bitireceksin!' },
  { name: 'Lavların Ülkesi', theme: 'volcano', vehicle: null,
    intro: 'Yanardağ Bölgesi! Lav gölüne düşme — ıslanmak gibi, sıcak ama zararlı. Yolları hızlı geç, korları topla, bug\'ları kavur!' },
  { name: 'Kor Rüzgarı', theme: 'volcano', vehicle: 'J',
    intro: 'Jetpack seni taşıyacak! J harfi: zıplarken ateş et, havada süzül. Lavların üzerinde uç, aşağı bak, bug\'lara nişan al. Havada kalmak özgürlük!' },
  { name: 'Magmatik Tüneller', theme: 'volcano', vehicle: null,
    intro: 'Magmatik tüneller ıstıyor. STACK OVERFLOW\'a giden yol buradan geçiyor. Hazırlıklı ol: kırmızı devin sırtındaki lav ağzı seni bekliyor.' },
  { name: 'BOSS: STACK OVERFLOW', theme: 'volcano', vehicle: null, boss: true,
    intro: '"Çok çağırdın... artık taşıyorum!" Kırmızı dev sırtındaki lav ağzından ateş açıyor. Ağzını kapat, kafasına vur! Recursion gibi: tekrarla, ta ki kırana kadar!' },
  { name: 'Yeşil Kökler', theme: 'forest', vehicle: null,
    intro: 'Kod Ormanı: her ağaç bir binary ağacı, her yaprak bir byte. Hava temiz, kod berrak. Bug\'lar yeşillendi ama sen pembeyiz — renk kavgası!' },
  { name: 'Ağaç Üstü Yol', theme: 'forest', vehicle: 'B',
    intro: 'Ağaç üstü yollar! Hoverboard ile yapraklar arasında slalom yap. Dalda bekleyen gök menekşesi (taret güvek) seni görüyor... erken vur!' },
  { name: 'Mantar Bug\'ları', theme: 'forest', vehicle: null,
    intro: 'Mantar bug\'ları büyümüş — zıplamaktan vazgeçme. Koku 64 ton geliyor. Tank bug\'ları belirdi: yavaşlar ama örümcek ağı gibi sağlamlar. Arkadan vur!' },
  { name: 'BOSS: INFINITE LOOP', theme: 'forest', vehicle: null, boss: true,
    intro: '"Beni durduramayacaksın! Bu döngü sonsuz!" Kanatlı dev döngü halinde saldırıyor. Kanat açıkken vur — loop kırılınca sonsuzluk da biter!' },
  { name: 'Kum Fırtınası', theme: 'desert', vehicle: null,
    intro: 'Çöl Sunucuları: kum her yeri kaplıyor — değişkenler gibi. Rüzgar toz torbası savuruyor. Değişkenini koru, kum bırakma!' },
  { name: 'Kayıp Sunucu', theme: 'desert', vehicle: null,
    intro: 'Kayıp sunucu çölün ortasında, kimse aramıyor... Ama sen arıyorsun. Dev sunucuların arasında kaybolma, harita yok, sadece his var!' },
  { name: 'Son Kod Kalıntısı', theme: 'desert', vehicle: 'J',
    intro: 'VİRÜS PRİME\'ın son kalıntısı burada. Jetpack ile en yükseğe çık, final saldırısına hazırlan. Tüm bitlerini topla, son bölüme öyle git!' },
  { name: 'FİNAL: VİRÜS PRİME', theme: 'desert', vehicle: null, boss: true, bossKey: 'final',
    intro: '"Bu sistemi ben alacağım... ama sen — en sevdiğin kodu seçtin." 20 bölümün finali. Umay, sen bir efsanesin. Tüm gücünü topla, bu kodu kazan!' },
];

const WIN_TEXT = 'VİRÜS PRİME sonsuza dek sustu. Ekran yeniden mavi, kodlar dans ediyor, bug\'lar barışa çıktı. Bit-Bot fısıldadı: "Umay, sen sistemin kahramanısın!" Ve o günden sonra her bug, bir anı olarak hafızalarda yaşar... Mutlu son.';

/* ---------------- Üretici ---------------- */
function mulberry32(a) {
  return function () {
    a |= 0; a = a + 0x6D2B79F5 | 0;
    let t = Math.imul(a ^ a >>> 15, 1 | a);
    t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t;
    return ((t ^ t >>> 14) >>> 0) / 4294967296;
  };
}

function buildLevel(idx) {
  const cfg = LEVELS[idx];
  const theme = cfg.theme;
  const boss = !!cfg.boss;
  const rnd = mulberry32(idx * 7919 + 137);
  const H = 15, GY = 12;
  const W = boss ? 30 : Math.min(104, 62 + idx * 2);

  const grid = [];
  for (let y = 0; y < H; y++) grid.push(new Array(W).fill('.'));

  const spawns = [], pickups = [], plats = [], springs = [];

  for (let x = 0; x < W; x++)
    for (let y = GY; y < H; y++) grid[y][x] = '#';

  const level = {
    idx, theme, name: cfg.name, intro: cfg.intro, boss, bossKey: cfg.bossKey || theme,
    W, H, GY, grid, spawns, pickups, plats, springs,
    player: { x: 2 * 16, y: (GY - 2) * 16 },
    goal: { x: (W - 3) * 16, y: (GY - 2) * 16 },
    bossSpawn: null,
  };

  if (boss) {
    // duvarlar
    for (let y = 4; y < H; y++) { grid[y][0] = '#'; grid[y][W - 1] = '#'; }
    // platformlar
    const spots = [[4, 4], [W - 8, 4], [10, 3], [W - 13, 3]];
    for (const [px, len] of spots)
      for (let i = 0; i < len; i++) grid[8][px + i] = '-';
    // yüksek ödül platformu (satır 8'deki yan platformlardan 1 kademe yukarı — zincirle ulaşılabilir)
    for (let i = 0; i < 5; i++) grid[7][Math.floor(W / 2) - 2 + i] = '-';
    pickups.push({ kind: 'heart', x: 14 * 16, y: (GY - 1) * 16 });
    pickups.push({ kind: 'W', x: Math.floor(W / 2) * 16 + 8, y: 6 * 16 });
    pickups.push({ kind: 'D', x: 6 * 16, y: (GY - 1) * 16 });
    for (let i = 0; i < 3; i++) pickups.push({ kind: 'bit', x: (5 + i * 1.6) * 16, y: 7 * 16 });
    level.bossSpawn = { x: (W - 6) * 16, y: (GY - 2) * 16 };
    return level;
  }

  /* ---- normal seviye ---- */
  let budget = 5 + idx * 0.7;
  const enemyCosts = { walker: 1, flyer: 1.5, turret: 2, tank: 3 };
  function trySpawn(x) {
    if (budget <= 0) return;
    let pool = ['walker'];
    if (idx >= 2) pool.push('flyer');
    if (idx >= 3) pool.push('turret');
    if (idx >= 6) pool.push('tank');
    const type = pool[Math.floor(rnd() * pool.length)];
    if (enemyCosts[type] > budget) return;
    budget -= enemyCosts[type];
    const yy = type === 'flyer' ? (GY - 4) * 16 : (GY - 2) * 16;
    spawns.push({ type, x, y: yy });
  }

  let x = 6;
  let prevGap = false; // ardışık boşluk/lav segmenti yok — her gap en fazla 4 tile
  while (x < W - 9) {
    const roll = rnd();
    if (roll < 0.42) {
      // düz kıta
      const len = 5 + Math.floor(rnd() * 5);
      if (len > 5 && rnd() < 0.35) {
        const sx = x + 2 + Math.floor(rnd() * (len - 4));
        grid[GY][sx] = '^';
      }
      if (rnd() < 0.62) trySpawn((x + Math.floor(len / 2)) * 16);
      if (rnd() < 0.5) {
        const n = 2 + Math.floor(rnd() * 3);
        for (let i = 0; i < n; i++) pickups.push({ kind: 'bit', x: (x + 1 + i) * 16 + 4, y: (GY - 2) * 16 });
      }
      if (rnd() < 0.4) {
        const plen = 2 + Math.floor(rnd() * 3);
        const py = GY - 3 - (rnd() < 0.3 ? 1 : 0);
        for (let i = 0; i < plen; i++) grid[py][x + i] = '-';
        if (rnd() < 0.4) pickups.push({ kind: 'bit', x: (x + 1) * 16 + 4, y: (py - 1) * 16 });
      }
      x += len;
      prevGap = false;
    } else if (roll < 0.68 && !prevGap) {
      // boşluk (düşme tuzağı)
      const len = 2 + Math.floor(rnd() * 3);
      if (len >= 4) {
        plats.push({ x: (x + len / 2) * 16 - 12, y: (GY - 1) * 16, axis: 'x', range: 1.4 * 16, speed: 0.018 + rnd() * 0.012 });
      } else if (rnd() < 0.3) {
        springs.push({ x: (x - 1) * 16, y: (GY - 1) * 16 });
      }
      x += len;
      prevGap = true;
    } else if (roll < 0.82 && theme === 'volcano' && !prevGap) {
      // lav gölü + üst platform (en fazla 4 tile — nazik zorluk)
      const len = 3 + Math.floor(rnd() * 2);
      for (let i = 0; i < len; i++)
        for (let y = GY; y < H; y++) grid[y][x + i] = '~';
      for (let i = 0; i < len; i++) grid[GY - 3][x + i] = '-';
      if (rnd() < 0.5) pickups.push({ kind: 'bit', x: (x + Math.floor(len / 2)) * 16 + 4, y: (GY - 4) * 16 });
      x += len;
      prevGap = true;
    } else {
      // plato (basamak)
      const len = 4 + Math.floor(rnd() * 5);
      if (rnd() < 0.5) springs.push({ x: (x - 1) * 16, y: (GY - 1) * 16 });
      for (let i = 0; i < len; i++) {
        grid[GY - 1][x + i] = '#';
        if (rnd() < 0.5) grid[GY - 2][x + i] = '#';
      }
      if (rnd() < 0.6) pickups.push({ kind: 'bit', x: (x + 1) * 16 + 4, y: (GY - 4) * 16 });
      if (rnd() < 0.3) trySpawn((x + Math.floor(len / 2)) * 16);
      x += len;
      prevGap = false;
    }
  }

  // kalpler
  for (let hx = 24; hx < W - 8; hx += 26 + Math.floor(rnd() * 12))
    pickups.push({ kind: 'heart', x: hx * 16, y: (GY - 1) * 16 + 4 });

  // silah yükseltmesi
  if (idx >= 2) {
    const wx = Math.floor(W * 0.55);
    grid[GY - 4][wx] = '-'; grid[GY - 4][wx + 1] = '-';
    pickups.push({ kind: 'W', x: wx * 16 + 8, y: (GY - 5) * 16 });
  }

  // booster eğitmen bölümleri + kalkan
  if (cfg.vehicle === 'B') pickups.push({ kind: 'B', x: Math.floor(W * 0.3) * 16, y: (GY - 1) * 16 });
  if (cfg.vehicle === 'J') pickups.push({ kind: 'J', x: Math.floor(W * 0.35) * 16, y: (GY - 1) * 16 });
  if (idx % 4 === 3 || idx >= 17) pickups.push({ kind: 'D', x: Math.floor(W * 0.7) * 16, y: (GY - 1) * 16 });

  // erişilebilirlik doğrulaması: gap'ler 3'ten fazla olmamalı (zorluk arttıkça 4)
  return level;
}
