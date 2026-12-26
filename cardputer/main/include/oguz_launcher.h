#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * rc50 · M.LAUNCH ve SD APPS arkasındaki başlatıcı.
 *
 * - M.LAUNCH: /sdcard/oguz/magaza.json içindeki uygulama kataloğunu okur.
 * - SD APPS : /sdcard/apps altındaki .bin dosyalarını listeler.
 * - Başlatma   : .bin imajını boştaki OTA yuvasına yazar, esp_ota_end ile
 *                doğrular, önyükleme bölümünü seçer ve yeniden başlatır.
 *                (Cardputer ADV'de PSRAM yok; .bin RAM'e tamponlanmaz, 4 KiB
 *                parçalarla doğrudan flash'a akıtılır.)
 *
 * Ayrıştırma ve yol çözümleme saf C'dir; host testlerinde donanım gerekmez.
 */
#define OGUZ_LAUNCHER_MAX_ENTRIES 16
#define OGUZ_LAUNCHER_NAME_BYTES  28
#define OGUZ_LAUNCHER_FILE_BYTES  64
#define OGUZ_LAUNCHER_DESC_BYTES  72
#define OGUZ_LAUNCHER_MANIFEST_PATH "/sdcard/oguz/magaza.json"
#define OGUZ_LAUNCHER_APPS_DIR      "/sdcard/apps"
#define OGUZ_LAUNCHER_MIN_IMAGE_BYTES (64u * 1024u)

typedef struct {
    char name[OGUZ_LAUNCHER_NAME_BYTES];
    char file[OGUZ_LAUNCHER_FILE_BYTES]; /* manifestteki ham değer */
    char desc[OGUZ_LAUNCHER_DESC_BYTES];
    char path[96];                        /* çözümlenmiş /sdcard yolu */
} oguz_launcher_entry_t;

/* JSON katalogdan ad + dosya içeren nesneleri çıkarır. Anahtarlar:
 * name/ad, file/dosya (veya url), desc/aciklama. Bozuk/eksik kayıt atlanır. */
size_t oguz_launcher_parse_manifest(const char *json, size_t len,
                                    oguz_launcher_entry_t *out, size_t max);

/* "oyun.bin" -> "/sdcard/apps/oyun.bin"; "/sdcard/..." yolu ".." içermeden
 * korunur. Yol /sdcard dışına çıkıyorsa veya boşsa false. */
bool oguz_launcher_resolve_path(const char *file, char *out, size_t cap);

/* OTA imaj boyutu makul aralıkta mı? (çok küçük dosya firmware değildir) */
bool oguz_launcher_image_size_ok(size_t bytes);

#if defined(ESP_PLATFORM)
#include "esp_err.h"

size_t oguz_launcher_scan_manifest(void);
size_t oguz_launcher_scan_apps(void);
size_t oguz_launcher_count(void);
const oguz_launcher_entry_t *oguz_launcher_entry(size_t index);
void oguz_launcher_clear(void);

/* .bin imajını boştaki OTA yuvasına yazıp doğrular; başarılıysa yeniden
 * başlatma bekler. msg insan okur durum/beklenti metnidir. */
esp_err_t oguz_launcher_launch(const char *path, char *msg, size_t cap);
bool oguz_launcher_reboot_pending(void);
void oguz_launcher_reboot_now(void);
#endif
