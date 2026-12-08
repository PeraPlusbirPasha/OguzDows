# rc20 implementation checkpoint

Base: `arena/cardputer-complete` (`8bf73cc`), approved as replacement for
unavailable incremental rc19 history. This is not a finished rc20 release.

Implemented:
- Remove IR source, driver initialization, UI entries, actions and pin define.
- Nine themes, including validated persistence and forward/backward wrap tests.
- Versioned fixed-width preferences blob with CRC32, legacy read migration,
  corruption fallback, no-op write suppression, existing UI write debounce.
- Storage fields for extra game scores, last station/feed and idle timeout.
  These additional fields are not yet wired to feature UI.
- Compose decomposed Turkish letters in RSS fields; sanitize incomplete and
  invalid UTF-8 at field completion. This is targeted Turkish composition,
  not a general-purpose Unicode NFC implementation.
- Reserve queued/running radio/news/NTP requests to prevent duplicate TLS jobs.

Verified at this checkpoint:
- Host ASan/UBSan: 1547 assertions over nine existing pure-C modules.
- Additional tests execute real preferences code against NVS stubs: migration,
  round trip, identical write suppression, every-byte CRC corruption, short /
  oversized blobs, invalid themes and write failure.
- ESP-IDF v5.4.2 development build succeeded, app size 0x141660 at that build.
- minimp3 unchanged. TLS certificate verification remains enabled.

Still required before rc20 release:
- Platform, Tetris, Car Race models, rendering, controls and tests.
- Calculator and idle clock; connect idle timeout preference to UI/power.
- Last radio/news selection restore and new game score integration.
- Radio memory fallback policy, TLS error detail propagation, end-to-end
  stop/consumer teardown audit and user-facing return-to-list behavior.
- Clean candidate gate after all features, release flasher/package, deployment.
- Physical Cardputer validation (not possible from this workspace alone).

No public upload, signing, release activation or device flashing has occurred.
