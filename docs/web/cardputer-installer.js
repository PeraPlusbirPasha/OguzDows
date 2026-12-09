/* OğuzDows Cep Web Serial installer.
 *
 * This module is deliberately inert unless the static site generator supplied a
 * complete, audited release configuration. It never discovers or opens a port
 * automatically, never sends telemetry, and never trusts an unsigned manifest.
 */

const MAX_MANIFEST_BYTES = 256 * 1024;
const MAX_FIRMWARE_BYTES = 8 * 1024 * 1024;
const FLASH_SIZE_BYTES = 8 * 1024 * 1024;
const SIGNATURE_BYTES = 64;
const RELEASE_REPOSITORY = "https://github.com/PeraPlusbirPasha/OguzDows";
const RELEASE_HOSTS = new Set([
  "github.com",
  "objects.githubusercontent.com",
  "release-assets.githubusercontent.com",
]);
const NAME_RE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$/;
const SHA256_RE = /^[0-9a-f]{64}$/;
const VERSION_RE = /^[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?$/;
const REVISION_RE = /^[0-9a-f]{40}$/;

const root = document.querySelector("[data-cardputer-installer]");
if (!root) {
  // This asset is emitted with the site but only loaded by the Cardputer page.
} else {
  const configNode = document.getElementById("cardputer-release-config");
  const controls = {
    verify: root.querySelector("[data-verify-release]"),
    select: root.querySelector("[data-select-port]"),
    confirm: root.querySelector("[data-flash-confirm]"),
    flash: root.querySelector("[data-flash]"),
    status: root.querySelector("[data-installer-status]"),
    progress: root.querySelector("[data-installer-progress]"),
    log: root.querySelector("[data-installer-log]"),
  };
  let config;
  try {
    config = JSON.parse(configNode?.textContent || "{}");
  } catch {
    config = { published: false };
  }
  const state = { busy: false, prepared: null, port: null };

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
    controls.progress.hidden = false;
    controls.progress.value = Math.max(0, Math.min(100, Math.round(value)));
    controls.progress.setAttribute("aria-label", label);
  };
  const setBusy = (busy) => {
    state.busy = busy;
    controls.verify.disabled = busy || !config.published;
    controls.select.disabled = busy || !state.prepared;
    controls.confirm.disabled = busy || !state.port || !state.prepared;
    controls.flash.disabled = busy || !state.port || !state.prepared || !controls.confirm.checked;
  };
  const fail = (error) => {
    const detail = error instanceof Error ? error.message : String(error);
    writeLog(detail);
    setStatus("İşlem güvenle durdu: " + detail, "error");
  };
  const strictObject = (value, keys, label) => {
    if (!value || typeof value !== "object" || Array.isArray(value)) {
      throw new Error(label + " nesne değil.");
    }
    const actual = Object.keys(value).sort();
    const expected = [...keys].sort();
    if (actual.length !== expected.length || actual.some((item, index) => item !== expected[index])) {
      throw new Error(label + " beklenmeyen alan içeriyor.");
    }
  };
  const integer = (value, label, minimum, maximum) => {
    if (!Number.isSafeInteger(value) || value < minimum || value > maximum) {
      throw new Error(label + " geçersiz.");
    }
    return value;
  };
  const equalBytes = (left, right) => left.length === right.length && left.every((byte, index) => byte === right[index]);
  const toHex = (bytes) => Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
  const sha256 = async (bytes) => toHex(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)));

  const allowedReleaseUrl = (value, label) => {
    let parsed;
    try {
      parsed = new URL(value);
    } catch {
      throw new Error(label + " güvenilir HTTPS URL değil.");
    }
    if (parsed.protocol !== "https:" || parsed.username || parsed.password || parsed.hash || !RELEASE_HOSTS.has(parsed.hostname)) {
      throw new Error(label + " izinli GitHub yayın alanında değil.");
    }
    return parsed;
  };
  const readBounded = async (url, maximum, label) => {
    const expected = allowedReleaseUrl(url, label);
    const response = await fetch(expected, { cache: "no-store", credentials: "omit", redirect: "follow" });
    if (!response.ok) throw new Error(label + " indirilemedi (HTTP " + response.status + ").");
    const finalUrl = allowedReleaseUrl(response.url, label + " yönlendirmesi");
    const advertised = response.headers.get("content-length");
    if (advertised && (!/^[0-9]+$/.test(advertised) || Number(advertised) > maximum)) {
      throw new Error(label + " izin verilen boyutu aşıyor.");
    }
    const bytes = new Uint8Array(await response.arrayBuffer());
    if (!bytes.length || bytes.length > maximum) throw new Error(label + " izin verilen boyutta değil.");
    writeLog(label + " alındı: " + bytes.length + " bayt (" + finalUrl.hostname + ")");
    return bytes;
  };

  const validateConfig = () => {
    strictObject(config, ["schema_version", "published", "product", "board", "chip", "flash_size_bytes", "tag", "version", "source_revision", "release_url", "publisher_key", "manifest", "signature", "artifacts", "recovery_url"], "Yayın yapılandırması");
    if (config.schema_version !== 1 || config.published !== true || config.product !== "oguzdows-cep" || config.board !== "m5stack-cardputer-adv" || config.chip !== "esp32s3" || config.flash_size_bytes !== FLASH_SIZE_BYTES || typeof config.tag !== "string" || !/^cardputer-v[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?$/.test(config.tag) || typeof config.version !== "string" || !VERSION_RE.test(config.version) || config.tag !== "cardputer-v" + config.version || typeof config.source_revision !== "string" || !REVISION_RE.test(config.source_revision) || config.release_url !== RELEASE_REPOSITORY + "/releases/tag/" + config.tag) {
      throw new Error("Yayın yapılandırması Cardputer ADV sözleşmesiyle eşleşmiyor.");
    }
    allowedReleaseUrl(config.release_url, "Yayın kaydı");
    const releaseAssetUrl = (name) => RELEASE_REPOSITORY + "/releases/download/" + config.tag + "/" + name;
    strictObject(config.publisher_key, ["kty", "crv", "x"], "Yayın anahtarı");
    if (config.publisher_key.kty !== "OKP" || config.publisher_key.crv !== "Ed25519" || typeof config.publisher_key.x !== "string" || !/^[A-Za-z0-9_-]{43}$/.test(config.publisher_key.x)) {
      throw new Error("Yayın anahtarı geçerli Ed25519 JWK değil.");
    }
    for (const [label, item, maximum, exact] of [
      ["Manifest", config.manifest, MAX_MANIFEST_BYTES, null],
      ["Manifest imzası", config.signature, SIGNATURE_BYTES, SIGNATURE_BYTES],
    ]) {
      strictObject(item, ["name", "url", "size", "sha256"], label);
      if (typeof item.name !== "string" || !NAME_RE.test(item.name) || item.url !== releaseAssetUrl(item.name) || typeof item.sha256 !== "string" || !SHA256_RE.test(item.sha256) || integer(item.size, label + " boyutu", 1, maximum) !== item.size || (exact !== null && item.size !== exact)) {
        throw new Error(label + " yapılandırması geçersiz.");
      }
      allowedReleaseUrl(item.url, label);
    }
    if (config.signature.name !== config.manifest.name + ".sig") throw new Error("Manifest imzasının adı geçersiz.");
    if (!Array.isArray(config.artifacts) || config.artifacts.length < 1 || config.artifacts.length > 8) throw new Error("Yayın firmware kesimleri geçersiz.");
    const names = new Set();
    const ordered = [];
    for (const item of config.artifacts) {
      strictObject(item, ["name", "url", "offset", "size", "sha256"], "Yayın firmware kesimi");
      if (typeof item.name !== "string" || !NAME_RE.test(item.name) || names.has(item.name) || item.name === config.manifest.name || item.name === config.signature.name || item.url !== releaseAssetUrl(item.name) || typeof item.sha256 !== "string" || !SHA256_RE.test(item.sha256)) throw new Error("Yayın firmware kesim adı veya özeti geçersiz.");
      integer(item.offset, "Firmware ofseti", 0, FLASH_SIZE_BYTES - 1);
      integer(item.size, "Firmware boyutu", 1, MAX_FIRMWARE_BYTES);
      if (item.offset + item.size > FLASH_SIZE_BYTES) throw new Error("Firmware kesimi Cardputer flash alanını aşıyor.");
      allowedReleaseUrl(item.url, "Firmware kesimi");
      names.add(item.name); ordered.push(item);
    }
    ordered.sort((left, right) => left.offset - right.offset);
    for (let index = 1; index < ordered.length; index += 1) {
      if (ordered[index - 1].offset + ordered[index - 1].size > ordered[index].offset) throw new Error("Firmware kesimleri flash alanında çakışıyor.");
    }
    const recovery = new URL(config.recovery_url);
    if (recovery.protocol !== "https:" || recovery.username || recovery.password || recovery.hash) throw new Error("Kurtarma belgesi HTTPS olmalı.");
  };

  const validateManifest = (raw, expected) => {
    let text;
    try {
      text = new TextDecoder("utf-8", { fatal: true }).decode(raw);
    } catch {
      throw new Error("İmzalı manifest geçerli UTF-8 değil.");
    }
    let manifest;
    try {
      manifest = JSON.parse(text);
    } catch {
      throw new Error("İmzalı manifest geçerli JSON değil.");
    }
    strictObject(manifest, ["schema_version", "product", "version", "published_at", "board", "chip", "flash_size_bytes", "source_revision", "artifacts", "recovery"], "İmzalı manifest");
    if (manifest.schema_version !== 1 || manifest.product !== "oguzdows-cep" || manifest.board !== "m5stack-cardputer-adv" || manifest.chip !== "esp32s3" || manifest.flash_size_bytes !== FLASH_SIZE_BYTES || manifest.version !== config.version || manifest.source_revision !== config.source_revision || typeof manifest.version !== "string" || !VERSION_RE.test(manifest.version) || typeof manifest.source_revision !== "string" || !REVISION_RE.test(manifest.source_revision)) {
      throw new Error("İmzalı manifest Cardputer yayın sözleşmesiyle eşleşmiyor.");
    }
    if (typeof manifest.published_at !== "string" || Number.isNaN(Date.parse(manifest.published_at)) || new Date(manifest.published_at).getUTCFullYear() < 2025) throw new Error("Manifest yayın zamanı geçersiz.");
    strictObject(manifest.recovery, ["documentation_url", "command_template"], "Manifest kurtarma bilgisi");
    if (manifest.recovery.documentation_url !== config.recovery_url || typeof manifest.recovery.command_template !== "string" || manifest.recovery.command_template.length < 1 || manifest.recovery.command_template.length > 1200) throw new Error("Manifest kurtarma bilgisi yayın kaydıyla eşleşmiyor.");
    if (!Array.isArray(manifest.artifacts) || manifest.artifacts.length !== expected.length) throw new Error("Manifest firmware kesim sayısı yayın kaydıyla eşleşmiyor.");
    const wanted = new Map(expected.map((item) => [item.name, item]));
    const accepted = [];
    for (const item of manifest.artifacts) {
      strictObject(item, ["name", "offset", "size", "sha256"], "Manifest firmware kesimi");
      const expectedItem = wanted.get(item.name);
      if (!expectedItem || item.offset !== expectedItem.offset || item.size !== expectedItem.size || item.sha256 !== expectedItem.sha256) throw new Error("Manifest firmware kesimi yayın kaydıyla eşleşmiyor.");
      wanted.delete(item.name); accepted.push(item);
    }
    if (wanted.size) throw new Error("Manifestte beklenen firmware kesimi yok.");
    return { manifest, artifacts: accepted.sort((left, right) => left.offset - right.offset) };
  };

  const verifyRelease = async () => {
    validateConfig();
    if (!crypto?.subtle) throw new Error("Bu tarayıcı gerekli Web Crypto API’sini sunmuyor.");
    if (!window.isSecureContext) throw new Error("Web Serial yalnız güvenli HTTPS bağlamında kullanılabilir.");
    setStatus("İmzalı manifest indiriliyor ve doğrulanıyor…");
    const rawManifest = await readBounded(config.manifest.url, MAX_MANIFEST_BYTES, "Manifest");
    if (rawManifest.length !== config.manifest.size || await sha256(rawManifest) !== config.manifest.sha256) throw new Error("Manifest boyutu veya SHA-256 özeti yayın kaydıyla eşleşmiyor.");
    const signature = await readBounded(config.signature.url, SIGNATURE_BYTES, "Manifest imzası");
    if (signature.length !== SIGNATURE_BYTES || signature.length !== config.signature.size || await sha256(signature) !== config.signature.sha256) throw new Error("Manifest imzası yayın kaydıyla eşleşmiyor.");
    let key;
    try {
      key = await crypto.subtle.importKey("jwk", config.publisher_key, { name: "Ed25519" }, false, ["verify"]);
    } catch {
      throw new Error("Bu tarayıcı Ed25519 yayın imzasını doğrulamayı desteklemiyor.");
    }
    if (!await crypto.subtle.verify({ name: "Ed25519" }, key, signature, rawManifest)) throw new Error("Manifest imzası OğuzDows yayın anahtarıyla doğrulanamadı.");
    const checked = validateManifest(rawManifest, config.artifacts);
    const firmware = [];
    for (const artifact of checked.artifacts) {
      setStatus(artifact.name + " indiriliyor ve SHA-256 doğrulanıyor…");
      const releaseItem = config.artifacts.find((item) => item.name === artifact.name);
      const bytes = await readBounded(releaseItem.url, MAX_FIRMWARE_BYTES, artifact.name);
      if (bytes.length !== artifact.size || await sha256(bytes) !== artifact.sha256) throw new Error(artifact.name + " manifestteki boyut veya SHA-256 ile eşleşmiyor.");
      firmware.push({ ...artifact, data: bytes });
    }
    return { manifest: checked.manifest, firmware };
  };

  const terminal = {
    clean() {},
    write(data) { writeLog(data); },
    writeLine(data) { writeLog(data); },
  };
  const totalBytes = (artifacts) => artifacts.reduce((sum, artifact) => sum + artifact.data.length, 0);

  controls.verify.addEventListener("click", async () => {
    if (state.busy) return;
    setBusy(true); controls.log.textContent = ""; controls.progress.hidden = true;
    try {
      state.prepared = await verifyRelease();
      state.port = null; controls.confirm.checked = false;
      writeLog("İmzalı manifest ve " + state.prepared.firmware.length + " firmware kesimi doğrulandı.");
      setStatus("Yayın doğrulandı. Şimdi Cardputer ADV’nin seri portunu sen seçebilirsin.", "success");
    } catch (error) {
      state.prepared = null; state.port = null; controls.confirm.checked = false; fail(error);
    } finally {
      setBusy(false);
    }
  });

  controls.select.addEventListener("click", async () => {
    if (state.busy || !state.prepared) return;
    if (!navigator.serial?.requestPort) {
      fail(new Error("Bu tarayıcı Web Serial API sunmuyor. Chrome veya Edge masaüstü kullan."));
      return;
    }
    try {
      // No filter: ADV can enumerate through different USB-serial bridges. The
      // target is checked as ESP32-S3 before any write occurs.
      state.port = await navigator.serial.requestPort();
      const details = state.port.getInfo?.() || {};
      const label = details.usbVendorId ? "USB VID 0x" + details.usbVendorId.toString(16) + (details.usbProductId ? " / PID 0x" + details.usbProductId.toString(16) : "") : "tarayıcı tarafından seçilen seri cihaz";
      writeLog("Seri port seçildi: " + label + ".");
      setStatus("Port seçildi. Aşağıdaki açık onayı işaretlemeden yazma başlatılamaz.", "success");
    } catch (error) {
      state.port = null;
      if (error?.name === "NotFoundError") setStatus("Seri port seçimi iptal edildi.");
      else fail(error);
    } finally {
      setBusy(false);
    }
  });
  controls.confirm.addEventListener("change", () => setBusy(false));

  controls.flash.addEventListener("click", async () => {
    if (state.busy || !state.prepared || !state.port || !controls.confirm.checked) return;
    setBusy(true); controls.progress.hidden = false; controls.progress.value = 0;
    let transport;
    try {
      setStatus("ESP32-S3 ve 8 MiB flash doğrulanıyor…");
      const { ESPLoader, Transport } = await import("./esptool-js-0.7.1.js");
      transport = new Transport(state.port, false);
      const loader = new ESPLoader({ transport, baudrate: 460800, terminal, debugLogging: false });
      await loader.main();
      const chipName = loader.chip?.CHIP_NAME || "";
      if (String(chipName).toUpperCase() !== "ESP32-S3") throw new Error("Seçilen seri port Cardputer ADV için gereken ESP32-S3 değil: " + (chipName || "bilinmiyor") + ".");
      const flashSize = await loader.detectFlashSize();
      if (flashSize !== "8MB") throw new Error("Seçilen ESP32-S3 8 MiB flash olarak doğrulanmadı: " + (flashSize || "bilinmiyor") + ".");
      const allBytes = totalBytes(state.prepared.firmware);
      let completed = 0;
      setStatus("Doğrulanmış firmware yazılıyor; kabloyu çıkarmayın…");
      await loader.writeFlash({
        fileArray: state.prepared.firmware.map((artifact) => ({ data: artifact.data, address: artifact.offset })),
        flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: true,
        reportProgress: (index, written, total) => {
          const prior = state.prepared.firmware.slice(0, index).reduce((sum, artifact) => sum + artifact.data.length, 0);
          const current = Math.min(state.prepared.firmware[index].data.length, total ? written / total * state.prepared.firmware[index].data.length : 0);
          setProgress((prior + current) / allBytes * 80, "Firmware yazılıyor");
        },
      });
      for (let index = 0; index < state.prepared.firmware.length; index += 1) {
        const artifact = state.prepared.firmware[index];
        setStatus(artifact.name + " cihazdan geri okunuyor ve doğrulanıyor…");
        const readBack = await loader.readFlash(artifact.offset, artifact.size, (packet, read, total) => {
          const prior = state.prepared.firmware.slice(0, index).reduce((sum, item) => sum + item.data.length, 0);
          setProgress(80 + (prior + Math.min(read, total)) / allBytes * 20, "Flash geri okunuyor");
        });
        if (!(readBack instanceof Uint8Array) || readBack.length !== artifact.size || await sha256(readBack) !== artifact.sha256) throw new Error(artifact.name + " flash geri-okuma SHA-256 doğrulamasını geçmedi.");
      }
      await loader.after("hard_reset");
      setProgress(100, "Doğrulandı");
      setStatus("Firmware yazıldı ve cihazdan geri okunarak SHA-256 ile doğrulandı. Cardputer yeniden başlatılıyor.", "success");
      writeLog("Yazma ve geri-okuma doğrulaması tamamlandı.");
    } catch (error) {
      fail(error);
    } finally {
      if (transport) {
        try { await transport.disconnect(); } catch { /* The device may reset/disconnect after a successful flash. */ }
      }
      setBusy(false);
    }
  });

  if (!config.published) {
    controls.verify.disabled = true;
    setStatus("İmzalı Cardputer ADV firmware’i henüz yayınlanmadı; tarayıcı seri-port erişimi kapalı.");
  } else if (!navigator.serial?.requestPort) {
    controls.verify.disabled = true;
    setStatus("Bu tarayıcı Web Serial sunmuyor. Chrome veya Edge masaüstü gerekir.", "error");
  } else if (!window.isSecureContext) {
    controls.verify.disabled = true;
    setStatus("Web Serial yalnız güvenli HTTPS sayfasında kullanılabilir.", "error");
  } else {
    setBusy(false);
  }
}
