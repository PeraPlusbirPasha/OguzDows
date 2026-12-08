#include "oguz_radio_catalog.h"
static const oguz_radio_preset_t presets[OGUZ_RADIO_PRESET_COUNT]={
    {{"TRT Haber","https://trt.radyotvonline.net/trt_haber.aac"},"Haber",128},
    {{"TRT Radyo 1","https://trt.radyotvonline.net/trt_1.aac"},"Haber / kültür",128},
    {{"NTV Radyo","https://dygmaster.radyotvonline.net/ntvradyo/playlist.m3u8"},"Haber",128},
    {{"TRT FM","https://trt.radyotvonline.net/trt_fm.aac"},"Türkçe pop",128},
    {{"Alem FM","https://turkmedya.radyotvonline.net/alemfmaac"},"Türkçe pop",128},
    {{"Süper FM","https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3"},"Türkçe pop",64},
    {{"PowerTürk","https://listen.powerapp.com.tr/powerturk/mpeg/icecast.audio"},"Türkçe pop",256},
    {{"PowerTürk Taptaze","https://listen.powerapp.com.tr/powerturktaptaze/mpeg/icecast.audio"},"Yeni pop",256},
    {{"Power Pop","https://listen.powerapp.com.tr/powerpop/mpeg/icecast.audio"},"Nostalji",256},
    {{"JoyTürk","https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3"},"Slow",64},
    {{"PowerTürk Slow","https://listen.powerapp.com.tr/powerturkslow/mpeg/icecast.audio"},"Slow",256},
    {{"Baba Radyo","https://officialbabaradyo.radyotvonline.net/babaofficial"},"Arabesk",128},
    {{"Damar FM","https://yayin.damarfm.com/stream"},"Arabesk",128},
    {{"Efkar","https://playerservices.streamtheworld.com/api/livestream-redirect/EFKAR.mp3"},"Arabesk / türkü",64},
    {{"TRT Türkü","https://rd-trtturku.medya.trt.com.tr/master.m3u8"},"Türkü",128},
    {{"TRT Nağme","https://rd-trtnagme.medya.trt.com.tr/master.m3u8"},"Sanat müziği",128},
    {{"PowerTürk Akustik","https://listen.powerapp.com.tr/powerturkakustik/mpeg/icecast.audio"},"Akustik",256},
    {{"PowerTürk Rock","https://listen.powerapp.com.tr/powerturkrock/mpeg/icecast.audio"},"Türkçe rock",256},
    {{"PowerTürk Rap","https://listen.powerapp.com.tr/powerturkrap/mpeg/icecast.audio"},"Türkçe rap",256},
    {{"PowerTürk Dans","https://listen.powerapp.com.tr/powerturkdans/mpeg/icecast.audio"},"Türkçe dans",256},
};
const oguz_radio_preset_t *oguz_radio_preset(size_t i){return i<OGUZ_RADIO_PRESET_COUNT?&presets[i]:NULL;}
