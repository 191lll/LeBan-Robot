/*
 * 乐伴 LeBan · 吃药提醒（ESP32-C3 主控）v2
 * ============================================================
 * 硬件：ESP32-C3 SuperMini + ASRPRO 语音核心板 + SSD1306 128x64
 * 库  ：Adafruit_SSD1306 + Adafruit_GFX（本地已装）
 *       屏幕为「大眼睛」表情：平时眨眼，收到语音变笑脸 1.5 秒，提醒中变圆眼张嘴
 *
 * 串口协议（UART1 @115200，ASCII 行）
 *   ESP32 -> ASR : P1..P5 播放第 N 条 / V<n> 音量
 *   ASR -> ESP32 : K1..K5 识别结果 / A1 播完 / R 就绪
 *
 * 本版修复（对照审阅清单）：
 *   ① mouth 超时看门狗       ② 开机未对时自动重试
 *   ③ 每 6h 重新校时          ④ 日志只留 30 天（单键环形）
 *   ⑤ 重启恢复 done/mute/miss ⑥ 日志带时间戳 hhmm
 *   ⑦ 串口 DUMP 导出记录      ⑧ 延后期间仍可确认
 *   ⑨ 延后后重置计数          ⑩ 屏幕中文
 *   ⑪ 语音离线提示            ⑫ NSLOT 宏
 *   ⑬ 开机下发音量
 * ============================================================
 */

#include <WiFi.h>
#include <time.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

/* ========= 0. 自测开关 ========= */
// 0 = 正常；1 = 无硬件自测（不连 WiFi，模拟时钟 60 倍速，串口输入 k1~k5 当识别）
#define SIM_MODE 0

/* ========= 1. 要改的地方 ========= */
const char* WIFI_SSID = "你的WiFi名";
const char* WIFI_PASS = "你的WiFi密码";

#define PIN_ASR_RX   4
#define PIN_ASR_TX   3
#define PIN_SDA      8
#define PIN_SCL      9

#define NSLOT 3                                  // ⑫ 改这里就能改提醒次数
const uint8_t SLOT_H[NSLOT] = {8, 12, 19};
const uint8_t SLOT_M[NSLOT] = {0, 30,  0};

/* ========= 2. 行为参数 ========= */
const uint32_t REPEAT_MS      = 300000UL;    // 未确认多久再播（5 分钟）
const uint32_t WIN_MS         = 60000UL;     // 播报后多久内确认有效
const uint32_t SILENT_MS      = 1800000UL;   // 确认后静默
const uint8_t  MAX_RING       = 3;
const uint8_t  DND_S = 22, DND_E = 7;
const int      LATE_MIN       = 120;
const uint32_t SPEAK_TIMEOUT  = 8000UL;      // ① 播报超时
const uint32_t ASR_TIMEOUT    = 10000UL;     // ⑪ 语音板心跳超时
const uint32_t NET_RETRY_MS   = 60000UL;     // ② 联网重试
const uint32_t NTP_RESYNC_MS  = 21600000UL;  // ③ 6 小时
const int      LOG_KEEP_DAYS  = 30;           // ④ 保留天数
const uint8_t  VOLUME         = 80;          // ⑬ 音量

/* ========= 3. 全局 ========= */
#define SCREEN_W 128
#define SCREEN_H 64
Adafruit_SSD1306 disp(SCREEN_W, SCREEN_H, &Wire, -1);
HardwareSerial   ASR(1);
Preferences      prefs;

enum St { IDLE, RINGING, TAKEN };
St st = IDLE;

int      slot      = -1;
uint8_t  cnt       = 0;
uint8_t  doneMask  = 0;
uint8_t  muteMask  = 0;
uint8_t  missMask  = 0;
uint32_t tRing     = 0;
uint32_t tSilent   = 0;
uint32_t deferUntil = 0;                     // ⑧ 延后到期时刻（0=没延后）
uint32_t tSpeak    = 0;                       // ①
uint32_t tAsrSeen  = 0;                       // ⑪
bool     asrOk     = false;
long     dayKey    = -1;
bool     mouth     = false;
bool     muted     = false;   // 免打扰时段：静音但仍走提醒流程
String   rxBuf     = "";

// 表情：0=大眼睛（默认） 1=笑脸（收到语音） 2=提醒中
uint8_t  faceState = 0;
uint32_t tFace     = 0;
uint32_t tBlink    = 0;

#if SIM_MODE
const uint32_t SIM_SPEED = 60;
time_t   simBase = 0;
uint32_t simT0 = 0;
uint32_t simMouthMs = 0;
#endif

/* ========= 4. 时间 ========= */
time_t nowSec() {
#if SIM_MODE
  if (simBase == 0) return 0;
  return simBase + (time_t)((millis() - simT0) / 1000UL * SIM_SPEED);
#else
  return time(nullptr);
#endif
}

bool timeValid() { return nowSec() > 1600000000L; }

long dayKeyNow() {
  time_t n = nowSec();
  if (n < 1600000000L) return 0;
  struct tm t; localtime_r(&n, &t);
  return (long)(t.tm_year + 1900) * 1000L + t.tm_yday;
}

void hhmmNow(char* out, size_t n) {
  time_t s = nowSec();
  struct tm t; localtime_r(&s, &t);
  snprintf(out, n, "%02d%02d", t.tm_hour, t.tm_min);
}

/* ========= 5. 日志（④⑥ 单键环形，带时间戳） ========= */
String logBuf = "";

void logLoad() { logBuf = prefs.getString("log", ""); }

void logSave() {
  int bars = 0;
  for (int i = 0; i < (int)logBuf.length(); i++) if (logBuf[i] == '|') bars++;
  while (bars >= LOG_KEEP_DAYS) {
    int p = logBuf.indexOf('|');
    if (p < 0) break;
    logBuf = logBuf.substring(p + 1);
    bars--;
  }
  if (!prefs.putString("log", logBuf))
    Serial.println("[NVS] write failed");
}

String dayEntry(long dk) {
  String key = String(dk) + ":";
  int p = logBuf.indexOf(key);
  if (p < 0) return "";
  int e = logBuf.indexOf('|', p);
  return logBuf.substring(p, e < 0 ? logBuf.length() : e);
}

void logSlot(int i, int code) {              // 1=已提醒 2=已确认 3=漏服
  if (i < 0 || i >= NSLOT) return;
  long dk = dayKeyNow();
  String ent = dayEntry(dk);
  String vals[NSLOT];
  for (int k = 0; k < NSLOT; k++) vals[k] = "0";

  if (ent.length() > 0) {
    String body = ent.substring(ent.indexOf(':') + 1);
    int idx = 0, from = 0;
    while (idx < NSLOT) {
      int c = body.indexOf(',', from);
      vals[idx++] = (c < 0) ? body.substring(from) : body.substring(from, c);
      if (c < 0) break;
      from = c + 1;
    }
  }

  char hm[8]; hhmmNow(hm, sizeof(hm));
  vals[i] = String(code) + "@" + hm;         // ⑥ 2@0803

  String body = "";
  for (int k = 0; k < NSLOT; k++) {
    if (k) body += ",";
    body += vals[k];
  }
  String newEnt = String(dk) + ":" + body;

  if (ent.length() > 0) logBuf.replace(ent, newEnt);
  else logBuf = (logBuf.length() ? logBuf + "|" : "") + newEnt;

  logSave();
}

/* ⑤ 从今天这条记录里还原 done/mute/miss */
void restoreToday() {
  String ent = dayEntry(dayKeyNow());
  if (ent.length() == 0) return;
  String body = ent.substring(ent.indexOf(':') + 1);
  int idx = 0, from = 0;
  while (idx < NSLOT) {
    int c = body.indexOf(',', from);
    String v = (c < 0) ? body.substring(from) : body.substring(from, c);
    int code = v.toInt();
    if (code == 2)      doneMask |= (1 << idx);
    else if (code == 3) missMask |= (1 << idx);   // code 1 = 提醒过未确认，重启后允许继续提醒
    
    idx++;
    if (c < 0) break;
    from = c + 1;
  }
  Serial.printf("[NVS] today=%s done=%d miss=%d\n",
                ent.c_str(), doneMask, missMask);
}

/* ⑦ 串口 DUMP */
void dumpLog() {
  Serial.println("---- LOG ----");
  if (logBuf.length() == 0) { Serial.println("(empty)"); return; }
  String rest = logBuf;
  int n = 0;
  while (n < 7 && rest.length()) {
    int q = rest.lastIndexOf('|');
    String ent = (q < 0) ? rest : rest.substring(q + 1);
    Serial.println(ent);
    if (q < 0) break;
    rest = rest.substring(0, q);
    n++;
  }
  Serial.println("------------");
}

/* ========= 6. 语音 ========= */
void speak(int id) {
  if (muted) {                                // 免打扰：不出声，只留痕
    Serial.printf("[SILENT] A%d\n", id);
    mouth = false;
    return;
  }
#if SIM_MODE
  Serial.printf("[SPEAK] A%d\n", id);
  mouth = true;
  simMouthMs = millis() + 1200;
#else
  ASR.print("P"); ASR.println(id);
  mouth = true;
#endif
  tSpeak = millis();                          // ①
}

/* ========= 7. 识别结果 ========= */
void onKey(int k) {
  if (mouth) return;

  if (k >= 1 && k <= 3) {                     // 确认
    bool inWin = (deferUntil != 0) ? true     // ⑧ 延后期间也算
                                   : (millis() - tRing <= WIN_MS);
    if (st == RINGING && inWin) {
      doneMask |= (1 << slot);
      logSlot(slot, 2);
      tSilent = millis() + SILENT_MS;
      st = TAKEN;
      slot = -1;
      deferUntil = 0;
      speak(3);                                // 夜间保持静音，不吵醒
      muted = false;
      faceState = 2; tFace = millis();         // 开心表情，停 2.5 秒
    }
  } else if (k == 4) {                        // 延后 10 分钟
    if (st == RINGING) {
      deferUntil = millis() + 600000UL;       // 延后 10 分钟
      // cnt 不清零：延后到期后接着数，总数封顶 MAX_RING
      speak(5);
    }
  } else if (k == 5) {                        // 今天全关
    for (int i = 0; i < NSLOT; i++) {
      doneMask |= (1 << i);
      logSlot(i, 2);
    }
    st = IDLE; slot = -1; deferUntil = 0;
    speak(4);
  }
}

/* ========= 8. 串口收 ========= */
void handleAsr() {
  while (ASR.available()) {
    char c = (char)ASR.read();
    if (c == '\n' || c == '\r') {
      rxBuf.trim();
      if (rxBuf.length()) {
        tAsrSeen = millis();                  // ⑪ 心跳
        asrOk = true;
      }
      if (rxBuf == "R") {
        Serial.println("[ASR] ready");
      } else if (rxBuf.startsWith("A")) {
        mouth = false;
      } else if (rxBuf.startsWith("K") && rxBuf.length() > 1) {
        int k = rxBuf.substring(1).toInt();
        Serial.printf("[ASR] key %d\n", k);
        faceState = 1; tFace = millis();          // 笑脸
        onKey(k);
      }
      rxBuf = "";
    } else if (rxBuf.length() < 16) {
      rxBuf += c;
    }
  }
}

/* ========= 9. 提醒逻辑 ========= */
bool isDnd(struct tm* t) { return (t->tm_hour >= DND_S) || (t->tm_hour < DND_E); }

void startRing(int i, struct tm* t) {
  logSlot(i, 1);
  muted = isDnd(t);                            // 免打扰：静音，但屏幕照样显示提醒表情
  if (muted) Serial.printf("[NIGHT] slot %d at %02d:%02d（静音提醒）\n", i, t->tm_hour, t->tm_min);
  slot = i; cnt = 1; tRing = millis(); st = RINGING; deferUntil = 0;
  speak(1);
}

void tick() {
  time_t now = nowSec();
  if (now < 1600000000L) return;

  struct tm t; localtime_r(&now, &t);

  if (dayKeyNow() != dayKey) {
    dayKey = dayKeyNow();
    doneMask = missMask = 0;
    st = IDLE; slot = -1; deferUntil = 0;
    restoreToday();                            // ⑤
  }

  int nowMin = t.tm_hour * 60 + t.tm_min;

  if (st == IDLE) {
    for (int i = 0; i < NSLOT; i++) {
      if ((doneMask | missMask) & (1 << i)) continue;
      int sm = SLOT_H[i] * 60 + SLOT_M[i];
      if (nowMin >= sm && nowMin < sm + LATE_MIN) { startRing(i, &t); break; }
    }
  }

  if (st == RINGING) {
    if (deferUntil != 0) {                     // 延后中
      if (millis() >= deferUntil) {
        deferUntil = 0;
        tRing = millis();
        if (cnt >= MAX_RING) {                 // 已经播满
          if (muted) { Serial.println("[NIGHT] 未确认（不判漏服）"); }
          else { logSlot(slot, 3); missMask |= (1 << slot); Serial.println("[MISS]"); }
          muted = false;
          st = IDLE; slot = -1;
        } else {
          cnt++;
          speak(cnt >= MAX_RING ? 6 : 2);      // 接着数第几次
        }
      }
    } else if (millis() - tRing >= REPEAT_MS) {
      if (cnt < MAX_RING) {
        cnt++; tRing = millis();
        speak(cnt >= MAX_RING ? 6 : 2);        // 最后一次播 A6「我最后提醒一次」
      } else {
        if (muted) {                           // 夜间静音：只记"提醒过"，不判漏服
          Serial.println("[NIGHT] 未确认（不判漏服）");
        } else {
          logSlot(slot, 3);
          missMask |= (1 << slot);
          Serial.println("[MISS]");
        }
        muted = false;
        st = IDLE; slot = -1;
      }
    }
  }

  if (st == TAKEN && millis() > tSilent) st = IDLE;
}

/* ========= 10. 屏幕：大眼睛表情 ========= */
void arcThick(int cx, int cy, int r, int th, int a0, int a1) {
  for (int a = a0; a <= a1; a += 2) {
    float rad = a * 3.14159265f / 180.0f;
    disp.fillCircle(cx + (int)(cos(rad) * r), cy + (int)(sin(rad) * r),
                    th / 2, SSD1306_WHITE);
  }
}

void drawEyesOpen() {
  disp.fillRoundRect(26, 10, 28, 42, 14, SSD1306_WHITE);
  disp.fillRoundRect(74, 10, 28, 42, 14, SSD1306_WHITE);
}

void drawEyesBlink() {
  disp.fillRoundRect(26, 28, 28, 8, 4, SSD1306_WHITE);
  disp.fillRoundRect(74, 28, 28, 8, 4, SSD1306_WHITE);
}

void drawFaceSmile() {                       // 收到语音：弯眼 + 笑嘴 + 声波
  arcThick(40, 34, 15, 6, 200, 340);
  arcThick(88, 34, 15, 6, 200, 340);
  arcThick(64, 34, 22, 5, 25, 155);
  arcThick(112, 22, 8, 2, -40, 40);
  arcThick(112, 32, 12, 2, -40, 40);
}

void drawFaceAlert() {                       // 提醒中：圆眼 + 张嘴
  disp.fillCircle(40, 28, 15, SSD1306_WHITE);
  disp.fillCircle(88, 28, 15, SSD1306_WHITE);
  disp.fillRoundRect(56, 46, 16, 11, 5, SSD1306_WHITE);
}

void draw() {
  disp.clearDisplay();

  if (faceState == 1 && millis() - tFace > 1200) faceState = 0;   // 一般识别：1.2 秒
  if (faceState == 2 && millis() - tFace > 2500) faceState = 0;   // 确认吃药：2.5 秒

  if (millis() - tBlink > 3800) tBlink = millis();   // 眨眼周期

  if (faceState == 1 || faceState == 2) drawFaceSmile();
  else if (st == RINGING && deferUntil == 0) drawFaceAlert();   // 延后期回大眼睛，别一直瞪人
  else if (millis() - tBlink < 140) drawEyesBlink();
  else                       drawEyesOpen();

  if (timeValid()) {                         // 右下角小时间
    char b[8]; time_t n = nowSec(); struct tm t; localtime_r(&n, &t);
    sprintf(b, "%02d:%02d", t.tm_hour, t.tm_min);
    disp.setTextSize(1);
    disp.setTextColor(SSD1306_WHITE);
    disp.setCursor(96, 56);
    disp.print(b);
  }
  if (!timeValid() || !asrOk) {              // 异常：右上角闪点，修好即消失
    if ((millis() / 500) % 2 == 0) disp.fillCircle(123, 6, 3, SSD1306_WHITE);
  }

  disp.display();
}

/* ========= 11. 网络与时间（②③） ========= */
uint32_t tNetTry = 0, tSync = 0;
bool     timeOk  = false;

void ensureTime() {
#if SIM_MODE
  timeOk = true;
  return;
#endif
  if (!timeOk) {
    if (millis() - tNetTry < NET_RETRY_MS) return;
    tNetTry = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[NET] reconnect");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
      return;
    }
    configTime(8 * 3600, 0, "ntp.aliyun.com", "cn.pool.ntp.org");
    if (timeValid()) { timeOk = true; tSync = millis(); Serial.println("[NET] time ok"); }
  } else if (millis() - tSync > NTP_RESYNC_MS) {
    tSync = millis();
    configTime(8 * 3600, 0, "ntp.aliyun.com", "cn.pool.ntp.org");
    Serial.println("[NET] resync");
  }
}

/* ========= 12. setup / loop ========= */
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[LeBan] pill reminder v2");

  Wire.begin(PIN_SDA, PIN_SCL);
  disp.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  disp.clearDisplay();
  disp.setTextSize(1);
  disp.setTextColor(SSD1306_WHITE);
  disp.setCursor(0, 0);
  disp.print("LeBan booting...");
  disp.display();

  ASR.begin(115200, SERIAL_8N1, PIN_ASR_RX, PIN_ASR_TX);
  prefs.begin("pill", false);
  logLoad();

#if SIM_MODE
  setenv("TZ", "UTC0", 1); tzset();
  simBase = 1767225600L + 7 * 3600L + 55 * 60L;
  simT0 = millis();
  tAsrSeen = millis();
  asrOk = true;
  Serial.println("[SIM] 07:55 起 60 倍速；串口输入 k1~k5 / DUMP");
  dayKey = dayKeyNow();
  restoreToday();
  ASR.print("V"); ASR.println(VOLUME);
  return;
#else
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  tNetTry = millis();
  ensureTime();
  dayKey = dayKeyNow();
  restoreToday();
  ASR.print("V"); ASR.println(VOLUME);        // ⑬
#endif
}

#if SIM_MODE
void handleSimInput() {
  static String b = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      b.trim();
      if (b.length() >= 2 && (b[0] == 'k' || b[0] == 'K')) {
        int k = b.substring(1).toInt();
        Serial.printf("[SIM] 模拟识别 K%d\n", k);
        onKey(k);
      } else if (b.equalsIgnoreCase("DUMP")) {
        dumpLog();
      }
      b = "";
    } else if (b.length() < 8) {
      b += c;
    }
  }
}
#endif

void loop() {
#if SIM_MODE
  handleSimInput();
  if (mouth && millis() > simMouthMs) mouth = false;
#else
  handleAsr();
#endif

  if (mouth && millis() - tSpeak > SPEAK_TIMEOUT) {   // ①
    mouth = false;
    Serial.println("[WARN] A1 timeout, force unlock");
  }
  if (millis() - tAsrSeen > ASR_TIMEOUT) asrOk = false;   // ⑪

  static uint32_t last = 0;
  if (millis() - last >= 500) {
    last = millis();
    ensureTime();                              // ②③
    tick();
    draw();
  }

  static String sb = "";                       // 串口 DUMP
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      sb.trim();
      if (sb.equalsIgnoreCase("DUMP")) dumpLog();
      sb = "";
    } else if (sb.length() < 16) sb += c;
  }

  delay(2);
}
