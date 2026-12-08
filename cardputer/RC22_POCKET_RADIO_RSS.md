# rc22 Pocket: radio and RSS firmware UI

User approved the visual prototype and requested radio/RSS implementation. This delivery ports those screens to the existing native LVGL firmware; it is NOT a complete Bruce/Archy firmware merge. BLE and the prototype's new 2D game graphics are not integrated in this build. Previous rc22 rebuild STATUS.md is a historical checkpoint; this document describes the newer radio/RSS delivery.

Implemented:
- Pocket palette (default theme), mint/graphite UI, radio icon, station marquee, actual decoder format/sample rate, audio queue occupancy (not a fake live waveform).
- Station list, Enter from player to list without stopping, A/D station change queued after old network job drains, W/S volume; Back stops radio. Bounded 12s station-change deadline; later requests replace earlier pending choice; Back cancels it.
- Three visible RSS headline cards, category selector, empty/loading/error states; A/D changes category; W/S selects; row0 Enter refreshes; headline Enter opens article.
- Scrollable title/date/summary/source-link card with pinned category and footer. No claim that an RSS summary is the full article. Article scroll is confined to a dedicated object, so list scroll state does not leak on return.
- Turkish/ASCII 10px font and corrected continuous-nibble 4bpp packing for odd-width glyphs, also fixing the existing Turkish14 font. OFL typeface and generator retained.
- Fn and every Fn chord remain blocked. WASD and Ctrl editor alternatives retained. Existing calculator retained.

Sources/behavior: the UI uses the existing radio decoder and TRT RSS pipeline. There are no synthetic articles, frequency visualizers, guessed bitrates, or fabricated Bluetooth success states in the firmware. Stream metadata/song titles are NOT implemented; the screen shows actual station name and playback status rather than invented track names.

Built-in station order (used when SD M3U has no valid stations): Radio Paradise AAC HTTPS, TRT FM HLS, TRT Radio1 HLS. SD /oguz/radyo.m3u still overrides defaults.

Endpoint checks from this environment, 2026-12-08: Radio Paradise audio/aac200 with ADTS bytes received; all four TRT RSS feeds200, parsed ten items each with title/source. Both TRT radio masters200 but master_128.m3u8 returned404. Firmware cannot fix the publisher's child playlist. Reachability here is not proof of playback on the device/network.

Test evidence:
- Host92,472 assertions/12 modules plus NVS tests.
- AAC-LC direct and MPEG-TS demux193 chunk sizes;88 frames,180224samples,71.10dB vs FFmpeg.
- Native LVGL renderer uses extracted exact firmware builder bodies with instrumented data providers: radio, real RSS headlines/article, article scroll, loading/error, measured queue state. Screenshots are host renders, not photographs of a Cardputer.
- SPI HAL tests preserved.
- Firmware build: ESP-IDF5.4.2 incremental. Not a reproducibility/clean-build claim.
- Installer offline/browser/consent/readback tests must pass before upload.

No physical device test or serial boot log is available. Do NOT state guaranteed boot/audio/BLE success. Standalone installer erases existing firmware/NVS after consent, and does not preserve an installed Launcher/Bruce firmware.
