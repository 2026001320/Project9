const state = {
  espBaseUrl: "",
  isConnected: false,
  alarmEnabled: true,
  alarmTime: "07:30",
  alarmTimeDirty: false,
  lastAlarmUpdateAt: 0,
  isRinging: false,
  humidity: 48.0,
  temperature: 23.5,
};

const els = {
  connDot: document.getElementById("connDot"),
  connStatusText: document.getElementById("connStatusText"),
  modeBadge: document.getElementById("modeBadge"),
  espIpInput: document.getElementById("espIpInput"),
  connectBtn: document.getElementById("connectBtn"),
  digitalTime: document.getElementById("digitalTime"),
  digitalDate: document.getElementById("digitalDate"),
  lcdRow1: document.getElementById("lcdRow1"),
  lcdRow2: document.getElementById("lcdRow2"),
  humidityValue: document.getElementById("humidityValue"),
  tempValue: document.getElementById("tempValue"),
  humidityBar: document.getElementById("humidityBar"),
  comfortBadge: document.getElementById("comfortBadge"),
  lastUpdated: document.getElementById("lastUpdated"),
  demoControls: document.getElementById("demoControls"),
  simHumidity: document.getElementById("simHumidity"),
  simHumidityLabel: document.getElementById("simHumidityLabel"),
  alarmToggle: document.getElementById("alarmToggle"),
  alarmTimeInput: document.getElementById("alarmTimeInput"),
  saveAlarmBtn: document.getElementById("saveAlarmBtn"),
  testBuzzerBtn: document.getElementById("testBuzzerBtn"),
  stopBuzzerBtn: document.getElementById("stopBuzzerBtn"),
  alarmStatePill: document.getElementById("alarmStatePill"),
  toastMsg: document.getElementById("toastMsg"),
};

function showToast(msg) {
  els.toastMsg.textContent = msg;
  clearTimeout(showToast._timer);
  showToast._timer = setTimeout(() => {
    els.toastMsg.textContent = "";
  }, 3000);
}

function playDemoBeep(durationMs = 250) {
  try {
    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtx) return;
    const ctx = new AudioCtx();
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "square";
    osc.frequency.value = 1800;
    gain.gain.value = 0.06;
    osc.connect(gain);
    gain.connect(ctx.destination);
    osc.start();
    setTimeout(() => {
      osc.stop();
      ctx.close();
    }, durationMs);
  } catch {
    // Ignore audio errors if browser blocks autoplay
  }
}

function formatPad(n) {
  return String(n).padStart(2, "0");
}

function updateClockAndLcd(serverTimeStr = null) {
  const now = new Date();
  const weekdays = ["일", "월", "화", "수", "목", "금", "토"];
  const timeStr =
    serverTimeStr ||
    `${formatPad(now.getHours())}:${formatPad(now.getMinutes())}:${formatPad(
      now.getSeconds()
    )}`;

  els.digitalTime.textContent = timeStr;
  els.digitalDate.textContent = `${now.getFullYear()}년 ${
    now.getMonth() + 1
  }월 ${now.getDate()}일 ${weekdays[now.getDay()]}요일`;

  // 16x2 LCD 1행: "HH:MM:SS  ALM:ON " (16자)
  const almText = state.alarmEnabled ? "ALM:ON " : "ALM:OFF";
  const row1 = `${timeStr}  ${almText}`.slice(0, 16).padEnd(16, " ");

  // 16x2 LCD 2행: "T:23.5C  H:48.0%" (16자)
  const tStr = state.temperature.toFixed(1);
  const hStr = state.humidity.toFixed(1);
  const row2 = `T:${tStr}C H:${hStr}%`.slice(0, 16).padEnd(16, " ");

  els.lcdRow1.textContent = row1;
  els.lcdRow2.textContent = row2;

  // 데모 모드에서 알림 시각 도달 시 시뮬레이션
  if (!state.isConnected && state.alarmEnabled) {
    const hhmm = timeStr.slice(0, 5);
    if (hhmm === state.alarmTime && now.getSeconds() === 0 && !state.isRinging) {
      state.isRinging = true;
      updateAlarmUI();
      playDemoBeep(500);
      showToast("설정한 알림 시각입니다!");
    }
  }
}

function updateSensorUI() {
  const h = Number(state.humidity);
  const t = Number(state.temperature);

  els.humidityValue.textContent = h.toFixed(1);
  els.tempValue.textContent = t.toFixed(1);
  els.humidityBar.style.width = `${Math.min(100, Math.max(0, h))}%`;

  els.comfortBadge.classList.remove("dry", "ok", "humid");
  if (h < 40) {
    els.comfortBadge.textContent = "건조";
    els.comfortBadge.classList.add("dry");
  } else if (h <= 60) {
    els.comfortBadge.textContent = "쾌적";
    els.comfortBadge.classList.add("ok");
  } else {
    els.comfortBadge.textContent = "습함";
    els.comfortBadge.classList.add("humid");
  }
}

function updateAlarmUI() {
  els.alarmToggle.checked = state.alarmEnabled;
  if (document.activeElement !== els.alarmTimeInput && !state.alarmTimeDirty) {
    els.alarmTimeInput.value = state.alarmTime;
  }

  els.alarmStatePill.classList.remove("off", "ringing");
  if (state.isRinging) {
    els.alarmStatePill.textContent = "알림 울리는 중!";
    els.alarmStatePill.classList.add("ringing");
  } else if (state.alarmEnabled) {
    els.alarmStatePill.textContent = `알림 켜짐 (${state.alarmTime})`;
  } else {
    els.alarmStatePill.textContent = "알림 꺼짐";
    els.alarmStatePill.classList.add("off");
  }
}

function setConnectionMode(connected, label = "") {
  state.isConnected = connected;
  if (connected) {
    els.connDot.classList.add("connected");
    els.connStatusText.textContent = `ESP8266 연결됨 (${label || "로컬"})`;
    els.modeBadge.textContent = "실시간 연동";
    els.demoControls.classList.add("hidden");
  } else {
    els.connDot.classList.remove("connected");
    els.connStatusText.textContent = "ESP8266 미연결 — 데모 모드로 동작 중";
    els.modeBadge.textContent = "데모 모드";
    els.demoControls.classList.remove("hidden");
  }
}

async function fetchStatus() {
  const url = `${state.espBaseUrl}/api/status`;
  try {
    const res = await fetch(url, { signal: AbortSignal.timeout(2500) });
    if (!res.ok) throw new Error("HTTP error");
    const data = await res.json();

    state.humidity = Number(data.humidity ?? state.humidity);
    state.temperature = Number(data.temperature ?? state.temperature);
    if (Date.now() - state.lastAlarmUpdateAt > 2000) {
      state.alarmEnabled = Boolean(data.alarmEnabled);
      if (data.alarmTime) state.alarmTime = data.alarmTime;
      state.isRinging = Boolean(data.isRinging);
    }

    setConnectionMode(true, state.espBaseUrl || window.location.host);
    updateSensorUI();
    updateAlarmUI();
    updateClockAndLcd(data.time || null);
    els.lastUpdated.textContent = `마지막 측정: ${new Date().toLocaleTimeString("ko-KR")}`;
  } catch {
    if (state.isConnected) {
      setConnectionMode(false);
    }
  }
}

async function sendAlarmConfig() {
  state.lastAlarmUpdateAt = Date.now();
  if (!state.isConnected) {
    state.alarmTimeDirty = false;
    updateAlarmUI();
    updateClockAndLcd();
    showToast(
      `[데모] 알림 ${state.alarmEnabled ? "켜짐" : "꺼짐"} (${state.alarmTime})`
    );
    return;
  }

  try {
    const body = new URLSearchParams({
      enabled: state.alarmEnabled ? "1" : "0",
      time: state.alarmTime,
    });
    const res = await fetch(`${state.espBaseUrl}/api/alarm`, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body,
    });
    if (!res.ok) throw new Error();
    state.alarmTimeDirty = false;
    state.lastAlarmUpdateAt = Date.now();
    updateAlarmUI();
    updateClockAndLcd();
    showToast(
      `ESP8266 알림 설정 저장 완료 (${state.alarmEnabled ? "켜짐" : "꺼짐"} · ${state.alarmTime})`
    );
  } catch {
    showToast("ESP8266에 알림 설정을 전송하지 못했습니다.");
  }
}

async function sendBuzzerAction(action) {
  if (!state.isConnected) {
    if (action === "test") {
      playDemoBeep(300);
      showToast("[데모] 부저 테스트 신호를 보냈습니다.");
    } else {
      state.isRinging = false;
      updateAlarmUI();
      showToast("[데모] 알림음을 중지했습니다.");
    }
    return;
  }

  try {
    const body = new URLSearchParams({ action });
    const res = await fetch(`${state.espBaseUrl}/api/buzzer`, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body,
    });
    if (!res.ok) throw new Error();
    if (action === "stop") state.isRinging = false;
    updateAlarmUI();
    showToast(action === "test" ? "부저 테스트 실행됨" : "알림음 중지됨");
  } catch {
    showToast("부저 제어 요청에 실패했습니다.");
  }
}

function normalizeBaseUrl(raw) {
  const trimmed = raw.trim().replace(/\/+$/, "");
  if (!trimmed) return "";
  if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) {
    return trimmed;
  }
  return `http://${trimmed}`;
}

// 이벤트 바인딩
els.connectBtn.addEventListener("click", () => {
  const base = normalizeBaseUrl(els.espIpInput.value);
  state.espBaseUrl = base;
  if (base) {
    localStorage.setItem("esp8266_ip", base);
    showToast(`${base} 연결 시도 중...`);
    fetchStatus();
  } else {
    localStorage.removeItem("esp8266_ip");
    setConnectionMode(false);
    showToast("데모 모드로 전환되었습니다.");
  }
});

els.alarmTimeInput.addEventListener("input", () => {
  state.alarmTimeDirty = true;
});

els.alarmTimeInput.addEventListener("change", () => {
  state.alarmTimeDirty = true;
});

els.alarmTimeInput.addEventListener("keydown", (e) => {
  if (e.key === "Enter") {
    els.saveAlarmBtn.click();
  }
});

els.alarmToggle.addEventListener("change", () => {
  state.alarmEnabled = els.alarmToggle.checked;
  if (els.alarmTimeInput.value) {
    state.alarmTime = els.alarmTimeInput.value;
  }
  if (!state.alarmEnabled) state.isRinging = false;
  sendAlarmConfig();
});

els.saveAlarmBtn.addEventListener("click", () => {
  state.alarmTime = els.alarmTimeInput.value || "07:30";
  sendAlarmConfig();
});

els.testBuzzerBtn.addEventListener("click", () => sendBuzzerAction("test"));
els.stopBuzzerBtn.addEventListener("click", () => sendBuzzerAction("stop"));

els.simHumidity.addEventListener("input", () => {
  const val = Number(els.simHumidity.value);
  state.humidity = val;
  els.simHumidityLabel.textContent = `${val}%`;
  updateSensorUI();
  updateClockAndLcd();
});

// 초기화
(function init() {
  const savedIp = localStorage.getItem("esp8266_ip");
  if (savedIp) {
    els.espIpInput.value = savedIp;
    state.espBaseUrl = savedIp;
  }

  // ESP8266에서 직접 호스팅되는 경우 상대 경로(/api/status) 우선 시도
  if (window.location.protocol.startsWith("http") && !savedIp) {
    state.espBaseUrl = "";
  }

  setConnectionMode(false);
  updateSensorUI();
  updateAlarmUI();
  updateClockAndLcd();

  if (state.espBaseUrl || window.location.protocol.startsWith("http")) {
    fetchStatus();
  }

  setInterval(() => {
    if (!state.isConnected) {
      updateClockAndLcd();
    }
  }, 1000);

  setInterval(() => {
    if (state.espBaseUrl || window.location.protocol.startsWith("http")) {
      fetchStatus();
    }
  }, 2500);
})();
