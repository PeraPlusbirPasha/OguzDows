# rc26: arrow keys, keyboard notes, visible calculator, persistent STA join

Approved LCD, games, zero-icon-object fix, Bluetooth/HID off and Fn/chords disabled retained.

## Keyboard/apps
- Printed arrow keys ; up, , left, . down, / right work directly in menus/games (WASD also retained). In text editors literal punctuation remains literal; Ctrl+printed-arrow moves cursor. Ctrl+IJKL remains an alternative. This avoids stealing punctuation from Wi-Fi passwords, notes and calculator divisions/decimals.
- Tools list now starts with Calculator, followed by Notes. Calculator: keyboard numbers/operators/parentheses, Enter or = evaluates, decimal comma accepted, Del deletes, Ctrl+Del clears, Ctrl+Q exits. Existing parser retained, UI made explicit.
- Notes: New note works without microSD as a RAM draft; keyboard types, Enter inserts newline, Ctrl+arrow moves, Ctrl+S saves only with SD. Exiting without SD retains draft in RAM; choosing first item resumes unsaved draft. Power loss/reboot erases RAM draft. Failed SD save on exit keeps editor open. Notes are not cloud synced.

## Bruce mechanism adaptation
Compared local upstream wifi_common.cpp: Bruce uses WiFi.mode(STA), 10ms pause, WiFi.begin(ssid,password,channel,bssid) against the already-running STA from scan, then bounded connection polling. rc24/25 added esp_wifi_stop/start after scan selection. rc26 removes that teardown entirely from join.

Pure-IDF C adapter (not full Arduino Bruce library merge): keep STA started, stop pending scan, intentional disconnect only, drain older events with IDF event-loop fence, 10ms pause, set selected SSID/password/channel/BSSID, esp_wifi_connect, association then DHCP. Retry once unpinned. Disconnect ACK/event fence replace STOP/START barriers. Country TR/HT20/PS-none, verified TLS and automatic time remain. No credentials logged or sent externally by tests.

## Tests/limits
- 92557 host assertions+NVS; matrix-arrow/menu versus literal-text regression, Ctrl-arrow, Fn-disabled checks, note UTF8/newline model, calculator parser/tool routes.
- Exact production wait_for_wifi compiled against mocked IDF: selected channel/BSSID/password, preconnected disconnect, event fence, success, authentication/association/DHCP timeouts, fallback; no driver stop/start symbols in function. This tests sequencing, not RF hardware.
- Production LVGL home, calculator screen block, note builder/editor, radio/RSS builders in64KiB host allocator;100 menu rebuilds retain low allocation count. Input buffer fixtures are not physical keyboard tests.
- HAL test and AAC/HLS/TS/RSS tests. Server-side two AAC default streams and four RSS endpoints checked again.
- ESP-IDF5.4.2 firmware build and merge, installer integrity/mock flash/readback tests.

No physical Cardputer access: cannot certify actual Wi-Fi join, keypad layout, audio or end-to-end radio on device. No HE-AAC/SBR, encrypted/fMP4 HLS. Reset diagnostics retained. No repeatable on-device Wi-Fi root cause proven without serial log.
