# rc20 AAC/HLS + RSS correction

## Added/changed

- Real Helix fixed-point AAC-LC decoding to I2S (mono/stereo, 8–48 kHz); no
  PSRAM dependency, checked allocation failure, bounded compressed/PCM buffers.
- HTTPS HLS master/media playlist traversal, relative URL resolution, live
  sequence deduplication and refresh; MPEG-TS PAT/PMT/PES demux to ADTS, plus
  audio-only ADTS segments. Bounded manifests, redirect depth and segment size.
- Backpressure replaces dropping compressed stream blocks when the ring fills.
- Response Content-Type is captured from HTTP response events (the old
  get_header API read request headers and could not detect the stream type).
- Built-in TRT FM / Radyo 1 HLS entries, or user microSD M3U entries.
- MP3 PCM frame-count correction; minimp3.h itself is unchanged.
- Four TRT RSS categories: Son Dakika, Gündem, Ekonomi, Spor. On the first row,
  Left/Right selects a category; Enter fetches it. Preference persists.
- Headline, date, bounded plain-text summary and source URL; Up/Down scrolls
  article details. No embedded images, scripts or full article downloads.
- Reliable completion handoff independent of key-event queue saturation;
  completion updates shell list count, returns to list, and clears loading.
- Turkish normalization/UTF-8 clipping retained; CDATA entities decoded without
  losing literal ampersands; incomplete items are not published on cut transfer.
- Preference SAVE actions now actually mark changes dirty before debounce.

## Verified

`tools/run_host_tests.sh`: 91,578 assertions across 12 pure-C modules and NVS
migration/CRC/error tests under ASan/UBSan.

`tools/run_stream_tests.sh` generates a 997 Hz stereo AAC-LC reference with
FFmpeg. The actual vendored decoder decoded 88 frames / 180,224 PCM samples;
71.10 dB SNR against FFmpeg. TS-demux and direct AAC PCM were byte-identical.
TS input tested with every chunk size from 1 through 193 bytes. Also tests HLS
master/media parsing, sequence numbers, HTTPS URL resolution, format rejection,
and all byte-split boundaries in RSS summaries/source links.

Four real TRT category feeds downloaded over HTTPS on 2026-12-08 were parsed in
37-byte chunks: ten items each, including Turkish headlines and source links.
These are host checks, not physical ESP32-S3 network/audio acceptance tests.

## Explicit limits / source availability

This is AAC-LC + unencrypted HLS MPEG-TS/ADTS support, not a claim to decode all
AAC/HLS variants. HE-AAC/SBR, LATM/LOAS, fMP4/CMAF, encryption/DRM, DASH and
byte-range HLS are not supported; unsupported playlist features fail closed.
Only HTTPS, CA verification enabled. First advertised master variant is used.

During the 2026-12-08 host check, TRT FM's `master.m3u8` returned HTTP 200 and
advertised AAC-LC (`mp4a.40.2`), but its relative `master_128.m3u8` returned
HTTP 404. Firmware support cannot repair an unavailable publisher endpoint.
The UI reports HTTP status and returns to the station list without rebooting.
Do not describe that endpoint as end-to-end verified playback.

Physical Cardputer ADV playback, sustained live buffering, peak TLS/AAC heap
usage, power and real keyboard operation still require hardware testing.
No signed public-release manifest is produced and no device is flashed remotely.
