# rc29 — MP3 stack overflow correction, on-demand radio only

## Report and proven defect
User reports Best FM/no playback followed by reset in rc28. No physical panic
log available, so an individual device reset cannot be attributed conclusively.
However Xtensa production compiler `-fstack-usage` proves a real defect:

| Function | rc28 automatic stack | rc29 automatic stack |
|---|---:|---:|
| mp3dec_decode_frame |16592bytes|352bytes|
| audio_task |864bytes|864bytes|
| pump_mp3_decoder |128bytes|128bytes|

Audio task's total allocated stack is6144bytes. Its rc28 MP3 function alone
exceeded that allocation. Prior desktop decoding tests did not constrain this
FreeRTOS stack, so they did not establish device safety. This release corrects
that missed defect rather than blaming Wi-Fi or only changing station URLs.

The16256-byte minimp3 scratch object is now supplied externally: allocated once
on demand for MP3, released on every decoder exit. Allocation failure publishes
an error and returns without calling MP3 decode. No permanent16KiB BSS addition
or large permanent stack increase. Vendor-header optional macro retains original
API/default behavior for other users; firmware selects external mode. One audio
worker owns it. Compressed radio ring is12/8KiB instead of16/12/8KiB to preserve
heap headroom. AAC-LC keeps its own existing on-demand decoder.

## Network policy
- No station list sweep/preload/probe at boot or Wi-Fi connection. Only the
 explicitly chosen station URL is requested. HLS follows that station's own
 manifest/segment chain, not other stations. No auto station fallback/retry loop.
- Source inspection: Wi-Fi/IP callbacks never dispatched RSS/radio/NTP in rc28
 either. User suspicion of20 simultaneous channels was not confirmed.
- RSS/radio/manual NTP share one network worker and exclusive reservation.
 Scans now reserve pending state and are rejected during reserved/active jobs;
 scans in progress also prevent new TLS jobs. Queue failures release admission.
- If RTC is not yet valid, HTTPS must obtain time once to validate certificates.
 SNTP is now deinitialized after success OR timeout, before TLS opens. Subsequent
 requests reuse valid time; no periodic background SNTP left running. Never
 bypass certificate verification to hide clock errors.
- HTML/JSON responses rejected before audio is queued. Malformed MP3 input yields
 instead of tight-looping over identical bytes. No decoded audio within12seconds
 ends the stream safely. Existing bounded read timeouts/user stop preserved.

## Revised catalog
Removed all four `Best ...` presets (Best FM/Slow/Kına/Rap), as requested by
reported failures; removal is not a claim their public endpoints are always down.
20 current presets: TRT Haber, TRT Radyo1, NTV Radyo, TRT FM, Alem FM, Süper FM,
PowerTürk, PowerTürk Taptaze, Power Pop, JoyTürk, PowerTürk Slow, Baba Radyo,
Damar FM, Efkar, TRT Türkü, TRT Nağme, PowerTürk Akustik/Rock/Rap/Dans.
All20 retrieved sequentially twice in fresh probes: HTTP/TLS/redirect chain,
no ICY metadata insertion, actual audio samples, HLS manifests plus segments.
All40 samples decoded by production minimp3/Helix; old/default and external
MP3-workspace versions produced identical PCM hashes, under ASan/UBSan with
vendor DSP shift/signed-overflow exclusions. No transcoding added. Some Power
streams remain256kbps; those need more bandwidth than64/128kbps selections.
SD M3U append retained; no SD required for default catalog.

## Additional tests and limits
-2000 malformed/truncated/random MP3 buffers and NULL external workspace safe.
- Exact production network-admission/SNTP functions compiled against mocks:
 one job, scan/radio exclusion, reservation recovery, one-time valid clock,
 NTP timeout cleanup/retry, no Wi-Fi callback-triggered downloads.
-92557 host assertions+NVS; native32KiB LVGL full dispatcher/password/calculator;
 mocked Wi-Fi sequence; LCD HAL; AAC/TS/RSS regression pass.
- All unrelated rc27/28 UI/apps remain. Bluetooth/Fn remain disabled.
- No physical device, RF, free-heap, audible I2S or long-duration stability proof.
 Public stream availability can change. No promise of zero resets, lossless
 Internet audio, zero latency or permanent uninterrupted playback.

Reproduce stack evidence: take oguz_audio.c command from compile_commands.json,
add -fstack-usage and a separate output path. Host policy test:
`python cardputer/tests/radio_policy_host.py`.
External decoder tests: set OGUZ_DECODER_FLAGS='-DOGUZ_EXTERNAL_WORKSPACE_TEST
-DMINIMP3_NO_SIMD', run tools/run_radio_sample_tests.sh with --negative or a
captured sample path and direct|ts plus mp3|aac. Radio sample extensions do not
imply container: TRT HLS segments may be ID3-prefixed ADTS.
