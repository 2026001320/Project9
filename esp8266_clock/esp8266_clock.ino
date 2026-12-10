#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>

// ========================
// 1. 사용자 Wi-Fi 설정
// ========================
const char* WIFI_SSID = "403CLASS";
const char* WIFI_PASSWORD = "403CLASS";

// ========================
// 2. 핀 번호 설정 (NodeMCU / ESP8266 기준)
// ========================
#define DHTPIN D5       // DHT11 DATA 핀 (GPIO14)
#define DHTTYPE DHT11
#define BUZZER_PIN D6   // 부저 + 핀 (GPIO12)

// I2C 16x2 LCD (기본 주소 0x27 또는 0x3F, SDA=D2, SCL=D1)
LiquidCrystal_I2C lcd(0x27, 16, 2);

DHT dht(DHTPIN, DHTTYPE);
ESP8266WebServer server(80);

// ========================
// 3. 상태 변수
// ========================
float currentHumidity = 0.0;
float currentTemp = 0.0;

bool alarmEnabled = true;
int alarmHour = 7;
int alarmMinute = 30;
bool isRinging = false;
int lastTriggeredMinute = -1;

unsigned long lastSensorRead = 0;
unsigned long lastLcdUpdate = 0;
unsigned long lastBuzzerToggle = 0;
bool buzzerState = false;

// ========================
// 4. ESP8266 내장 웹페이지 (HTML + CSS + JS)
// ========================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP8266 스마트 디지털 시계</title>
  <style>
    :root {
      --bg: #0f172a; --card: #1e293b; --border: #334155;
      --text: #f8fafc; --muted: #94a3b8; --accent: #38bdf8;
      --ok: #22c55e; --warn: #f59e0b; --danger: #ef4444;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: system-ui, -apple-system, sans-serif;
      background: var(--bg); color: var(--text);
      padding: 20px 14px; min-height: 100vh;
    }
    .wrap { max-width: 780px; margin: 0 auto; display: grid; gap: 16px; }
    .card {
      background: var(--card); border: 1px solid var(--border);
      border-radius: 16px; padding: 20px;
    }
    .head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 12px; }
    .head h2 { font-size: 1rem; color: #e2e8f0; }
    .pill {
      font-size: 0.78rem; font-weight: 600; padding: 4px 10px;
      border-radius: 999px; background: rgba(56,189,248,0.16); color: var(--accent);
    }
    .time { font-size: 2.5rem; font-weight: 800; letter-spacing: 2px; font-variant-numeric: tabular-nums; }
    .lcd {
      margin-top: 14px; background: #14532d; color: #a7f3d0;
      border: 2px solid #0f291e; border-radius: 10px; padding: 10px 12px;
      font-family: monospace; font-size: 1rem; white-space: pre; line-height: 1.5;
    }
    .grid2 { display: grid; grid-template-columns: repeat(auto-fit, minmax(220px, 1fr)); gap: 12px; }
    .metric { background: #0f172a; border: 1px solid var(--border); border-radius: 12px; padding: 14px; }
    .metric .label { font-size: 0.85rem; color: var(--muted); }
    .metric .val { font-size: 2rem; font-weight: 700; margin: 4px 0; }
    .bar-bg { height: 8px; background: #1e293b; border-radius: 999px; overflow: hidden; margin-top: 8px; }
    .bar-fill { height: 100%; background: linear-gradient(90deg, #f59e0b, #22c55e, #38bdf8); width: 0%; transition: width .3s; }
    .row {
      display: flex; justify-content: space-between; align-items: center; gap: 12px;
      background: #0f172a; border: 1px solid var(--border); padding: 14px; border-radius: 12px;
    }
    .switch { position: relative; width: 52px; height: 28px; display: inline-block; }
    .switch input { opacity: 0; width: 0; height: 0; }
    .slider { position: absolute; inset: 0; background: #334155; border-radius: 999px; cursor: pointer; transition: .2s; }
    .slider:before {
      content: ""; position: absolute; width: 22px; height: 22px; left: 3px; bottom: 3px;
      background: #fff; border-radius: 50%; transition: .2s;
    }
    input:checked + .slider { background: var(--ok); }
    input:checked + .slider:before { transform: translateX(24px); }
    .controls { display: flex; gap: 8px; margin-top: 12px; flex-wrap: wrap; }
    input[type="time"] {
      flex: 1; min-width: 130px; background: #0f172a; border: 1px solid var(--border);
      color: var(--text); color-scheme: dark; padding: 10px; border-radius: 10px; font-size: 1rem;
    }
    button {
      border: none; border-radius: 10px; padding: 10px 16px;
      font-weight: 600; cursor: pointer; font-size: 0.9rem;
    }
    .btn-primary { background: var(--accent); color: #0f172a; }
    .btn-sec { background: #334155; color: var(--text); }
    .btn-danger { background: rgba(239,68,68,0.25); color: #fca5a5; border: 1px solid rgba(239,68,68,0.4); }
    .msg { margin-top: 10px; font-size: 0.85rem; color: var(--accent); min-height: 18px; }
  </style>
</head>
<body>
  <div class="wrap">
    <div class="card">
      <div class="head">
        <h2>ESP8266 디지털 시계</h2>
        <span class="pill" id="connPill">실시간 연결</span>
      </div>
      <div class="time" id="timeText">--:--:--</div>
      <div class="lcd" id="lcdPreview">--:--:--  ALM:ON
T:--.-C H:--.-%</div>
    </div>

    <div class="card">
      <div class="head">
        <h2>DHT11 온습도 센서</h2>
        <span class="pill" id="comfortPill">측정 중</span>
      </div>
      <div class="grid2">
        <div class="metric">
          <div class="label">현재 습도</div>
          <div class="val"><span id="humVal">--</span> %</div>
          <div class="bar-bg"><div class="bar-fill" id="humBar"></div></div>
        </div>
        <div class="metric">
          <div class="label">현재 온도</div>
          <div class="val"><span id="tempVal">--</span> °C</div>
        </div>
      </div>
    </div>

    <div class="card">
      <div class="head">
        <h2>알림 (부저) 제어</h2>
        <span class="pill" id="alarmPill">알림 켜짐</span>
      </div>
      <div class="row">
        <div>
          <div style="font-weight:600;">알림 활성화</div>
          <div style="font-size:0.8rem;color:#94a3b8;">설정한 시각에 부저 울림을 켜거나 끕니다.</div>
        </div>
        <label class="switch">
          <input type="checkbox" id="alarmToggle" />
          <span class="slider"></span>
        </label>
      </div>
      <div class="controls">
        <input type="time" id="alarmTime" value="07:30" />
        <button class="btn-primary" onclick="saveAlarm()">시각 저장</button>
        <button class="btn-sec" onclick="buzzer('test')">부저 테스트</button>
        <button class="btn-danger" onclick="buzzer('stop')">알림음 중지</button>
      </div>
      <div class="msg" id="toast"></div>
    </div>
  </div>

  <script>
    const $ = (id) => document.getElementById(id);
    let alarmDirty = false;
    let lastAlarmSaveAt = 0;
    function toast(t) { $('toast').textContent = t; setTimeout(() => $('toast').textContent = '', 2500); }

    async function refresh() {
      try {
        const res = await fetch('/api/status');
        const d = await res.json();
        $('timeText').textContent = d.time;
        $('humVal').textContent = Number(d.humidity).toFixed(1);
        $('tempVal').textContent = Number(d.temperature).toFixed(1);
        $('humBar').style.width = Math.min(100, Math.max(0, d.humidity)) + '%';

        const h = Number(d.humidity);
        $('comfortPill').textContent = h < 40 ? '건조' : (h <= 60 ? '쾌적' : '습함');

        if (Date.now() - lastAlarmSaveAt > 2000) {
          $('alarmToggle').checked = d.alarmEnabled;
          if (document.activeElement !== $('alarmTime') && !alarmDirty) $('alarmTime').value = d.alarmTime;
          $('alarmPill').textContent = d.isRinging ? '울리는 중!' : (d.alarmEnabled ? `켜짐 (${d.alarmTime})` : '꺼짐');
        }

        const r1 = `${d.time}  ${d.alarmEnabled ? 'ALM:ON ' : 'ALM:OFF'}`;
        const r2 = `T:${Number(d.temperature).toFixed(1)}C H:${Number(d.humidity).toFixed(1)}%`;
        $('lcdPreview').textContent = r1 + '\n' + r2;
      } catch (e) {
        $('connPill').textContent = '연결 끊김';
      }
    }

    $('alarmTime').addEventListener('input', () => { alarmDirty = true; });
    $('alarmTime').addEventListener('change', () => { alarmDirty = true; });

    async function saveAlarm() {
      lastAlarmSaveAt = Date.now();
      const body = new URLSearchParams({
        enabled: $('alarmToggle').checked ? '1' : '0',
        time: $('alarmTime').value
      });
      await fetch('/api/alarm', { method: 'POST', body });
      alarmDirty = false;
      lastAlarmSaveAt = Date.now();
      toast('알림 설정이 저장되었습니다.');
      refresh();
    }

    $('alarmToggle').addEventListener('change', saveAlarm);

    async function buzzer(action) {
      await fetch('/api/buzzer', { method: 'POST', body: new URLSearchParams({ action }) });
      toast(action === 'test' ? '부저 테스트 실행' : '알림음 중지됨');
      refresh();
    }

    refresh();
    setInterval(refresh, 1500);
  </script>
</body>
</html>
)rawliteral";

void sendCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

String getFormattedTime(int& hourOut, int& minOut, int& secOut) {
  time_t now = time(nullptr);
  struct tm* t = localtime(&now);
  hourOut = t->tm_hour;
  minOut = t->tm_min;
  secOut = t->tm_sec;

  char buf[9];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", hourOut, minOut, secOut);
  return String(buf);
}

void handleOptions() {
  sendCorsHeaders();
  server.send(204);
}

void handleRoot() {
  sendCorsHeaders();
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleStatus() {
  sendCorsHeaders();
  int h, m, s;
  String timeStr = getFormattedTime(h, m, s);

  char alarmBuf[6];
  snprintf(alarmBuf, sizeof(alarmBuf), "%02d:%02d", alarmHour, alarmMinute);

  String json = "{";
  json += "\"time\":\"" + timeStr + "\",";
  json += "\"humidity\":" + String(currentHumidity, 1) + ",";
  json += "\"temperature\":" + String(currentTemp, 1) + ",";
  json += "\"alarmEnabled\":" + String(alarmEnabled ? "true" : "false") + ",";
  json += "\"alarmTime\":\"" + String(alarmBuf) + "\",";
  json += "\"isRinging\":" + String(isRinging ? "true" : "false");
  json += "}";

  server.send(200, "application/json", json);
}

void handleAlarm() {
  sendCorsHeaders();
  if (server.hasArg("enabled")) {
    alarmEnabled = (server.arg("enabled") == "1" || server.arg("enabled") == "true");
    if (!alarmEnabled) {
      isRinging = false;
      noTone(BUZZER_PIN);
      digitalWrite(BUZZER_PIN, LOW);
    }
  }
  if (server.hasArg("time")) {
    String t = server.arg("time");
    int colonIdx = t.indexOf(':');
    if (colonIdx > 0) {
      alarmHour = constrain(t.substring(0, colonIdx).toInt(), 0, 23);
      alarmMinute = constrain(t.substring(colonIdx + 1).toInt(), 0, 59);
    }
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleBuzzer() {
  sendCorsHeaders();
  String action = server.arg("action");
  if (action == "test") {
    tone(BUZZER_PIN, 1800, 300);
  } else if (action == "stop") {
    isRinging = false;
    noTone(BUZZER_PIN);
    digitalWrite(BUZZER_PIN, LOW);
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  dht.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Connecting.");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected! IP: " + WiFi.localIP().toString());

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("IP:");
  lcd.print(WiFi.localIP());
  delay(2000);

  // 한국 표준시 (KST = UTC+9)
  configTime(9 * 3600, 0, "pool.ntp.org", "time.google.com");
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/alarm", HTTP_POST, handleAlarm);
  server.on("/api/alarm", HTTP_OPTIONS, handleOptions);
  server.on("/api/buzzer", HTTP_POST, handleBuzzer);
  server.on("/api/buzzer", HTTP_OPTIONS, handleOptions);
  server.begin();
}

void loop() {
  server.handleClient();

  unsigned long nowMs = millis();

  if (nowMs - lastSensorRead >= 2000) {
    lastSensorRead = nowMs;
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h)) currentHumidity = h;
    if (!isnan(t)) currentTemp = t;
  }

  if (nowMs - lastLcdUpdate >= 500) {
    lastLcdUpdate = nowMs;
    int h, m, s;
    String timeStr = getFormattedTime(h, m, s);

    lcd.setCursor(0, 0);
    lcd.print(timeStr);
    lcd.print("  ");
    lcd.print(alarmEnabled ? "ALM:ON " : "ALM:OFF");

    lcd.setCursor(0, 1);
    char row2[17];
    snprintf(row2, sizeof(row2), "T:%4.1fC H:%4.1f%%", currentTemp, currentHumidity);
    lcd.print(row2);

    if (alarmEnabled && h == alarmHour && m == alarmMinute && s == 0 && lastTriggeredMinute != m) {
      isRinging = true;
      lastTriggeredMinute = m;
    }
    if (m != alarmMinute) {
      lastTriggeredMinute = -1;
    }
  }

  if (isRinging && nowMs - lastBuzzerToggle >= 400) {
    lastBuzzerToggle = nowMs;
    buzzerState = !buzzerState;
    if (buzzerState) {
      tone(BUZZER_PIN, 1800);
    } else {
      noTone(BUZZER_PIN);
    }
  }
}
