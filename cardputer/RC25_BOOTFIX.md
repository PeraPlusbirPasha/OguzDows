# rc25: boot regression investigation and correction

User reports rc24 repeatedly resets at splash. No physical board or serial reset log available. Therefore physical root cause is not confirmed, and there is no claim of verified hardware recovery.

Concrete regression: rc24 draws each lit home-icon pixel using lv_obj_create and several style allocations. Six menu tiles and labels became 322 LVGL objects (310 added pixel objects). Firmware uses CLIB LVGL allocation from the shared internal heap; host test used a separate 512KiB allocator and did not model this pressure.

Correction: existing tile DRAW_MAIN_END callbacks draw bitmap pixels directly. No per-pixel LVGL objects, no extra icon canvas or framebuffer; six tiles and six labels remain. Design, game code, radio, RSS, Wi-Fi flow, Fn-disabled policy, BT-off and key sounds unchanged. Added reset reason/free heap logs on boot and heap/largest block before and after home creation. Did not disable watchdog, brownout, certificate checking or audio startup to hide an unknown reset reason.

Evidence from same x86 LVGL harness, not ESP32 physical measurements:
- rc24: 322 menu objects, LVGL used104264 / peak104792 bytes.
- rc25: 12 menu objects, LVGL used15384 / peak15928 bytes, stable through100 rebuild/render cycles.
- Exact production home/radio/news/article builders pass with bounded65536-byte host LVGL pool; article scroll and loading/error states pass. This pool is a regression guard, not a claim that the board has exactly64KiB free heap.
- Host92474 assertions+NVS, LCD HAL command tests pass. ESP-IDF5.4.2 build/merge succeeds. Installer mock write/readback/integrity/consent tests separately recorded.

If reset persists, use embedded installer Açılış Logunu Oku and inspect reset_reason and Guru Meditation/brownout lines; stack decode requires matching build/oguzdows_cep.elf. Avoid treating another unlogged reset as a Wi-Fi issue: RF still does not start at boot.
