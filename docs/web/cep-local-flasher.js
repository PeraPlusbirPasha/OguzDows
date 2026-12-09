/* OğuzDows Cep Burner — local .bin flasher (M5Burner-style custom image mode).
 *
 * Security boundaries:
 * - Reads ONLY a file explicitly chosen by the user via <input type="file">.
 * - Never uploads or fetches firmware: zero network calls; page CSP keeps
 *   connect-src 'none' unless an audited official release is active.
 * - Opens a serial port ONLY inside the click handler via requestPort().
 * - Accepts only a merged 0x0 ESP image (0xE9 magic), <= 8 MiB.
 * - Verifies ESP32-S3 + 8MB flash before writing and reads back every byte
 *   after writing to compare SHA-256.
 */

const MAX_IMAGE_BYTES = 8 * 1024 * 1024;
const ESP_IMAGE_MAGIC = 0xe9;

const localRoot = document.querySelector("[data-local-flasher]");
if (localRoot) {
  const controls = {
    file: localRoot.querySelector("[data-local-file]"),
    meta: localRoot.querySelector("[data-local-meta]"),
    copy: localRoot.querySelector("[data-local-copy]"),
    port: localRoot.querySelector("[data-local-port]"),
    erase: localRoot.querySelector("[data-local-erase]"),
    confirm: localRoot.querySelector("[data-local-confirm]"),
    flash: localRoot.querySelector("[data-local-flash]"),
    status: localRoot.querySelector("[data-local-status]"),
    progress: localRoot.querySelector("[data-local-progress]"),
    percent: localRoot.querySelector("[data-local-percent]"),
    log: localRoot.querySelector("[data-local-log]"),
  };
  const state = { busy: false, bytes: null, sha256: "", name: "", port: null };

  const setStatus = (message, tone = "") => {
    controls.status.textContent = message;
    controls.status.dataset.tone = tone;
  };
  const writeLog = (message) => {
    const line = String(message).replace(/\r/g, "").trim();
    if (!line) return;
    controls.log.textContent += (controls.log.textContent ? "\n" : "") + line;
  };
  const setProgress = (value, label) => {
    const pct = Math.max(0, Math.min(100, Math.round(value)));
    controls.progress.hidden = false;
    controls.progress.value = pct;
    controls.progress.setAttribute("aria-label", label);
    controls.percent.textContent = "%" + pct;
  };
  const refreshButtons = () => {
    const ready = Boolean(state.bytes) && !state.busy;
    controls.port.disabled = !ready;
    controls.file.disabled = state.busy;
    controls.erase.disabled = state.busy;
    controls.confirm.disabled = state.busy || !state.port || !state.bytes;
    controls.copy.hidden = !state.sha256 || state.busy;
    controls.flash.disabled = state.busy || !state.bytes || !state.port || !controls.confirm.checked;
  };
  const fail = (error) => {
    const detail = error instanceof Error ? error.message : String(error);
    writeLog("HATA: " + detail);
    setStatus("İşlem güvenle durdu: " + detail, "error");
  };
  const toHex = (bytes) => Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
  const sha256 = async (bytes) => {
    if (!crypto?.subtle) throw new Error("Bu tarayıcı Web Crypto (SHA-256) desteklemiyor; HTTPS veya güncel Chrome/Edge kullan.");
    return toHex(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)));
  };

  controls.port.disabled = true;
  controls.confirm.disabled = true;
  controls.flash.disabled = true;
  controls.copy.hidden = true;

  if (!navigator.serial?.requestPort || !window.isSecureContext) {
    setStatus("Tarayıcıdan yazmak için masaüstü Chrome veya Edge'de HTTPS sayfası gerekir (Firefox/Safari Web Serial sunmaz). Dosya yine seçilip SHA-256 özeti görülebilir.", "error");
  }

  controls.file.addEventListener("change", async () => {
    const picked = controls.file.files?.[0];
    state.bytes = null; state.sha256 = ""; state.name = ""; state.port = null;
    controls.confirm.checked = false;
    controls.progress.hidden = true;
    controls.percent.textContent = "";
    refreshButtons();
    if (!picked) {
      controls.meta.textContent = "Henüz dosya seçilmedi.";
      return;
    }
    try {
      if (!picked.size || picked.size > MAX_IMAGE_BYTES) {
        throw new Error("Dosya boş veya 8 MiB Cardputer ADV flash sınırını aşıyor (" + picked.size + " bayt).");
      }
      const bytes = new Uint8Array(await picked.arrayBuffer());
      if (bytes.length < 1024 || bytes[0] !== ESP_IMAGE_MAGIC) {
        throw new Error("Bu dosya 0x0 birleşik ESP32 imajı değil (0xE9 başlığı yok). Tek başına uygulama bin'ini 0x0'a yazmayın; oguzdows-cep-cardputer-adv.bin gibi birleşik imaj seçin.");
      }
      state.bytes = bytes;
      state.name = picked.name;
      controls.meta.textContent = "SHA-256 hesaplanıyor…";
      const digest = await sha256(bytes);
      state.sha256 = digest;
      const sizeNibble = (bytes[3] >> 4) & 0x0f;
      controls.meta.textContent = picked.name + " · " + bytes.length.toLocaleString("tr-TR") + " bayt · 0x0 ofseti";
      controls.log.textContent = "";
      writeLog("Dosya: " + picked.name + " (" + bytes.length + " bayt)");
      writeLog("SHA-256: " + digest);
      if (sizeNibble !== 3 && sizeNibble !== 15) {
        writeLog("Uyarı: imaj başlığındaki flash boyutu kodu 8 MB (3) değil: " + sizeNibble + ". Yazmadan önce cihazın gerçek flash boyutu ayrıca ölçülecek.");
      }
      setStatus("Dosya hazır. Şimdi Cardputer ADV'yi USB ile bağla ve 'Cardputer portunu seç' düğmesine bas.", "success");
    } catch (error) {
      state.bytes = null; state.sha256 = "";
      controls.meta.textContent = "Dosya reddedildi.";
      fail(error);
    } finally {
      refreshButtons();
    }
  });

  controls.copy.addEventListener("click", async () => {
    if (!state.sha256) return;
    try {
      await navigator.clipboard.writeText(state.sha256);
      setStatus("SHA-256 özeti panoya kopyalandı: " + state.sha256.slice(0, 16) + "…", "success");
    } catch {
      setStatus("SHA-256: " + state.sha256);
    }
  });

  controls.port.addEventListener("click", async () => {
    if (state.busy || !state.bytes) return;
    if (!navigator.serial?.requestPort || !window.isSecureContext) {
      fail(new Error("Web Serial yalnız masaüstü Chrome/Edge ve HTTPS sayfasında kullanılabilir."));
      return;
    }
    try {
      state.port = await navigator.serial.requestPort();
      controls.confirm.checked = false;
      const info = state.port.getInfo?.() || {};
      writeLog("Port seçildi" + (info.usbVendorId ? " (VID 0x" + info.usbVendorId.toString(16) + ")" : "") + ". Henüz porta yazılmadı.");
      setStatus("Port seçildi. Risk onayını işaretle ve 'Cihaza Yaz' düğmesine bas. Port açılmazsa cihazı G0 ile indirme moduna al.", "success");
    } catch (error) {
      state.port = null;
      if (error?.name === "NotFoundError") setStatus("Port seçimi iptal edildi.");
      else fail(error);
    } finally {
      refreshButtons();
    }
  });

  controls.confirm.addEventListener("change", refreshButtons);

  controls.flash.addEventListener("click", async () => {
    if (state.busy || !state.bytes || !state.port || !controls.confirm.checked) return;
    state.busy = true;
    refreshButtons();
    setProgress(0, "Bağlanılıyor");
    const imageBytes = state.bytes;
    const expectedSha = state.sha256;
    let transport;
    try {
      setStatus("Cardputer ADV ile el sıkışılıyor (ESP32-S3 / 8 MB kontrolü)…");
      writeLog("Seri port açılıyor; ESP-ROM bootloader yanıtı bekleniyor…");
      const { ESPLoader, Transport } = await import("./esptool-js-0.7.1.js");
      transport = new Transport(state.port, false);
      const terminal = { clean() {}, write(data) { writeLog(data); }, writeLine(data) { writeLog(data); } };
      const loader = new ESPLoader({ transport, baudrate: 460800, terminal, debugLogging: false });
      await loader.main();
      const chipName = String(loader.chip?.CHIP_NAME || "").toUpperCase();
      if (chipName !== "ESP32-S3") {
        throw new Error("Seçilen aygıt ESP32-S3 değil (" + (chipName || "bilinmiyor") + "). Yazma durduruldu.");
      }
      const flashSize = await loader.detectFlashSize();
      if (flashSize !== "8MB") {
        throw new Error("Cardputer ADV 8 MB flash bekleniyor; algılanan: " + (flashSize || "bilinmiyor") + ".");
      }
      writeLog("Hedef doğrulandı: ESP32-S3 · 8MB flash.");
      const eraseFirst = controls.erase.checked;
      if (eraseFirst) writeLog("Seçenek etkin: yazmadan önce tüm flash silinecek (NVS ayarları sıfırlanır).");
      setStatus("Firmware yazılıyor — USB kablosunu çıkarma ve sayfayı kapatma…");
      await loader.writeFlash({
        fileArray: [{ data: imageBytes, address: 0 }],
        flashMode: "keep", flashFreq: "keep", flashSize: "keep",
        eraseAll: eraseFirst, compress: true,
        reportProgress: (_index, written, total) => {
          const ratio = total ? written / total : 0;
          setProgress(ratio * 80, "Firmware yazılıyor");
        },
      });
      setStatus("Yazma bitti. Cihazdan geri okunup SHA-256 doğrulanıyor…");
      const readBack = await loader.readFlash(0, imageBytes.length, (_packet, read, total) => {
        setProgress(80 + (total ? Math.min(read, total) / total : 0) * 20, "Geri okuma doğrulaması");
      });
      if (!(readBack instanceof Uint8Array) || readBack.length !== imageBytes.length || await sha256(readBack) !== expectedSha) {
        throw new Error("Geri-okuma SHA-256 özeti seçilen dosyayla eşleşmiyor. Kabloyu kontrol edip tekrar dene.");
      }
      await loader.after("hard_reset");
      setProgress(100, "Tamamlandı");
      writeLog("BAŞARILI: " + imageBytes.length + " bayt yazıldı ve geri-okuma SHA-256 eşleşti.");
      setStatus("Tamamlandı! Yazılım cihazdan geri okunup doğrulandı. Yan güç anahtarını ON yap; ekran açılmazsa Reset düğmesine bir kez bas.", "success");
    } catch (error) {
      fail(error);
      if (error?.name === "NetworkError") {
        writeLog("İpucu: Cihaz indirme modunda olmayabilir. Yan anahtarı OFF yap, G0 basılı tutarken USB-C kablosunu tak ve G0'ı bırak; ardından tekrar dene.");
      }
    } finally {
      if (transport) {
        try { await transport.disconnect(); } catch { /* device resets after flashing */ }
      }
      state.busy = false;
      state.port = null;
      controls.confirm.checked = false;
      refreshButtons();
    }
  });
}
