# rc23 connection + pixel release candidate

- Pure-IDF C STA connection flow follows Bruce scan/select channel+BSSID/bounded join architecture; not a full Arduino/Bruce source merge. Existing reference LCD HAL unchanged.
- STA STOP event barrier drains intentional disconnect; phase checks ignore reset/start disconnects. Two bounded attempts, second unpinned all-channel search. WPA2/WPA3 PMF-capable config; WEP/Enterprise rejected. SSID/password copied into request only after validation; no target mutation on busy queue. Fn/chords remain disabled.
- Automatic SNTP after join and before HTTPS; certificate checks retained; corrected Turkey UTC+3 POSIX timezone. NTP-blocked networks produce an explicit TLS time error, not insecure HTTPS.
- Default stations now Radio Paradise AAC and SomaFM Groove Salad AAC (HTTP200/ADTS verified server-side). Broken TRT HLS defaults removed; user M3U HLS support retained. Four TRT RSS feeds retained.
- Actual firmware uses allocation-free scene renderer: square 7px colored Tetris blocks retaining locked-piece colors, city platform sprite/grass/brick scene, road/car sprites, tea-cup snake garden.
- PC OguzDows crescent/star, wordmark, Köklerinden güç alır tagline adapted to nearest-neighbor pixel art. Original seven-note startup cue queued as a single command; volume zero suppresses it. Splash retained during peripheral startup. No music recording or external copyrighted melody.
- Tests: strict sanitizer host suite 92472 assertions + NVS; production scene/flow host regression and bounds (1800 frames); actual LCD HAL tests; AAC/TS/HLS/RSS regression. ESP-IDF5.4.2 compilation/merge. Installer consent/embedded hashes/mock flash/readback failures tested separately.
- No physical Cardputer available: actual RF join, LCD boot visibility, audio quality, power and button acceptance NOT verified. No BLE service client added; no claim of full Bruce/Archy integration. AAC-LC only; HE-AAC/SBR, encrypted/fMP4 HLS unsupported.
