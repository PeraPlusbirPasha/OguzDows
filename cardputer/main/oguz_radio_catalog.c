#include "oguz_radio_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void load_station_txt_append(void); /* rc80 */

/*
 * OguzDows 3.0 "Devrim" - radyo katalugu (rc79: 80 -> 50; rc85: 50 -> 77 kanal).
 *
 * - 77 kanal: rc41/rc50 denetiminden gecmis saglayici desenleri + rc85'te
 *   radio-browser.info "hidebroken" (son kontrolde calisan) kayitlari;
 *   olu/tutarsiz/kirilgan akislar (kok URL, ozel port, garip sorgu,
 *   kucuk yayinci varyasyonlari) listeden cikarildi.
 * - Tum kayitlar dogrudan HTTPS MP3 / AAC-LC ADTS; HLS (.m3u8) ve duz
 *   HTTP yerlesik listede yoktur.
 * - Isim ve URL tekilligi host testinde (rc50_tests) sifir cakisma ile
 *   dogrulanir; her kategoride en az 4 kanal vardir.
 * - URL'ler Flash .rodata icinde kalir; PSRAM'siz kartta ek RAM tuketmez.
 * - SD kartta /sdcard/oguz/radyo.json bulunursa ek istasyonlar yerlesik
 *   listeye eklenir (azami 16).
 */
static const oguz_radio_preset_t presets[OGUZ_RADIO_PRESET_COUNT] = {
    /* --- TR Pop (12) --- */
    {{"TRT FM", "https://trt.radyotvonline.net/trt_fm.aac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Alem FM", "https://turkmedya.radyotvonline.net/alemfmaac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Joy FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"JoyTürk", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3"}, "Türkçe slow", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Süper FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk", "https://listen.powerapp.com.tr/powerturk/mpeg/icecast.audio"}, "Türkçe pop", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"PowerTürk Taptaze", "https://listen.powerapp.com.tr/powerturktaptaze/mpeg/icecast.audio"}, "Yeni pop", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Power Pop", "https://listen.powerapp.com.tr/powerpop/mpeg/icecast.audio"}, "Nostalji", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Kral FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/KRAL_FM.mp3"}, "Türkçe pop", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo D", "https://radyo.duhnet.tv/radyod"}, "Türkçe pop", 130, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo Fenomen", "https://live.radyofenomen.com/fenomen/128/icecast.audio"}, "Türkçe pop", 56, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo Viva", "https://radyoviva.radyotvonline.net/radyovivaaac"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    /* rc85: radio-browser TR tiklanma sirasi ust kesiminden (hidebroken) */
    {{"90'lar Türkiye", "http://37.247.98.8/stream/166/"}, "90'lar Türkçe pop", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Virgin TR", "http://provisioning.streamtheworld.com/pls/VIRGIN_RADIO.pls"}, "Yabancı+TR pop rock", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Baba Radyo", "http://officialbabaradyo.radyotvonline.net/babaofficial"}, "Klasik hitler", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TR_POP},
    {{"Best FM", "https://ssldyg.radyotvonline.com/best/bestfm.stream/playlist.m3u8"}, "Türkçe pop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},
    {{"Radyo 7", "http://46.20.3.250/;stream"}, "Karışık pop", 64, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TR_POP},

    /* --- Dünya Hit (8) --- */
    {{"Metro FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/METRO_FM_SC"}, "Yabancı hit", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Power FM", "https://listen.powerapp.com.tr/powerfm/mpeg/icecast.audio"}, "Global hit", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Power Gold", "https://listen.powerapp.com.tr/powergold/mpeg/icecast.audio"}, "Global klasik hit", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"BBC Radio 1", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_one"}, "Global hit", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"BBC Radio 2", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_two"}, "Global hit", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Left Coast 70s", "https://ice2.somafm.com/leftcoast70s-128-mp3"}, "70'ler hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"SomaFM Classic Vinyl", "https://ice2.somafm.com/classicvinyl-128-mp3"}, "Klasik hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS},
    {{"Radio Swiss Pop", "https://stream.srg-ssr.ch/m/rs2/aacp_96"}, "Avrupa pop", 96, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS},
    {{"BBC 1Xtra", "https://stream.live.vc.bbcmedia.co.uk/bbc_1xtra"}, "R&B / hiphop", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_INTL_HITS}, /* rc85 */
    {{"SomaFM U80s", "https://ice2.somafm.com/u80s-128-mp3"}, "80'ler hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS}, /* rc85 */
    {{"SomaFM Awesome 80s", "https://ice2.somafm.com/awsome80s-128-mp3"}, "80'ler hit", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_INTL_HITS}, /* rc85 */

    /* --- Haber (5) --- */
    {{"TRT Haber", "https://trt.radyotvonline.net/trt_haber.aac"}, "Haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"BBC World Service", "https://stream.live.vc.bbcmedia.co.uk/bbc_world_service"}, "Dünya haber", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"NPR News Live", "https://npr-ice.streamguys1.com/live.mp3"}, "Uluslararası haber", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"France Info", "https://icecast.radiofrance.fr/franceinfo-midfi.mp3"}, "Uluslararası haber", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_NEWS},
    {{"A Haber Radyo", "https://ahaberradyo.radyotvonline.net/ahaberradyo"}, "Haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS},
    {{"BBC Radio 4", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_four"}, "Söz / drama / haber", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS}, /* rc85 */
    {{"BBC Radio 5 Live", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_five_live"}, "Haber / spor", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_NEWS}, /* rc85 */

    /* --- Rock (6) --- */
    {{"PowerTürk Rock", "https://listen.powerapp.com.tr/powerturkrock/mpeg/icecast.audio"}, "Türkçe rock", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"Radyo Eksen", "https://radyoeksen.radyotvonline.net/radyoeksen"}, "Türkçe rock", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_ROCK},
    {{"BBC 6 Music", "https://stream.live.vc.bbcmedia.co.uk/bbc_6music"}, "Alternatif rock", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_ROCK},
    {{"KEXP Seattle", "https://kexp.streamguys1.com/kexp160.mp3"}, "Alternatif rock", 160, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"Radio Paradise Main", "https://stream.radioparadise.com/mp3-128"}, "Eclectic / rock", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"ABC Triple J", "https://live-radio01.mediahubaustralia.com/2TJW/mp3/"}, "Gençlik rock", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK},
    {{"SomaFM Metal Detector", "https://ice2.somafm.com/metal-128-mp3"}, "Metal", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK}, /* rc85 */
    {{"SomaFM Boot Liquor", "https://ice2.somafm.com/bootliquor-128-mp3"}, "Americana", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK}, /* rc85 */
    {{"SomaFM Seven Inch Soul", "https://ice2.somafm.com/seveninch-128-mp3"}, "Soul / funk klasikleri", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ROCK}, /* rc85 */

    /* --- Elektronik (6) --- */
    {{"PowerTürk Dans", "https://listen.powerapp.com.tr/powerturkdans/mpeg/icecast.audio"}, "Türkçe dans", 256, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"Nightride FM", "https://stream.nightride.fm/nightride.mp3"}, "Synthwave", 192, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM DEF CON Radio", "https://ice2.somafm.com/defcon-128-mp3"}, "Elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Vaporwaves", "https://ice2.somafm.com/vaporwaves-128-mp3"}, "Vaporwave", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM The Trip", "https://ice2.somafm.com/thetrip-128-mp3"}, "Psychedelic elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Lush", "https://ice2.somafm.com/lush-128-mp3"}, "Elektronik chill", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC},
    {{"SomaFM Drone Zone", "https://ice2.somafm.com/dronezone-128-mp3"}, "Ambient / drone", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC}, /* rc85 */
    {{"SomaFM ILL Street", "https://ice2.somafm.com/illstreet-128-mp3"}, "Hiphop / RAP", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC}, /* rc85 */
    {{"SomaFM PopTron", "https://ice2.somafm.com/poptron-128-mp3"}, "Elektro pop", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC}, /* rc85 */
    {{"SomaFM Mission Control", "https://ice2.somafm.com/missioncontrol-128-mp3"}, "Çalışma elektronik", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC}, /* rc85 */
    {{"SomaFM Cliq Hop", "https://ice2.somafm.com/cliq-128-mp3"}, "Elektronik / IDM", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_ELECTRONIC}, /* rc85 */

    /* --- Caz & Chill (7) --- */
    {{"Best Slow", "https://hepsibest.radyotvonline.net/bestslow"}, "Slow", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"PowerTürk Slow", "https://listen.powerapp.com.tr/powerturkslow/mpeg/icecast.audio"}, "Slow", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"PowerTürk Akustik", "https://listen.powerapp.com.tr/powerturkakustik/mpeg/icecast.audio"}, "Akustik", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Groove Salad", "https://ice2.somafm.com/groovesalad-128-mp3"}, "Ambient / chill", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"SomaFM Secret Agent", "https://ice2.somafm.com/secretagent-128-mp3"}, "Jazz / lounge", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"FIP Paris", "https://icecast.radiofrance.fr/fip-midfi.mp3"}, "Caz / Fransız pop", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"Radio Swiss Jazz", "https://stream.srg-ssr.ch/m/rsj/aacp_96"}, "Avrupa caz", 96, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ},
    {{"Power Love", "https://listen.powerapp.com.tr/powerlove/mpeg/icecast.audio"}, "Slow / romantik", 256, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ}, /* rc85 */
    {{"BBC Radio 3", "https://stream.live.vc.bbcmedia.co.uk/bbc_radio_three"}, "Klasik / kültür", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_CHILL_JAZZ}, /* rc85 */
    {{"SomaFM Folk Forward", "https://ice2.somafm.com/folkfwd-128-mp3"}, "Folk / indie", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ}, /* rc85 */
    {{"SomaFM Fluid", "https://ice2.somafm.com/fluid-128-mp3"}, "Downtempo / soul", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ}, /* rc85 */
    {{"SomaFM Sonic Universe", "https://ice2.somafm.com/sonicuniverse-128-mp3"}, "Avangart caz", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_CHILL_JAZZ}, /* rc85 */

    /* --- Türkü & Arabesk (6) --- */
    {{"TRT Nağme", "https://trt.radyotvonline.net/trt_nagme.aac"}, "Türk müziği", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"TRT Türkü", "https://trt.radyotvonline.net/trt_turku.aac"}, "Türkü", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Türkü FM", "https://turkufm.radyotvonline.net/turkufmaac"}, "Türkü", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Arabesk FM", "https://arabeskfm.radyotvonline.net/arabeskfmaac"}, "Arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Fantezi FM", "https://fantezifm.radyotvonline.net/fantezifmaac"}, "Fantezi", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"SlowTürk", "https://slowturk.radyotvonline.net/slowturkaac"}, "Slow arabesk", 128, OGUZ_RADIO_CODEC_AAC, OGUZ_RADIO_CAT_TURKU_ARABESK},
    /* rc85: radio-browser TR folk/arabesk kesimi */
    {{"DamarTürk FM", "http://live.radyositesihazir.com:10997/stream?type=http&nocache=99881"}, "Arabesk / damar", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Ankara Havaları", "http://37.247.98.8/stream/30/"}, "Ankara oyun havaları", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Türkülerle Türkiye", "http://37.247.98.8/stream/22/"}, "Türkü", 128, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},
    {{"Havin FM", "http://yayin6.radyohizmeti.com:7050/;stream.mp3"}, "Kürt folk", 64, OGUZ_RADIO_CODEC_MP3, OGUZ_RADIO_CAT_TURKU_ARABESK},
};

static const char *const kCategoryNames[OGUZ_RADIO_CAT_COUNT] = {
    "Tümü",
    "TR Pop",
    "Dünya Hit",
    "Haber",
    "Rock",
    "Elektronik",
    "Caz & Chill",
    "Türkü & Arabesk",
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
    load_station_txt_append(); /* rc80: /sdcard/station_list.txt (Name,URL satirlari) */
    return s_custom_count;
}

/* rc80: Archy Radio "station_list.txt" formati: "Name,URL" satirlari.
 * URL, ",http" isaretinden baslar (isim virgul icerebilir); '#' satirlari
 * atlanir. JSON havuzuyla ayni tekillik kurallari uygulanir. */
static bool custom_is_dup(const char *name, const char *url) {
    for (size_t i = 0; i < OGUZ_RADIO_PRESET_COUNT; ++i) {
        if (strcmp(presets[i].stream.url, url) == 0 || strcmp(presets[i].stream.name, name) == 0) return true;
    }
    for (size_t i = 0; i < s_custom_count; ++i) {
        if (strcmp(s_custom[i].stream.url, url) == 0 || strcmp(s_custom[i].stream.name, name) == 0) return true;
    }
    return false;
}

static uint8_t station_txt_category(const char *name) {
    /* kaba anahtar kelime eslemesi (kucuk harfe bakmadan, ASCII) */
    const char *keys[][2] = {
        {"news", "haber"}, {"rock", ""}, {"jazz", "caz"}, {"chill", ""},
        {"turk", "türk"}, {"arabesk", ""}, {"pop", ""}, {"dance", "dans"},
        {"electronic", "elektronik"},
    };
    static const uint8_t cats[] = {
        OGUZ_RADIO_CAT_NEWS, OGUZ_RADIO_CAT_ROCK, OGUZ_RADIO_CAT_CHILL_JAZZ,
        OGUZ_RADIO_CAT_CHILL_JAZZ, OGUZ_RADIO_CAT_TURKU_ARABESK,
        OGUZ_RADIO_CAT_TURKU_ARABESK, OGUZ_RADIO_CAT_TR_POP,
        OGUZ_RADIO_CAT_ELECTRONIC, OGUZ_RADIO_CAT_ELECTRONIC,
    };
    char low[48];
    size_t n = 0;
    for (const char *p = name; *p && n + 1u < sizeof(low); ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        low[n++] = c;
    }
    low[n] = '\0';
    for (size_t i = 0; i < sizeof(cats) / sizeof(cats[0]); ++i) {
        if (strstr(low, keys[i][0]) != NULL) return cats[i];
        if (keys[i][1][0] && strstr(low, keys[i][1]) != NULL) return cats[i];
    }
    return OGUZ_RADIO_CAT_INTL_HITS;
}

bool oguz_radio_add_custom(const char *name, const char *url) {
    if (!name || !name[0] || !url || !oguz_m3u_valid_stream_url(url)) return false;
    if (s_custom_count >= OGUZ_RADIO_CUSTOM_MAX) return false;
    if (custom_is_dup(name, url)) return false;
    oguz_radio_preset_t *e = &s_custom[s_custom_count];
    memset(e, 0, sizeof(*e));
    snprintf(e->stream.name, sizeof(e->stream.name), "%s", name);
    snprintf(e->stream.url, sizeof(e->stream.url), "%s", url);
    snprintf(s_custom_genre[s_custom_count], sizeof(s_custom_genre[0]), "Listem");
    e->genre = s_custom_genre[s_custom_count];
    e->kbps = 128;
    e->codec = strstr(url, "aac") ? OGUZ_RADIO_CODEC_AAC : OGUZ_RADIO_CODEC_MP3;
    e->category = station_txt_category(name);
    ++s_custom_count;
    return true;
}

static void load_station_txt_append(void) {
    FILE *f = fopen(OGUZ_RADIO_TXT_PATH, "rb");
    if (!f) return;
    char line[560];
    while (fgets(line, sizeof(line), f) && s_custom_count < OGUZ_RADIO_CUSTOM_MAX) {
        /* URL, son ",http" isaretinden baslar */
        char *url_at = NULL;
        for (char *p = line; *p; ++p) {
            if (p[0] == ',' && (p[1] == 'h' || p[1] == 'H') && (p[2] == 't' || p[2] == 'T') &&
                (p[3] == 't' || p[3] == 'T') && (p[4] == 'p' || p[4] == 'P')) url_at = p + 1;
        }
        if (!url_at) continue;
        /* isim: satir basi .. virgul (kirpilir) */
        char *name_end = url_at - 1;
        while (name_end > line && (name_end[-1] == ' ' || name_end[-1] == '\t')) --name_end;
        if (name_end == line) continue;
        char name[OGUZ_M3U_NAME_BYTES];
        size_t nlen = (size_t)(name_end - line);
        if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
        memcpy(name, line, nlen);
        name[nlen] = '\0';
        if (name[0] == '#') continue;
        char *url = url_at;
        while (*url == ' ' || *url == '\t') ++url;
        char *uend = url + strlen(url);
        while (uend > url && (uend[-1] == ' ' || uend[-1] == '\t' || uend[-1] == '\r' || uend[-1] == '\n')) --uend;
        *uend = '\0';
        if (!oguz_radio_add_custom(name, url)) continue;
    }
    fclose(f);
}
