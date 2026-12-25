# Cardputer ADV Bağımsız Doom Portları

M5Stack Cardputer ADV (`ESP32-S3FN8`, **8 MiB flash**, **PSRAM yok**).

OğuzDows Cep ana firmware'i (`LVGL`, Wi-Fi, 36 radyo, AI, OğuzKöprü, 7 pixel-art oyun) zaten 8 MiB flash alanının büyük kısmını kullanır. Gerçek PSRAM'siz Doom portları tek başına **~5.8–6 MiB** flash gerektirdiği için ana firmware içine gömülmek yerine ayrı ikili olarak flash'lanmalıdır:

- [MAXXTANG/CardPuterAdvancedDoom](https://github.com/MAXXTANG/CardPuterAdvancedDoom)
- [therezor/pocket-apocalypse](https://github.com/therezor/pocket-apocalypse)
- [romalik/m5cardputer_doom](https://github.com/romalik/m5cardputer_doom)

OğuzDows Cep içinde ise sıfır-heap çalışan hafif `oguz_doom_t` raycaster oyunu yer alır.
