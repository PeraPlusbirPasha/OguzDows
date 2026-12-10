#include "oguz_radio_catalog.h"

/* Flash-resident catalog. The URLs are deliberately kept in .rodata: the
 * no-PSRAM Cardputer must not copy 37 stream addresses into RAM. Direct MP3,
 * AAC/AAC+ Icecast and HLS are mixed so one transport path cannot hide a
 * broken station. */
static const oguz_radio_preset_t presets[OGUZ_RADIO_PRESET_COUNT] = {
    {{"TRT Radyo 1", "https://trt.radyotvonline.net/trt_1.aac"}, "Haber / kültür", 128},
    {{"TRT FM", "https://trt.radyotvonline.net/trt_fm.aac"}, "Türkçe pop", 128},
    {{"TRT Haber", "https://trt.radyotvonline.net/trt_haber.aac"}, "Haber", 128},
    {{"TRT Türkü", "https://rd-trtturku.medya.trt.com.tr/master.m3u8"}, "Türkü", 128},
    {{"TRT Nağme", "https://rd-trtnagme.medya.trt.com.tr/master.m3u8"}, "Sanat müziği", 128},
    {{"NTV Radyo", "http://ntvrdwmp.radyotvonline.com/"}, "Haber", 224},
    {{"Radyo Trafik", "http://37.247.100.118/stream/157/"}, "Trafik / şehir", 128},
    {{"Kral FM", "https://ssldyg.radyotvonline.com/smil/smil:kralfm.smil/playlist.m3u8"}, "Arabesk", 128},
    {{"Kral Pop", "https://ssldyg.radyotvonline.com/smil/smil:kralpop.smil/playlist.m3u8"}, "Türkçe pop", 128},
    {{"Alem FM", "https://turkmedya.radyotvonline.net/alemfmaac"}, "Türkçe pop", 128},
    {{"Joy FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_FM.mp3"}, "Türkçe pop", 64},
    {{"JoyTürk", "https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3"}, "Slow", 64},
    {{"Süper FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3"}, "Türkçe pop", 64},
    {{"PowerTürk", "https://listen.powerapp.com.tr/powerturk/mpeg/icecast.audio"}, "Türkçe pop", 256},
    {{"PowerTürk Taptaze", "https://listen.powerapp.com.tr/powerturktaptaze/mpeg/icecast.audio"}, "Yeni pop", 256},
    {{"Power Pop", "https://listen.powerapp.com.tr/powerpop/mpeg/icecast.audio"}, "Nostalji", 256},
    {{"PowerTürk Slow", "https://listen.powerapp.com.tr/powerturkslow/mpeg/icecast.audio"}, "Slow", 256},
    {{"PowerTürk Akustik", "https://listen.powerapp.com.tr/powerturkakustik/mpeg/icecast.audio"}, "Akustik", 256},
    {{"PowerTürk Rock", "https://listen.powerapp.com.tr/powerturkrock/mpeg/icecast.audio"}, "Türkçe rock", 256},
    {{"PowerTürk Rap", "https://listen.powerapp.com.tr/powerturkrap/mpeg/icecast.audio"}, "Türkçe rap", 256},
    {{"PowerTürk Dans", "https://listen.powerapp.com.tr/powerturkdans/mpeg/icecast.audio"}, "Türkçe dans", 256},
    {{"Best FM", "https://ssldyg.radyotvonline.com/best/bestfm.stream/playlist.m3u8"}, "Türkçe pop", 128},
    {{"Best Slow", "https://hepsibest.radyotvonline.net/bestslow"}, "Slow", 128},
    {{"Show Radyo", "http://showradyo.radyotvonline.net/showradyoaac/"}, "Türkçe pop", 128},
    {{"Metro FM", "https://playerservices.streamtheworld.com/api/livestream-redirect/METRO_FM_SC"}, "Türkçe pop", 64},
    {{"Radyo D", "https://radyo.duhnet.tv/radyod"}, "Türkçe pop", 130},
    {{"Radyo Fenomen", "https://live.radyofenomen.com/fenomen/128/icecast.audio"}, "Türkçe pop", 56},
    {{"Pal FM", "https://ssl4.radyotvonline.com/radyohome/palfmhome.stream/playlist.m3u8"}, "Türkçe pop", 128},
    {{"Radyo 7", "http://46.20.3.250/;stream"}, "Arabesk", 128},
    {{"Slow Türk", "http://dijimedya.radyotvonline.net/turkslow"}, "Slow", 128},
    {{"Radyo Viva", "https://radyoviva.radyotvonline.net/radyovivaaac"}, "Türkçe pop", 128},
    {{"Radyo Mydonose", "https://playerservices.streamtheworld.com/api/livestream-redirect/RADIO_MYDONOSE128AAC.aac?/;stream.mp3"}, "Dans", 128},
    {{"Kafa Radyo", "https://radyofitrat.radyotvonline.net/"}, "Rock", 64},
    {{"Radyo Seymen", "https://yayin.radyoseymen.com.tr:1070/stream"}, "Türkü / arabesk", 128},
    {{"Baba Radyo", "https://officialbabaradyo.radyotvonline.net/babaofficial"}, "Arabesk", 128},
    {{"Damar FM", "https://yayin.damarfm.com/stream"}, "Arabesk", 128},
    {{"Efkar", "https://playerservices.streamtheworld.com/api/livestream-redirect/EFKAR.mp3"}, "Arabesk / türkü", 64},
};

const oguz_radio_preset_t *oguz_radio_preset(size_t i) {
    return i < OGUZ_RADIO_PRESET_COUNT ? &presets[i] : NULL;
}
