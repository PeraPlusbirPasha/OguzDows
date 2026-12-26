#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * rc50 · M.LAUNCHER uyumlu SD mağaza kataloğu (saf C11, host testli).
 *
 * Cardputer ADV'de 5-6 MiB'lık bağımsız Doom/mağaza .bin oyunları ana
 * firmware'e gömülmez (2 MiB OTA slotu). Bunun yerine katalog
 * /sdcard/oguz/magaza.json dosyasından okunur; her kayıt doğrudan HTTPS
 * .bin indirme adresi taşıyorsa dosya /sdcard/apps/ altına iner ve
 * M5Launcher/OTA uyumlu SD boot sınırıyla kullanıcıya gösterilir.
 * Dosya yoksa yerleşik kürasyonlu liste (bilinen Cardputer Doom
 * projeleri) gösterilir; yerleşik kayıtlarda doğrudan .bin adresi
 * uydurulmaz — indirme için magaza.json'da URL tanımlanması gerekir.
 */
#define OGUZ_MLAUNCH_MAX 8
#define OGUZ_MLAUNCH_NAME_BYTES 40
#define OGUZ_MLAUNCH_URL_BYTES 192
#define OGUZ_MLAUNCH_NOTE_BYTES 48
#define OGUZ_MLAUNCH_JSON_PATH "/sdcard/oguz/magaza.json"
#define OGUZ_SD_APPS_DIR "/sdcard/apps"

typedef struct {
    char name[OGUZ_MLAUNCH_NAME_BYTES];
    char url[OGUZ_MLAUNCH_URL_BYTES];   /* doğrudan HTTPS adresi (veya proje sayfası) */
    char note[OGUZ_MLAUNCH_NOTE_BYTES];
} oguz_mlaunch_entry_t;

/* /sdcard/oguz/magaza.json (satır başına bir kayıt: name/url/note alanları)
 * okur. Yalnız HTTPS adresler kabul edilir; yinelenen URL/isim atlanır.
 * Bulunamazsa veya boşsa 0 döner (çağıran yerleşik listeyi kullanır). */
size_t oguz_mlaunch_load_json(const char *path, oguz_mlaunch_entry_t *out, size_t max_entries);

/* Yerleşik kürasyonlu liste: bilinen bağımsız Cardputer projeleri. */
size_t oguz_mlaunch_builtin(oguz_mlaunch_entry_t *out, size_t max_entries);

/* URL doğrudan indirilebilir .bin mi? (https:// ve ".bin" ile biten yol) */
bool oguz_mlaunch_is_bin_url(const char *url);

/* İndirme hedef yolu: /sdcard/apps/<dosya>.bin (geçici tampon çağırana ait). */
bool oguz_mlaunch_dest_path(const char *url, char *out, size_t cap);
