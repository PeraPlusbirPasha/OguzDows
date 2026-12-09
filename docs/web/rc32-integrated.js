
(() => {
  "use strict";
  const FW_NAME = "oguzdows-cep-cardputer-adv-rc32-bridge_0x0.bin";
  const FW_SHA = "4a990adaf21429e7ecbb68151e56bdf58e1093178a9085a89ca2b929ddcd891d";
  const MAX_BYTES = 8 * 1024 * 1024;
  const $ = (id) => document.getElementById(id);
  const statusEl = $("status"), logEl = $("log"), prog = $("prog"), pct = $("pct");
  let fwBytes = null;
  let esptoolModulePromise = null;
  let busy = false;
  let integrityReady = false;
  const consent = $("consent");
  function refreshControls() {
    $("flashBtn").disabled = busy || !integrityReady || !consent.checked || !navigator.serial?.requestPort || !window.isSecureContext;
    $("logBtn").disabled = busy || !navigator.serial?.requestPort || !window.isSecureContext;
    consent.disabled = busy;
  }
  consent.addEventListener("change", refreshControls);

  function setStatus(msg, tone = "") { statusEl.textContent = msg; statusEl.dataset.tone = tone; }
  function setProgress(v) {
    const p = Math.max(0, Math.min(100, Math.round(v)));
    prog.hidden = false; prog.value = p; pct.textContent = "%" + p;
  }
  function writeLog(line) {
    const s = String(line).replace(/\r/g, "");
    if (!s.trim()) return;
    logEl.textContent += (logEl.textContent ? "\n" : "") + s;
    if (logEl.textContent.length > 200000) logEl.textContent = logEl.textContent.slice(-150000);
    logEl.scrollTop = logEl.scrollHeight;
  }
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const toHex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("");

  function decodeFirmware() {
    const b64 = $("fw-b64").textContent.trim();
    const raw = atob(b64);
    const out = new Uint8Array(raw.length);
    for (let i = 0; i < raw.length; i++) out[i] = raw.charCodeAt(i);
    return out;
  }

  function loadEsptool() {
    if (!esptoolModulePromise) {
      const src = $("esptool-src").textContent;
      const url = URL.createObjectURL(new Blob([src], { type: "text/javascript" }));
      esptoolModulePromise = import(url);
    }
    return esptoolModulePromise;
  }

  async function sha256Hex(bytes) {
    if (!globalThis.crypto?.subtle) throw new Error("SHA-256 için güvenli Chrome/Edge sekmesi gerekir; doğrulamasız yükleme yapılmaz.");
    return toHex(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)));
  }

  // ESP32-S3 native USB-JTAG: DTR=0, RTS=1 pulls CHIP_PU (EN) low; DTR=0, RTS=0
  // releases EN with GPIO0 high -> normal boot from flash (not download mode).
  async function pulseNormalBootReset(port) {
    await port.setSignals({ dataTerminalReady: false, requestToSend: true });
    await sleep(150);
    await port.setSignals({ dataTerminalReady: false, requestToSend: false });
  }

  async function captureBootLog(port, seconds, note) {
    if (note) writeLog(note);
    await port.open({ baudRate: 115200 });
    await pulseNormalBootReset(port);
    const decoder = new TextDecoder();
    const deadline = Date.now() + seconds * 1000;
    while (Date.now() < deadline && port.readable) {
      let reader;
      try {
        reader = port.readable.getReader();
        while (Date.now() < deadline) {
          const timeout = sleep(Math.max(50, deadline - Date.now())).then(() => ({ timeout: true }));
          const res = await Promise.race([reader.read(), timeout]);
          if (res.timeout) { try { await reader.cancel(); } catch {} break; }
          if (res.done) break;
          if (res.value) writeLog(decoder.decode(res.value, { stream: true }).replace(/\x1b\[[0-9;]*m/g, ""));
        }
      } catch (e) {
        writeLog("(Log okuma bitti: " + (e?.message || e) + ")");
      } finally {
        try { reader?.releaseLock(); } catch {}
        break;
      }
    }
    try { await port.setSignals({ dataTerminalReady: false, requestToSend: false }); } catch {}
    try { await port.close(); } catch {}
  }

  async function runFlash() {
    if (busy) return;
    if (!integrityReady || !consent.checked) { setStatus("Önce bütünlük kontrolü tamamlanmalı ve silme onayı verilmeli.","error"); return; }
    if (!navigator.serial?.requestPort) {
      setStatus("Bu tarayıcı Web Serial desteklemiyor. Masaüstü Chrome veya Edge kullan (Firefox/Safari olmaz).", "error");
      return;
    }
    let port = null;
    busy = true; refreshControls();
    try {
      port = await navigator.serial.requestPort();
    } catch (e) {
      if (e?.name !== "NotFoundError") setStatus("Port seçilemedi: " + (e?.message || e), "error");
      busy = false; refreshControls();
      return;
    }
    busy = true;
    $("flashBtn").disabled = true; $("logBtn").disabled = true;
    setProgress(0);
    let transport = null;
    let flashed = false;
    try {
      if (!fwBytes) fwBytes = decodeFirmware();
      if (await sha256Hex(fwBytes) !== FW_SHA) throw new Error("Yükleme öncesi SHA-256 bütünlük kontrolü başarısız.");
      setStatus("ESP32-S3 USB üzerinden otomatik indirme moduna alınıyor…");
      writeLog("--- Yükleme başladı: " + FW_NAME + " (" + fwBytes.length + " bayt) ---");
      const { ESPLoader, Transport } = await loadEsptool();
      transport = new Transport(port, false);
      const terminal = { clean() {}, write(d) { writeLog(d); }, writeLine(d) { writeLog(d); } };
      const loader = new ESPLoader({ transport, baudrate: 460800, terminal, debugLogging: false });
      await loader.main("default_reset");
      const chip = String(loader.chip?.CHIP_NAME || "").toUpperCase();
      if (chip !== "ESP32-S3") throw new Error("Seçilen aygıt ESP32-S3 değil: " + chip);
      const flashSize = await loader.detectFlashSize();
      if (flashSize !== "8MB") throw new Error("8 MB flash bekleniyordu, algılanan: " + flashSize);
      writeLog("Doğrulandı: ESP32-S3 · 8 MB flash · 0x0 birleşik imaj; factory @ 0x10000; OTA bölümleri korunmuş kaynak düzeni.");
      setProgress(5);
      setStatus("Eski yazılım ve NVS/otadata kalıntıları siliniyor…");
      await loader.writeFlash({
        fileArray: [{ data: fwBytes, address: 0 }],
        // Header already carries verified DIO / 80m / 8MB; keep exact bytes so
        // read-back SHA-256 matches FW_SHA bit-for-bit.
        flashMode: "keep", flashFreq: "keep", flashSize: "keep",
        eraseAll: true, compress: true,
        reportProgress: (_i, written, total) => {
          const r = total ? written / total : 0;
          setProgress(5 + r * 75);
          setStatus("Yazılım yazılıyor — kabloyu çıkarma… (%" + Math.round(r * 100) + ")");
        },
      });
      setStatus("Cihazdan geri okunup SHA-256 doğrulanıyor…");
      const readBack = await loader.readFlash(0, fwBytes.length, (_p, read, total) => {
        setProgress(80 + (total ? Math.min(read, total) / total : 0) * 20);
      });
      if (!(readBack instanceof Uint8Array) || readBack.length !== fwBytes.length) {
        throw new Error("Geri okunan bayt sayısı eşleşmedi.");
      }
      const digest = await sha256Hex(readBack);
      if (digest && digest !== FW_SHA) throw new Error("Geri okuma SHA-256 eşleşmedi: " + digest);
      if (!digest) {
        for (let i = 0; i < fwBytes.length; i++) {
          if (readBack[i] !== fwBytes[i]) throw new Error("Geri okuma bayt farkı: 0x" + i.toString(16));
        }
      }
      flashed = true;
      writeLog("BAŞARILI: " + fwBytes.length + " bayt yazıldı; geri okuma " + (digest ? "SHA-256 eşleşti." : "bayt-bayt eşleşti."));
      // Do NOT call loader.after(...) here: esptool-js routes stub reset to
      // softReset(), which throws on ESP32-S3. Instead HOLD EN low (DTR=0, RTS=1)
      // across disconnect/reopen so the chip cannot boot mid-handoff and then get
      // reset a second time by captureBootLog — exactly ONE normal boot follows.
      await port.setSignals({ dataTerminalReady: false, requestToSend: true });
      await transport.disconnect();
      transport = null;
      setProgress(100);
      setStatus("Tamamlandı! Cardputer yeni yazılımla TEK kez yeniden başlatılıyor; açılış logu aşağıda…", "success");
      await captureBootLog(port, 6, "--- Cihaz yeniden başlatılıyor (tek normal açılış) ---");
      setStatus("Yazma ve SHA-256 geri okuma doğrulandı; normal açılış reseti uygulandı. Cihazın uygulama davranışını ekrandan ve logdan kontrol et.", "success");
    } catch (e) {
      const msg = e?.message || String(e);
      writeLog("HATA: " + msg);
      if (!flashed) {
        setStatus("Yükleme tamamlanamadı: " + msg + "\nOtomatik reset tutmadıysa yalnız bu durumda: anahtar OFF → G0 basılıyken USB tak → G0 bırak → tekrar dene.", "error");
      } else {
        setStatus("Yazılım yazıldı ve doğrulandı; açılış logu alınamadı (" + msg + "). Yan güç anahtarını ON yap.", "success");
      }
    } finally {
      if (transport) { try { await transport.disconnect(); } catch {} }
      if (port) { try { if (port.readable || port.writable) await port.close(); } catch {} }
      busy = false;
      refreshControls();
    }
  }

  async function runLogOnly() {
    if (busy || !navigator.serial?.requestPort) return;
    let port;
    try { port = await navigator.serial.requestPort(); }
    catch (e) { if (e?.name !== "NotFoundError") setStatus("Port seçilemedi: " + (e?.message || e), "error"); return; }
    busy = true;
    $("flashBtn").disabled = true; $("logBtn").disabled = true;
    try {
      setStatus("Cihaz bir kez resetleniyor; 6 saniye boyunca 115200 baud açılış logu okunuyor…");
      await captureBootLog(port, 6, "--- Açılış logu okunuyor ---");
      setStatus("Log okuma bitti. Ekran boşsa 'Logu Kopyala' ile bu metni gönder.");
    } catch (e) {
      setStatus("Log okunamadı: " + (e?.message || e), "error");
    } finally {
      try { if (port && (port.readable || port.writable)) await port.close(); } catch {}
      busy = false;
      refreshControls();
    }
  }

  $("flashBtn").addEventListener("click", runFlash);
  $("logBtn").addEventListener("click", runLogOnly);
  $("clearBtn").addEventListener("click", () => { logEl.textContent = ""; });
  $("copyBtn").addEventListener("click", async () => {
    try { await navigator.clipboard.writeText(logEl.textContent); setStatus("Log panoya kopyalandı.", "success"); }
    catch { const r = document.createRange(); r.selectNodeContents(logEl); const s = getSelection(); s.removeAllRanges(); s.addRange(r); setStatus("Log seçildi; Ctrl+C / Cmd+C ile kopyala."); }
  });

  try {
    fwBytes = decodeFirmware();
    if (!fwBytes.length || fwBytes.length > MAX_BYTES || fwBytes[0] !== 0xe9) throw new Error("Gömülü imaj başlığı geçersiz.");
    $("savebin").href = URL.createObjectURL(new Blob([fwBytes], { type: "application/octet-stream" }));
    const view = new DataView(fwBytes.buffer,fwBytes.byteOffset,fwBytes.byteLength);
    /* Boyut sabit değil: her yeni sürüm birkaç bayt büyür/küçülür. Yapı
       kontrolü aşağıdaki adreslerde yapılır, bayt sayısı yalnız sınırlanır. */
    if (fwBytes.length < 0x30000 || fwBytes.length > MAX_BYTES || view.getUint16(12,true) !== 9
        || fwBytes[0x10000] !== 0xe9)
      throw new Error("Gömülü ESP32-S3 imajı veya bölüm düzeni uyuşmuyor.");
    let factoryOK=false;
    for (let off=0x8000; off<0x8c00 && view.getUint16(off,true)===0x50aa; off+=32)
      if (fwBytes[off+2]===0 && fwBytes[off+3]===0 && view.getUint32(off+4,true)===0x10000) factoryOK=true;
    if (!factoryOK) throw new Error("Factory bölümü 0x10000 adresinde değil.");
    sha256Hex(fwBytes).then((d) => {
      if (d !== FW_SHA) throw new Error("Gömülü yazılım bütünlük hatası: " + d);
      integrityReady=true; refreshControls();
      setStatus("Gömülü rc32 imajının SHA-256 kontrolü geçti. Silme onayını verip Cardputer’a bağlanabilirsin.");
    }).catch((e) => { integrityReady=false; refreshControls(); setStatus(e.message,"error"); });
    $("savesource").addEventListener("click", () => {
      if ($("savesource").dataset.ready) return;
      const raw=atob($("source-b64").textContent.trim());
      const bytes=Uint8Array.from(raw,c=>c.charCodeAt(0));
      $("savesource").href=URL.createObjectURL(new Blob([bytes],{type:"application/zip"}));
      $("savesource").dataset.ready="1";
    });
    refreshControls();
    if (!navigator.serial?.requestPort) {
      setStatus("Bu dosya hazır, ancak Web Serial için masaüstü Chrome veya Edge gerekir. '.bin dosyasını M5Burner için indir' bağlantısı her tarayıcıda çalışır.");
    }
  } catch (e) {
    $("flashBtn").disabled = true;
    setStatus("Başlatma hatası: " + (e?.message || e), "error");
  }
})();
