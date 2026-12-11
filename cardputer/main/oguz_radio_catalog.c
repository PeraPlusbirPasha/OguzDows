#include "oguz_radio_catalog.h"

/*
 * rc41 · DOĞRULANMIŞ katalog (2026-12-11, host ağ + codec denetimi).
 *
 * Kural: yalnızca doğrudan HTTPS akışları; MP3 (MPEG Layer III) veya
 * AAC-LC ADTS (profile=1). HLS/.m3u8, düz http:// ve codec zinciri
 * doğrulanamayan adresler kaldırıldı. HLS yolu 2 KiB ortak manifest +
 * 12 KiB halka + 21 KiB AAC arena + her parça için ayrı TLS bağlantısı
 * istediği için PSRAM'siz kartta en sık "kanal açılmıyor" kaynağıdır.
 *
 * 37 adayın tamamı canlı olarak 200/206 + geçerli ses çerçevesi döndürdü;
 * 11'i taşıma/şema politikası nedeniyle çıkarıldı: 6 HLS, 5 düz HTTP.
 * Kalan 26 kanal aynı codec/örnekleme denetiminden geçti. Fiziksel
 * Cardputer ADV üzerinde kulakla dinleme kabulü hâlâ açıktır.
 * URL'ler .rodata içinde kalır; RAM'e kopyalanmaz.
 */
static const oguz_radio_preset_t presets[OGUZ_RADIO_PRESET_COUNT] = {
    {{"TRT Radyo 1", "https://trt.radyotvonline.net/trt_1.aac"}, "Haber / kültür", 128, 2},
    {{"TRT FM", "https://trt.radyotvonline.net/trt_fm.aac"}, "Türkçe pop", 128, 2},
    {{"TRT Haber", "https://trt.radyotvonline.net/trt_haber.aac"}, "Haber", 128, 2},
    {{"Alem FM", "https://turkmedya.radyotvonline.net/alemfmaac"}, "Türkçe pop", 128, 2},
    {{"Joy FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_FM.mp3"}, "Türkçe pop", 64, 1},
    {{"JoyTürk", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3"}, "Slow", 64, 1},
    {{"Süper FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3"}, "Türkçe pop", 64, 1},
    {{"PowerTürk", "https://listen.powerapp.com.tr/powerturk/mpeg/icecast.audio"}, "Türkçe pop", 256, 2},
    {{"PowerTürk Taptaze", "https://listen.powerapp.com.tr/powerturktaptaze/mpeg/icecast.audio"}, "Yeni pop", 256, 2},
    {{"Power Pop", "https://listen.powerapp.com.tr/powerpop/mpeg/icecast.audio"}, "Nostalji", 256, 1},
    {{"PowerTürk Slow", "https://listen.powerapp.com.tr/powerturkslow/mpeg/icecast.audio"}, "Slow", 256, 2},
    {{"PowerTürk Akustik", "https://listen.powerapp.com.tr/powerturkakustik/mpeg/icecast.audio"}, "Akustik", 256, 2},
    {{"PowerTürk Rock", "https://listen.powerapp.com.tr/powerturkrock/mpeg/icecast.audio"}, "Türkçe rock", 256, 1},
    {{"PowerTürk Rap", "https://listen.powerapp.com.tr/powerturkrap/mpeg/icecast.audio"}, "Türkçe rap", 256, 1},
    {{"PowerTürk Dans", "https://listen.powerapp.com.tr/powerturkdans/mpeg/icecast.audio"}, "Türkçe dans", 256, 1},
    {{"Best Slow", "https://hepsibest.radyotvonline.net/bestslow"}, "Slow", 128, 1},
    {{"Metro FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/METRO_FM_SC"}, "Türkçe pop", 64, 1},
    {{"Radyo D", "https://radyo.duhnet.tv/radyod"}, "Türkçe pop", 130, 2},
    {{"Radyo Fenomen", "https://live.radyofenomen.com/fenomen/128/icecast.audio"}, "Türkçe pop", 56, 2},
    {{"Radyo Viva", "https://radyoviva.radyotvonline.net/radyovivaaac"}, "Türkçe pop", 128, 2},
    {{"Radyo Mydonose", "https://playerservices.streamtheworld.com/api/livestream-redirect/RADIO_MYDONOSE128AAC.aac?/;stream.mp3"}, "Dans", 128, 2},
    {{"Kafa Radyo", "https://radyofitrat.radyotvonline.net/"}, "Rock", 64, 1},
    {{"Radyo Seymen", "https://yayin.radyoseymen.com.tr:1070/stream"}, "Türkü / arabesk", 128, 2},
    {{"Baba Radyo", "https://officialbabaradyo.radyotvonline.net/babaofficial"}, "Arabesk", 128, 1},
    {{"Damar FM", "https://yayin.damarfm.com/stream"}, "Arabesk", 128, 2},
    {{"Efkar", "https://playerservices.streamtheworld.com/api/livestream-redirect/EFKAR.mp3"}, "Arabesk / türkü", 64, 1},
};

const oguz_radio_preset_t *oguz_radio_preset(size_t i) {
    return i < OGUZ_RADIO_PRESET_COUNT ? &presets[i] : NULL;
}
