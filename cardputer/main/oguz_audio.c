#include "oguz_audio.h"
#include "oguz_tts.h"
#include "oguz_cardputer_adv.h"
#include "oguz_i2c.h"
#include "oguz_path.h"
#include "oguz_wav.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "portmacro.h"

/* One decoder workspace for the firmware lifetime. Allocating ~7 KiB per
 * playback fragmented the no-PSRAM heap, and a failed malloc silently turned
 * Stop/next-track into a dead end. */
static void *s_mp3_workspace;
static oguz_stream_session_t *s_active_session;
#define MINIMP3_EXTERNAL_SCRATCH s_mp3_workspace
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "aacdec.h"


#define ES8311_REG_RESET 0x00
#define ES8311_REG_CLK1 0x01
#define ES8311_REG_CLK2 0x02
#define ES8311_REG_SYSTEM 0x0d
#define ES8311_REG_ADC_PWR 0x0e
#define ES8311_REG_DAC_PWR 0x12
#define ES8311_REG_OUT 0x13
#define ES8311_REG_ADC_VOL 0x17
#define ES8311_REG_ADC_EQ 0x1c
#define ES8311_REG_DAC_VOL 0x32
#define ES8311_REG_DAC_EQ 0x37

#define MP3_BUF_BYTES 8192
#define IO_FRAMES 512
/* 6 ms at 48 kHz: the ramp that removes the stop click. */
#define QUIET_RAMP_FRAMES 288
#define RECORD_DIR OGUZ_SD_MOUNT_POINT "/oguz/kayit"

typedef enum {
    CMD_NONE = 0,
    CMD_TONE,
    CMD_STARTUP,
    CMD_FILE,
    CMD_STREAM,
    CMD_RECORD,
    CMD_SPEAK, /* rc55: TTS */
    CMD_STOP,
} cmd_type_t;

typedef struct {
    cmd_type_t type;
    uint32_t seq;
    uint32_t arg;
    uint32_t arg2;
    oguz_stream_session_t *session;
    char text[160];
} audio_cmd_t;

static const char *TAG = "oguz_audio";
static i2s_chan_handle_t s_tx;
static i2s_chan_handle_t s_rx;
/* rc74: kanal gercekten acilmadiysa disable cagirma ("i2s_channel_disable:
 * the channel has not been enabled yet" spam'ini kes). */
static volatile bool s_tx_enabled;
static volatile bool s_rx_enabled;
static void tx_disable_guarded(void) { if (s_tx_enabled) { i2s_channel_disable(s_tx); s_tx_enabled = false; } }
static void rx_disable_guarded(void) { if (s_rx_enabled) { i2s_channel_disable(s_rx); s_rx_enabled = false; } }
static QueueHandle_t s_cmds;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static oguz_audio_status_t s_status;
static bool s_codec_present;
static bool s_i2s_ready;
static uint8_t s_volume = 50;
static atomic_bool s_abort;
/* Stop is acknowledged by the audio task after I2S is disabled. The UI waits
 * briefly so a decoder stuck in one long write cannot keep the speaker alive. */
static volatile bool s_stop_ack;
/* Monotonic command stamp: a Stop that lands after a play command was already
 * dequeued must still win, otherwise the track starts and Stop looks dead. */
static uint32_t s_cmd_seq;
static uint32_t s_stop_at;
/* One contiguous AAC arena. Two separate mallocs (120 B + 20.8 KiB) failed
 * after TLS and the ring fragmented the internal heap. Keep it in BSS, like
 * Archy Radio's preallocated codec block, so a radio session never depends on
 * a late 21 KiB heap allocation. */
#define AAC_ARENA_BYTES 21000
static void *s_aac_arena;
static HAACDecoder s_aac;
/* Last PCM level that reached the DAC; a hard I2S stop leaves it in the
 * amplifier and the user hears a click. */
static int32_t s_last_l;
static int32_t s_last_r;

/* Large working buffers live in internal BSS, never on task stacks. */
static mp3dec_t s_mp3;
static int16_t s_pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int16_t s_out_stereo[IO_FRAMES * 2];
static uint8_t s_io_buf[2048];
static uint8_t *s_mp3_buf;
static uint16_t s_sine_lut[256];

static esp_err_t codec_write(uint8_t reg, uint8_t value) {
    return oguz_i2c_write_reg8(OGUZ_AUDIO_CODEC_I2C_ADDRESS, reg, value);
}

static esp_err_t codec_speaker_on(void) {
    /* Verified M5Stack Cardputer ADV ES8311 playback profile (MCLK = BCLK). */
    static const uint8_t seq[][2] = {
        {ES8311_REG_RESET, 0x80}, {ES8311_REG_CLK1, 0xb5}, {ES8311_REG_CLK2, 0x18},
        {ES8311_REG_SYSTEM, 0x01}, {ES8311_REG_DAC_PWR, 0x00}, {ES8311_REG_OUT, 0x10},
        {ES8311_REG_DAC_VOL, 0xbf}, {ES8311_REG_DAC_EQ, 0x08},
    };
    oguz_i2c_lock();
    esp_err_t err = ESP_OK;
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); ++i) {
        if ((err = codec_write(seq[i][0], seq[i][1])) != ESP_OK) break;
    }
    oguz_i2c_unlock();
    return err;
}

static esp_err_t codec_mic_on(void) {
    static const uint8_t seq[][2] = {
        {ES8311_REG_RESET, 0x80}, {ES8311_REG_CLK1, 0xba}, {ES8311_REG_CLK2, 0x18},
        {ES8311_REG_SYSTEM, 0x01}, {ES8311_REG_ADC_PWR, 0x02},
        {0x14, 0x10}, {ES8311_REG_ADC_VOL, 0xbf}, {ES8311_REG_ADC_EQ, 0x6a},
    };
    oguz_i2c_lock();
    esp_err_t err = ESP_OK;
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); ++i) {
        if ((err = codec_write(seq[i][0], seq[i][1])) != ESP_OK) break;
    }
    oguz_i2c_unlock();
    return err;
}

static void publish_mode(oguz_audio_mode_t mode, uint32_t rate, uint16_t channels,
                         uint32_t duration_ms, const char *detail) {
    taskENTER_CRITICAL(&s_lock);
    s_status.mode = mode;
    s_status.sample_rate = rate;
    s_status.channels = channels;
    s_status.duration_ms = duration_ms;
    s_status.elapsed_ms = 0;
    s_status.recorded_bytes = 0;
    if(!rate){s_status.stream_codec=0;s_status.queue_known=false;s_status.queue_percent=0;}
    snprintf(s_status.detail, sizeof(s_status.detail), "%s", detail ? detail : "");
    taskEXIT_CRITICAL(&s_lock);
}

static void publish_progress(uint32_t elapsed_ms, uint32_t recorded_bytes) {
    taskENTER_CRITICAL(&s_lock);
    s_status.elapsed_ms = elapsed_ms;
    s_status.recorded_bytes = recorded_bytes;
    taskEXIT_CRITICAL(&s_lock);
}

static esp_err_t set_i2s_rate(uint32_t sample_rate, bool enable_tx, bool enable_rx) {
    if (!s_i2s_ready) return ESP_ERR_INVALID_STATE;
    tx_disable_guarded();
    rx_disable_guarded();
    const i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate);
    esp_err_t err = i2s_channel_reconfig_std_clock(s_tx, &clk);
    if (err == ESP_OK) err = i2s_channel_reconfig_std_clock(s_rx, &clk);
    if (err == ESP_OK && enable_tx) { err = i2s_channel_enable(s_tx); if (err == ESP_OK) s_tx_enabled = true; }
    if (err == ESP_OK && enable_rx) { err = i2s_channel_enable(s_rx); if (err == ESP_OK) s_rx_enabled = true; }
    return err;
}

/* The ES8311 has no MCLK line on this board: its PLL locks onto BCLK. The bit
 * clock must run before the codec registers are written, or the DAC stays
 * silent while I2S happily consumes samples. */
static esp_err_t codec_start(uint32_t rate) {
    esp_err_t err = set_i2s_rate(rate, true, false);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(5));
    return codec_speaker_on();
}

/* Linear volume. The old square-law curve gave 2.5x gain at 50 %, so every
 * track clipped into distortion and sounded like it was not playing. */
static inline int32_t apply_gain(int32_t sample) {
    return (sample * (int32_t)s_volume) / 100;
}

static void init_sine_lut(void) {
    /* 256-entry quarter-wave-free Q1.15 sine table generated without libm. */
    static const uint16_t quarter[65] = {
        0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512,
        10278, 11039, 11793, 12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868,
        19519, 20159, 20787, 21403, 22005, 22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319,
        26790, 27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956, 30273, 30571, 30852, 31113,
        31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757, 32767,
    };
    for (int i = 0; i < 64; ++i) s_sine_lut[i] = quarter[i];
    for (int i = 64; i < 128; ++i) s_sine_lut[i] = quarter[128 - i];
    for (int i = 128; i < 256; ++i) s_sine_lut[i] = (uint16_t)(0u - s_sine_lut[i - 128]);
}

static inline int16_t sine_sample(uint32_t phase) {
    return (int16_t)s_sine_lut[(phase >> 24) & 0xffu];
}

static bool i2s_write_all(const int16_t *frames, size_t count) {
    size_t offset = 0;
    unsigned stalls = 0;
    const size_t bytes = count * 4;
    while (offset < bytes && !s_abort) {
        size_t written = 0;
        const esp_err_t e = i2s_channel_write(s_tx, (uint8_t *)frames + offset, bytes - offset, &written,
                                              pdMS_TO_TICKS(60));
        offset += written;
        if (written) stalls = 0;
        else if (e != ESP_OK && e != ESP_ERR_TIMEOUT) return false;
        else if (++stalls >= 3) return false;
    }
    if (offset == bytes && count) {
        s_last_l = frames[(count - 1) * 2];
        s_last_r = frames[(count - 1) * 2 + 1];
        return true;
    }
    return false;
}

static void write_stereo_frames(const int16_t *frames, size_t start_frame, size_t count) {
    while (count > 0 && !s_abort) {
        const size_t chunk = count > IO_FRAMES ? IO_FRAMES : count;
        const int16_t *src = frames + start_frame * 2;
        for (size_t i = 0; i < chunk * 2; ++i) s_out_stereo[i] = (int16_t)apply_gain(src[i]);
        if (!i2s_write_all(s_out_stereo, chunk)) s_abort = true;
        start_frame += chunk;
        count -= chunk;
    }
}

/* Ramp the last written level to zero and mute the codec DAC before the I2S
 * clock stops. Without this the DAC keeps the last DC level and the user hears
 * a click when a song or stream is stopped. */
static void audio_quiet_path(void) {
    if (!s_i2s_ready || !s_codec_present) return;
    const int32_t l = s_last_l, r = s_last_r;
    for (size_t i = 0; i < QUIET_RAMP_FRAMES; ++i) {
        const int32_t step = (int32_t)(QUIET_RAMP_FRAMES - i);
        s_out_stereo[i * 2] = (int16_t)((l * step) / (int32_t)QUIET_RAMP_FRAMES);
        s_out_stereo[i * 2 + 1] = (int16_t)((r * step) / (int32_t)QUIET_RAMP_FRAMES);
    }
    const bool saved_abort = s_abort;
    s_abort = false;
    (void)i2s_write_all(s_out_stereo, QUIET_RAMP_FRAMES);
    memset(s_out_stereo, 0, IO_FRAMES * 4);
    (void)i2s_write_all(s_out_stereo, IO_FRAMES);
    s_abort = saved_abort;
    oguz_i2c_lock();
    (void)codec_write(ES8311_REG_DAC_VOL, 0x00); /* muted until the next playback re-arms */
    oguz_i2c_unlock();
    s_last_l = s_last_r = 0;
}

static oguz_audio_mode_t current_mode(void) {
    taskENTER_CRITICAL(&s_lock);
    const oguz_audio_mode_t mode = s_status.mode;
    taskEXIT_CRITICAL(&s_lock);
    return mode;
}

static void wait_if_paused(void) {
    while (current_mode() == OGUZ_AUDIO_PAUSED && !s_abort) {
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

/* rc55/rc60: TTS PCM (16 kHz mono) -> stereo; 48 kHz yolunda dogrusal
 * enterpolasyon (eski en-yakin-komsu merdiveni robotik/sert duyuluyordu). */
typedef struct {
    int16_t stereo[IO_FRAMES * 2];
    size_t n; /* kare sayisi */
    uint32_t frames_out; /* toplam yazilan kare (tani icin) */
    unsigned repeats; /* rc60: 48k enterpolasyon=3, 16k native=1 */
    int16_t prev; /* rc60: enterpolasyon onceki ornegi */
    bool have_prev;
} tts_sink_t;

static void tts_sink_flush(tts_sink_t *c) {
    if (c->n > 0u) {
        write_stereo_frames(c->stereo, 0, c->n);
        c->frames_out += (uint32_t)c->n;
        c->n = 0u;
    }
}

static void tts_sink_cb(const int16_t *samples, size_t count, void *ctx) {
    tts_sink_t *c = (tts_sink_t *)ctx;
    for (size_t i = 0u; i < count; ++i) {
        const int32_t v = samples[i];
        if (c->repeats == 3u && c->have_prev) {
            /* rc60: 16k -> 48k dogrusal enterpolasyon (ZOH merdiveni yerine) */
            const int32_t pv = c->prev;
            const int32_t d = v - pv;
            const int16_t seq[3] = {(int16_t)(pv + d / 3), (int16_t)(pv + (2 * d) / 3), (int16_t)v};
            for (unsigned k = 0u; k < 3u; ++k) {
                c->stereo[c->n * 2u] = seq[k];
                c->stereo[c->n * 2u + 1u] = seq[k];
                ++c->n;
                if (c->n >= IO_FRAMES) tts_sink_flush(c);
            }
        } else {
            for (unsigned k = 0u; k < c->repeats; ++k) {
                c->stereo[c->n * 2u] = (int16_t)v;
                c->stereo[c->n * 2u + 1u] = (int16_t)v;
                ++c->n;
                if (c->n >= IO_FRAMES) tts_sink_flush(c);
            }
        }
        c->prev = (int16_t)v;
        c->have_prev = true;
    }
}

static void play_tone(uint32_t freq_hz, uint32_t duration_ms) {
    if (!s_codec_present || s_volume == 0 || freq_hz < 40 || freq_hz > 12000) return;
    duration_ms = duration_ms > 600 ? 600 : duration_ms;
    s_abort = false;
    if (codec_start(48000) != ESP_OK) return;
    publish_mode(OGUZ_AUDIO_TONE, 48000, 2, duration_ms, "TON");
    const uint32_t total_frames = 48u * duration_ms;
    const uint32_t phase_step = (uint32_t)(((uint64_t)freq_hz << 32) / 48000ull);
    uint32_t phase = 0;
    const uint32_t fade = 144; /* 3 ms */
    for (uint32_t pos = 0; pos < total_frames && !s_abort;) {
        uint32_t n = total_frames - pos;
        if (n > IO_FRAMES) n = IO_FRAMES;
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t idx = pos + i;
            int32_t env = 6554; /* -14 dBFS gentle UI click */
            if (idx < fade) env = (int32_t)(6554u * idx / fade);
            else if (total_frames - idx < fade) env = (int32_t)(6554u * (total_frames - idx) / fade);
            const int16_t v = (int16_t)(((int32_t)sine_sample(phase) * env) >> 16);
            s_out_stereo[i * 2] = (int16_t)apply_gain(v);
            s_out_stereo[i * 2 + 1] = s_out_stereo[i * 2];
            phase += phase_step;
        }
        (void)i2s_write_all(s_out_stereo, n);
        pos += n;
    }
}

static size_t skip_id3(const uint8_t *buf, size_t len) {
    if (len >= 10 && memcmp(buf, "ID3", 3) == 0) {
        const uint32_t size = ((uint32_t)(buf[6] & 0x7f) << 21) | ((uint32_t)(buf[7] & 0x7f) << 14)
                              | ((uint32_t)(buf[8] & 0x7f) << 7) | (uint32_t)(buf[9] & 0x7f);
        return (size_t)size + 10u;
    }
    return 0;
}

static void play_wav(FILE *f, const char *name) {
    uint8_t header[512];
    const size_t got = fread(header, 1, sizeof(header), f);
    oguz_wav_info_t info;
    if (oguz_wav_parse(header, got, &info) != OGUZ_WAV_OK) {
        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "WAV BICIMI DESTEKLENMIYOR");
        return;
    }
    /* rc88: codec kayitlari dosyanin gercek hizinda yazilir (CMD_FILE'in
     * 48 kHz baslangici 16 kHz kayit WAV'larinda BCLK uyumsuzlugu birakiyordu). */
    if (codec_start(info.sample_rate) != ESP_OK) return;
    (void)fseek(f, (long)info.data_offset, SEEK_SET);
    publish_mode(OGUZ_AUDIO_PLAYING, info.sample_rate, info.channels, info.duration_ms, name);

    const uint32_t bytes_per_frame = info.channels * (info.bits_per_sample / 8u);
    uint32_t remaining = info.data_bytes;
    uint64_t frames_done = 0;
    while (remaining > 0 && !s_abort) {
        wait_if_paused();
        const size_t max_read = IO_FRAMES * bytes_per_frame;
        size_t want = remaining > max_read ? max_read : remaining;
        want -= want % bytes_per_frame;
        if (!want) break;
        const size_t n = fread(s_io_buf, 1, want, f);
        if (!n) break;
        const size_t frames = n / bytes_per_frame;
        for (size_t i = 0; i < frames && i < IO_FRAMES; ++i) {
            int32_t l, r;
            if (info.bits_per_sample == 8) {
                l = ((int32_t)s_io_buf[i * info.channels] - 128) << 8;
                r = info.channels == 2 ? ((int32_t)s_io_buf[i * 2 + 1] - 128) << 8 : l;
            } else {
                const int16_t *pcm = (const int16_t *)(s_io_buf + i * bytes_per_frame);
                l = pcm[0];
                r = info.channels == 2 ? pcm[1] : l;
            }
            s_out_stereo[i * 2] = (int16_t)apply_gain(l);
            s_out_stereo[i * 2 + 1] = (int16_t)apply_gain(r);
        }
        (void)i2s_write_all(s_out_stereo, frames);
        frames_done += frames;
        remaining -= (uint32_t)n;
        const uint32_t media_ms = (uint32_t)((frames_done * 1000ull) / info.sample_rate);
        publish_progress(media_ms, 0);
    }
}

static void publish_stream_metrics(RingbufHandle_t ring,uint8_t codec) {
    size_t capacity=ring?xRingbufferGetMaxItemSize(ring):0;
    size_t free_bytes=ring?xRingbufferGetCurFreeSize(ring):0;
    unsigned percent=capacity && free_bytes<capacity?(unsigned)((capacity-free_bytes)*100u/capacity):0;
    taskENTER_CRITICAL(&s_lock);
    s_status.stream_codec=codec;
    s_status.queue_known=ring && capacity;
    s_status.queue_percent=percent>100?100:percent;
    taskEXIT_CRITICAL(&s_lock);
}

static void pump_mp3_decoder(const char *title, oguz_stream_session_t *session, FILE *file, size_t skip_bytes) {
    mp3dec_init(&s_mp3);
    HAACDecoder aac = NULL;
    bool aac_owned = false;
    size_t avail = 0;
    bool configured = false;
    bool source_done = false;
    uint32_t duration_ms = 0;
    /* rc75: radyo teshis sayaclari (asagidaki RADIO diag satiri) */
    uint32_t diag_underruns = 0;
    int64_t diag_last_us = esp_timer_get_time();
    if (file) {
        struct { long off; } seek = {.off = (long)skip_bytes};
        if (skip_bytes) (void)fseek(file, seek.off, SEEK_SET);
    }
    uint32_t active_rate = 0;
    int64_t last_data = esp_timer_get_time();
    RingbufHandle_t ring = session ? session->ring : NULL;
    publish_mode(ring ? OGUZ_AUDIO_STREAMING : OGUZ_AUDIO_PLAYING, 0, 0, 0, title);
    if(ring){
        const int64_t until=esp_timer_get_time()+2500000;
        size_t cap=xRingbufferGetMaxItemSize(ring),target=cap-(cap/4u);
        while(!s_abort && !session->abort && !session->producer_done && esp_timer_get_time()<until){
            size_t free_bytes=xRingbufferGetCurFreeSize(ring);
            if(cap>free_bytes && cap-free_bytes>=target)break;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    size_t buf_bytes = ring ? MP3_BUF_BYTES : 4096u;
    if (!s_mp3_buf) {
        s_mp3_buf = malloc(buf_bytes);
        if (!s_mp3_buf && buf_bytes > 4096u) { buf_bytes = 4096u; s_mp3_buf = malloc(buf_bytes); }
        if (!s_mp3_buf && buf_bytes > 2048u) { buf_bytes = 2048u; s_mp3_buf = malloc(buf_bytes); }
    }
    if (!s_mp3_buf) {
        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "BELLEK YETERSIZ");
        goto decoder_done;
    }
    int64_t last_pcm=esp_timer_get_time();
    while (!s_abort && !(session && session->abort)) {
        wait_if_paused();
        /* rc75: 5 sn'de bir tek satir radyo teshisi (ag vs codec vs I2S ayrimi) */
        if (ring && esp_timer_get_time() - diag_last_us >= 5000000) {
            const size_t cap = xRingbufferGetMaxItemSize(ring);
            const size_t fr = xRingbufferGetCurFreeSize(ring);
            const size_t used = cap > fr ? cap - fr : 0;
            ESP_LOGI(TAG, "RADIO diag: ring=%u%% underruns=%u sr=%u heap=%u dma_largest=%u",
                     (unsigned)(cap ? (used * 100u) / cap : 0u), (unsigned)diag_underruns,
                     (unsigned)active_rate, (unsigned)esp_get_free_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
            diag_last_us = esp_timer_get_time();
        }
        if(ring && esp_timer_get_time()-last_pcm>12000000){
            publish_mode(OGUZ_AUDIO_IDLE,0,0,0,"YAYIN COZULEMEDI");goto decoder_done;
        }
        if(!active_rate)vTaskDelay(pdMS_TO_TICKS(1));
        if (avail < buf_bytes / 2 && !source_done) {
            /* rc66: rc41 deseni — tek cekim, 120 ms bekleme. rc65'in halkayi
             * bosaltan coklu-cekim dongusu + 4 KiB on-tamponu calisan
             * desenden sapmaydi; bilinen-iyi tek-cekim geri yuklendi. */
            size_t got = 0;
            if (file) {
                got = fread(s_mp3_buf + avail, 1, buf_bytes - avail, file);
                if (got == 0) source_done = true;
            } else if (ring) {
                size_t item_size = 0;
                void *item = xRingbufferReceiveUpTo(ring, &item_size, pdMS_TO_TICKS(120), buf_bytes - avail);
                if (item) {
                    memcpy(s_mp3_buf + avail, item, item_size);
                    vRingbufferReturnItem(ring, item);
                    got = item_size;
                } else if (session && session->producer_done) {
                    source_done = true;
                } else if (ring) {
                    diag_underruns++; /* rc75: gecici halka bosalmasi */
                }
            }
            if (got) {
                avail += got;
                last_data = esp_timer_get_time();
            } else if (ring && esp_timer_get_time() - last_data > 15000000) {
                publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "AKIS ZAMAN ASIMI");
                goto decoder_done;
            }
        }

        if (avail == 0 && source_done) break;
        /* HLS demux outputs ADTS. Direct streams are detected from ADTS sync,
         * whose layer bits differ from MPEG Layer III. One decoder is active. */
        bool adts = session && session->codec == 2;
        if (!adts && avail >= 2 && s_mp3_buf[0] == 0xff && (s_mp3_buf[1] & 0xf6u) == 0xf0u) adts = true;
        if (adts) {
            if (!aac) {
                aac = s_aac;
                if (!aac) { aac = AACInitDecoder(); aac_owned = true; }
                if (!aac) { publish_mode(OGUZ_AUDIO_IDLE,0,0,0,"AAC BELLEK YETERSIZ"); break; }
            }
            int sync = AACFindSyncWord(s_mp3_buf, (int)avail);
            if (sync < 0) {
                /* rc66: rc41 deseni. rc65'in MP3 senkrona dusme kolu kaldirildi:
                 * katalog etiketleri rc41 host dogrulamasinda AAC-LC cikti
                 * (radios.tr.json rc41-13..20), kol gereksizdi. */
                if (avail > 1) { s_mp3_buf[0] = s_mp3_buf[avail-1]; avail = 1; }
                if (source_done) break;
                continue;
            }
            if (sync) { avail -= (size_t)sync; memmove(s_mp3_buf,s_mp3_buf+sync,avail); }
            if (avail < 7) { if (source_done) break; continue; }
            size_t frame_len = ((size_t)(s_mp3_buf[3]&3u)<<11) | ((size_t)s_mp3_buf[4]<<3) | (s_mp3_buf[5]>>5);
            if (frame_len < 7 || frame_len > buf_bytes) {
                --avail; memmove(s_mp3_buf,s_mp3_buf+1,avail); continue;
            }
            if (avail < frame_len) {
                if (source_done) break;
                /* Refill even when a large AAC frame is over the usual half-buffer threshold. */
                size_t n=0;
                if (file) { n=fread(s_mp3_buf+avail,1,buf_bytes-avail,file); if (!n) source_done=true; if (n) { avail+=n; last_data=esp_timer_get_time(); } }
                else if (ring) {
                    /* rc66: rc41 deseni — tek cekim 120 ms (rc65 4x30 ms sapmasi geri alindi). */
                    size_t item_size=0;
                    void *item=xRingbufferReceiveUpTo(ring,&item_size,pdMS_TO_TICKS(120),buf_bytes-avail);
                    if (item) { memcpy(s_mp3_buf+avail,item,item_size); vRingbufferReturnItem(ring,item); avail+=item_size; n+=item_size; last_data=esp_timer_get_time(); }
                    else if (ring && session && !session->producer_done) diag_underruns++; /* rc75 */
                }
                if (!n) {
                    if (session && session->producer_done) source_done=true;
                    else if (esp_timer_get_time()-last_data>15000000) break;
                }
                continue;
            }
            /* AAC-LC, one or two channels. Reject SBR/HE-AAC rather than overrun PCM. */
            unsigned channels=((unsigned)(s_mp3_buf[2]&1u)<<2)|(s_mp3_buf[3]>>6);
            if (channels < 1 || channels > 2 || (s_mp3_buf[6]&3u) != 0) break;
            if ((s_mp3_buf[2]>>6) != 1) { publish_mode(OGUZ_AUDIO_IDLE,0,0,0,"YALNIZ AAC-LC"); break; }
            unsigned char *input=s_mp3_buf; int left=(int)frame_len;
            int rc=AACDecode(aac,&input,&left,s_pcm);
            avail-=frame_len; memmove(s_mp3_buf,s_mp3_buf+frame_len,avail);
            if (rc != 0) continue;
            AACFrameInfo ai; AACGetLastFrameInfo(aac,&ai);
            if (ai.nChans < 1 || ai.nChans > 2 || ai.sampRateOut < 8000 || ai.sampRateOut > 48000
                || ai.outputSamps < 0 || ai.outputSamps > MINIMP3_MAX_SAMPLES_PER_FRAME) break;
            if ((uint32_t)ai.sampRateOut != active_rate) {
                if (set_i2s_rate((uint32_t)ai.sampRateOut,true,false) != ESP_OK) break;
                active_rate=(uint32_t)ai.sampRateOut;
            }
            size_t frames=(size_t)ai.outputSamps/(size_t)ai.nChans;
            if (ai.nChans == 1) {
                size_t n = frames < 1024 ? frames : 1024;
                for (size_t i = n; i-- > 0;) { int16_t v = s_pcm[i]; s_pcm[2*i] = v; s_pcm[2*i+1] = v; }
                write_stereo_frames(s_pcm,0,n);
            } else write_stereo_frames(s_pcm,0,frames);
            last_pcm=esp_timer_get_time();
            duration_ms+=(uint32_t)((frames*1000u)/active_rate);
            publish_mode(OGUZ_AUDIO_STREAMING,active_rate,(uint16_t)ai.nChans,0,title);
            publish_progress(duration_ms,0);
            publish_stream_metrics(ring,2);
            continue;
        }
        mp3dec_frame_info_t info;
        memset(&info, 0, sizeof(info));
        if (!s_mp3_workspace) {
            for (int attempt = 0; attempt < 4 && !s_mp3_workspace; ++attempt) {
                s_mp3_workspace = calloc(1, sizeof(mp3dec_scratch_t));
                if (!s_mp3_workspace) vTaskDelay(pdMS_TO_TICKS(30));
            }
        }
        if(!s_mp3_workspace){publish_mode(OGUZ_AUDIO_IDLE,0,0,0,"MP3 BELLEK YETERSIZ");goto decoder_done;}
        const int samples = mp3dec_decode_frame(&s_mp3, s_mp3_buf, (int)avail, s_pcm, &info);
        /* rc52: bozuk cercevede frame_bytes avail'i asarsa memmove tasirir. */
        if (info.frame_bytes < 0 || (size_t)info.frame_bytes > avail) break;
        if (info.frame_bytes > 0) {
            memmove(s_mp3_buf, s_mp3_buf + info.frame_bytes, avail - (size_t)info.frame_bytes);
            avail -= (size_t)info.frame_bytes;
        } else if (!source_done) {
            /* Malformed/incomplete payload must never spin on the same bytes.
             * Keep a bounded suffix for the next frame and yield to idle/WDT. */
            if(avail>=buf_bytes/2){
                const size_t keep=avail>4?4:avail;
                memmove(s_mp3_buf,s_mp3_buf+avail-keep,keep);avail=keep;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        } else {
            break;
        }
        if (samples > 0 && info.channels > 0) {
            if (info.hz < 8000 || info.hz > 48000) continue;
            if (!configured || (uint32_t)info.hz != active_rate) {
                if (set_i2s_rate((uint32_t)info.hz, true, false) != ESP_OK) goto decoder_done;
                configured = true;
                active_rate = (uint32_t)info.hz;
            }
            const size_t frames = (size_t)samples; /* minimp3 returns samples per channel */
            if (info.channels == 1) {
                const size_t n = frames > 1152 ? 1152 : frames;
                for (size_t i = n; i-- > 0; ) {
                    const int16_t v = s_pcm[i];
                    s_pcm[i * 2] = v;
                    s_pcm[i * 2 + 1] = v;
                }
                write_stereo_frames(s_pcm, 0, n);
            } else {
                write_stereo_frames(s_pcm, 0, frames);
            }
            last_pcm=esp_timer_get_time();
            duration_ms += (uint32_t)((frames * 1000u) / (uint32_t)info.hz);
            if (active_rate != (uint32_t)info.hz) active_rate = (uint32_t)info.hz;
            taskENTER_CRITICAL(&s_lock);
            s_status.mode = ring ? OGUZ_AUDIO_STREAMING : OGUZ_AUDIO_PLAYING;
            s_status.sample_rate = (uint32_t)info.hz;
            s_status.channels = (uint16_t)info.channels;
            s_status.elapsed_ms = duration_ms;
            taskEXIT_CRITICAL(&s_lock);
            publish_stream_metrics(ring,1);
        }
    }
decoder_done:
    if (aac && aac_owned) AACFreeDecoder(aac);
    free(s_mp3_buf);
    s_mp3_buf = NULL;
    /* rc70: scratch de oturum omurlu; sonraki oynatma gecici tahsis noktasinda
     * settle+retry ile yeniden ayirir (asagidaki ilk-kare yolu). */
    free(s_mp3_workspace);
    s_mp3_workspace = NULL;
}

static void record_wav(const char *path, uint32_t max_seconds) {
    if (!s_codec_present) return;
    if (strncmp(path, RECORD_DIR "/", strlen(RECORD_DIR) + 1) != 0 || strstr(path, "..")) {
        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "KAYIT YOLU REDDEDILDI");
        return;
    }
    if (max_seconds == 0 || max_seconds > 120) max_seconds = 120;
    FILE *f = fopen(path, "wb");
    if (!f) {
        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "SD KAYIT ACILAMADI");
        return;
    }
    uint8_t hdr[44];
    oguz_wav_write_header(hdr, 16000, 1, 0);
    (void)fwrite(hdr, 1, 44, f);

    s_abort = false;
    if (codec_mic_on() != ESP_OK || set_i2s_rate(16000, false, true) != ESP_OK) {
        fclose(f);
        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "MIKROFON BASLATILAMADI");
        return;
    }
    /* ES8311 absorbs SYSTEM(0x0D) writes unless the I2S clock is already
     * running (M5Unified hardware erratum): re-arm at +30/+60/+90 ms. */
    for (unsigned i = 0; i < 3; ++i) {
        vTaskDelay(pdMS_TO_TICKS(30));
        (void)codec_write(ES8311_REG_SYSTEM, 0x01);
    }
    publish_mode(OGUZ_AUDIO_RECORDING, 16000, 1, max_seconds * 1000u, "KAYIT SURUYOR");

    int16_t *stereo = s_out_stereo;
    int16_t *mono = (int16_t *)s_io_buf;
    const size_t max_rec_bytes = IO_FRAMES * 4u;
    uint32_t data_bytes = 0;
    uint64_t sum_l = 0, sum_r = 0;
    uint32_t probe_frames = 0;
    bool pick_right = false;
    const uint32_t max_bytes = max_seconds * 16000u * 2u;
    while (!s_abort && data_bytes < max_bytes) {
        size_t got = 0;
        if (i2s_channel_read(s_rx, stereo, max_rec_bytes, &got, pdMS_TO_TICKS(200)) != ESP_OK || got < 4) continue;
        const size_t frames = got / 4;
        for (size_t i = 0; i < frames; ++i) {
            const int32_t l = stereo[i * 2], r = stereo[i * 2 + 1];
            if (probe_frames < 4800) {
                sum_l += (uint64_t)(l < 0 ? -l : l);
                sum_r += (uint64_t)(r < 0 ? -r : r);
                ++probe_frames;
                if (probe_frames == 4800) pick_right = sum_r > sum_l * 2u && sum_r > 0;
            }
            mono[i] = pick_right ? (int16_t)r : (int16_t)l;
        }
        const size_t payload = frames * 2;
        if (fwrite(mono, 1, payload, f) != payload) break;
        data_bytes += (uint32_t)payload;
        publish_progress(data_bytes / 32u, data_bytes);
    }
    oguz_wav_write_header(hdr, 16000, 1, data_bytes);
    (void)fseek(f, 0, SEEK_SET);
    (void)fwrite(hdr, 1, 44, f);
    fclose(f);
    rx_disable_guarded();
    (void)codec_start(48000);
    publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, data_bytes ? "KAYIT KAYDEDILDI" : "BOS KAYIT");
}

static void audio_task(void *arg) {
    (void)arg;
    audio_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_cmds, &cmd, portMAX_DELAY) != pdTRUE) continue;
        if (cmd.type == CMD_STOP) { s_abort = true; continue; }
        if (!s_codec_present) continue;
        taskENTER_CRITICAL(&s_lock);
        const bool superseded = cmd.seq && cmd.seq <= s_stop_at;
        if (!superseded) s_abort = false;
        taskEXIT_CRITICAL(&s_lock);
        if (superseded) continue;
        switch (cmd.type) {
            case CMD_STARTUP: {
                static const uint16_t notes[]={523,659,784,1047,988,1319,1568};
                for(unsigned i=0;i<sizeof(notes)/sizeof(notes[0]) && !s_abort;i++)play_tone(notes[i],i==6?260:100);
                break;
            }
            case CMD_TONE:
                play_tone(cmd.arg, cmd.arg2);
                break;
            case CMD_FILE: {
                FILE *f = fopen(cmd.text, "rb");
                if (!f) { publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "DOSYA ACILAMADI"); break; }
                if (codec_start(48000) != ESP_OK) { fclose(f); break; }
                char base[64];
                oguz_path_basename(cmd.text, base, sizeof(base));
                if (oguz_path_has_ext(cmd.text, ".wav")) {
                    play_wav(f, base);
                } else {
                    /* rc88: dosya yolunda da decoder oncesi ayni settle'li
                     * hazirlik (radyo yolu oguz_net'te hazirlar; medya yolu
                     * hic hazirlamadan ilk karede calloc'a kaliyordu). */
                    if (oguz_audio_prepare_mp3() != ESP_OK) {
                        publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, "MP3 BELLEK YETERSIZ");
                        ESP_LOGW(TAG, "medya hazirligi basarisiz heap=%u largest=%u",
                                 (unsigned)esp_get_free_heap_size(),
                                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
                        fclose(f);
                        break;
                    }
                    size_t skip = 0;
                    uint8_t probe[10];
                    if (fread(probe, 1, 10, f) == 10) skip = skip_id3(probe, 10);
                    (void)fseek(f, 0, SEEK_SET);
                    pump_mp3_decoder(base, NULL, f, skip);
                }
                fclose(f);
                break;
            }
            case CMD_STREAM:
                s_active_session = cmd.session;
                if (codec_start(48000) == ESP_OK && cmd.session) {
                    pump_mp3_decoder(cmd.text, cmd.session, NULL, 0);
                }
                s_active_session = NULL;
                if (cmd.session) cmd.session->consumer_done = true;
                break;
            case CMD_RECORD:
                record_wav(cmd.text, cmd.arg);
                break;
            case CMD_SPEAK: {
                /* rc60: once 48 kHz + dogrusal enterpolasyon — codec bu hizda
                 * kanitlanmis (ton/radyo yolu) ve interpolasyon merdiveni
                 * kaldirir; acilmazsa 16 kHz native dusulur. Sink statik BSS'te. */
                static tts_sink_t sink;
                sink.n = 0u;
                sink.frames_out = 0u;
                sink.have_prev = false;
                const esp_err_t se48 = codec_start(48000);
                if (se48 == ESP_OK) {
                    publish_mode(OGUZ_AUDIO_TONE, 48000, 1, 0, "KONUS");
                    sink.repeats = 3u;
                    ESP_LOGI(TAG, "TTS48 basliyor (%u karakter)", (unsigned)strlen(cmd.text));
                    oguz_tts_render(cmd.text, tts_sink_cb, &sink);
                    tts_sink_flush(&sink);
                    ESP_LOGI(TAG, "TTS48 bitti (kare=%u abort=%d)", (unsigned)sink.frames_out, s_abort ? 1 : 0);
                } else {
                    ESP_LOGW(TAG, "TTS48 codec acilamadi (%s); 16k native yola dusuluyor", esp_err_to_name(se48));
                    const esp_err_t se = codec_start(16000);
                    if (se == ESP_OK) {
                        publish_mode(OGUZ_AUDIO_TONE, 16000, 1, 0, "KONUS");
                        sink.repeats = 1u;
                        oguz_tts_render(cmd.text, tts_sink_cb, &sink);
                        tts_sink_flush(&sink);
                        ESP_LOGI(TAG, "TTS16 bitti (kare=%u abort=%d)", (unsigned)sink.frames_out, s_abort ? 1 : 0);
                    } else {
                        ESP_LOGE(TAG, "TTS codec baslatilamadi: %s", esp_err_to_name(se));
                    }
                }
                break;
            }
            default:
                break;
        }
        if (!s_abort) audio_quiet_path();
        tx_disable_guarded();
        rx_disable_guarded();
        s_stop_ack = true;
        oguz_audio_mode_t last = s_status.mode;
        if (last != OGUZ_AUDIO_IDLE || s_abort) {
            publish_mode(OGUZ_AUDIO_IDLE, 0, 0, 0, s_abort ? "DURDURULDU" : "TAMAMLANDI");
        }
    }
}

esp_err_t oguz_audio_init(void) {
    init_sine_lut();
    atomic_init(&s_abort, false);
    s_active_session = NULL;
    /* One workspace for the firmware lifetime; allocating it per playback
     * fragmented the no-PSRAM heap. It stays on the heap because TLS needs the
     * remaining internal DRAM during radio playback. */
    /* rc70: MP3 scratch (~15 KiB) ve AAC arenasi (21 KiB) artik boot'ta
     * omur boyu tutulmuyor; ilk kullanimda ayrilip oturum sonunda birakiliyor.
     * rc69 cihaz logu: bu iki kalici tahsis + rc69 boot Wi-Fi init'i bosta
     * ~13 KiB birakiyor, her oturum kapisi "7/12K" ile reddediyordu. rc51'in
     * "gec malloc" korkusu, tahsis oncesi settle+retry ve dusuk heap baskisi
     * ile gideriliyor; basarisizlikta mevcut graceful hata yollari (AAC/TLS
     * bellek yok toast'i, MP3 BELLEK YETERSIZ) ayni sekilde calisir. */
    memset(&s_status, 0, sizeof(s_status));
    s_status.volume = s_volume;
    s_cmds = xQueueCreate(4, sizeof(audio_cmd_t));
    if (!s_cmds) return ESP_ERR_NO_MEM;

    if (oguz_i2c_bus() == NULL && oguz_i2c_init() != ESP_OK) return ESP_FAIL;
    if (oguz_i2c_probe(OGUZ_AUDIO_CODEC_I2C_ADDRESS) != ESP_OK) {
        ESP_LOGW(TAG, "ES8311 at 0x%02x absent; audio disabled safely", OGUZ_AUDIO_CODEC_I2C_ADDRESS);
        if (xTaskCreatePinnedToCore(audio_task, "oguz_audio", 12288, NULL, 6, NULL, 1) /* rc75: decode+I2S Core1, LVGL(prio5) ustu */ != pdPASS) return ESP_ERR_NO_MEM;
        return ESP_OK;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(OGUZ_AUDIO_I2S_PORT, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 8;   /* rc75: I2S DMA cushion (varsayilan 6x240) */
    chan_cfg.dma_frame_num = 256; /* rc77: 384->256 heap geri kazanimi */
    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, &s_rx);
    if (err != ESP_OK) return err;
    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(48000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = GPIO_NUM_NC,
            .bclk = OGUZ_AUDIO_I2S_BCLK,
            .ws = OGUZ_AUDIO_I2S_WS,
            .dout = OGUZ_AUDIO_I2S_SPEAKER_OUT,
            .din = OGUZ_AUDIO_I2S_MIC_IN,
            .invert_flags = {.mclk_inv = false, .bclk_inv = false, .ws_inv = false},
        },
    };
    if ((err = i2s_channel_init_std_mode(s_tx, &std_cfg)) != ESP_OK) return err;
    if ((err = i2s_channel_init_std_mode(s_rx, &std_cfg)) != ESP_OK) return err;
    s_i2s_ready = true;
    if ((err = codec_start(48000)) != ESP_OK) {
        ESP_LOGW(TAG, "ES8311 playback register setup failed: %s", esp_err_to_name(err));
        return err;
    }
    tx_disable_guarded();
    s_codec_present = true;
    s_status.codec_present = true;
    if (xTaskCreatePinnedToCore(audio_task, "oguz_audio", 12288, NULL, 6, NULL, 1) /* rc75: decode+I2S Core1, LVGL(prio5) ustu */ != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "ES8311 + I2S std duplex ready (48 kHz playback, 16 kHz opt-in capture)");
    return ESP_OK;
}

esp_err_t oguz_audio_prepare_mp3(void) {
    /* rc71: radyo baslangicinda, TLS+ring sikismasi olmadan once ayir.
     * Birakma decoder_done'dadir (pump_mp3_decoder); burada yalniz hazirla.
     * rc88: SD'den calan medya yolu ayni hazirligi hic cagirmiyordu; ustelik
     * denemeler arasi bekleme disinda parcaciklari birlestiren adim yoktu.
     * SD takili heap'te en buyuk blok ~15 KiB scratch'in altina duser ve dosya
     * oynatma sessizce biterdi (radyo SD'yi birakip settle ile ayni tahsisi
     * alabiliyordu). AAC arenasi deseni: deneme arasi en-buyuk-bloga yakin
     * gecici tahsis/birakma ile komsu bosluklar birlesir, sonra tekrar denenir. */
    if (!s_mp3_workspace) {
        for (int attempt = 0; attempt < 8 && !s_mp3_workspace; ++attempt) {
            s_mp3_workspace = calloc(1, sizeof(mp3dec_scratch_t));
            if (!s_mp3_workspace) {
                const size_t large = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
                if (large >= 8192u) {
                    void *probe = malloc(large - 1024u);
                    if (probe) free(probe);
                }
                ESP_LOGW(TAG, "MP3 scratch deneme %d basarisiz (largest=%u)", attempt, (unsigned)large);
                vTaskDelay(pdMS_TO_TICKS(80));
            }
        }
    }
    return s_mp3_workspace ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t oguz_audio_prepare_aac(void) {
    if (!s_aac_arena) {
        /* rc82: denemeler arasi heap toparla (en buyuk bloga yakin gecici
         * tahsis/birakma parcalari birlestirir); radyo isi bunu zaten TLS
         * oncesi settle ile cagirir, buradaki prob son savunmadir. Arena
         * oturum sonu yine birakilir (rc70: kalici tutma oturum kapilarini
         * boguyordu) - kritik olan, TLS+ring sonrasi degil onceki ayrilmasi. */
        for (int attempt = 0; attempt < 6 && !s_aac_arena; ++attempt) {
            s_aac_arena = malloc(AAC_ARENA_BYTES);
            if (!s_aac_arena) {
                const size_t large = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
                if (large >= 8192u) {
                    void *probe = malloc(large - 1024u);
                    if (probe) free(probe);
                }
                ESP_LOGW(TAG, "AAC arena deneme %d basarisiz (largest=%u)", attempt, (unsigned)large);
                vTaskDelay(pdMS_TO_TICKS(80));
            }
        }
    }
    if (!s_aac_arena) return ESP_ERR_NO_MEM;
    s_aac = AACInitDecoderPre(s_aac_arena, AAC_ARENA_BYTES);
    if (!s_aac) {
        free(s_aac_arena);
        s_aac_arena = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

/* rc86: radyo isi acilis sonrasi hazirlar; tuketici (decode dongusu) hic
 * baslamadiysa decoder_done calismaz, scratch oturum sonunda birakilir.
 * Calistiysa decoder_done zaten free+NULL yapti; ikinci cagri no-op. */
void oguz_audio_release_mp3(void) {
    free(s_mp3_workspace);
    s_mp3_workspace = NULL;
}

void oguz_audio_release_aac(void) {
    /* rc70: oturum sonu gercekten birak. Cagiran (radyo durdurma) bunu yalniz
     * tuketici bittikten (consumer_done) sonra cagirir; arena'ya erisim yok.
     * Sonraki radyo oturumu prepare_aac ile settle+retry'li yeniden ayirir.
     * NOT: AACFreeDecoder CAGIRILMAZ — Pre decoder'da FreeBuffers, arena-ici
     * pointer'lari free() eder (bkz. helix_aac/src/buffers.c); dogru birakma
     * yalniz arena'nin kendisidir (prepare hata yolu da oyle yapar). */
    s_aac = NULL;
    free(s_aac_arena);
    s_aac_arena = NULL;
}

bool oguz_audio_present(void) {
    return s_codec_present;
}

esp_err_t oguz_audio_set_volume(uint8_t percent) {
    s_volume = percent > 100 ? 100 : percent;
    taskENTER_CRITICAL(&s_lock);
    s_status.volume = s_volume;
    taskEXIT_CRITICAL(&s_lock);
    return ESP_OK;
}

/* Dropped queued streams must acknowledge ownership just like consumed ones. */
static void discard_pending_commands(void) {
    audio_cmd_t pending;
    while (xQueueReceive(s_cmds, &pending, 0) == pdTRUE) {
        if (pending.type == CMD_STREAM && pending.session) {
            pending.session->abort = true;
            pending.session->consumer_done = true;
        }
    }
}

static esp_err_t send_cmd_wait(const audio_cmd_t *cmd, bool replace_active, TickType_t wait_ticks);
static esp_err_t send_cmd(const audio_cmd_t *cmd, bool replace_active) {
    return send_cmd_wait(cmd, replace_active, pdMS_TO_TICKS(20));
}
static esp_err_t send_cmd_wait(const audio_cmd_t *cmd, bool replace_active, TickType_t wait_ticks) {
    if (!s_cmds || !cmd) return ESP_ERR_INVALID_STATE;
    audio_cmd_t out = *cmd;
    taskENTER_CRITICAL(&s_lock);
    out.seq = ++s_cmd_seq;
    taskEXIT_CRITICAL(&s_lock);
    if (replace_active) {
        audio_cmd_t stop = {.type = CMD_STOP};
        discard_pending_commands();
        s_abort = true;
        (void)xQueueSend(s_cmds, &stop, 0);
        /* Silence the previous track at once; the new command re-arms the DAC. */
        if (s_codec_present) {
            oguz_i2c_lock();
            (void)codec_write(ES8311_REG_DAC_VOL, 0x00);
            oguz_i2c_unlock();
        }
        s_last_l = s_last_r = 0;
    }
    if (xQueueSend(s_cmds, &out, wait_ticks) != pdTRUE) return ESP_ERR_TIMEOUT;
    return ESP_OK;
}

esp_err_t oguz_audio_beep(uint16_t freq_hz, uint16_t duration_ms) {
    if (!s_codec_present || s_status.mode == OGUZ_AUDIO_PLAYING || s_status.mode == OGUZ_AUDIO_STREAMING
        || s_status.mode == OGUZ_AUDIO_RECORDING) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_status.mode == OGUZ_AUDIO_TONE) return ESP_OK; /* coalesce rapid key clicks */
    const audio_cmd_t cmd = {.type = CMD_TONE, .arg = freq_hz, .arg2 = duration_ms};
    return send_cmd(&cmd, false);
}

esp_err_t oguz_audio_speak(const char *text) {
    if (!text || !text[0]) return ESP_ERR_INVALID_ARG;
    if (!s_codec_present) return ESP_ERR_NOT_FOUND; /* rc56: UI ayirt edebilsin */
    taskENTER_CRITICAL(&s_lock);
    const oguz_audio_mode_t m = s_status.mode;
    taskEXIT_CRITICAL(&s_lock);
    if (m == OGUZ_AUDIO_RECORDING) return ESP_ERR_INVALID_STATE;
    /* rc57: radyo/medya calarken FN "mesgul" deyip konusmamak yerine sesi
     * kesip konusur — kullanici icin TTS'in calismamasi algisi buydu. */
    if (m == OGUZ_AUDIO_PLAYING || m == OGUZ_AUDIO_STREAMING || m == OGUZ_AUDIO_PAUSED) oguz_audio_stop();
    audio_cmd_t cmd = {.type = CMD_SPEAK};
    snprintf(cmd.text, sizeof(cmd.text), "%s", text);
    return send_cmd(&cmd, true);
}

esp_err_t oguz_audio_speak_long(const char *text, size_t len) {
    if (!text || len == 0u) return ESP_ERR_INVALID_ARG;
    if (!s_codec_present) return ESP_ERR_NOT_FOUND;
    taskENTER_CRITICAL(&s_lock);
    const oguz_audio_mode_t m = s_status.mode;
    taskEXIT_CRITICAL(&s_lock);
    if (m == OGUZ_AUDIO_RECORDING) return ESP_ERR_INVALID_STATE;
    if (m == OGUZ_AUDIO_PLAYING || m == OGUZ_AUDIO_STREAMING || m == OGUZ_AUDIO_PAUSED) oguz_audio_stop();
    size_t off = 0u;
    bool first = true;
    unsigned sent = 0u;
    esp_err_t err = ESP_OK;
    while (off < len) {
        while (off < len && (text[off] == ' ' || text[off] == '\n' || text[off] == '\r' || text[off] == '\t')) ++off;
        if (off >= len) break;
        size_t cut = off + 140u;
        if (cut >= len) {
            cut = len;
        } else {
            /* once cumle sonu, sonra son bosluk; UTF-8 siniri korunur */
            size_t best = off;
            for (size_t i = off + 20u; i < cut; ++i) {
                const char c = text[i];
                if (c == '.' || c == '!' || c == '?' || c == ',') best = i + 1u;
            }
            if (best == off) {
                for (size_t i = cut; i > off + 20u; --i) {
                    if (text[i - 1u] == ' ') { best = i; break; }
                }
            }
            cut = (best > off) ? best : off + 140u;
            while (cut > off && cut < len && ((unsigned char)text[cut] & 0xC0u) == 0x80u) --cut;
            if (cut <= off) break;
        }
        audio_cmd_t cmd = {.type = CMD_SPEAK};
        const size_t clen = cut - off;
        memcpy(cmd.text, text + off, clen < sizeof(cmd.text) - 1u ? clen : sizeof(cmd.text) - 1u);
        cmd.text[clen < sizeof(cmd.text) - 1u ? clen : sizeof(cmd.text) - 1u] = '\0';
        err = send_cmd_wait(&cmd, first, pdMS_TO_TICKS(300));
        if (err != ESP_OK) break;
        first = false;
        ++sent;
        off = cut;
    }
    return sent > 0u ? ESP_OK : (err != ESP_OK ? err : ESP_ERR_INVALID_STATE);
}

esp_err_t oguz_audio_play_file(const char *path) {
    if (!s_codec_present || !path || strncmp(path, OGUZ_SD_MOUNT_POINT "/", strlen(OGUZ_SD_MOUNT_POINT) + 1) != 0
        || strstr(path, "..")) {
        return ESP_ERR_INVALID_ARG;
    }
    audio_cmd_t cmd = {.type = CMD_FILE};
    snprintf(cmd.text, sizeof(cmd.text), "%s", path);
    return send_cmd(&cmd, true);
}

esp_err_t oguz_audio_play_stream(oguz_stream_session_t *session, const char *title) {
    if (!s_codec_present || !session || !session->ring) return ESP_ERR_INVALID_ARG;
    audio_cmd_t cmd = {.type = CMD_STREAM, .session = session};
    snprintf(cmd.text, sizeof(cmd.text), "%s", title ? title : "CANLI YAYIN");
    return send_cmd(&cmd, true);
}

void oguz_audio_pause_toggle(void) {
    taskENTER_CRITICAL(&s_lock);
    if (s_status.mode == OGUZ_AUDIO_PLAYING || s_status.mode == OGUZ_AUDIO_STREAMING) s_status.mode = OGUZ_AUDIO_PAUSED;
    else if (s_status.mode == OGUZ_AUDIO_PAUSED) s_status.mode = OGUZ_AUDIO_PLAYING;
    taskEXIT_CRITICAL(&s_lock);
}

void oguz_audio_stop(void) {
    if (!s_cmds) return;
    taskENTER_CRITICAL(&s_lock);
    s_stop_at = s_cmd_seq;
    const bool was_active = s_status.mode != OGUZ_AUDIO_IDLE;
    taskEXIT_CRITICAL(&s_lock);
    s_stop_ack = false;
    s_abort = true;
    discard_pending_commands();
    /* Abort the producer too: otherwise the network task keeps filling the ring
     * for another few seconds after the user pressed Stop. */
    oguz_stream_session_t *session = s_active_session;
    if (session) session->abort = true;
    /* Silence the amplifier here and now, but leave i2s_channel_disable to the
     * audio task. Disabling a channel from another task while it is blocked in
     * i2s_channel_write is what made Stop appear to do nothing. */
    if (s_codec_present) {
        oguz_i2c_lock();
        (void)codec_write(ES8311_REG_DAC_VOL, 0x00);
        oguz_i2c_unlock();
    }
    s_last_l = s_last_r = 0;
    taskENTER_CRITICAL(&s_lock);
    if (s_status.mode != OGUZ_AUDIO_IDLE) {
        s_status.mode = OGUZ_AUDIO_IDLE;
        s_status.elapsed_ms = 0;
        s_status.stream_codec = 0;
        s_status.queue_known = false;
        s_status.queue_percent = 0;
        snprintf(s_status.detail, sizeof(s_status.detail), "%s", "DURDURULDU");
    }
    taskEXIT_CRITICAL(&s_lock);
    if (!was_active) return;
    for (unsigned i = 0; i < 40 && !s_stop_ack; ++i) vTaskDelay(pdMS_TO_TICKS(10));
    if (!s_stop_ack && s_i2s_ready) {
        /* Last-resort stop: the decoder did not acknowledge within 400 ms. */
        tx_disable_guarded();
        rx_disable_guarded();
        if (s_codec_present) {
            oguz_i2c_lock();
            (void)codec_write(ES8311_REG_DAC_VOL, 0x00);
            oguz_i2c_unlock();
        }
    }
}

esp_err_t oguz_audio_record_start(const char *path, uint16_t max_seconds) {
    if (!s_codec_present || !path) return ESP_ERR_INVALID_STATE;
    audio_cmd_t cmd = {.type = CMD_RECORD, .arg = max_seconds};
    snprintf(cmd.text, sizeof(cmd.text), "%s", path);
    return send_cmd(&cmd, true);
}

void oguz_audio_record_stop(void) {
    if (s_status.mode == OGUZ_AUDIO_RECORDING) s_abort = true;
}

void oguz_audio_get_status(oguz_audio_status_t *out) {
    if (!out) return;
    taskENTER_CRITICAL(&s_lock);
    *out = s_status;
    taskEXIT_CRITICAL(&s_lock);
}

esp_err_t oguz_audio_startup(void){const audio_cmd_t cmd={.type=CMD_STARTUP};return send_cmd(&cmd,false);}
