# rc24: approved UI preserved, menu icons, key sounds, STA/DHCP diagnostics

User reports rc23 joins time out, not proven bad password. No physical device is available, so do not label the RF problem confirmed fixed.

- Existing approved game scene renderer unchanged byte-for-byte. Home tiles now include six original 12px bitmap icons, without emoji/font dependencies.
- Keyboard click default is ON at every boot; can disable in Settings for the current session. Volume/mute and streaming/recording guards retained.
- Bluetooth was already disabled in rc23; confirmed CONFIG_BT_ENABLED is unset in effective sdkconfig, no BLE/BT init path, no HID/remote feature in compiled main sources or menu. Remains disabled; no claim of removing an active stack.
- Wi-Fi country TR allows channels 12/13; 20MHz bandwidth and no modem power save after each start. First selected BSSID/channel, then unpinned all-channel retry; two internal join retries. Driver return codes logged without passwords.
- New associated/DHCP state. Up to 20s to associate and another 30s for DHCP per attempt, with DHCP start if client is stopped. Previous rc23 deadline combined association and DHCP into 15s.
- UI reports modem association separately from IP. DHCP timeout reason 65534 versus association timeout 65535; actual driver disconnection reasons preserved. Resets cannot count as failed joins. STA stop event FIFO barrier retained.
- TLS certificate checks, automatic SNTP, AAC-LC/HLS TS and four RSS categories retained. Default Paradise/SomaFM AAC HTTP200+ADTS; all four fresh TRT RSS HTTP200 and parsed by firmware parser on host.

Tests: 92474 host assertions + NVS; production flow/scene under ASan/UBSan including associated->DHCP->IP and DHCP disconnect; native LVGL exact home/radio/news/article builders and loading/error/scroll tests; LCD HAL commands; 88 AAC frames/180224 samples, TS193 chunk sizes, 71.10dB vs FFmpeg. ESP-IDF5.4.2 incremental build from rc23 clean baseline; merged 0x0 image. Physical RF/audio not tested. Publisher/internet availability can change. No HE-AAC/SBR, encrypted/fMP4 HLS.
