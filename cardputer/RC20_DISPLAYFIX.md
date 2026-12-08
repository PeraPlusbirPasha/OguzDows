# rc20 display-fix: comparison with supplied rc19 ADV binary

Reference downloaded through the user-supplied Gofile page hAUfg0ns:
`oguzdows-cep-cardputer-adv-0.2.0-rc19_0x0.bin`, 1,744,976 bytes,
SHA-256 `a51bd3c61e72758b604c2492a7a7ce3eb3d6bb065c5176e1f1ba1bf421bf4129`.
This is byte-identical to the firmware embedded in the supplied rc19 HTML.

The reference is a compiled image, not a source tree. It advertises version
0.2.0-rc19, IDF v5.4.2-dirty and ELF digest
`ee001796a447b9494a3a031bbd4698a2bcd641a81e6444d256c504020af313b0`.
Its embedded diagnostics explicitly identify SPI3 20 MHz mode3, MADCTL 0x60,
gap40/53 and synchronous LCD flush. Its partition table was decoded directly.

## Concrete corrections to our source build

- Previous backlight requested 20 kHz with 13-bit LEDC resolution: this requires
  at least 163.84 MHz, above the S3's available LEDC source clocks. Error was
  fatal before LCD creation. Use 10-bit / 20 kHz (20.48 MHz minimum), with a
  compile-time clock-budget assertion and GPIO38 HIGH fallback if PWM fails.
- Match reference LCD transport: SPI3 20 MHz mode3, gap40/53, MADCTL 0x60.
  Flush waits for SPI completion; SPI ISR signals a semaphore, not LVGL.
  RGB565 bytes are swapped for the panel's wire order.
- Send diagnostic color bars immediately after LCD initialization, before
  audio, SD, keyboard, battery or Wi-Fi initialization.
- Render first UI frame on the UI task, not on the undersized default main
  stack; UI stack 12 KiB, main stack 8 KiB.
- Optional peripheral/network failures log and leave the display alive rather
  than aborting/rebooting before the first frame.
- Allocate Wi-Fi driver resources only on explicit scan/connect, not boot.
- Match the reference partition addresses: NVS 0x9000/0x4000; otadata 0xd000;
  phy 0xf000; factory 0x10000; OTA slots 0x210000 and 0x410000; storage 0x610000.
  Always write the newly merged image at offset0 with explicit full-erase consent.
- Preserve current AAC-LC/HLS MPEG-TS/ADTS, RSS source/summary/refresh fixes.

This is a rebuild of our available source with the reference's verified LCD and
partition parameters; it is NOT a claim to have recovered/patched all rc19 source
from an opaque .bin. Thin historical bundles still lack delta bases.

## Validation and limits

Host regression tests cover PWM clock-budget constants, reference LCD offsets,
existing games/settings/parsers and NVS CRC behavior. AAC/HLS and RSS tests are
retained. Build/partition/image hashes are checked before HTML embedding.
No physical Cardputer is connected to this workspace; screen operation cannot
be certified remotely. The PWM error and configuration mismatch are concrete
code findings, not a substitute for the user's actual boot log.

If the new image remains blank, use the embedded HTML's 115200 boot-log reader
and send the full output, including BOOT stage markers / errors. Color bars
without a menu indicate an application/UI startup issue; no color bars require
checking LCD/backlight/boot diagnostics. Do not repeatedly erase/reflash blindly.
