const $ = (id) => document.getElementById(id);

const TIMEZONES = [
  'Etc/UTC',
  'Europe/London',
  'Europe/Dublin',
  'Europe/Paris',
  'Europe/Berlin',
  'Europe/Amsterdam',
  'Europe/Madrid',
  'Europe/Rome',
  'Europe/Zurich',
  'Europe/Stockholm',
  'Europe/Warsaw',
  'Europe/Athens',
  'America/New_York',
  'America/Chicago',
  'America/Denver',
  'America/Los_Angeles',
  'America/Toronto',
  'America/Vancouver',
  'America/Mexico_City',
  'America/Sao_Paulo',
  'Africa/Johannesburg',
  'Asia/Dubai',
  'Asia/Kolkata',
  'Asia/Bangkok',
  'Asia/Singapore',
  'Asia/Hong_Kong',
  'Asia/Shanghai',
  'Asia/Seoul',
  'Asia/Tokyo',
  'Australia/Perth',
  'Australia/Brisbane',
  'Australia/Sydney',
  'Australia/Melbourne',
  'Pacific/Auckland',
  'Pacific/Honolulu',
];

function populateTimezones() {
  for (let i = 0; i < 4; i++) {
    const sel = $('clkTz' + i);
    if (!sel) continue;
    sel.innerHTML = TIMEZONES.map((tz) => `<option value="${tz}">${tz}</option>`).join('');
  }
}

function setTimezoneValue(sel, tz) {
  if (!sel || !tz) return;
  if (!Array.from(sel.options).some((o) => o.value === tz)) {
    const opt = document.createElement('option');
    opt.value = tz;
    opt.textContent = tz;
    sel.appendChild(opt);
  }
  sel.value = tz;
}

populateTimezones();

document.querySelectorAll('.tab').forEach((btn) => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('.tab').forEach((b) => b.classList.remove('active'));
    document.querySelectorAll('.panel').forEach((p) => p.classList.remove('active'));
    btn.classList.add('active');
    $('tab-' + btn.dataset.tab).classList.add('active');
  });
});

function toast(msg, isErr = false) {
  const t = $('toast');
  t.textContent = msg;
  t.style.background = isErr ? '#ef4444' : '#22c55e';
  t.style.color = isErr ? '#fff' : '#000';
  t.style.display = 'block';
  setTimeout(() => (t.style.display = 'none'), 2500);
}

let otaUploading = false;
let statusInFlight = false;
let statusTimer = null;

async function fetchStatus() {
  if (otaUploading || document.hidden || statusInFlight) return;
  statusInFlight = true;
  try {
    const r = await fetch('/api/status');
    const s = await r.json();
    $('fwBadge').textContent = 'v' + s.fwVersion;
    $('netBadge').textContent = s.apMode ? 'AP Setup Mode' : (s.connected ? 'Connected' : 'Offline');
    $('liveText').textContent = s.currentText || '--';
    $('statIp').textContent = s.ip;
    $('statRssi').textContent = s.rssi ? s.rssi + ' dBm' : '-';
    $('statBright').textContent = s.ldr + ' / ' + s.brightness;
    const dispLive = $('dispLiveBright');
    if (dispLive) {
      const flags = [];
      if (s.darkOff) flags.push('Dark Off');
      if (s.quietHours) flags.push('Quiet Hours');
      const suffix = flags.length ? ` (${flags.join(', ')})` : '';
      dispLive.textContent = `Live: Brightness ${s.brightness}/15 · LDR ${s.ldr}${suffix}`;
    }
    $('statHeap').textContent = Math.round(s.freeHeap / 1024) + ' KB';

    if (s.pomodoro) {
      $('pomoState').textContent = s.pomodoro.state;
      const rem = s.pomodoro.remainingSec || 0;
      const m = String(Math.floor(rem / 60)).padStart(2, '0');
      const sec = String(rem % 60).padStart(2, '0');
      $('pomoTime').textContent = `${m}:${sec}`;
    }
  } catch (e) {} finally {
    statusInFlight = false;
  }
}

function startStatusPolling() {
  if (statusTimer) return;
  statusTimer = setInterval(fetchStatus, 2000);
}

function stopStatusPolling() {
  if (!statusTimer) return;
  clearInterval(statusTimer);
  statusTimer = null;
}

document.addEventListener('visibilitychange', () => {
  if (document.hidden) {
    stopStatusPolling();
  } else if (!otaUploading) {
    fetchStatus();
    startStatusPolling();
  }
});

async function loadConfig() {
  try {
    const r = await fetch('/api/config');
    const c = await r.json();
    if (c.display) {
      $('cfgBrightness').value = c.display.brightness;
      $('cfgBrightnessVal').textContent = c.display.brightness;
      $('cfgAutoBright').checked = c.display.autoBrightness;
      $('cfgOffDark').checked = !!c.display.offInDarkness;
      $('cfgDarkThresh').value = c.display.darkThreshold ?? 30;
      $('cfgSpeed').value = c.display.scrollSpeedMs;
      $('cfg24h').checked = c.display.use24hClock;
      $('cfgSprites').checked = c.display.spriteTransitions !== false;
      $('cfgQuietEn').checked = c.display.quietHoursEnabled;
      $('cfgQuietStart').value = c.display.quietStartHour;
      $('cfgQuietEnd').value = c.display.quietEndHour;
      $('cfgQuietClock').checked = c.display.quietShowClock;
      $('cfgWClock').value = c.display.weightClock ?? 2;
      $('cfgWQuotes').value = c.display.weightQuotes ?? 2;
      $('cfgWWeather').value = c.display.weightWeather ?? 1;
      $('cfgWNews').value = c.display.weightNews ?? 1;
      $('cfgWCountdown').value = c.display.weightCountdown ?? 0;
      $('cfgWCustom').value = c.display.weightCustom ?? 0;
      $('cfgWSaver').value = c.display.weightScreensaver ?? 1;
      $('cfgSaverMode').value = c.display.screensaverMode ?? 0;
      $('cfgSaverSec').value = c.display.screensaverSec ?? 10;
      $('cfgCustomMsg').value = c.display.customMessage || '';
    }
    if (c.countdown) {
      $('cfgCdLabel').value = c.countdown.label || 'EVENT';
      if (c.countdown.targetEpoch > 0) {
        const d = new Date(c.countdown.targetEpoch * 1000);
        $('cfgCdDate').value = new Date(d.getTime() - d.getTimezoneOffset() * 60000).toISOString().slice(0, 16);
      }
    }
    if (c.proxy) {
      $('cfgBaseUrl').value = c.proxy.baseUrl || '';
      $('cfgCurrency').value = c.proxy.currency || 'USD';
      $('cfgCrypto').value = c.proxy.cryptoSymbols || '';
      $('cfgStock').value = c.proxy.stockSymbols || '';
      $('cfgNews').value = c.proxy.newsFeeds || 'bbc';
      $('cfgCityName').value = c.proxy.weatherCityName || '';
      $('cfgCityId').value = c.proxy.weatherCityId || '';
      $('cfgUnits').value = c.proxy.weatherUnits || 'metric';
      if (Array.isArray(c.proxy.clocks)) {
        for (let i = 0; i < 4; i++) {
          const clk = c.proxy.clocks[i] || {};
          $('clkEn' + i).checked = !!clk.enabled;
          $('clkName' + i).value = clk.name || '';
          setTimezoneValue($('clkTz' + i), clk.timezone || 'Europe/London');
        }
      }
    }
    if (c.wifi) {
      $('wifiSsid').value = c.wifi.ssid || '';
    }
  } catch (e) {}
}

async function saveConfig() {
  let targetEpoch = 0;
  if ($('cfgCdDate').value) {
    targetEpoch = Math.floor(new Date($('cfgCdDate').value).getTime() / 1000);
  }
  const payload = {
    display: {
      brightness: Number($('cfgBrightness').value),
      autoBrightness: $('cfgAutoBright').checked,
      offInDarkness: $('cfgOffDark').checked,
      darkThreshold: Number($('cfgDarkThresh').value),
      scrollSpeedMs: Number($('cfgSpeed').value),
      use24hClock: $('cfg24h').checked,
      spriteTransitions: $('cfgSprites').checked,
      quietHoursEnabled: $('cfgQuietEn').checked,
      quietStartHour: Number($('cfgQuietStart').value),
      quietEndHour: Number($('cfgQuietEnd').value),
      quietShowClock: $('cfgQuietClock').checked,
      weightClock: Number($('cfgWClock').value),
      weightQuotes: Number($('cfgWQuotes').value),
      weightWeather: Number($('cfgWWeather').value),
      weightNews: Number($('cfgWNews').value),
      weightCountdown: Number($('cfgWCountdown').value),
      weightCustom: Number($('cfgWCustom').value),
      weightScreensaver: Number($('cfgWSaver').value),
      screensaverMode: Number($('cfgSaverMode').value),
      screensaverSec: Number($('cfgSaverSec').value),
      customMessage: $('cfgCustomMsg').value,
    },
    countdown: {
      label: $('cfgCdLabel').value,
      targetEpoch,
    },
    proxy: {
      baseUrl: $('cfgBaseUrl').value,
      currency: $('cfgCurrency').value,
      cryptoSymbols: $('cfgCrypto').value,
      stockSymbols: $('cfgStock').value,
      newsFeeds: $('cfgNews').value,
      weatherCityName: $('cfgCityName').value.trim(),
      weatherCityId: $('cfgCityId').value.trim(),
      weatherUnits: $('cfgUnits').value,
      clocks: [0, 1, 2, 3].map((i) => ({
        enabled: $('clkEn' + i).checked,
        name: $('clkName' + i).value.trim(),
        timezone: $('clkTz' + i).value.trim(),
      })),
    },
  };
  const r = await fetch('/api/config', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  const res = await r.json();
  toast(res.ok ? 'Settings saved' : 'Save failed', !res.ok);
}

async function pomoAction(action) {
  const r = await fetch('/api/pomodoro', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({
      action,
      workMin: Number($('pomoWork').value),
      breakMin: Number($('pomoBreak').value),
    }),
  });
  if (r.ok) {
    toast('Pomodoro: ' + action);
    fetchStatus();
  }
}

let wifiScanTimer = null;

async function scanWifi(attempt = 0) {
  const btn = $('btnScan');
  if (wifiScanTimer) {
    clearTimeout(wifiScanTimer);
    wifiScanTimer = null;
  }
  if (attempt === 0) {
    $('wifiList').innerHTML = '<div class="muted">Scanning...</div>';
    if (btn) btn.disabled = true;
  }

  try {
    const r = await fetch('/api/wifi/scan');
    const data = await r.json();
    if (r.status === 202 || (data && data.scanning)) {
      if (attempt < 10) {
        wifiScanTimer = setTimeout(() => scanWifi(attempt + 1), 1500);
        return;
      }
      $('wifiList').innerHTML = '<div class="muted">Scan timed out. Try again.</div>';
      if (btn) btn.disabled = false;
      return;
    }

    if (!r.ok || !Array.isArray(data)) {
      $('wifiList').innerHTML = '<div class="muted">Scan failed.</div>';
      if (btn) btn.disabled = false;
      return;
    }

    $('wifiList').innerHTML = '';
    if (data.length === 0) {
      $('wifiList').innerHTML = '<div class="muted">No networks found.</div>';
    }
    data.forEach((n) => {
      const div = document.createElement('div');
      div.className = 'wifi-item';
      const ssidSpan = document.createElement('span');
      ssidSpan.textContent = n.ssid || '(hidden)';
      const rssiSpan = document.createElement('span');
      rssiSpan.textContent = `${n.rssi} dBm`;
      div.appendChild(ssidSpan);
      div.appendChild(rssiSpan);
      div.onclick = () => ($('wifiSsid').value = n.ssid || '');
      $('wifiList').appendChild(div);
    });
  } catch (e) {
    $('wifiList').innerHTML = '<div class="muted">Scan failed.</div>';
  } finally {
    if (!wifiScanTimer && btn) btn.disabled = false;
  }
}

async function saveWifi() {
  const ssid = $('wifiSsid').value.trim();
  if (!ssid) return toast('SSID required', true);
  const r = await fetch('/api/wifi/save', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ ssid, password: $('wifiPass').value }),
  });
  const res = await r.json();
  toast(res.ok ? 'Saved! Rebooting...' : 'Failed', !res.ok);
}

function uploadOta() {
  const file = $('otaFile').files[0];
  if (!file) return toast('Choose a .bin file first', true);
  otaUploading = true;
  stopStatusPolling();

  const resumePolling = (delayMs = 0) => {
    setTimeout(() => {
      otaUploading = false;
      if (!document.hidden) {
        fetchStatus();
        startStatusPolling();
      }
    }, delayMs);
  };

  const xhr = new XMLHttpRequest();
  const form = new FormData();
  form.append('file', file, file.name);
  xhr.upload.onprogress = (e) => {
    if (e.lengthComputable) {
      const pct = Math.round((e.loaded / e.total) * 100);
      $('otaBar').style.width = pct + '%';
      $('otaStatus').textContent = `Uploading ${pct}%`;
    }
  };
  xhr.onload = () => {
    const ok = xhr.status === 200;
    toast(ok ? 'Update complete! Rebooting...' : 'Upload failed', !ok);
    resumePolling(ok ? 6000 : 0);
  };
  xhr.onerror = () => {
    toast('Upload failed', true);
    resumePolling(0);
  };
  xhr.onabort = () => {
    toast('Upload aborted', true);
    resumePolling(0);
  };
  xhr.open('POST', '/api/ota/upload');
  xhr.send(form);
}

async function postAction(url) {
  await fetch(url, { method: 'POST' });
  toast('Done');
}

$('btnRefresh').onclick = () => postAction('/api/refresh');
$('cfgBrightness').oninput = () => ($('cfgBrightnessVal').textContent = $('cfgBrightness').value);

loadConfig();
fetchStatus();
startStatusPolling();
