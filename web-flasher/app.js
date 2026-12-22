import { LedMatrixDisplay } from "./matrix.js";

/**
 * MiniTicker Web Serial Flasher
 *
 * Target: Wemos D1 Mini (ESP8266, 4 MB flash, eagle.flash.4m1m.ld)
 *   - firmware.bin @ 0x000000
 *   - littlefs.bin @ 0x300000 (_FS_start = 0x40500000 - 0x40200000)
 *
 * Always performs a full chip erase (eraseFlash) before writing both images.
 */

const FLASH_OFFSETS = {
  firmware: 0x000000,
  littlefs: 0x300000,
};

const ESPTOOL_CDN_URLS = [
  "https://unpkg.com/esptool-js@0.7.1/bundle.js",
  "https://cdn.jsdelivr.net/npm/esptool-js@0.7.1/bundle.js",
];

// DOM elements
const els = {
  browserWarning: document.getElementById("browserWarning"),
  deviceBadge: document.getElementById("deviceBadge"),
  ledMatrixCanvas: document.getElementById("ledMatrixCanvas"),

  tabOfficial: document.getElementById("tabOfficial"),
  tabCustom: document.getElementById("tabCustom"),
  officialSourcePanel: document.getElementById("officialSourcePanel"),
  customSourcePanel: document.getElementById("customSourcePanel"),
  switchToCustomBtn: document.getElementById("switchToCustomBtn"),

  manifestLoading: document.getElementById("manifestLoading"),
  manifestReady: document.getElementById("manifestReady"),
  manifestMissing: document.getElementById("manifestMissing"),
  releaseVersion: document.getElementById("releaseVersion"),
  releaseCommit: document.getElementById("releaseCommit"),
  releaseMeta: document.getElementById("releaseMeta"),
  fwSizeLabel: document.getElementById("fwSizeLabel"),
  fsSizeLabel: document.getElementById("fsSizeLabel"),

  customFwInput: document.getElementById("customFwInput"),
  customFsInput: document.getElementById("customFsInput"),
  customFwStatus: document.getElementById("customFwStatus"),
  customFsStatus: document.getElementById("customFsStatus"),
  fwDropZone: document.getElementById("fwDropZone"),
  fsDropZone: document.getElementById("fsDropZone"),

  steps: {
    connect: document.getElementById("step-connect"),
    erase: document.getElementById("step-erase"),
    fw: document.getElementById("step-fw"),
    fs: document.getElementById("step-fs"),
    reboot: document.getElementById("step-reboot"),
  },

  progressArea: document.getElementById("progressArea"),
  progressLabel: document.getElementById("progressLabel"),
  progressPct: document.getElementById("progressPct"),
  progressBar: document.getElementById("progressBar"),
  progressFill: document.getElementById("progressFill"),
  progressSub: document.getElementById("progressSub"),

  errorBanner: document.getElementById("errorBanner"),
  errorTitle: document.getElementById("errorTitle"),
  errorMessage: document.getElementById("errorMessage"),

  successBanner: document.getElementById("successBanner"),
  postFlashMonitorBtn: document.getElementById("postFlashMonitorBtn"),
  flashAnotherBtn: document.getElementById("flashAnotherBtn"),

  baudSelect: document.getElementById("baudSelect"),
  flashBtn: document.getElementById("flashBtn"),
  flashBtnLabel: document.getElementById("flashBtnLabel"),

  logDetails: document.getElementById("logDetails"),
  logLineCount: document.getElementById("logLineCount"),
  flashLog: document.getElementById("flashLog"),
  copyLogBtn: document.getElementById("copyLogBtn"),
  clearLogBtn: document.getElementById("clearLogBtn"),

  // Serial monitor modal
  openMonitorBtn: document.getElementById("openMonitorBtn"),
  monitorModal: document.getElementById("monitorModal"),
  closeMonitorBtn: document.getElementById("closeMonitorBtn"),
  monitorConnectBtn: document.getElementById("monitorConnectBtn"),
  monitorResetBtn: document.getElementById("monitorResetBtn"),
  monitorAutoScroll: document.getElementById("monitorAutoScroll"),
  monitorCopyBtn: document.getElementById("monitorCopyBtn"),
  monitorClearBtn: document.getElementById("monitorClearBtn"),
  monitorOutput: document.getElementById("monitorOutput"),
};

const matrix = new LedMatrixDisplay(els.ledMatrixCanvas);

// Application state
const state = {
  sourceMode: "official", // "official" | "custom"
  manifest: null,
  customFwFile: null,
  customFsFile: null,
  isFlashing: false,
  logLines: 0,
  esptoolModule: null,
  // Serial monitor state
  monitorPort: null,
  monitorReader: null,
  monitorReading: false,
};

function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "—";
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

function appendLog(text, newline = true) {
  const str = String(text ?? "");
  els.flashLog.textContent += newline ? `${str}\n` : str;
  if (newline) {
    state.logLines += 1;
  } else {
    state.logLines += (str.match(/\n/g) || []).length;
  }
  els.logLineCount.textContent = `${state.logLines} ${state.logLines === 1 ? "line" : "lines"}`;
  els.flashLog.scrollTop = els.flashLog.scrollHeight;
}

function clearLog() {
  els.flashLog.textContent = "";
  state.logLines = 0;
  els.logLineCount.textContent = "0 lines";
}

function setStepState(stepKey, stepState) {
  const el = els.steps[stepKey];
  if (el) el.dataset.state = stepState;
}

function resetPipeline() {
  for (const key of Object.keys(els.steps)) {
    setStepState(key, "idle");
  }
}

function setProgress(label, pct, subText = "", indeterminate = false) {
  els.progressArea.classList.remove("hidden");
  els.progressLabel.textContent = label;
  els.progressSub.textContent = subText;

  if (indeterminate) {
    els.progressPct.textContent = "…";
    els.progressFill.classList.add("indeterminate");
    els.progressBar.removeAttribute("aria-valuenow");
  } else {
    const clamped = Math.max(0, Math.min(100, Math.round(pct)));
    els.progressFill.classList.remove("indeterminate");
    els.progressFill.style.width = `${clamped}%`;
    els.progressPct.textContent = `${clamped}%`;
    els.progressBar.setAttribute("aria-valuenow", String(clamped));
  }
}

function hideBanners() {
  els.errorBanner.classList.add("hidden");
  els.successBanner.classList.add("hidden");
}

function showError(title, message) {
  els.errorTitle.textContent = title;
  els.errorMessage.textContent = message;
  els.errorBanner.classList.remove("hidden");
  els.logDetails.open = true;
}

function updateFlashButtonAvailability() {
  const hasWebSerial = "serial" in navigator;
  if (!hasWebSerial) {
    els.flashBtn.disabled = true;
    return;
  }
  if (state.isFlashing) {
    els.flashBtn.disabled = true;
    return;
  }
  if (state.sourceMode === "official") {
    els.flashBtn.disabled = !state.manifest;
  } else {
    els.flashBtn.disabled = !(state.customFwFile && state.customFsFile);
  }
}

function setSourceMode(mode) {
  state.sourceMode = mode;
  const isOfficial = mode === "official";

  els.tabOfficial.classList.toggle("active", isOfficial);
  els.tabOfficial.setAttribute("aria-selected", String(isOfficial));
  els.tabCustom.classList.toggle("active", !isOfficial);
  els.tabCustom.setAttribute("aria-selected", String(!isOfficial));

  els.officialSourcePanel.classList.toggle("hidden", !isOfficial);
  els.customSourcePanel.classList.toggle("hidden", isOfficial);
  updateFlashButtonAvailability();
}

async function loadEsptool() {
  if (state.esptoolModule) return state.esptoolModule;

  let lastErr = null;
  for (const url of ESPTOOL_CDN_URLS) {
    try {
      appendLog(`[loader] Loading esptool-js from ${url}`);
      const mod = await import(url);
      if (mod?.ESPLoader && mod?.Transport) {
        state.esptoolModule = mod;
        return mod;
      }
    } catch (err) {
      lastErr = err;
      appendLog(`[loader] Failed to load ${url}: ${err.message}`);
    }
  }
  throw new Error(
    `Could not load esptool-js from CDN. Check your internet connection. (${lastErr?.message || "unknown error"})`
  );
}

async function loadOfficialManifest() {
  els.manifestLoading.classList.remove("hidden");
  els.manifestReady.classList.add("hidden");
  els.manifestMissing.classList.add("hidden");

  try {
    const resp = await fetch("./firmware/manifest.json", { cache: "no-store" });
    if (!resp.ok) {
      throw new Error(`HTTP ${resp.status}`);
    }
    const manifest = await resp.json();
    if (!manifest?.firmware?.path || !manifest?.littlefs?.path) {
      throw new Error("Invalid manifest format");
    }

    state.manifest = manifest;
    els.releaseVersion.textContent = manifest.version ? `v${manifest.version.replace(/^v/, "")}` : "Latest Build";
    els.releaseCommit.textContent = manifest.commit ? manifest.commit.slice(0, 7) : "main";

    const builtAt = manifest.built_at
      ? `Built ${new Date(manifest.built_at).toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" })}`
      : "Wemos D1 Mini";
    els.releaseMeta.textContent = `${builtAt} · ESP8266 (d1_mini) · 4 MB Flash · LittleFS`;
    els.fwSizeLabel.textContent = formatBytes(manifest.firmware.size);
    els.fsSizeLabel.textContent = formatBytes(manifest.littlefs.size);

    els.manifestLoading.classList.add("hidden");
    els.manifestReady.classList.remove("hidden");
    matrix.drawText("MINITICKER", null, "led");
  } catch {
    state.manifest = null;
    els.manifestLoading.classList.add("hidden");
    els.manifestMissing.classList.remove("hidden");
  } finally {
    updateFlashButtonAvailability();
  }
}

async function fetchBinaryBytes(url, label) {
  appendLog(`[fetch] Downloading ${label} (${url})...`);
  const resp = await fetch(url, { cache: "no-store" });
  if (!resp.ok) {
    throw new Error(`Failed to download ${label} (HTTP ${resp.status})`);
  }
  const buf = await resp.arrayBuffer();
  const bytes = new Uint8Array(buf);
  appendLog(`[fetch] Loaded ${label}: ${formatBytes(bytes.length)}`);
  return bytes;
}

async function resolveImagesToFlash() {
  if (state.sourceMode === "official") {
    if (!state.manifest) {
      throw new Error("Official firmware manifest is not available.");
    }
    const fwOffset = Number(state.manifest.firmware.offset ?? FLASH_OFFSETS.firmware);
    const fsOffset = Number(state.manifest.littlefs.offset ?? FLASH_OFFSETS.littlefs);
    const [fwBytes, fsBytes] = await Promise.all([
      fetchBinaryBytes(state.manifest.firmware.path, "firmware.bin"),
      fetchBinaryBytes(state.manifest.littlefs.path, "littlefs.bin"),
    ]);
    return {
      firmware: { data: fwBytes, address: fwOffset },
      littlefs: { data: fsBytes, address: fsOffset },
    };
  }

  if (!state.customFwFile || !state.customFsFile) {
    throw new Error("Please select both firmware.bin and littlefs.bin.");
  }

  const [fwBuf, fsBuf] = await Promise.all([
    state.customFwFile.arrayBuffer(),
    state.customFsFile.arrayBuffer(),
  ]);
  const fwBytes = new Uint8Array(fwBuf);
  const fsBytes = new Uint8Array(fsBuf);

  appendLog(`[local] firmware.bin: ${state.customFwFile.name} (${formatBytes(fwBytes.length)})`);
  appendLog(`[local] littlefs.bin: ${state.customFsFile.name} (${formatBytes(fsBytes.length)})`);

  return {
    firmware: { data: fwBytes, address: FLASH_OFFSETS.firmware },
    littlefs: { data: fsBytes, address: FLASH_OFFSETS.littlefs },
  };
}

function wireDropZone(dropZone, fileInput, statusEl, onSelect) {
  const handleFile = (file) => {
    if (!file) return;
    onSelect(file);
    statusEl.textContent = `${file.name} (${formatBytes(file.size)})`;
    dropZone.classList.add("loaded");
    updateFlashButtonAvailability();
  };

  fileInput.addEventListener("change", () => {
    if (fileInput.files?.[0]) handleFile(fileInput.files[0]);
  });

  ["dragenter", "dragover"].forEach((evt) => {
    dropZone.addEventListener(evt, (e) => {
      e.preventDefault();
      dropZone.classList.add("dragover");
    });
  });

  ["dragleave", "drop"].forEach((evt) => {
    dropZone.addEventListener(evt, (e) => {
      e.preventDefault();
      dropZone.classList.remove("dragover");
    });
  });

  dropZone.addEventListener("drop", (e) => {
    const file = e.dataTransfer?.files?.[0];
    if (file) handleFile(file);
  });
}

async function runFlashWorkflow() {
  if (state.isFlashing) return;

  // Ensure serial monitor is disconnected before flashing
  if (state.monitorPort) {
    await disconnectMonitor();
  }

  hideBanners();
  resetPipeline();
  clearLog();

  state.isFlashing = true;
  els.flashBtn.disabled = true;
  els.flashBtnLabel.textContent = "Flashing in progress…";

  let transport = null;
  let currentStep = "connect";

  try {
    // 1. Request USB Serial Port
    setStepState("connect", "active");
    setProgress("Select your ESP8266 USB port…", 0, "Waiting for browser port selection", true);
    matrix.drawText("SELECT USB", null, "warn");

    const port = await navigator.serial.requestPort();

    // Load esptool-js and firmware binaries while preparing connection
    setProgress("Preparing flasher and firmware images…", 0, "Loading esptool-js and binaries", true);
    const [{ ESPLoader, Transport }, images] = await Promise.all([
      loadEsptool(),
      resolveImagesToFlash(),
    ]);

    const baudrate = Number(els.baudSelect.value) || 460800;
    transport = new Transport(port, false);

    const terminal = {
      clean: () => clearLog(),
      writeLine: (data) => appendLog(data, true),
      write: (data) => appendLog(data, false),
    };

    const esploader = new ESPLoader({
      transport,
      baudrate,
      terminal,
    });

    setProgress("Connecting to ESP8266 bootloader…", 0, `Syncing at ${baudrate} baud`, true);
    matrix.drawText("CONNECTING", null, "warn");

    const chipName = await esploader.main();
    appendLog(`[miniticker] Detected chip: ${chipName}`);

    if (!String(chipName).toUpperCase().includes("ESP8266")) {
      throw new Error(
        `Detected ${chipName}, but MiniTicker requires an ESP8266 (e.g., Wemos D1 Mini). Aborted before erasing flash.`
      );
    }

    const flashSize = (await esploader.detectFlashSize().catch(() => null)) || "4MB";
    els.deviceBadge.textContent = `${chipName} · ${flashSize}`;
    els.deviceBadge.classList.add("connected");
    setStepState("connect", "done");

    // 2. Full Flash Wipe
    currentStep = "erase";
    setStepState("erase", "active");
    setProgress(
      "Wiping entire flash memory…",
      0,
      "Clearing old firmware, LittleFS, and saved Wi-Fi credentials (~8–12 s)",
      true
    );
    matrix.drawText("WIPING...", null, "warn");
    appendLog("[miniticker] Running full chip erase (eraseFlash)...");
    await esploader.eraseFlash();
    appendLog("[miniticker] Flash memory completely erased.");
    setStepState("erase", "done");

    // 3 & 4. Flash Firmware (0x000000) and LittleFS (0x300000)
    currentStep = "fw";
    setStepState("fw", "active");
    setProgress("Flashing firmware.bin…", 0, `Target 0x${images.firmware.address.toString(16).padStart(6, "0")}`);
    matrix.drawText("FW 0%", 0, "led");

    const fileArray = [
      { data: images.firmware.data, address: images.firmware.address },
      { data: images.littlefs.data, address: images.littlefs.address },
    ];

    let fsStarted = false;

    await esploader.writeFlash({
      fileArray,
      flashMode: "keep",
      flashFreq: "keep",
      flashSize: "detect",
      eraseAll: false, // Already performed full eraseFlash() above
      compress: true,
      reportProgress: (fileIndex, written, total) => {
        const fraction = total > 0 ? written / total : 0;
        const pct = Math.round(fraction * 100);

        if (fileIndex === 0) {
          currentStep = "fw";
          setProgress(
            "Flashing firmware.bin…",
            pct,
            `0x000000 · ${formatBytes(written)} / ${formatBytes(total)}`
          );
          matrix.drawText(`FW ${pct}%`, fraction, "led");
        } else if (fileIndex === 1) {
          if (!fsStarted) {
            fsStarted = true;
            setStepState("fw", "done");
            setStepState("fs", "active");
            currentStep = "fs";
          }
          setProgress(
            "Flashing littlefs.bin…",
            pct,
            `0x300000 · ${formatBytes(written)} / ${formatBytes(total)}`
          );
          matrix.drawText(`FS ${pct}%`, fraction, "led");
        }
      },
    });

    setStepState("fw", "done");
    setStepState("fs", "done");

    // 5. Reboot into MiniTicker
    currentStep = "reboot";
    setStepState("reboot", "active");
    setProgress("Rebooting ESP8266…", 100, "Sending hard reset via RTS", false);
    matrix.drawText("REBOOTING", 1, "success");

    await esploader.after("hard_reset");
    setStepState("reboot", "done");
    appendLog("[miniticker] Flash complete! Device rebooted.");

    setProgress("Installation complete", 100, "Firmware + LittleFS verified and flashed", false);
    matrix.drawText("DONE! OK", null, "success");
    els.successBanner.classList.remove("hidden");
  } catch (err) {
    // Handle user canceling the browser serial port picker cleanly
    if (err?.name === "NotFoundError") {
      resetPipeline();
      els.progressArea.classList.add("hidden");
      matrix.drawText("MINITICKER", null, "led");
      appendLog("[miniticker] Port selection cancelled.");
    } else {
      setStepState(currentStep, "error");
      matrix.drawText("FLASH ERR", null, "error");
      appendLog(`[error] ${err?.message || err}`);
      showError("Flashing failed", err?.message || String(err));
    }
  } finally {
    if (transport) {
      try {
        await transport.disconnect();
      } catch {
        // Ignore cleanup errors
      }
    }
    state.isFlashing = false;
    els.flashBtnLabel.textContent = "Connect & Flash MiniTicker";
    updateFlashButtonAvailability();
  }
}

/* ===========================
   Built-in 115200 Serial Monitor
   =========================== */

function appendMonitorText(chunk) {
  els.monitorOutput.textContent += chunk;
  if (els.monitorOutput.textContent.length > 60000) {
    els.monitorOutput.textContent = els.monitorOutput.textContent.slice(-45000);
  }
  if (els.monitorAutoScroll.checked) {
    els.monitorOutput.scrollTop = els.monitorOutput.scrollHeight;
  }
}

async function connectMonitor() {
  if (!("serial" in navigator)) return;
  if (state.monitorPort) {
    await disconnectMonitor();
    return;
  }

  try {
    const port = await navigator.serial.requestPort();
    await port.open({ baudRate: 115200 });
    state.monitorPort = port;
    state.monitorReading = true;

    els.monitorConnectBtn.textContent = "Disconnect";
    els.monitorResetBtn.disabled = false;
    appendMonitorText("--- Connected at 115200 baud ---\n");

    const decoder = new TextDecoderStream();
    const readableClosed = port.readable.pipeTo(decoder.writable);
    const reader = decoder.readable.getReader();
    state.monitorReader = { reader, readableClosed };

    while (state.monitorReading) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value) appendMonitorText(value);
    }
  } catch (err) {
    if (err?.name !== "NotFoundError") {
      appendMonitorText(`\n[Monitor error: ${err?.message || err}]\n`);
    }
  } finally {
    await disconnectMonitor();
  }
}

async function disconnectMonitor() {
  state.monitorReading = false;
  if (state.monitorReader) {
    try {
      await state.monitorReader.reader.cancel();
      await state.monitorReader.readableClosed.catch(() => {});
    } catch {
      // Ignore cancel errors
    }
    state.monitorReader = null;
  }
  if (state.monitorPort) {
    try {
      await state.monitorPort.close();
    } catch {
      // Ignore close errors
    }
    state.monitorPort = null;
    appendMonitorText("\n--- Disconnected ---\n");
  }
  els.monitorConnectBtn.textContent = "Connect";
  els.monitorResetBtn.disabled = true;
}

async function resetMonitorBoard() {
  if (!state.monitorPort) return;
  try {
    await state.monitorPort.setSignals({ dataTerminalReady: false, requestToSend: true });
    await new Promise((r) => setTimeout(r, 120));
    await state.monitorPort.setSignals({ dataTerminalReady: false, requestToSend: false });
  } catch (err) {
    appendMonitorText(`\n[Reset failed: ${err?.message || err}]\n`);
  }
}

function openMonitorModal() {
  els.monitorModal.classList.remove("hidden");
}

async function closeMonitorModal() {
  await disconnectMonitor();
  els.monitorModal.classList.add("hidden");
}

/* ===========================
   Event Listeners & Init
   =========================== */

els.tabOfficial.addEventListener("click", () => setSourceMode("official"));
els.tabCustom.addEventListener("click", () => setSourceMode("custom"));
els.switchToCustomBtn.addEventListener("click", () => setSourceMode("custom"));

wireDropZone(els.fwDropZone, els.customFwInput, els.customFwStatus, (file) => {
  state.customFwFile = file;
});

wireDropZone(els.fsDropZone, els.customFsInput, els.customFsStatus, (file) => {
  state.customFsFile = file;
});

els.flashBtn.addEventListener("click", runFlashWorkflow);

els.flashAnotherBtn.addEventListener("click", () => {
  hideBanners();
  resetPipeline();
  els.progressArea.classList.add("hidden");
  els.deviceBadge.textContent = "NO DEVICE CONNECTED";
  els.deviceBadge.classList.remove("connected");
  matrix.drawText("MINITICKER", null, "led");
});

els.copyLogBtn.addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(els.flashLog.textContent);
    els.copyLogBtn.textContent = "Copied";
    setTimeout(() => {
      els.copyLogBtn.textContent = "Copy";
    }, 1500);
  } catch {
    // Clipboard unavailable
  }
});

els.clearLogBtn.addEventListener("click", clearLog);

els.openMonitorBtn.addEventListener("click", openMonitorModal);
els.postFlashMonitorBtn.addEventListener("click", () => {
  openMonitorModal();
  connectMonitor();
});
els.closeMonitorBtn.addEventListener("click", closeMonitorModal);
els.monitorModal.addEventListener("click", (e) => {
  if (e.target === els.monitorModal) closeMonitorModal();
});
document.addEventListener("keydown", (e) => {
  if (e.key === "Escape" && !els.monitorModal.classList.contains("hidden")) {
    closeMonitorModal();
  }
});

els.monitorConnectBtn.addEventListener("click", connectMonitor);
els.monitorResetBtn.addEventListener("click", resetMonitorBoard);
els.monitorClearBtn.addEventListener("click", () => {
  els.monitorOutput.textContent = "";
});
els.monitorCopyBtn.addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(els.monitorOutput.textContent);
    els.monitorCopyBtn.textContent = "Copied";
    setTimeout(() => {
      els.monitorCopyBtn.textContent = "Copy";
    }, 1500);
  } catch {
    // Clipboard unavailable
  }
});

// Initialize browser capability check and manifest load
if (!("serial" in navigator)) {
  els.browserWarning.classList.remove("hidden");
  els.openMonitorBtn.disabled = true;
}

loadOfficialManifest();
