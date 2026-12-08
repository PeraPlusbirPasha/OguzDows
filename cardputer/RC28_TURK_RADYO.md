# rc28 — Türk radyo güncellemesi

Approved rc27 is the base. Menus, home icons, games, Wi-Fi modal fixes, notes,
calculator, news and startup key sounds remain. Bluetooth/Fn stay disabled.

## Changes
-20 default Turkish radio presets in a const flash catalog, no20-entry RAM copy.
 Existing8-entry SD M3U appends to the defaults (30 total menu rows with controls).
- News: TRT Haber, TRT Radyo1, NTV. Pop: TRT FM, Best FM, Alem FM, Süper FM,
 PowerTürk, Taptaze. Slow/nostalgia: JoyTürk, PowerTürk Slow, Best Slow, Power Pop.
 Arabesk: Baba Radyo. Türkü/sanat: TRT Türkü/Nağme. Other: Best Kına,
 PowerTürk Akustik/Rock, Best Rap.
- Genre and nominal bitrate shown below selection; existing player volume,
 station switching, stop controls retained. SD refresh cannot hide ready presets.
- Decoder is queued after initial verified TLS open, not before network wait.
 Startup compressed-data prefill capped at4096bytes /1.5seconds. Ring allocation
 unchanged (24/12/8KiB fallback). Direct-radio jobs no longer allocate the8KiB
 HLS/RSS workspace; HLS alone allocates it on demand.
- Direct stream short EAGAIN/socket timeouts tolerated within8seconds without
 throwing away decoder state; no-data loop bounded. Metadata not requested.
- Production I2S writer retries partially written PCM, rather than skipping the
 remainder on timeout. Fatal/stalled output bounded; stop remains interruptible.

## Validation and limitations
- All20 selected endpoints: real downloaded compressed samples decoded using
 the firmware's actual minimp3 / Helix AAC-LC on host under ASan/UBSan (vendor
 signed shift/overflow sanitizer classes excluded). NTV/TRT HLS manifests AND
 real segments retrieved. These segments are ADTS, sometimes ID3-prefixed,
 not necessarily TS despite evidence sample file extension.
- HE-AAC alternatives excluded. Babel/Baba HLS is HE-AAC, but official Baba
 direct MP3 is supported. Generic FFmpeg alone was not considered proof.
-92557 host assertions+NVS,193 TS fragment sizes, AAC/FFmpeg71.10dB comparison,
 native32KiB LVGL full dispatcher/password/calculator regression, mocked Wi-Fi
 sequence, LCD HAL tests and exact production partial-I2S-write test pass.
- No physical Cardputer available. No RF/heap/I2S audible or long-duration
 continuity proof. These are lossy compressed broadcasts: no claim of lossless,
 zero latency, uninterrupted Internet or upstream station availability.
- Power streams are~256kbps, so use more bandwidth than64/128kbps stations.
 HLS inherently adds segment latency. No transcoding or proxy server added.
- Existing codec restrictions remain: AAC-LC/MP3, unencrypted ADTS/MPEG-TS HLS;
 no HE-AAC/SBR, fMP4 or DRM. Valid HTTPS certificates/SNTP remain required.

Public endpoint sources: https://www.trtdinle.com/radyolar ,
https://www.hepsibest.com/ , https://www.powerapp.com.tr/ ,
https://www.ntvradyo.com.tr/ . Endpoint availability is point-in-time only.
