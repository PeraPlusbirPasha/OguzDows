# rc27: pre-password reset and calculator crash, low RAM

## Concrete defects, reproduced with old production function
`rebuild_screen` reset row widget pointers to NULL when building a modal view. `refresh_list` unconditionally styled these row pointers. Calculator `case` used `break` then fell through to `refresh_list`; while Wi-Fi password was open the one-second settings tick also called `refresh_list` without checking the view. Neither crash required a network password or a failed RF authentication.

Two host reproductions using the rc26 production refresh_list in the expanded dispatcher harness exited SIGSEGV(-11): calculator refresh and Wi-Fi password refresh. This is stronger than the earlier isolated-builder screenshots, which did not exercise dispatch/periodic updates. Physical reset reason is still not captured, so no guarantee that these are the only faults on the user's board.

Fixes: Calculator returns after building; list refresh verifies all widget references before any styling; periodic refresh only operates on settings ROOT or Wi-Fi LIST, not password/diagnostic views. Production calculator dispatcher and key handler tested with actual typed arithmetic, not a prefilled result alone.

## Low memory, features retained
- LCD double buffers:20->8 lines,19200->7680 bytes (11520 bytes saved).
- File indices:24->12 each for audio/notes (6240 static bytes saved). Larger SD directories show only first12 entries per index.
- Network RSS/HLS workspace:16KiB permanent union ->8KiB allocated only during HTTP work, freed afterwards. HLS manifest capacity now8KiB; oversized manifests fail explicitly.
- Pending RSS copy: permanent parser -> checked heap allocation only while passing a completed feed to UI, freed after UI consumption. Main10-item news cache retained.
- UI queue16->8; request queue4->2. Existing task stacks retained rather than shrinking blindly.
- Wi-Fi: static RX10->4, dynamic RX32->8, dynamic TX32->8; AMPDU off; IRAM/RX-IRAM hot-path optimizations off. Reduced peak throughput is a tradeoff; no claim of measured hardware throughput.
- Scan event callback only sets ready bit. Network task retrieves one AP record at a time and releases scan storage. System event callback Xtensa compiler frame shrinks976->48 bytes; old nested publisher was another528 bytes. Frame sizes are not total measured task stack usage.
- BT/HID stays off. Fn/chords disabled, menus/games/keyboard notes, verified TLS, startup cue and AAC-LC/HLS retained.

## Tests
- Host92557 assertions+NVS; HAL; AAC/HLS/TS/RSS suite.
- Exact production STA sequence with mocked IDF events (not RF hardware).
- Exact production rebuild dispatcher, calculator key-handler block, password builder and refresh_list with32KiB host LVGL pool:100 home rebuilds,50 list/password/calculator transitions,1000 password refresh attempts; typed(2+3)*4/2=>10 and2+3=>5.
- ESP-IDF5.4.2 rebuilt following config change; actual ELF section and stack evidence recorded in delivery directory. Installer offline tool/hash/consent/mock-write/readback/wrong-chip tests separately recorded.

Hardware limitation: no physical Cardputer or serial log access; cannot certify RF association, keypad electrical correctness, audio quality or absence of other reset causes. Reset reason/free-heap logs retained. No HE-AAC/SBR/encrypted/fMP4 HLS. Full flash/NVS erase in installer.
