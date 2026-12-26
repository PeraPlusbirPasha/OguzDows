#!/usr/bin/env python3
"""Küçük Türkçe kelime-bigram dil modelini eğitip C başlığı üretir.

Model tamamen Flash .rodata'dadır: 0 bayt çalışma zamanı SRAM'i (üretici
yalnızca birkaç yüz bayt yığın kullanır). Parametre değil, istatistiksel bir
dil modelidir: derlemdeki kelime ardışıklıklarını sıklağa göre öğrenir.

Çıktı: cardputer/main/oguz_ai_tr_model.h
"""
from __future__ import annotations

import re
import unicodedata
from collections import Counter, defaultdict
from pathlib import Path

MAX_EDGES_PER_WORD = 8

CORPUS = [
    # Sohbet / selamlaşma
    "Merhaba, ben OğuzDows Cep'in yerleşik Türkçe dil modeliyim.",
    "Bugün sana nasıl yardımcı olabilirim?",
    "Bu cihaz internet olmadan da çalışan küçük bir Türkçe asistan taşır.",
    "Adım Oğuz, seninle Türkçe konuşmayı seviyorum.",
    "Nasılsın? Umarım günün güzel geçiyordur.",
    "İyiyim, teşekkür ederim. Sen nasılsın?",
    "Bugün hava çok güzel, dışarıda yürüyüş yapmak iyi gelir.",
    "Yorgunsan biraz dinlen ve bol su iç.",
    "Küçük hedefler koy, her gün biraz ilerle.",
    "Öğrenmek sabır ister, ama zamanla her şey yerine oturur.",
    "Sana nasıl yardım edebilirim?",
    "Bunu duymak güzel, umarım günün iyi geçer.",
    "Ben burada olduğum sürece sorularını yanıtlamaya çalışırım.",
    "Anladım, anlatmaya devam edebilirsin.",
    "Haklısın, bu konuda dikkatli olmak gerekir.",
    "Teşekkürler, sana da iyi günler dilerim.",
    # Cihaz
    "Bu cihazın adı Cardputer ADV ve üzerinde OğuzDows Cep çalışır.",
    "Cardputer ADV modelinde PSRAM yoktur, bu yüzden bellek dikkatli kullanılır.",
    "Esp32 çipinde sekiz megabayt flaş ve beş yüz on iki kilobayt bellek vardır.",
    "Ekran iki yüz kırk çarpı yüz otuz beş pikseldir.",
    "Ayarlar menüsünden temayı, parlaklığı ve ses düzeyini değiştirebilirsin.",
    "Wi-Fi ağına bağlanmak için Ayarlar bölümünü aç.",
    "Radyo dinlemek için ana ekrandaki Radyo kutusunu seç.",
    "Bellek ekranı boş belleği gösterir ve tek tuşla oturumları kapatır.",
    "Dosya sunucusu açıkken bilgisayarından SD karta dosya gönderebilirsin.",
    "Cihaz kendi Wi-Fi ağını açınca bağlanan cihazlar otomatik olarak portala yönlenir.",
    "Yerel model cihazın içinde saklıdır ve internet gerektirmez.",
    "Model küçük bir istatistiksel Türkçe modeldir, büyük dil modelleriyle karıştırılmamalıdır.",
    "Oyunlar bölümünde yılan, tetris, pacman ve mayın tarlası gibi oyunlar bulunur.",
    "Bir oyunu açmak için üzerine gel ve Enter tuşuna bas.",
    "Her oyunun kendine ait bir yüksek puanı vardır.",
    "Wi-Fi ağı bağlı değilse haberler ve web araması çalışmaz.",
    "Şarj göstergesi azaldığında cihazı USB kablosuyla şarj et.",
    "Klavyede Türkçe harfler için Alt tuşuyla birlikte ilgili harfe bas.",
    # Radyo / müzik
    "Radyoda MP3 ve AAC yayınları ilk çerçeveden otomatik olarak seçilir.",
    "İyi bir yayın için yeterli bellek ve kararlı bir bağlantı gerekir.",
    "Müzik dinlemek insanın ruhunu dinlendirir.",
    "Sevdiğin şarkıyı bulduğunda sesini aç ve keyfine bak.",
    # Günlük yaşam
    "Sabah erken kalkmak günün geri kalanını daha verimli yapar.",
    "Kahvaltıda peynir, zeytin ve domates yemeyi seviyorum.",
    "Türk kahvesi içmek sohbeti güzelleştirir.",
    "Kitap okumak kelime dağarcığını geliştirir.",
    "Trafikte dikkatli olmak hepimiz için önemlidir.",
    "Yağmur yağarken camdan dışarıyı izlemek huzur verir.",
    "Akşam olunca güneş batar ve sokaklar sakinleşir.",
    "Hafta sonu ailemle birlikte vakit geçirmeyi seviyorum.",
    "Bugün ne yemek pişirsem diye düşünüyorum.",
    "Çay demlemek için taze su kaynatmak gerekir.",
    "Bugün işlerim biraz yoğundu ama akşam rahatladım.",
    "Sabah spor yapmak enerji verir.",
    "Kahve içmeden uyanamıyorum.",
    "Bu akşam film izlemek için güzel bir fırsat.",
    "Yarın hava yağmurlu olabilir, şemsiyeni al.",
    "Yolculuk planlıyorsan önce biletini kontrol et.",
    "Telefonun şarjı bitmesin diye yanına powerbank al.",
    "İnternet yavaşsa sayfayı yenilemek yardımcı olabilir.",
    "Bir sorun olduğunda yeniden başlatmak çoğu zaman işe yarar.",
    "Bilgisayarında düzenli yedek almak verilerini korur.",
    "Kod yazarken küçük parçalar halinde denemek daha kolaydır.",
    "Bir hatayı bulmak için önce hatayı tekrar üretmek gerekir.",
    "Yeni bir dil öğrenmek düzenli pratik ister.",
    "Her gün on dakika okumak bile büyük fark yaratır.",
    "Uyumadan önce ekranı kapatmak daha iyi uyumanı sağlar.",
    "Su içmek baş ağrısına iyi gelir.",
    "Kısa bir yürüyüş fikirleri tazeler.",
    "Arkadaşlarınla sohbet etmek günün yorgunluğunu alır.",
    "Bugün kendin için güzel bir şey yap.",
    "Yarın daha iyi olacak, sadece biraz sabret.",
    "Plan yapmak işleri kolaylaştırır.",
    "Not almak unutmayı engeller.",
    # Motivasyon / yardım
    "Bir sorunla karşılaşırsan sakin ol ve adım adım düşün.",
    "Zor günler geçer, önemli olan umudunu kaybetmemektir.",
    "Başarılı olmak için çok çalışmak ve sabırlı olmak gerekir.",
    "Her gün yeni bir şey öğrenmek insanı geliştirir.",
    "Hayat kısa, sevdiklerine zaman ayır.",
    "Bir işi bitirmeden önce mutlaka kontrol et.",
    "Yardım istemek zayıflık değil, akıllılıktır.",
    "Sağlığın için düzenli uyu ve hareket et.",
    "Sevmediğin bir işi yaparken mola vermeyi unutma.",
    "Küçük bir mola bazen en iyi çözümdür.",
    "Bugün biraz yorgun görünüyorsun, kendine iyi bak.",
    "Sen elinden geleni yapıyorsun, bunu unutma.",
    "Her sabah yeni bir başlangıçtır.",
    "Doğru soru sormak, cevabın yarısını bulmaktır.",
    # Genel bilgi
    "Türkiye'nin başkenti Ankara'dır.",
    "İstanbul iki kıtanın buluştuğu güzel bir şehirdir.",
    "Su deniz seviyesinde yüz derecede kaynar.",
    "Bir yılda on iki ay vardır.",
    "Bir hafta yedi gündür.",
    "Bir saat altmış dakikadır.",
    "İnsan vücudunun büyük bir kısmı sudur.",
    "Güneş doğudan doğar ve batıdan batar.",
    "Kuzey yıldızı kuzeyi gösterir.",
    "Türkçe, sondan eklemeli bir dildir.",
    "Matematikte iki artı iki dört eder.",
    "Bir kilometre bin metredir.",
    "Dünya güneşin etrafında döner.",
    "Ay dünyanın uydusudur.",
    "Bir gün yirmi dört saattir.",
]

_TR_LOWER = str.maketrans({"I": "ı", "İ": "i"})


def tr_lower(text: str) -> str:
    return text.translate(_TR_LOWER).lower()


def normalize_sentence(text: str) -> list[str]:
    text = tr_lower(text).replace("’", "'").replace("‘", "'")
    text = re.sub(r"\s+", " ", text).strip()
    # Kelime içi kesme işaretlerini koru (OğuzDows'un gibi), diğer noktalama
    # yalnızca kelime sonundaki . ? ! olarak kalsın.
    tokens = []
    for raw in text.split(" "):
        tok = re.sub(r"^[^\wçğıöşüâîû']+|[^\wçğıöşüâîû'.?!]+$", "", raw)
        # Sondaki .?! korunur; içerideki noktalama temizlenir.
        m = re.match(r"^(.*?)([.?!]*)$", tok)
        core = re.sub(r"[^\wçğıöşüâîû']", "", m.group(1)) if m else ""
        if core:
            tokens.append(core + (m.group(2) if m else ""))
    return tokens


def build():
    unigram = Counter()
    bigram = defaultdict(Counter)
    for sentence in CORPUS:
        toks = ["<s>"] + normalize_sentence(sentence)
        for tok in toks[1:]:
            unigram[tok] += 1
        for a, b in zip(toks, toks[1:]):
            bigram[a][b] += 1
    # vocab: 0 = <s>, then words ordered by frequency (deterministic tiebreak)
    words = ["<s>"] + sorted(unigram, key=lambda w: (-unigram[w], w))
    # Drop words with no outgoing or incoming edge (not useful for generation),
    # except <s> (only outgoing) and sentence-final tokens (only incoming).
    index = {w: i for i, w in enumerate(words)}
    starts, counts, edges = [], [], []
    for w in words:
        starts.append(len(edges))
        if w == "<s>":
            pass
        # Final punctuation tokens are not contexts.
        ctx = bigram.get(w, Counter()) if not (w != "<s>" and w[-1] in ".?!") else Counter()
        items = sorted(ctx.items(), key=lambda kv: (-kv[1], kv[0]))[:MAX_EDGES_PER_WORD]
        counts.append(len(items))
        total = sum(c for _, c in items) or 1
        for target, c in items:
            weight = max(1, min(255, round(c * 255 / total)))
            edges.append((index[target], weight))
    return words, starts, counts, edges


def emit(words, starts, counts, edges) -> str:
    out = [
        "/* Auto-generated by cardputer/tools/train_tr_lm.py. Do not edit by hand.",
        " * Yerel Türkçe kelime-bigram modeli (istatistiksel, parametre değil).",
        " * Tüm tablo Flash .rodata'dadır; çalışma zamanı SRAM gerektirmez. */",
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        "#define OGUZ_AI_LM_CORPUS_SENTENCES %d" % len(CORPUS),
        "#define OGUZ_AI_LM_VOCAB_COUNT %d" % len(words),
        "#define OGUZ_AI_LM_EDGE_COUNT %d" % len(edges),
        "#define OGUZ_AI_LM_MAX_CONTEXT %d" % MAX_EDGES_PER_WORD,
        "",
        "typedef struct { uint16_t next; uint8_t weight; } oguz_ai_lm_edge_t;",
        "",
        "static const char *const OGUZ_AI_LM_WORDS[OGUZ_AI_LM_VOCAB_COUNT] = {",
    ]
    for w in words:
        out.append('    "%s",' % w)
    out += ["};", "", "static const uint16_t OGUZ_AI_LM_EDGE_START[OGUZ_AI_LM_VOCAB_COUNT] = {"]
    for i in range(0, len(starts), 16):
        out.append("    " + ", ".join(str(v) for v in starts[i:i + 16]) + ",")
    out += ["};", "", "static const uint8_t OGUZ_AI_LM_ROW_START[OGUZ_AI_LM_VOCAB_COUNT] = {"]
    for i in range(0, len(counts), 24):
        out.append("    " + ", ".join(str(v) for v in counts[i:i + 24]) + ",")
    out += ["};", "", "static const oguz_ai_lm_edge_t OGUZ_AI_LM_EDGES[OGUZ_AI_LM_EDGE_COUNT] = {"]
    for i in range(0, len(edges), 8):
        out.append("    " + ", ".join("{%d, %d}" % e for e in edges[i:i + 8]) + ",")
    out += ["};", ""]
    return "\n".join(out)


def main():
    words, starts, counts, edges = build()
    root = Path(__file__).resolve().parents[1]
    path = root / "main/oguz_ai_tr_model.h"
    path.write_text(emit(words, starts, counts, edges), encoding="utf-8")
    size = path.stat().st_size
    print("wrote %s: %d sentences, %d vocab, %d edges, %d bytes header" %
          (path.name, len(CORPUS), len(words), len(edges), size))


if __name__ == "__main__":
    main()
