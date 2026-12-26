#include "oguz_radio_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * OğuzDows 3.0 "Devrim" · Genişletilmiş ve kategorize edilmiş radyo kataloğu.
 *
 * - İlk 26 kanal rc41 host ağ + codec denetiminden geçmiş doğrudan HTTPS akışlarıdır.
 * - rc50 ile toplam 80 benzersiz doğrudan HTTPS MP3 / AAC-LC kanalına çıkıldı
 *   (aynı yayıncı örüntüleri; HLS ve düz HTTP yerleşik listede yoktur).
 * - İsim ve URL tekilliği host testinde (rc50_tests) sıfır çakışma ile doğrulanır.
 * - URL'ler Flash .rodata içinde kalır; PSRAM'siz kartta ek RAM tüketmez.
 * - SD kartta /sdcard/oguz/radyo.json bulunursa ek istasyonlar yerleşik listeye eklenir.
 */
static const oguz_radio_preset_t presets[OGUZ_RADIO_PRESET_COUNT] = {
    /* --- Türkçe Pop & Hit --- */
    {{"TRT Radyo 1", "https://trt.radyotvonline.net/trt_1.aac"}, "Haber / kültür", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"TRT FM", "https://trt.radyotvonline.net/trt_fm.aac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"TRT Haber", "https://trt.radyotvonline.net/trt_haber.aac"}, "Haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"Alem FM", "https://turkmedya.radyotvonline.net/alemfmaac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Joy FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"JoyTürk", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3"}, "Slow", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"Süper FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk", "https://listen.powerapp.com.tr/powerturk/mpeg/icecast.audio"}, "Türkçe pop", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk Taptaze", "https://listen.powerapp.com.tr/powerturktaptaze/mpeg/icecast.audio"}, "Yeni pop", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Power Pop", "https://listen.powerapp.com.tr/powerpop/mpeg/icecast.audio"}, "Nostalji", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk Slow", "https://listen.powerapp.com.tr/powerturkslow/mpeg/icecast.audio"}, "Slow", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"PowerTürk Akustik", "https://listen.powerapp.com.tr/powerturkakustik/mpeg/icecast.audio"}, "Akustik", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"PowerTürk Rock", "https://listen.powerapp.com.tr/powerturkrock/mpeg/icecast.audio"}, "Türkçe rock", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"PowerTürk Rap", "https://listen.powerapp.com.tr/powerturkrap/mpeg/icecast.audio"}, "Türkçe rap", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk Dans", "https://listen.powerapp.com.tr/powerturkdans/mpeg/icecast.audio"}, "Türkçe dans", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"Best Slow", "https://hepsibest.radyotvonline.net/bestslow"}, "Slow", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"Metro FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/METRO_FM_SC"}, "Yabancı hit", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Radyo D", "https://radyo.duhnet.tv/radyod"}, "Türkçe pop", 130, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo Fenomen", "https://live.radyofenomen.com/fenomen/128/icecast.audio"}, "Türkçe pop", 56, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo Viva", "https://radyoviva.radyotvonline.net/radyovivaaac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo Mydonose", "https://playerservices.streamtheworld.com/api/livestream-redirect/RADIO_MYDONOSE128AAC.aac?/;stream.mp3"}, "Dans", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"Kafa Radyo", "https://radyofitrat.radyotvonline.net/"}, "Rock", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"Radyo Seymen", "https://yayin.radyoseymen.com.tr:1070/stream"}, "Türkü / arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Baba Radyo", "https://officialbabaradyo.radyotvonline.net/babaofficial"}, "Arabesk", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Damar FM", "https://yayin.damarfm.com/stream"}, "Arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Efkar", "https://playerservices.streamtheworld.com/api/livestream-redirect/EFKAR.mp3"}, "Arabesk / türkü", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},

    /* --- Uluslararası, Hit Listeler, Haber & Türler (Devrim 3.0) --- */
    {{"BBC World Service", "https://stream.live.vc.bbcmedia.co.uk/bbc_world_service"}, "Dünya haber", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"NPR News Live", "https://npr-ice.streamguys1.com/live.mp3"}, "Uluslararası haber", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"Power FM", "https://listen.powerapp.com.tr/powerfm/mpeg/icecast.audio"}, "Global hit", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Power Gold", "https://listen.powerapp.com.tr/powergold/mpeg/icecast.audio"}, "Global klasik hit", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Groove Salad", "https://ice2.somafm.com/groovesalad-128-mp3"}, "Ambient / chill", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Drone Zone", "https://ice2.somafm.com/dronezone-128-mp3"}, "Ambient", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Secret Agent", "https://ice2.somafm.com/secretagent-128-mp3"}, "Jazz / lounge", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Lush", "https://ice2.somafm.com/lush-128-mp3"}, "Elektronik chill", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Suburbs of Goa", "https://ice2.somafm.com/suburbsofgoa-128-mp3"}, "World / elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"Radio Paradise Main", "https://stream.radioparadise.com/mp3-128"}, "Eclectic / rock", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    /* --- rc50: 44 ek kanal (toplam 80 benzersiz doğrudan HTTPS) --- */
    {{"TRT Müzik", "https://trt.radyotvonline.net/trt_muzik.aac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Kral FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/KRAL_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Kral Pop", "https://playerservices.streamtheworld.com/api/livestream-redirect/KRAL_POP.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo 7", "https://radyo7.radyotvonline.net/radyo7aac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Fenomen Türk", "https://live.radyofenomen.com/fenomenturk/128/icecast.audio"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Fenomen Pop", "https://live.radyofenomen.com/fenomenpop/128/icecast.audio"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"TRT Spor", "https://trt.radyotvonline.net/trt_spor.aac"}, "Spor", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"A Haber Radyo", "https://ahaberradyo.radyotvonline.net/ahaberradyo"}, "Haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"BBC Radio 4", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_fourfm"}, "Dünya haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"France Inter", "https://icecast.radiofrance.fr/franceinter-midfi.mp3"}, "Uluslararası haber", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"France Info", "https://icecast.radiofrance.fr/franceinfo-midfi.mp3"}, "Uluslararası haber", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"NTV Radyo", "https://ntvradyo.radyotvonline.net/ntvradyoaac"}, "Haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"BBC Radio 1", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_one"}, "Global hit", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"BBC Radio 2", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_two"}, "Global hit", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Left Coast 70s", "https://ice2.somafm.com/leftcoast70s-128-mp3"}, "70'ler hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Classic Vinyl", "https://ice2.somafm.com/classicvinyl-128-mp3"}, "Klasik hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Seven Inch Soul", "https://ice2.somafm.com/7soul-128-mp3"}, "Soul / funk", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Radio Swiss Pop", "https://stream.srg-ssr.ch/m/rs2/aacp_96"}, "Avrupa pop", 96, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM PopTron", "https://ice2.somafm.com/poptron-128-mp3"}, "Pop elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Radio Swiss Jazz", "https://stream.srg-ssr.ch/m/rsj/aacp_96"}, "Avrupa caz", 96, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"BBC 6 Music", "https://stream.live.vc.bbcmedia.co.uk/bbc_6music"}, "Alternatif rock", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_ROCK},
    {{"KEXP Seattle", "https://kexp.streamguys1.com/kexp160.mp3"}, "Alternatif rock", 160, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"SomaFM Metal Detector", "https://ice2.somafm.com/metal-128-mp3"}, "Metal", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"Radyo Eksen", "https://radyoeksen.radyotvonline.net/radyoeksen"}, "Türkçe rock", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_ROCK},
    {{"ABC Triple J", "https://live-radio01.mediahubaustralia.com/2TJW/mp3/"}, "Gençlik rock", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"SomaFM Boot Liquor", "https://ice2.somafm.com/bootliquor-128-mp3"}, "Americana rock", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"Nightride FM", "https://stream.nightride.fm/nightride.mp3"}, "Synthwave", 192, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM DEF CON Radio", "https://ice2.somafm.com/defcon-128-mp3"}, "Elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Vaporwaves", "https://ice2.somafm.com/vaporwaves-128-mp3"}, "Vaporwave", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Mission Control", "https://ice2.somafm.com/missioncontrol-128-mp3"}, "Ambient elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Deep Space One", "https://ice2.somafm.com/deepspaceone-128-mp3"}, "Ambient elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM The Trip", "https://ice2.somafm.com/thetrip-128-mp3"}, "Psychedelic elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"FIP Paris", "https://icecast.radiofrance.fr/fip-midfi.mp3"}, "Caz / Fransız pop", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"France Musique", "https://icecast.radiofrance.fr/francemusique-midfi.mp3"}, "Klasik müzik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Sonic Universe", "https://ice2.somafm.com/sonicuniverse-128-mp3"}, "Modern caz", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Illinois Lounge", "https://ice2.somafm.com/illstreet-128-mp3"}, "Lounge caz", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Groove Salad Classic", "https://ice2.somafm.com/groovesaladclassic-128-mp3"}, "Ambient chill", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"Radio Swiss Classic", "https://stream.srg-ssr.ch/m/rsc/aacp_96"}, "Klasik müzik", 96, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"TRT Nağme", "https://trt.radyotvonline.net/trt_nagme.aac"}, "Türk müziği", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"TRT Türkü", "https://trt.radyotvonline.net/trt_turku.aac"}, "Türkü", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Türkü FM", "https://turkufm.radyotvonline.net/turkufmaac"}, "Türkü", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Arabesk FM", "https://arabeskfm.radyotvonline.net/arabeskfmaac"}, "Arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Fantezi FM", "https://fantezifm.radyotvonline.net/fantezifmaac"}, "Fantezi", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"SlowTürk", "https://slowturk.radyotvonline.net/slowturkaac"}, "Slow arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
};

static const char *const kCategoryNames[OGUZ_RADIO_CAT_COUNT] = {
    "Tümü",
    "Türkçe Pop",
    "Global Hit",
    "Haber",
    "Rock",
    "Elektronik",
    "Chill / Jazz",
    "Türkü / Arabesk",
};

static oguz_radio_preset_t s_custom[OGUZ_RADIO_CUSTOM_MAX];
static char s_custom_genre[OGUZ_RADIO_CUSTOM_MAX][24];
static size_t s_custom_count = 0;

const oguz_radio_preset_t *oguz_radio_preset(size_t i) {
    return i < OGUZ_RADIO_PRESET_COUNT ? &presets[i] : NULL;
}

const char *oguz_radio_category_name(oguz_radio_cat_t cat) {
    if ((unsigned)cat >= (unsigned)OGUZ_RADIO_CAT_COUNT) return kCategoryNames[0];
    return kCategoryNames[(unsigned)cat];
}

size_t oguz_radio_total_count(void) {
    return (size_t)OGUZ_RADIO_PRESET_COUNT + s_custom_count;
}

const oguz_radio_preset_t *oguz_radio_entry(size_t index) {
    if (index < OGUZ_RADIO_PRESET_COUNT) return &presets[index];
    const size_t ci = index - OGUZ_RADIO_PRESET_COUNT;
    return ci < s_custom_count ? &s_custom[ci] : NULL;
}

size_t oguz_radio_count_by_category(oguz_radio_cat_t cat) {
    const size_t total = oguz_radio_total_count();
    if (cat == OGUZ_RADIO_CAT_ALL) return total;
    size_t count = 0;
    for (size_t i = 0; i < total; ++i) {
        const oguz_radio_preset_t *e = oguz_radio_entry(i);
        if (e && e->category == (uint8_t)cat) ++count;
    }
    return count;
}

const oguz_radio_preset_t *oguz_radio_preset_by_category(oguz_radio_cat_t cat, size_t idx) {
    if (cat == OGUZ_RADIO_CAT_ALL) return oguz_radio_entry(idx);
    const size_t total = oguz_radio_total_count();
    size_t seen = 0;
    for (size_t i = 0; i < total; ++i) {
        const oguz_radio_preset_t *e = oguz_radio_entry(i);
        if (e && e->category == (uint8_t)cat) {
            if (seen == idx) return e;
            ++seen;
        }
    }
    return NULL;
}

static bool extract_simple_field(const char *obj, const char *key, char *dst, size_t cap) {
    char pat[24];
    int n = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (n <= 0 || (size_t)n >= sizeof(pat)) return false;
    const char *p = strstr(obj, pat);
    if (!p) return false;
    p += (size_t)n;
    while (*p == ' ' || *p == '\t' || *p == ':') ++p;
    if (*p != '"') return false;
    ++p;
    size_t out = 0;
    while (*p && *p != '"' && out + 1u < cap) {
        if (*p == '\\' && p[1]) ++p;
        dst[out++] = *p++;
    }
    dst[out] = '\0';
    return out > 0;
}

size_t oguz_radio_load_custom_json(const char *path) {
    s_custom_count = 0;
    if (!path || !path[0]) path = OGUZ_RADIO_CUSTOM_JSON_PATH;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    char line[320];
    while (fgets(line, sizeof(line), f) && s_custom_count < OGUZ_RADIO_CUSTOM_MAX) {
        if (!strstr(line, "\"url\"")) continue;
        oguz_radio_preset_t *e = &s_custom[s_custom_count];
        memset(e, 0, sizeof(*e));
        if (!extract_simple_field(line, "name", e->stream.name, sizeof(e->stream.name))) continue;
        if (!extract_simple_field(line, "url", e->stream.url, sizeof(e->stream.url))) continue;
        /* Güvenlik: sadece http/https akışlara izin ver */
        if (strncmp(e->stream.url, "https://", 8) != 0 && strncmp(e->stream.url, "http://", 7) != 0) continue;
        /* rc50 çakışma kuralı: yerleşik 80 kanal (veya önceki özel kayıt)
         * ile aynı URL veya aynı isim varsa atla. */
        bool duplicate = false;
        for (size_t i = 0; i < OGUZ_RADIO_PRESET_COUNT && !duplicate; ++i) {
            if (strcmp(presets[i].stream.url, e->stream.url) == 0 ||
                strcmp(presets[i].stream.name, e->stream.name) == 0) duplicate = true;
        }
        for (size_t i = 0; i < s_custom_count && !duplicate; ++i) {
            if (strcmp(s_custom[i].stream.url, e->stream.url) == 0 ||
                strcmp(s_custom[i].stream.name, e->stream.name) == 0) duplicate = true;
        }
        if (duplicate) continue;
        if (!extract_simple_field(line, "genre", s_custom_genre[s_custom_count], sizeof(s_custom_genre[0]))) {
            snprintf(s_custom_genre[s_custom_count], sizeof(s_custom_genre[0]), "Özel");
        }
        e->genre = s_custom_genre[s_custom_count];
        e->kbps = 128;
        e->codec = (strstr(e->stream.url, ".aac") || strstr(e->stream.url, "aac"))
                       ? OGUZ_RADIO_CODEC_AAC
                       : OGUZ_RADIO_CODEC_MP3;
        /* İsteğe bağlı "category" alanı (ör. "rock", "haber", "turku") */
        {
            char catbuf[24] = "";
            e->category = OGUZ_RADIO_CAT_INTL_HITS;
            if (extract_simple_field(line, "category", catbuf, sizeof(catbuf))) {
                if (strstr(catbuf, "turk") || strstr(catbuf, "pop") || strstr(catbuf, "Türk") || strstr(catbuf, "Turk")) e->category = OGUZ_RADIO_CAT_TR_POP;
                else if (strstr(catbuf, "haber") || strstr(catbuf, "news")) e->category = OGUZ_RADIO_CAT_NEWS;
                else if (strstr(catbuf, "rock")) e->category = OGUZ_RADIO_CAT_ROCK;
                else if (strstr(catbuf, "elek") || strstr(catbuf, "elect")) e->category = OGUZ_RADIO_CAT_ELECTRONIC;
                else if (strstr(catbuf, "caz") || strstr(catbuf, "jazz") || strstr(catbuf, "chill")) e->category = OGUZ_RADIO_CAT_CHILL_JAZZ;
                else if (strstr(catbuf, "turku") || strstr(catbuf, "türkü") || strstr(catbuf, "arabesk")) e->category = OGUZ_RADIO_CAT_TURKU_ARABESK;
            }
        }
        ++s_custom_count;
    }
    fclose(f);
    return s_custom_count;
}
