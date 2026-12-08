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

## Second implementation checkpoint

Now implemented (supersedes corresponding pending items above):
- Original heap-free Platform, Tetris and Car Race models, four-game selector,
  pause/restart controls, themed rendering and per-game persisted high scores.
- Bounded calculator supporting parentheses, precedence, unary signs and
  decimals; invalid expressions/non-finite results/division by zero rejected.
- Home-only idle clock, first-key wake consumption, adjustable 30–600s timeout
  wired to power management and versioned preferences.
- Last station selection persisted and restored without autoplay.
- Ring allocation tries PSRAM then internal memory at 16/12/8 KiB.
- TLS error/verification details logged before client cleanup.
- Dropped audio commands acknowledge pending streams; teardown only frees a
  stream after consumer acknowledgement, retaining/reaping safely on timeout.
- Stream ownership flags and audio abort use C11 atomics.
- Radio terminal messages return the UI to the list rather than rebooting.

Host validation: 91,571 assertions across 11 pure-C modules plus NVS stub tests.
Combined development firmware build succeeded before final atomic-flag changes
(app 0x1454b0 bytes, 36% app partition free). Clean gate still required.

Scope caveat: approved base only has one TRT RSS source; the reserved news-feed
preference does not imply a multi-feed catalog/selector. Physical behavior and
radio heap stress still need actual Cardputer hardware validation.
