# OğuzDows Cep third-party source notices

All upstream pins below were fetched and reviewed on **2026-12-05** (UTC+3). Vendored files outside the LVGL submodule have CRLF line endings normalized to LF; upstream commit IDs remain the provenance anchor.

## LVGL

- Component: [LVGL](https://github.com/lvgl/lvgl)
- Pinned source: Git submodule `cardputer/components/lvgl`, commit `7f07a129e8d77f4984fff8e623fd5be18ff42e74` (`v9.2.2`)
- License: MIT; upstream `LICENCE.txt` remains in the initialized submodule.
- Use: the ESP-IDF display/UI component only (`lv_conf.h` disables demos, examples and logging).

The submodule is pinned rather than copied or silently updated. Updating it requires a license review, an ESP-IDF 5.4.2 repeat build and Cardputer ADV UI acceptance before a firmware release can use the result.

## Bosch BMI270 Sensor API

- Component: [boschsensortec/BMI270_SensorAPI](https://github.com/boschsensortec/BMI270_SensorAPI)
- Pinned upstream commit: `41129fcfe39c583ee5462d79195741945d51c1fe`
- Vendored files (`components/bmi270/`): LICENSE, bmi2.c, bmi2.h, bmi270.c, bmi270.h, bmi2_defs.h.
- Local SHA-256: `bmi2.c` `046dfcead51507071ab9e97333ec67caa0bd9e5433ff4de0d293e4862b4e024d`, `bmi270.c` `69ef54827569de27ac76ca2f0cf532ee658f4da3d91eaa9546a96c233da330d8`, `LICENSE` `56df116398e0b72a12ae353d93002d29175583590283ced2c2510e3d8075546f`
- License: BSD-3-Clause (Copyright (c) 2023 Bosch Sensortec GmbH); full text in `components/bmi270/LICENSE`.
- Use: I2C (`0x68`) initialization and 100 Hz accelerometer/gyroscope reads in `oguz_imu.c`.

## minimp3

- Component: [lieff/minimp3](https://github.com/lieff/minimp3)
- Pinned upstream commit: `48e3a085f0e1a99446b34614e1e7f17f09dc2e82`
- Vendored file: `components/minimp3/minimp3.h`
- Local SHA-256: `7e9fb173e6091307e2738e7dc782e8262e4fa1cdda24ad34f54d61ef71f37ccf`
- Local patch: `MINIMP3_EXTERNAL_SCRATCH` keeps the whole decoder scratch space in the
  audio task's on-demand heap block instead of static BSS. Upstream CC0 text is unmodified.
- License: CC0-1.0 (public-domain dedication by Timur Lieff / lieff).
- Use: header-only MP3 frame decoder (`MINIMP3_ONLY_MP3`, `MINIMP3_NO_SIMD`) in `oguz_audio.c` for SD files and user-supplied HTTPS MP3 streams. It does **not** decode AAC-LC or HLS playlists.

## Montserrat typeface (Turkish UI font)

- Component: [JulietaUla/Montserrat](https://github.com/JulietaUla/Montserrat)
- Pinned upstream commit: `555facfb2a18c72c3c0380f0d9c0f060453a9058`
- Source file: `tools/fonts/Montserrat-Medium.ttf`, SHA-256 `dae47428bb041f9716604e0e07b5b0c8585b3bdd8183362f75c69fe7bb3cfaf4`
- License: SIL Open Font License 1.1 (`tools/fonts/OFL.txt`, SHA-256 `e6a98ecae58789d8602a7263a9cb5a5125799d2df178daa03bea55787c4df0cb`).
- Use: `tools/generate_tr_font.py` renders a deterministic 14 px, 4-bpp LVGL 9 font (`oguz_font_tr_14`, 88 non-ASCII Turkish/Latin-1/general-punctuation glyphs) with fallback to LVGL's built-in `lv_font_montserrat_14`. No reserved font name is modified in the TTF; the generated C identifier is prefixed `oguz_`.

## Hardware reference material (not linked into firmware)

Pin assignments, ES8311 register sequences (including the post-I2S-clock `0x0D` re-arm workaround), SDSPI parameters and the 4x14 TCA8418 matrix were cross-checked against M5Stack's public documentation and MIT-licensed sources:

- [M5Stack Cardputer ADV product docs](https://docs.m5stack.com/en/core/Cardputer-Adv) and Stamp-S3A schematic.
- [m5stack/M5Unified](https://github.com/m5stack/M5Unified) (`src/M5Unified.inl`, `src/utility/Power_Class.inl`, `Speaker_Class.inl`), MIT license.
- [m5stack/M5Cardputer-UserDemo (`CardputerADV` branch)](https://github.com/m5stack/M5Cardputer-UserDemo/tree/CardputerADV), MIT license.

No code from M5Unified or M5Cardputer-UserDemo is copied into this repository; only hardware constants and register behavior were re-implemented for ESP-IDF v5.4.2.

## Helix AAC-LC (rc20)

`components/helix_aac`: RealNetworks Helix fixed-point AAC code, copied from
pschatzmann/arduino-libhelix commit
`1c98fa0739f846d08918a292d959003196ff400e`. Copyright notices and RPSL terms are
included alongside complete source. Local additions are the C allocator, IDF
build recipe and a minimal no-SBR configuration. See the component's
`PROVENANCE.md` and `RPSL.txt`. No Helix MP3 implementation or Arduino wrapper is
linked; existing minimp3 is unchanged. Distribution includes the corresponding
source, modifications and build instructions, not only an opaque binary.
