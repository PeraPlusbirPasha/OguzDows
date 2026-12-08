# rc21: reconstruct rc19 Bruce-style LCD HAL

Reference: user-provided merged rc19 BIN, SHA256 a51bd3c61e72758b604c2492a7a7ce3eb3d6bb065c5176e1f1ba1bf421bf4129.

Previous rc20 incorrectly substituted esp_lcd's generic ST7789 panel driver. Matching SPI speed/mode, orientation and offsets did NOT restore the custom Bruce-style HAL. rc21 removes that generic panel initialization and transport from the active display path.

Reverse-engineering evidence from reference ESP32-S3 instructions:
- Init: 0x420279a4..0x42027bd4; drawing: 0x42027c70; window: 0x42027920.
- SPI3 mode3 20MHz, manual GPIO37 CS (spics=-1), SPI_DEVICE_NO_DUMMY=64, queue1.
- Polling synchronous transmit, explicit DC34, bus acquire/release and CS retained across address window/pixel data.
- Reset GPIO33 HIGH/LOW/HIGH; NOP, SLPOUT, COLMOD55, MADCTL00, CASET/RASET 000000f0, INVON, NORON, MADCTL60.
- Clear GRAM, DISPON, then backlight; original backlight string specifies 1kHz/8bit gamma2.2.
- Landscape window offsets 40/53. RGB565 bytes swapped in LVGL flush as before.

This is a NEW source implementation of the observed LCD behavior, NOT a binary patch of rc19, NOT recovered original source, and NOT the complete Bruce firmware architecture. Radio AAC-LC/unencrypted HLS MPEG-TS/ADTS and RSS changes remain in the existing app. Non-display app code differs from rc19. Reset delays are expressed in milliseconds; original disassembly uses RTOS ticks whose configuration has not been recovered. No claim of bit-for-bit HAL equivalence is made.

Host tests compile the actual oguz_lcd.c with an instrumented SPI/GPIO backend and ASan/UBSan. They check init commands/data, manual CS, NO_DUMMY, bus release on errors, RGB565 format, address windows and bounds. They cannot prove physical boot/display/audio/network behavior. Build is incremental from the previous IDF5.4.2 build, not a clean/reproducibility build.

Known radio limit: TRT master playlists responded but child playlist returned404 during earlier tests. This does not establish live radio playback. No HE-AAC/SBR/fMP4/encrypted HLS support.

The installer erases flash/NVS after explicit consent. It is NOT appropriate to preserve an installed M5Launcher or Bruce firmware; it installs this standalone firmware. To use an existing compatible launcher, use the app-only BIN via the launcher's normal installation interface, without this erase-all installer. Such launcher use has not been hardware tested.
