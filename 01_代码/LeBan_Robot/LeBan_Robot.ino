/* ================================================
 * 乐伴 LeBan  v3.6-gesture
 * ESP32-C3 + SSD1306 OLED + 双N20电机 + 语音模块 + 手势传感器 + WiFi调试面板
 * ------------------------------------------------
 *   - NTP网络校时(ntp.ntsc.ac.cn): AP+STA双模式, 联网自动校准
 *   - 可配置时间表: 默认 9:00/13:00/20:00吃药 15:00活动 21:00晚安
 *     (网页/串口可改, 存NVS断电不丢, 最多8项)
 *   - 待机时钟轮换: 笑脸10秒 -> 整屏数码管大时钟40分钟 -> 循环往复
 *   - 角标时间贯穿: 除笑脸外, 提醒/回应表情左上角都叠加当前HH:MM
 *   - 串口命令: T吃药 K拍击 N校时 C大时钟 F/B/L/R/S行驶 1-6逐个看表情
 *     M静音开关 V试播语音 D打印时间表 Q免打扰开关 E读电量 P打印统计 X模拟低电量
 *   - 网页全中文按钮 + 行驶转速滑块可调(80~240, 存NVS断电不丢)
 *     + 提醒时间表编辑 + 夜间免打扰设置 + 语音试播 + 静音开关 + 电量显示
 *     + 提醒互动统计(今日提醒/确认次数 + 漏接记录, 子女/护工照护闭环)
 *   - 开机LeBan字标 + 眨眼开机动画
 *   - 统一角色脸六表情: 笑脸/吃药/活动/晚安/星星眼/爱心眼,
 *     全部共用同一双大眼, 低速轻量动效; 待机眨眼/张望/呼吸/歪头
 *   6种语义表情 / 四重提醒(语音+图标+表情+晃动, 仅吃药晃动;
 *   重试1.5Hz慢闪; 活动/晚安帧动画) / 遗忘保护1/3/5分钟 /
 *   拍击/语音/悬停三通道确认 + 隔空手势确认(GY-9960, 悬停=确认/撒娇;
 *   方向手势可选, 仿版模块不可用) + 确认回应语音("好的", UART GPIO20发OK命令) /
 *   离线剧本对话(语音模块词条对, 待机说话=撒娇回应) /
 *   长按3秒静音(仅待机态) / 语音先行错峰防掉压 /
 *   夜间免打扰(仅视觉提醒, 默认关闭) / 低电量检测(GPIO0分压) /
 *   答辩自动演示 / 网页调试 / 电机软启动 / 掉电防护
 * ------------------------------------------------
 * 接线:
 *   左电机 INT1=GPIO3 INT2=GPIO2
 *   右电机 INT3=GPIO1 INT4=GPIO21 (原GPIO0为strapping脚, 已弃用)
 *   OLED   SDA=GPIO8 SCL=GPIO9 (I2C 0x3C)
 *   拍击按键 GPIO4 <-> GND  (无按键时内部上拉, 不影响运行)
 *   ASR-PRO语音模块(天问Block编程, 单线触发+UART报时):
 *     吃药=GPIO5->PA0 活动=GPIO6->PA1 晚安=GPIO7->PA2 (低电平脉冲150ms触发)
 *     报时TX=GPIO20 -> 模块RX(PB_6), UART 9600, 每秒发"HHMM\n"; 确认回应"好的"同为OK\n帧
 *     识别输出 PA6 -> GPIO10 (老人说"知道了"=确认, 内部上拉输入)
 *   手势传感器 GY-9960(APDS-9960): 挂OLED同一I2C总线(0x39), 探头朝前
 *   电源: 两节18640并联(3.7V标称) -> 升压模块5V -> ESP32/语音板; 电机经驱动板
 *   电池分压采样 -> GPIO0 (100k+100k分压比2:1进ADC, 待机时读电压)
 * 热点: DeskRobot  密码 12345678  页面: http://192.168.4.1
 * ================================================ */

#include <Wire.h>
#include <math.h>
#include <WiFi.h>
#include <WebServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <Preferences.h>   // 纠偏值/转速存NVS闪存, 掉电不丢
#include <SparkFun_APDS9960.h>   // 手势传感器(隔空确认/撒娇, 挂I2C总线地址0x39)
#include <esp_task_wdt.h>        // 任务看门狗(loop卡死自动重启)
#include <esp_wifi.h>            // 读 AP 已连客户端 RSSI(串口 W 诊断信号强度)
SparkFun_APDS9960 apds;
bool gestureOK = false;          // 传感器未检测到时自动停用手势, 不影响其余功能
bool dirGestureOK = false;       // 方向手势(需正版APDS-9960)
bool proxOK = false;             // 接近/悬停感应(仿版模块通常可用)

// ---------------- 引脚 ----------------
#define IN1 3
#define IN2 2
#define IN3 1
#define IN4 20          // 【2026-11-27 互换】原 21: GPIO21 是 UART0 TX, bootloader 会输出启动日志导致电机上电乱转; GPIO20 为 UART0 RX(纯输入)不会输出
#define TAP_PIN 4         // 拍击按键
#define OLED_SDA 8
#define OLED_SCL 9
byte oledAddr = 0x3C;
bool screenOK = false;

// ---------------- 语音模块 (单线触发 + UART报时, ASR-PRO离线语音模块, 天问Block编程) ----------------
// 触发线: ESP32拉低150ms后释放 -> 模块播对应词条(吃药/活动/晚安), 平时保持高
// 确认线: 老人说"知道了", 模块识别输出脚拉低 -> 与按键/网页共用同一条确认路径
// 报时线: GPIO20=UART TX -> 模块RX, 每秒发 HHMM\n, 模块缓存后按"现在几点"播报
#define VP_MED    5      // 吃药词条触发
#define VP_ACT    6      // 活动词条触发
#define VP_SLEEP  7      // 晚安词条触发
#define VP_RESP   21     // 【2026-11-27 互换】原 20: 与 IN4 对调; 20 做电机 PWM, 21 本就是 UART0 TX 更适合发报时帧
#define VP_ACK    10     // 语音识别输出(输入, 复用strapping保护的INPUT_PULLUP)
#define VP_TRIG_MS      150    // 触发脉冲宽度(ASR-PRO单线触发一般100~200ms)
#define VOICE_FIRST_MS  5000   // 主动提醒: 语音先播, 留5秒给老人反应(拍击确认), 没反应才开始晃动吸引
#define ASR_TIME_BAUD   9600   // 报时串口波特率(模块端须一致)
#define ASR_TIME_MS     1000   // 时间帧发送间隔(1秒, 负载约4字节/秒)

// ---------------- PWM / 速度 ----------------
#define PWM_FREQ 1000
#define PWM_RES 8
#define SPEED_MIN 80      // 转速滑块下限(必须大于START_PWM)
#define SPEED_MAX 240     // 转速滑块上限
int maxSpeed = 180;       // 网页调试行驶力度(网页滑块可调, 存NVS)
#define START_PWM 70      // 越过蜗轮蜗杆自锁区
#define SOFT_STEP 8
#define SOFT_DELAY 12
#define DOWN_STEP 12

// ---------------- 演示开关 ----------------
// demoEnabled=true 上电自动演示(答辩用, 时间压缩); 网页可随时暂停/开启
// false=按真实时钟9/15/21点触发
bool demoEnabled = false;
bool webHold = false;                   // 网页/串口手动触发时=按住当前状态不放, 直到下一条命令
#define DEMO_BOOT_MS  3000   // 开机后多久开始演示
#define DEMO_GAP_MS   25000  // 每轮提醒间隔: 笑脸10秒+大时钟15秒(40分钟的演示压缩)
// 遗忘重试: 真实1/3/5分钟; 演示6/10/15秒
const uint32_t retryReal[3] = { 60000UL, 180000UL, 300000UL };
const uint32_t retryDemo[3] = { 6000UL,  10000UL, 15000UL };
#define REMIND_MS  5000     // 每次提醒持续5秒(与商家版一致)

// ---------------- 方向 ----------------
enum { MOT_NONE, MOT_FWD, MOT_BACK, MOT_LEFT, MOT_RIGHT };   // 加MOT_前缀: 避免与SparkFun_APDS9960库的DIR_*全局枚举撞名

// ---------------- OLED 显存 ----------------
uint8_t buf[1024];
void clearBuf() { memset(buf, 0, 1024); }
void px(int x, int y) {
  if (x < 0 || x > 127 || y < 0 || y > 63) return;
  buf[(y / 8) * 128 + x] |= (1 << (y & 7));
}
void fillRect(int x, int y, int w, int h, int c) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      if (c) px(x + i, y + j);
      else {
        int xx = x + i, yy = y + j;
        if (xx < 0 || xx > 127 || yy < 0 || yy > 63) continue;
        buf[(yy / 8) * 128 + xx] &= ~(1 << (yy & 7));
      }
    }
}
void drawLine(int x0, int y0, int x1, int y1) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  while (1) {
    px(x0, y0);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
void pxBlack(int x, int y) {   // 清像素(黑), 用于挖黑缝
  if (x < 0 || x > 127 || y < 0 || y > 63) return;
  buf[(y / 8) * 128 + x] &= ~(1 << (y & 7));
}
void drawLineBlack(int x0, int y0, int x1, int y1) {   // 黑色画线
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  while (1) {
    pxBlack(x0, y0);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
void fillCircle(int cx, int cy, int r, int c) {
  for (int dy = -r; dy <= r; dy++) {
    int dx = (int)sqrt((float)(r * r - dy * dy));
    fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}
void fillEllipse(int cx, int cy, int rx, int ry, int c) {   // 横椭圆, 大口用
  for (int dy = -ry; dy <= ry; dy++) {
    int dx = (int)(rx * sqrt(1.0f - (float)(dy * dy) / (float)(ry * ry)));
    fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

void oledCmd(uint8_t c) {
  Wire.beginTransmission(oledAddr);
  Wire.write(0x00); Wire.write(c);
  Wire.endTransmission();
}
void initOLED() {
  uint8_t cmds[] = {0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
    0x20,0x00,0xA1,0xC8,0xDA,0x12,0x81,0x9F,0xD9,0xF1,0xDB,0x40,0xA4,0xA6,0xAF};
  // 0x81 0x9F: 对比度从默认0xCF降到0x9F, 减少OLED刷新电流尖峰, 防单电池brownout
  for (int i = 0; i < 25; i++) oledCmd(cmds[i]);
}
void oledCmd3(uint8_t a, uint8_t b, uint8_t c) {   // 3 条命令合并成 1 次 I2C 事务(原来要 3 次)
  Wire.beginTransmission(oledAddr);
  Wire.write(0x00);
  Wire.write(a); Wire.write(b); Wire.write(c);
  Wire.endTransmission();
}
void showOLED() {
  if (!screenOK) return;   // 屏幕已判离线: 直接跳过。否则每帧 24 次事务 × 25ms 超时最长卡 600ms, 会拖死主循环
  static uint8_t writeFail = 0;
  uint8_t bad = 0;
  for (int p = 0; p < 8; p++) {
    oledCmd3(0xB0 + p, 0x00, 0x10);              // 页地址 + 列地址低/高, 一次发完
    for (int half = 0; half < 2; half++) {
      int base = p * 128 + half * 64;
      // 单次干扰会导致"半页新半页旧"看起来像乱码, 所以失败重试一次再放过
      bool ok = false;
      for (int retry = 0; retry < 2 && !ok; retry++) {
        Wire.beginTransmission(oledAddr);
        Wire.write(0x40);
        for (int c = 0; c < 64; c++) Wire.write(buf[base + c]);
        ok = (Wire.endTransmission() == 0);
      }
      if (!ok) bad++;
    }
  }
  // 16 个半页全失败说明屏幕不在了, 连 2 帧即判离线, 不必等热插检测的 3 次×2 秒
  if (bad >= 16) {
    if (++writeFail >= 2) { screenOK = false; writeFail = 0; Serial.println("[OLED] 写入连续失败, 判离线"); }
  } else writeFail = 0;
}
void oledNormal()  { oledCmd(0xA6); }   // 正常显示
void oledInvert()  { oledCmd(0xA7); }   // 反色(重试慢闪用)

// ==================== 软时钟 (millis兜底, NTP后续接入) ====================
int sysHour = 8, sysMinute = 0;
unsigned long lastMinuteTick = 0;
bool timeDirty = false;   // 分钟跳变标志(声明在此, tickClock 与 idleFaceTick 都在其后)
bool hourChime = false;   // 整点到达标志: tickClock 置位, voiceTick 消费(那时 voiceMuted 已可见)

void tickClock(unsigned long now) {
  if (now - lastMinuteTick >= 60000) {
    lastMinuteTick = now;
    sysMinute++;
    if (sysMinute >= 60) { sysMinute = 0; sysHour = (sysHour + 1) % 24; hourChime = true; }   // 整点到达, voiceTick 发报时帧
    timeDirty = true;   // 分钟跳变: 通知待机脸重画一帧刷新右下角时间
  }
}

// ==================== 时间显示 (5x7点阵数字) ====================
// 整屏大时钟(待机轮换用) + 定时提醒时表情左上角的角标时间
bool gCorner = false;    // true=在提醒表情左上角叠加当前HH:MM
const uint8_t DIG7[11][7] = {          // 0-9 和冒号
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},  // 0
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},  // 1
  {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},  // 2
  {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},  // 3
  {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},  // 4
  {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},  // 5
  {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},  // 6
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},  // 7
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},  // 8
  {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},  // 9
  {0x00,0x04,0x00,0x00,0x04,0x00,0x00},  // :
};
const uint8_t* glyphOf(char c) {
  if (c >= '0' && c <= '9') return DIG7[c - '0'];
  if (c == ':') return DIG7[10];
  return nullptr;
}
void drawGlyph(int x0, int y0, const uint8_t* g, int s) {   // s=放大倍数
  for (int r = 0; r < 7; r++)
    for (int b = 0; b < 5; b++)
      if (g[r] & (0x10 >> b)) fillRect(x0 + b * s, y0 + r * s, s, s, 1);
}
void stampCornerTime() {               // 左上角小时间(1倍, 提醒表情用)
  char t[6];
  snprintf(t, sizeof(t), "%02d:%02d", sysHour, sysMinute);
  for (int i = 0; t[i]; i++) {
    const uint8_t* g = glyphOf(t[i]);
    if (g) drawGlyph(i * 6, 0, g, 1);
  }
}
// stampCornerTimeBR 已撤销: 时间统一放左上角, 待机脸靠缩眼眶+下移让出顶部空间
// 7段数码管字形 (a b c d e f g -> 0x40..0x01), 大时钟整屏用
const uint8_t SEG7DIG[11] = {        // 0-9 和冒号
  0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x6F, 0x00
};
void drawSeg7(int x0, int yo, char c) {   // 单个数码管字符 24x48, 笔画粗8
  const int DW = 24, DH = 48, DT = 8;
  if (c == ':') {
    fillRect(x0 + 2, yo + 10, 8, 8, 1);
    fillRect(x0 + 2, yo + 30, 8, 8, 1);
    return;
  }
  if (c < '0' || c > '9') return;
  uint8_t m = SEG7DIG[c - '0'];
  if (m & 0x40) fillRect(x0 + 2, yo, DW - 4, DT, 1);                        // a 上
  if (m & 0x20) fillRect(x0 + DW - DT, yo + 2, DT, DH / 2 - 4, 1);          // b 右上
  if (m & 0x10) fillRect(x0 + DW - DT, yo + DH / 2 + 2, DT, DH / 2 - 4, 1); // c 右下
  if (m & 0x08) fillRect(x0 + 2, yo + DH - DT, DW - 4, DT, 1);              // d 下
  if (m & 0x04) fillRect(x0, yo + DH / 2 + 2, DT, DH / 2 - 4, 1);           // e 左下
  if (m & 0x02) fillRect(x0, yo + 2, DT, DH / 2 - 4, 1);                    // f 左上
  if (m & 0x01) fillRect(x0 + 2, yo + DH / 2 - DT / 2, DW - 4, DT, 1);      // g 中
}
void drawClockBig() {                  // 整屏大时钟(数码管风格, 占满整屏)
  clearBuf();
  char t[6];
  snprintf(t, sizeof(t), "%02d:%02d", sysHour, sysMinute);
  int x = (128 - (24 * 4 + 12 + 3 * 4)) / 2;   // 4数字x24 + 冒号12 + 4间隔x3 = 120宽
  for (int i = 0; t[i]; i++) {
    drawSeg7(x, 8, t[i]);
    x += (t[i] == ':') ? 12 : 24;
    x += 3;
  }
  showOLED();
}

// ==================== 统一角色脸 (待机/开心/撒娇) ====================
// 所有表情共用这双大眼和嘴; yOff=整体上下1px呼吸, tilt=左右眼错位模拟歪头
int exprFrame = -1;            // 当前表情动画帧, -1=下一轮强制重画
void drawEyeSized(int ex, int ey, int ew, int eh, int dx, int dy, bool blink, int pupil = 10, int lid = 0) {
  if (blink) { fillRect(ex, ey + eh / 2 - 4, ew, 8, 1); return; }   // 闭眼条(加厚)
  fillRect(ex, ey, ew, eh, 1);                                       // 眼白
  fillRect(ex + ew / 2 - pupil / 2 + dx, ey + eh / 2 - pupil / 2 + dy, pupil, pupil, 0);   // 瞳孔
  if (lid > 0) fillRect(ex, ey, ew, lid, 0);                         // 上眼皮压下
}
// drawEyeHappy 已废弃删除: 笑脸统一改用 4px 粗笔 drawEyeHappyBold
void drawMouthFlat(int yOff) {
  drawLine(54, 52 + yOff, 74, 52 + yOff);
  drawLine(54, 53 + yOff, 74, 53 + yOff);
}
void drawMouthSmile(int yOff, bool big) {
  if (big) {
    drawLine(48, 48 + yOff, 64, 58 + yOff);
    drawLine(64, 58 + yOff, 80, 48 + yOff);
    drawLine(48, 49 + yOff, 64, 59 + yOff);
    drawLine(64, 59 + yOff, 80, 49 + yOff);
  } else {
    drawLine(54, 50 + yOff, 64, 56 + yOff);
    drawLine(64, 56 + yOff, 74, 50 + yOff);
    drawLine(54, 51 + yOff, 64, 57 + yOff);
    drawLine(64, 57 + yOff, 74, 51 + yOff);
  }
}
void drawMouthSmileBold(int yOff) {   // 4px 粗开心笑(吃药结尾/大笑脸共用), 必须定义在 drawIdleFace 之前
  for (int o = 0; o < 4; o++) {
    drawLine(54, 50 + o + yOff, 64, 56 + o + yOff);
    drawLine(64, 56 + o + yOff, 74, 50 + o + yOff);
  }
}
void drawCheeks(int yOff) {   // 两个 2x2 脸颊点
  fillRect(22, 52 + yOff, 2, 2, 1);
  fillRect(102, 52 + yOff, 2, 2, 1);
}
void drawIdleFace(int mood, int dx, int dy, bool blink, int yOff, int tilt, bool cheeks, int lid, bool showTime) {
  clearBuf();
  if (mood == 1) {                  // 笑脸统一用4px粗笔(原2px太软, 与吃药结尾不一致)
    drawEyeHappyBold(18, 8 + yOff, 28);
    drawEyeHappyBold(82, 8 + yOff, 28);
    drawMouthSmileBold(yOff);
  } else {
    drawEyeSized(12, 8 + yOff + tilt, 36, 40, dx, dy, blink, 12, lid);   // 眼眶 48→40、下移到 y=8: 顶部 8px 让给左上角时间
    drawEyeSized(80, 8 + yOff - tilt, 36, 40, dx, dy, blink, 12, lid);
    drawMouthFlat(yOff);
  }
  if (cheeks) drawCheeks(yOff);
  if (showTime) stampCornerTime();       // 待机: 左上角显示当前时间(与其他表情统一)
  showOLED();
}
void drawEyes(int mood, int dx, int dy, bool blink) {   // 旧接口: 首帧/开机眨眼用
  drawIdleFace(mood, dx, dy, blink, 0, 0, false, 0, false);
}

// 开机字标 LeBan (标准5x7字库, 4倍放大, 居中占满)
void drawLogo() {
  clearBuf();
  // Adafruit glcdfont 经典5x7标准字库 (列扫描, bit0=顶行); 小写按x高度排版
  static const uint8_t FONT[5][5] = {
    {0x7F,0x40,0x40,0x40,0x40},  // L
    {0x38,0x54,0x54,0x54,0x18},  // e  上弧+中横, 下方右侧开口
    {0x7F,0x49,0x49,0x49,0x36},  // B
    {0x20,0x54,0x54,0x54,0x78},  // a  封闭碗形+右竖
    {0x7C,0x04,0x04,0x04,0x78},  // n
  };
  const int s = 4;                 // 4倍放大: 每字20x28
  const int gw = 5 * s;            // 字宽20
  const int gh = 7 * s;            // 字高28
  const int adv = 23;              // 字间距3像素
  const int x0 = (128 - (4 * adv + gw)) / 2;   // 整串水平居中
  const int y0 = (64 - gh) / 2;                 // 垂直居中
  for (int c = 0; c < 5; c++)
    for (int col = 0; col < 5; col++)
      for (int row = 0; row < 7; row++)
        if (FONT[c][col] & (1 << row))
          fillRect(x0 + c * adv + col * s, y0 + row * s, s, s, 1);
  showOLED();
}

// ==================== 统一角色脸语义表情 ====================
void fillHeart(int cx, int cy, int r) {   // 两圆 + 横向扫描收尖
  int cr = r / 2 + 1;
  fillCircle(cx - r / 2, cy - r / 3, cr, 1);
  fillCircle(cx + r / 2, cy - r / 3, cr, 1);
  for (int y = -2; y <= r - 2; y++) {
    int hw = r - 2 - y;
    if (hw > 0) fillRect(cx - hw, cy + y, 2 * hw, 1, 1);
  }
}
void drawSparkle(int cx, int cy, int r) {   // 凹边4角星, 像闪光而不是叉
  for (int y = -r; y <= r; y++) {
    int t = r - abs(y);
    int hw = (t * t) / r;
    if (hw > 0) fillRect(cx - hw, cy + y, 2 * hw, 1, 1);
  }
  for (int x = -r; x <= r; x++) {
    int t = r - abs(x);
    int hh = (t * t) / r;
    if (hh > 0) fillRect(cx + x, cy - hh, 1, 2 * hh, 1);
  }
  fillRect(cx - 2, cy - 2, 5, 5, 1);
}
void drawEyeSleep(int ex, int ey, bool moreClosed) {
  const int EW = 32, EH = 42;
  int barH = moreClosed ? 12 : 10;
  int barY = ey + EH / 2 - barH / 2;
  fillRect(ex, barY, EW, barH, 1);   // 闭眼横条, moreClosed 更厚
  fillCircle(ex, barY + barH / 2, barH / 2, 1);          // 两端做圆, 像眼睑
  fillCircle(ex + EW - 1, barY + barH / 2, barH / 2, 1);
}
void drawEyeHeart(int cx, int cy, bool big) {
  fillHeart(cx, cy, big ? 13 : 11);
}
void drawEyeSparkle(int cx, int cy, bool big) {
  drawSparkle(cx, cy, big ? 13 : 11);
}
void drawZ(int x, int y) {
  drawLine(x, y, x + 12, y);
  drawLine(x + 12, y, x, y + 10);
  drawLine(x, y + 10, x + 12, y + 10);
}
void drawSmallStar(int x, int y) {
  px(x + 1, y); px(x, y + 1); px(x + 1, y + 1); px(x + 2, y + 1); px(x + 1, y + 2);
}
void fillCapsule(int cx, int cy, int len, int r, int c) {   // 胶囊: 左右圆 + 中间矩形
  fillCircle(cx - len / 2, cy, r, c);
  fillCircle(cx + len / 2, cy, r, c);
  fillRect(cx - len / 2, cy - r, len + 1, 2 * r + 1, c);
}
void drawPill(int cx, int cy, int w, int h) {   // 白药体 + 1px 黑描边 + 2px 接缝
  int r = h / 2;
  int seg = w - 2 * r;
  fillCapsule(cx, cy, seg + 2, r + 1, 0);
  fillCapsule(cx, cy, seg, r, 1);
  drawLineBlack(cx, cy - r, cx, cy + r);
  drawLineBlack(cx + 1, cy - r, cx + 1, cy + r);
}
void drawMouthOpen() {   // 大半圆: 椭圆下移, 只露上大半圆
  fillEllipse(64, 64, 38, 25, 1);
  fillEllipse(64, 64, 37, 24, 0);
}
void drawMouthHalf() {   // 半张: 小一号的同款大半圆
  fillEllipse(64, 66, 28, 19, 1);
  fillEllipse(64, 66, 27, 18, 0);
}
void drawEyeHappyBold(int ex, int ey, int ew) {   // 吃药结尾的开心眯眼, 4px 粗
  for (int o = 0; o < 4; o++) {
    drawLine(ex, ey + 22 + o, ex + ew / 2 - 1, ey + 6 + o);
    drawLine(ex + ew / 2 - 1, ey + 6 + o, ex + ew - 1, ey + 22 + o);
  }
}
void drawMedFace(int f) {   // 吃药: 12帧加细, 药从右下慢慢送进嘴
  clearBuf();
  static const int8_t PX[10] = {106, 100, 94, 88, 82, 76, 72, 68, 64, 64};
  static const int8_t PY[10] = {57, 56, 56, 56, 56, 55, 55, 55, 56, 56};
  static const int8_t EDX[12] = {7, 6, 5, 4, 3, 2, 1, 1, 0, 0, 0, 0};
  static const int8_t EDY[12] = {3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 6, 6};
  if (f >= 11) {
    drawEyeHappyBold(18, 8, 28);
    drawEyeHappyBold(82, 8, 28);
    drawMouthSmileBold(0);
  } else {
    drawEyeSized(18, 8, 28, 28, EDX[f], EDY[f], false);
    drawEyeSized(82, 8, 28, 28, EDX[f], EDY[f], false);
    if (f <= 2) drawMouthSmile(0, false);
    else if (f <= 4) drawMouthHalf();
    else if (f <= 9) drawMouthOpen();
    else drawMouthHalf();                 // f10: 闭嘴收尾
    if (f <= 9) drawPill(PX[f], PY[f], 30, 13);
  }
  if (gCorner) stampCornerTime();
  showOLED();
}
void drawSleepFace(int f) {   // 晚安: 闭眼条 + Z字漂移 + 星星闪烁
  clearBuf();
  int yOff = (f == 1) ? 1 : 0;
  drawEyeSleep(16, 8 + yOff, f == 2);
  drawEyeSleep(80, 8 + yOff, f == 2);
  drawLine(58, 54 + yOff, 70, 54 + yOff);
  drawLine(58, 55 + yOff, 70, 55 + yOff);
  drawZ(90 + f * 6, 10 - f * 4);
  if (f == 1) drawSmallStar(24, 10);
  else if (f == 2) drawSmallStar(116, 50);
  if (gCorner) stampCornerTime();
  showOLED();
}
void faceTransit() {   // 切换过场: 两帧眼睑收紧, 位置与待机/提醒的眼睛区域对齐, 避免单帧闪现的突兀
  if (!screenOK) return;
  for (int8_t i = 0; i < 2; i++) {
    clearBuf();
    int h = (i == 0) ? 22 : 12;            // 眼睑 22px -> 12px 收拢
    int y = 26 - h / 2;
    fillRect(14, y, 34, h, 1);
    fillRect(80, y, 34, h, 1);
    showOLED();
    delay(30);
  }
}
void drawMissFace(int f) {   // 漏接: 眼睑下垂 + 瞳孔下移 + 嘴角下弯 + 泪滴
  clearBuf();
  int yOff = f ? 1 : 0;
  drawEyeSized(18, 8 + yOff, 28, 30, 0, 7, false, 10, 17);   // lid=17: 上眼皮压掉大半
  drawEyeSized(82, 8 + yOff, 28, 30, 0, 7, false, 10, 17);
  drawLine(54, 57 + yOff, 64, 51 + yOff);                    // 倒V: 嘴角向下
  drawLine(64, 51 + yOff, 74, 57 + yOff);
  drawLine(54, 58 + yOff, 64, 52 + yOff);
  drawLine(64, 52 + yOff, 74, 58 + yOff);
  fillRect(30, 44 + yOff + f * 2, 4, 6, 1);                  // 左眼下方泪滴, 两帧下移
  if (gCorner) stampCornerTime();
  showOLED();
}
void drawSleepyFace(int f) {   // 犯困(低电量): 形状不变, 整体放大1.25倍, 眼珠固定不动
  clearBuf();
  int lid = f ? 33 : 29;                 // 两帧只动眼皮(比例同原版), 眼珠坐标不变
  drawEyeSized(12, 12, 40, 42, 0, 15, false, 10, lid);   // 40x42, 中心 x=32/96 与平常脸一致; 瞳孔 10px 小一点
  drawEyeSized(76, 12, 40, 42, 0, 15, false, 10, lid);
  drawLine(54, 58, 74, 58);              // 短平嘴, 同步加宽下移
  drawLine(54, 59, 74, 59);
  if (gCorner) stampCornerTime();
  showOLED();
}
void drawRespondFace(int f, bool star) {   // 点赞/爱心: 星星眼或爱心眼 + 1px 弹跳(两个函数已合并)
  clearBuf();
  int yOff = f ? 1 : 0;
  if (star) {
    drawEyeSparkle(32, 30 + yOff, f == 0 ? 13 : 11);
    drawEyeSparkle(96, 30 + yOff, f == 0 ? 11 : 13);
  } else {
    drawEyeHeart(32, 30 + yOff, f == 0 ? 13 : 11);
    drawEyeHeart(96, 30 + yOff, f == 0 ? 11 : 13);
  }
  drawMouthSmile(yOff, star);   // 星星眼配大笑, 爱心眼配微笑
  drawCheeks(yOff);
  if (gCorner) stampCornerTime();
  showOLED();
}
void drawPetFace(int f) {   // 撒娇: 开心脸 + 1px 弹跳
  drawIdleFace(1, 0, 0, false, f ? 1 : 0, 0, true, 0, false);
}
void drawActiveFace(int f) {   // 活动: 大笑脸 + 整体左右轻晃 + 两侧短运动线(与"大笑脸"区分开)
  clearBuf();
  int sway = f ? 3 : -3;                     // 整张脸左右晃 3px
  drawEyeHappyBold(18 + sway, 8, 28);
  drawEyeHappyBold(82 + sway, 8, 28);
  for (int o = 0; o < 4; o++) {              // 嘴随头一起移, 不能只动眼睛
    drawLine(54 + sway, 50 + o, 64 + sway, 56 + o);
    drawLine(64 + sway, 56 + o, 74 + sway, 50 + o);
  }
  fillRect(22 + sway, 52, 2, 2, 1);          // 脸颊点同步
  fillRect(102 + sway, 52, 2, 2, 1);
  static const int8_t LEN0[3] = {6, 10, 6};
  static const int8_t LEN1[3] = {10, 6, 10};
  for (int i = 0; i < 3; i++) {              // 两侧速度线, 长度交替, 强化"在动"
    int y = 24 + i * 9;
    int len = f ? LEN1[i] : LEN0[i];
    drawLine(2, y, 2 + len, y);
    drawLine(125, y, 125 - len, y);
  }
  if (gCorner) stampCornerTime();
  showOLED();
}
// drawRespondFace 已上移到表情绘制区(星星眼/爱心眼合并成一个函数)
void drawRemindFace(uint8_t type, int f) {
  if (type == 1) drawActiveFace(f);   // 活动: 开心脸 + 运动线 + 2px 弹跳
  else if (type == 2) drawMedFace(f);
  else drawSleepFace(f);
}
void showRemindFace(uint8_t type) {
  if (!demoEnabled) faceTransit();  // 演示模式连播时跳过过场, 避免每次阻塞60ms累积成卡顿
  drawRemindFace(type, 0);
  exprFrame = 0;
}

// ==================== 电机 ====================
// 右轮镜像安装: INT4=右轮前进, INT3=右轮后退
// ---- 直行纠偏 ----
// 双电机出厂转速有差异, 直行会往"弱轮"一侧跑偏.
// fwdTrim>0 = 左轮加强(纠右偏), fwdTrim<0 = 右轮加强(纠左偏)
// 串口 ] 加5 / [ 减5, 自动存NVS断电不丢
int fwdTrim = 0;
void trimSave() {
  Preferences prefs;
  prefs.begin("leban", false);
  prefs.putInt("trim", fwdTrim);
  prefs.end();
}
void applyMotor(int dir, int pwm) {
  int a = 0, b = 0, c = 0, d = 0;
  int tL = constrain(pwm + fwdTrim, 0, 255);   // 左轮
  int tR = constrain(pwm - fwdTrim, 0, 255);   // 右轮
  switch (dir) {
    case MOT_FWD:   a = tL; d = tR; break;
    case MOT_BACK:  b = tL; c = tR; break;
    case MOT_LEFT:  b = pwm; d = pwm; break;
    case MOT_RIGHT: a = pwm; c = pwm; break;
  }
  ledcWrite(IN1, a); ledcWrite(IN2, b);
  ledcWrite(IN3, c); ledcWrite(IN4, d);
}

// ---- 网页调试行驶状态机(非阻塞软启动; 仅待机态使用) ----
int dbgDir = MOT_NONE;
int activeDir = MOT_NONE;
int currentPwm = 0;
int mState = 0;
unsigned long stateTimer = 0;
bool wiggleMode = false;
unsigned long wiggleTimer = 0;

void motorTick(unsigned long now) {
  if (wiggleMode && mState == 2 && now - wiggleTimer >= 450) {
    wiggleTimer = now;
    dbgDir = (activeDir == MOT_LEFT) ? MOT_RIGHT : MOT_LEFT;
  }
  switch (mState) {
    case 0:
      if (dbgDir != MOT_NONE) {
        activeDir = dbgDir;
        currentPwm = START_PWM;
        applyMotor(activeDir, currentPwm);
        mState = 1; stateTimer = now;
      }
      break;
    case 1:
    case 2:
      if (dbgDir != activeDir) { mState = 3; break; }
      if (mState == 1 && now - stateTimer >= SOFT_DELAY) {
        stateTimer = now;
        currentPwm += SOFT_STEP;
        if (currentPwm >= maxSpeed) { currentPwm = maxSpeed; mState = 2; }
        applyMotor(activeDir, currentPwm);
      }
      break;
    case 3:
      if (now - stateTimer >= SOFT_DELAY) {
        stateTimer = now;
        currentPwm -= DOWN_STEP;
        if (currentPwm <= START_PWM) {
          currentPwm = 0;
          applyMotor(MOT_NONE, 0);
          activeDir = dbgDir;
          if (activeDir == MOT_NONE) mState = 0;
          else { currentPwm = START_PWM; applyMotor(activeDir, currentPwm); mState = 1; }
          stateTimer = now;
        } else {
          applyMotor(activeDir, currentPwm);
        }
      }
      break;
  }
}

// ==================== 原地晃动(提醒动作, 防跌落) ====================
// 前进0.5s-停0.2s-后退0.5s-停0.2s 循环; 力度随提醒级别增强
// 关键: PWM软启动斜坡, 消除电池供电下的起步浪涌(防欠压重启)
enum { ROCK_FWD, ROCK_STOP1, ROCK_BACK, ROCK_STOP2 };
int rockPhase = ROCK_FWD;
unsigned long rockStart = 0;

// 斜坡驱动: 实际出力向目标逼近, 换向前先回零
int rockCurDir = MOT_NONE, rockCurPwm = 0;
int rockWantDir = MOT_NONE, rockWantPwm = 0;
unsigned long rockRampLast = 0;
bool rockActive = false;     // 晃动子系统是否占用电机(停稳后释放给调试状态机)
void rockRamp(unsigned long now) {
  if (!rockActive) {
    if (rockWantDir == MOT_NONE && rockWantPwm == 0) return;  // 无任务: 不碰电机
    rockActive = true;                                         // 有新目标: 接管
  }
  if (now - rockRampLast < 12) return;         // 约83Hz刷新, 拉长斜坡周期
  rockRampLast = now;
  if (rockCurDir != rockWantDir) {             // 需要换向/启动/停止: 先降到0
    if (rockCurPwm > 0) {
      rockCurPwm -= 30;
      if (rockCurPwm < 0) rockCurPwm = 0;
      applyMotor(rockCurDir, rockCurPwm);
      return;
    }
    rockCurDir = rockWantDir;
  }
  if (rockCurPwm < rockWantPwm) {              // 软加速: 每步+6, 0->70约140ms
    rockCurPwm += 6;
    if (rockCurPwm > rockWantPwm) rockCurPwm = rockWantPwm;
  } else if (rockCurPwm > rockWantPwm) {
    rockCurPwm -= 40;
    if (rockCurPwm < rockWantPwm) rockCurPwm = rockWantPwm;
  }
  applyMotor(rockCurDir, rockCurPwm);
  if (rockWantDir == MOT_NONE && rockCurDir == MOT_NONE && rockCurPwm == 0)
    rockActive = false;                        // 已停稳, 释放电机控制权
}

void rockStop() {
  rockPhase = ROCK_FWD;
  rockWantDir = MOT_NONE; rockWantPwm = 0;      // 斜坡软停, 不突然断电
  rockCurDir = MOT_NONE;  rockCurPwm = 0;       // 重置斜坡当前状态, 防止rockRamp重新出力
  rockActive = false;
  applyMotor(MOT_NONE, 0);                      // 立即切断电机PWM, 防止残留出力
}
// 统一的全停入口: 网页/串口/状态机所有"停"都走这里, 一次清干净, 防残留PWM与状态错位
void motorAllStop() {
  dbgDir = MOT_NONE; wiggleMode = false; activeDir = MOT_NONE; mState = 0;
  currentPwm = 0; stateTimer = 0;
  rockStop();
  applyMotor(MOT_NONE, 0);
}
void rockTick(unsigned long now, int level) {
  // 三档力度: 首次轻 / 重试中 / 最强 (压低峰值防欠压重启, 2026-09调降)
  int spdF = (level >= 3) ? 120 : (level == 2 ? 100 : 70);
  int spdB = (level >= 3) ? 90  : (level == 2 ? 75  : 50);
  unsigned long durs[4] = { 500, 200, 500, 200 };
  if (now - rockStart >= durs[rockPhase]) {
    rockStart = now;
    rockPhase = (rockPhase + 1) & 3;
    if      (rockPhase == ROCK_FWD)  { rockWantDir = MOT_FWD;  rockWantPwm = spdF; }
    else if (rockPhase == ROCK_BACK) { rockWantDir = MOT_BACK; rockWantPwm = spdB; }
    else                             { rockWantDir = MOT_NONE; rockWantPwm = 0;    }
  }
  rockRamp(now);
}

// ==================== 拍击按键 (GPIO4) ====================
// 防抖升级: 需低电平持续40ms才算真拍 (电机EMI毛刺撑不过40ms, 手拍可以)
// 开机2.5秒静默期: WiFi射频启动的RF脉冲会被铜丝天线接收产生假拍
bool tapped() {
  if (millis() < 2500) return false;
  static bool lastLow = false;
  static unsigned long lastTap = 0;
  static unsigned long lowSince = 0;
  bool nowLow = (digitalRead(TAP_PIN) == LOW);
  unsigned long now = millis();
  if (nowLow) {
    if (lowSince == 0) {
      lowSince = now;
      Serial.printf("[TapRaw] LOW起 pwm=%d want=%d @%lu\n", rockCurPwm, rockWantPwm, now);
    }
    if (now - lowSince >= 40 && !lastLow && (now - lastTap >= 50)) {
      lastLow = true; lastTap = now; lowSince = 0;
      Serial.printf("[TapOK] @%lu\n", now);
      return true;
    }
  } else {
    if (lowSince != 0) Serial.printf("[TapRaw] LOW止 dur=%lu @%lu\n", now - lowSince, now);
    lowSince = 0;
    lastLow = false;
  }
  return false;
}

// ==================== 语音模块 (带线小喇叭 + ASR-PRO模块) ====================
bool voiceMuted = false;         // 静音开关(长按3秒/串口M/网页, 存NVS)
int voicePin = -1;               // 正在触发的引脚(-1=无)
unsigned long voiceTrigAt = 0;

// 报时串口: TX=GPIO20 -> ASR-PRO RX。每秒发一帧 "HHMM\n"(4~5字节), 非阻塞。
HardwareSerial ASRTime(1);
unsigned long lastAsrTimeTx = 0;
void asrTimeTick(unsigned long now) {
  if (now - lastAsrTimeTx < ASR_TIME_MS) return;
  lastAsrTimeTx = now;
  char f[6];
  snprintf(f, sizeof(f), "%02d%02d\n", sysHour, sysMinute);
  ASRTime.print(f);              // 如 "0830\n"; 9600下约4ms, 不卡主循环
}
void asrSendCmd(const char *cmd) {   // 发控制帧给语音模块, 如 "OK\n"=播"好的"
  Serial.printf("[Voice] UART发 %s", cmd);
  ASRTime.print(cmd);
}

void voiceSave() {
  Preferences prefs;
  prefs.begin("leban", false);
  prefs.putBool("mute", voiceMuted);
  prefs.end();
}
int voicePinOf(uint8_t type) {   // 1活动 2吃药 3晚安; 4回应改由模块自播(不走触发脚)
  if (type == 1) return VP_ACT;
  if (type == 2) return VP_MED;
  if (type == 3) return VP_SLEEP;
  return -1;                      // type=4(GPIO20已改UART TX), 不再拉低
}
void voicePlay(uint8_t type) {   // 单线触发: 拉低150ms后释放
  if (voiceMuted) return;
  int p = voicePinOf(type);
  if (p < 0) return;              // 4=模块自播"好的", 主控不触发
  digitalWrite(p, LOW);
  voicePin = p;
  voiceTrigAt = millis();
  const char *nm = (type == 1) ? "活动(GPIO6->PA1)" : (type == 2) ? "吃药(GPIO5->PA0)"
                 : (type == 3) ? "晚安(GPIO7->PA2)" : "回应(GPIO4,模块自播)";
  Serial.printf("[Voice] 触发 %s\n", nm);   // 带中文名+目标引脚, 串口监视器可直接对号
}
void voiceTick(unsigned long now) {   // 非阻塞释放触发线, 不卡loop
  if (hourChime) {                    // 整点报时: 发 CLK 命令; 语音板工程需把 "CLK\n" 绑定到"现在X点了"词条
    hourChime = false;
    if (!voiceMuted && !isQuietNow()) { asrSendCmd("CLK\n"); Serial.println("[Voice] 整点报时 CLK"); }
  }
  if (voicePin >= 0 && now - voiceTrigAt >= VP_TRIG_MS) {
    digitalWrite(voicePin, HIGH);
    voicePin = -1;
  }
}
// 静音反馈闪烁: 非阻塞状态机, 替代原4次delay共300ms的阻塞写法
unsigned long muteFlashAt = 0;
int muteFlashPhase = -1;
void muteFlashTick(unsigned long now) {
  if (!muteFlashAt) return;
  unsigned long e = now - muteFlashAt;
  if (e >= 420) { muteFlashAt = 0; muteFlashPhase = -1; oledNormal(); return; }
  int ph = (e < 120) ? 0 : (e < 180 ? 1 : (e < 300 ? 2 : 3));  // 反120/正60/反120/正120
  if (ph != muteFlashPhase) {
    muteFlashPhase = ph;
    if (ph == 0 || ph == 2) oledInvert(); else oledNormal();
  }
}
void voiceToggleMute() {          // 静音开关 + 屏幕闪两下反馈(非阻塞)
  oledWake(millis());             // 夜间按静音键也算一次操作, 顺带亮屏
  voiceMuted = !voiceMuted;
  voiceSave();
  Serial.printf("[Voice] mute=%d\n", voiceMuted);
  if (screenOK) { muteFlashAt = millis(); muteFlashPhase = -1; }
}

// 语音确认: 老人说"知道了" -> 模块识别输出脚拉低
// 与按键同一确认通道; 40ms防抖 + 800ms间隔防一句话多次脉冲
bool voiceAck() {
  if (millis() < 2500) return false;   // 开机静默期(语音模块上电初始化)
  static bool lastLow = false;
  static unsigned long lastAck = 0;
  static unsigned long lowSince = 0;
  bool nowLow = (digitalRead(VP_ACK) == LOW);
  unsigned long now = millis();
  if (nowLow) {
    if (lowSince == 0) lowSince = now;
    if (now - lowSince >= 40 && !lastLow && (now - lastAck >= 800)) {
      lastLow = true; lastAck = now; lowSince = 0;
      Serial.printf("[VoiceAck] @%lu\n", now);
      return true;
    }
  } else {
    lowSince = 0;
    lastLow = false;
  }
  return false;
}

// ==================== 提醒时间表 (网页/串口可配, NVS掉电不丢) ====================
#define MAX_SCHED 8
struct ScheduleItem { int h, m; uint8_t type; bool en; };
ScheduleItem schedule[MAX_SCHED];
int schedCount = 0;
int lastTrigMin[MAX_SCHED];

const ScheduleItem schedDefaults[5] = {
  { 9, 0, 2, true },   // 9:00  吃药
  {13, 0, 2, true },   // 13:00 吃药
  {15, 0, 1, true },   // 15:00 活动
  {20, 0, 2, true },   // 20:00 吃药
  {21, 0, 3, true },   // 21:00 晚安
};

// 存储格式 "09:00:2:1,13:00:2:1,..." (时:分:类型1活动2吃药3晚安:启用0/1)
String schedToStr() {
  String s = "";
  for (int i = 0; i < schedCount; i++) {
    if (i) s += ",";
    char c[10];
    snprintf(c, sizeof(c), "%02d:%02d:%u:%d", schedule[i].h, schedule[i].m,
             schedule[i].type, schedule[i].en ? 1 : 0);
    s += c;
  }
  return s;
}
void schedFromStr(String s) {
  schedCount = 0;
  int p = 0;
  while (p < (int)s.length() && schedCount < MAX_SCHED) {
    int c1 = s.indexOf(':', p);            if (c1 < 0) return;
    int c2 = s.indexOf(':', c1 + 1);       if (c2 < 0) return;
    int c3 = s.indexOf(',', c2 + 1);       if (c3 < 0) c3 = s.length();
    int h = s.substring(p, c1).toInt();
    int m = s.substring(c1 + 1, c2).toInt();
    int t = s.substring(c2 + 1, c2 + 2).toInt();
    bool en = (c3 - c2 >= 4 && s.charAt(c2 + 3) == '1');   // 格式 HH:MM:T:E
    if (h < 0 || h > 23 || m < 0 || m > 59 || t < 1 || t > 3) return;
    schedule[schedCount].h = h; schedule[schedCount].m = m;
    schedule[schedCount].type = t; schedule[schedCount].en = en;
    schedCount++;
    p = (c3 < (int)s.length()) ? c3 + 1 : s.length();
  }
  for (int i = 0; i < MAX_SCHED; i++) lastTrigMin[i] = -1;   // 表改变后重置触发记录
}
void schedSave() {
  Preferences prefs; prefs.begin("leban", false);
  prefs.putString("sched", schedToStr());
  prefs.end();
  Serial.printf("[Sched] 已保存 %d 项: %s\n", schedCount, schedToStr().c_str());
}
void schedPrint() {
  for (int i = 0; i < schedCount; i++)
    Serial.printf("[Sched] %02d:%02d type=%u en=%d\n",
                  schedule[i].h, schedule[i].m, schedule[i].type, schedule[i].en);
}

// ==================== 夜间免打扰 (默认关闭, 网页/串口可配) ====================
// 免打扰时段内自动触发的提醒仅视觉呈现(不发声、不晃动、不闪烁), 手动/网页/演示触发不受限
bool quietOn = false;
int quietStartMin = 22 * 60, quietEndMin = 7 * 60;   // 22:00 - 07:00

// ---- 夜间自动灭屏: 免打扰时段内无提醒且 30 秒无操作 -> 关显示(0xAE); 提醒/拍击/网页操作/静音键唤醒 ----
bool oledSleep = false;
bool oledManual = false;             // 手动灭屏测试模式: true 时 nightTick 不自动调度, O 命令可稳定保持灭/亮
unsigned long oledWakeHold = 0;      // 非网页类唤醒(拍击/静音键)的保亮起点
void oledWake(unsigned long now) {
  oledWakeHold = now;
  if (!oledSleep) return;
  oledSleep = false;
  if (screenOK) oledCmd(0xAF);       // 开显示; 灭屏期间帧一直在刷, GDDRAM 已是最新画面, 亮屏即显
  Serial.println("[OLED] 夜间唤醒");
}
bool isQuietNow() {
  if (!quietOn) return false;
  int m = sysHour * 60 + sysMinute;
  if (quietStartMin < quietEndMin) return m >= quietStartMin && m < quietEndMin;
  return m >= quietStartMin || m < quietEndMin;      // 跨午夜时段
}
String quietToStr() {                                  // "22:00-07:00:1"
  char c[16];   // 需容纳13字符+结束符; 原c[13]会把末尾状态位截掉, 导致开关存不进NVS
  snprintf(c, sizeof(c), "%02d:%02d-%02d:%02d:%d",
           quietStartMin / 60, quietStartMin % 60, quietEndMin / 60, quietEndMin % 60, quietOn ? 1 : 0);
  return String(c);
}
void quietFromStr(String s) {
  if (s.length() < 11) return;
  quietStartMin = s.substring(0, 2).toInt() * 60 + s.substring(3, 5).toInt();
  quietEndMin   = s.substring(6, 8).toInt() * 60 + s.substring(9, 11).toInt();
  quietOn       = (s.length() >= 13 && s.charAt(12) == '1');
}
void quietSave() {
  Preferences prefs; prefs.begin("leban", false);
  prefs.putString("quiet", quietToStr());
  prefs.end();
  Serial.printf("[Quiet] %s 当前免打扰=%d\n", quietToStr().c_str(), isQuietNow());
}

// ==================== NTP 网络校时 (可选, 断网照常跑) ====================
// AP(DeskRobot)一直保持调试面板; STA顺带连家里WiFi拿网络时间校准软时钟.
// staNetworks里改成你家WiFi; 都连不上则自动回纯AP, 用软时钟照常提醒.
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "ntp.ntsc.ac.cn", 8 * 3600, 600000); // UTC+8, 10分钟更新

// 备用硬编码WiFi(留空=跳过, 纯离线跑; 需联网校时才在这里填)
const char* staNetworks[][2] = {
  {"", ""},
};
#define STA_COUNT (sizeof(staNetworks) / sizeof(staNetworks[0]))
bool staActive = false;          // 是否已STA联网
unsigned long lastNtpSync = 0;
char curSsid[33] = "";           // 当前STA凭证(WiFi自愈重连用)
char curPwd[65] = "";

void syncClockFromNTP() {
  if ((WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED) {
    timeClient.update();
    sysHour   = timeClient.getHours();
    sysMinute = timeClient.getMinutes();
    lastMinuteTick = millis();
    for (int i = 0; i < MAX_SCHED; i++) lastTrigMin[i] = -1;   // 校时跳分钟后重置触发记录, 防漏触发/重复
    Serial.printf("[NTP] 校时 %02d:%02d\n", sysHour, sysMinute);
  } else {
    Serial.println("[NTP] 无网络, 沿用软时钟");
  }
}

void tryStaConnect() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setAutoReconnect(true);
  // 备用硬编码列表(默认留空全部跳过)
  for (int i = 0; i < (int)STA_COUNT; i++) {
    if (!staNetworks[i][0][0]) continue;
    Serial.printf("[STA] 尝试: %s\n", staNetworks[i][0]);
    WiFi.begin(staNetworks[i][0], staNetworks[i][1]);
    int w = 0;
    while (WiFi.status() != WL_CONNECTED && w < 10) { delay(500); w++; }
    if (WiFi.status() == WL_CONNECTED) {
      strncpy(curSsid, staNetworks[i][0], 32);
      strncpy(curPwd,  staNetworks[i][1], 64);
      staActive = true;
      Serial.printf("[STA] 已连接 IP=%s\n", WiFi.localIP().toString().c_str());
      return;
    }
    WiFi.disconnect(true, false);
  }
  WiFi.setAutoReconnect(false);          // 关自动重连, 避免后台持续拉电流
  WiFi.mode(WIFI_AP);
  delay(100);
  // mode() 会重启 WiFi 栈, 之前 softAP 的广播可能丢失(softAPIP 仍返回缓存值, 日志看不出异常),
  // 表现为手机/电脑扫不到 DeskRobot。这里显式重新广播一次兜底。
  if (WiFi.softAP("DeskRobot", "12345678", 1, 0, 4)) {
    Serial.printf("[AP] 重新广播 OK, IP=%s\n", WiFi.softAPIP().toString().c_str());
  } else {
    Serial.println("[AP] 重新广播 FAIL");
  }
  Serial.println("[STA] 未联通, 纯AP离线模式(软时钟兜底)");
}

void ntpTick(unsigned long now) {
  if (!staActive) return;
  if (now - lastNtpSync < 600000UL) return;
  lastNtpSync = now;
  syncClockFromNTP();
}

// ==================== 应用状态机 ====================
enum { ST_IDLE, ST_REMIND, ST_FORGOT, ST_RESPOND, ST_PET, ST_MISS, ST_DEMO };
int appState = ST_IDLE;
uint8_t demoFaceKind = 0;    // ST_DEMO 时展示: 1=平常脸 2=大笑脸 3=犯困
uint8_t remindType = 0;      // 1活动 2吃药 3晚安
int remindLevel = 0;         // 0首次 1/2/3重试
unsigned long rockWaitUntil = 0;  // 吃药提醒: 语音说完才开始晃(错峰防掉压)
bool remindQuiet = false;         // 本轮提醒是否处于免打扰(仅视觉提醒)
bool petBack = false;             // ST_PET方向: false=前进撒娇 true=后退蠕动(手势DOWN)
bool encourage = false;      // true=点赞(吃药) false=爱心
unsigned long stateStart = 0;
unsigned long nextRetryAt = 0;
unsigned long bootStart = 0, nextDemoAt = 0;
uint8_t demoSeq = 0;
unsigned long manualLockUntil = 0;   // 网页手动操作后暂停自动演示20秒

// ==================== 待机时钟轮换 (笑脸10秒 <-> 大时钟40分钟) ====================
// 待机先亮10秒笑脸, 然后整屏大时钟40分钟, 再回笑脸10秒, 循环往复.
// 演示模式压缩为15秒时钟便于答辩展示; 提醒/拍击/网页行驶随时打断.
#define IDLE_FACE_MS 10000UL          // 笑脸阶段时长
bool idleClockMode = false;           // true=当前整屏显示大时钟
unsigned long idlePhaseAt = 0;        // 当前阶段开始时刻
int lastClockMin = -1;                // 大时钟已显示的分钟(每分钟刷新一次)
int eyeMood = -1, eyeDx = -99, eyeDy = -99;   // 眼睛当前帧(-1=强制重画)
bool eyeBlink = false;
bool eyeBatLow = false;             // 低电量角标当前帧状态(变化才重画)
int eyeYOff = -99, eyeTilt = -99;   // 呼吸/歪头当前帧
bool eyeCheeks = false;
int eyeLid = -1;                    // 低电量慢眨眼的上眼皮高度

unsigned long idleClockDur() { return 1000UL; }   // 整屏时钟只闪1秒: 10秒表情 + 1秒时间

void idleEnterFace() {                // 切回笑脸阶段
  if (!demoEnabled) faceTransit();    // 硬切整屏会闪, 加闭眼过场
  idleClockMode = false;
  eyeMood = -1;                       // 强制idleFaceTick重画
  eyeYOff = -99; eyeTilt = -99; eyeCheeks = false;
}
void idleEnterClock(unsigned long now) {   // 切到整屏大时钟(仅显示1秒, 每11秒一次)
  if (!demoEnabled) faceTransit();    // 同上
  idleClockMode = true;
  idlePhaseAt = now;
  lastClockMin = -1;
}
void idleCycleTick(unsigned long now) {
  if (appState != ST_IDLE) return;
  if (webHold && !idleClockMode) return;     // 网页笑脸模式: 保持大眼不切换
  if (!idleClockMode) {
    if (now - idlePhaseAt >= IDLE_FACE_MS) idleEnterClock(now);
    return;
  }
  if (dbgDir != MOT_NONE || wiggleMode) {    // 行驶调试中: 切回笑脸看眼睛
    idlePhaseAt = now; idleEnterFace(); return;
  }
  int curMin = sysHour * 60 + sysMinute;
  if (curMin != lastClockMin) {              // 每分钟才刷新一次, 省电
    lastClockMin = curMin;
    if (screenOK) drawClockBig();
  }
  if (!webHold && now - idlePhaseAt >= idleClockDur()) {   // 网页手动时钟: 按住不自动切回
    idlePhaseAt = now;
    idleEnterFace();
  }
}

// ==================== 电池电压采样 (GPIO0分压ADC, 仅待机电机静止时读) ====================
// 两节18640并联(3.7V标称, 满电4.2V), 100k+100k 分压比2:1 -> GPIO0(ADC1_CH0)
// 满电4.2V/2=2.1V 在ADC量程内; 并联只增容量不升压, 整机5V由升压模块提供
// WiFi只占ADC2, 不冲突; 电机运转时采样会被动力电流拉低虚报, 故只在待机且电机静止时读
#define BATT_PIN    0
#define BATT_DIV    2.0f     // 分压比2:1(100k+100k)
#define BATT_LOW_MV 3400     // 低压阈值(单节锂电3.4V)
float batMv = 0;
bool batLow = false;
bool forceBatLow = false;   // 串口X: 强制低电量, 测试困倦慢眨眼
unsigned long lastBatRead = 0;

void drawLowBat() {          // 右上角小电池角标(缩小, 避开待机大眼)
  int x0 = 117, y0 = 2;
  fillRect(x0 + 3, y0 - 2, 4, 2, 1);           // 正极凸头
  fillRect(x0, y0, 10, 16, 1);                 // 电池体
  fillRect(x0 + 2, y0 + 2, 6, 12, 0);           // 掏空
  fillRect(x0 + 3, y0 + 8, 4, 6, 1);           // 剩余电量(近空)
}
void batRead() {
  analogSetPinAttenuation(BATT_PIN, ADC_11db);
  long sum = 0;
  for (int i = 0; i < 8; i++) { sum += analogReadMilliVolts(BATT_PIN); delay(2); }
  batMv = (float)sum / 8.0f * BATT_DIV;
  // 低于2.5V 说明电池未接(USB供电时ADC悬空), 不能当低电量, 否则待机一直演困倦慢眨眼
  batLow = (batMv < BATT_LOW_MV) && (batMv > 2500.0f);
}
void batTick(unsigned long now) {
  if (appState != ST_IDLE || rockActive) return;   // 电机静止才读, 避开动力电流虚压
  if (now - lastBatRead < 30000) return;
  lastBatRead = now;
  batRead();
  if (batLow) Serial.printf("[BATT] %.0f mV 低电量!\n", batMv);
}
int batPct() {
  return constrain((int)((batMv - 3000.0f) / (4300.0f - 3000.0f) * 100.0f), 0, 100);   // 并联锂电: 3.0V=0% ~ 4.3V=100%
}

// ==================== 提醒互动统计 (网页可见, 子女/护工照护闭环) ====================
// 只统计"自动时间表"触发的提醒(非force); 演示/网页/串口手动触发不计入
// 记录: 今日提醒次数 / 今日确认次数 / 漏接记录(三轮重试均未确认, 最近10条, 存NVS)
// 日期键: 联网时用NTP的北京时间日期, 断网时退化为开机天数
#define MISS_MAX 10
int statDay = 0, statTrig = 0, statCfm = 0;
bool statArmed = false;              // 本轮自动提醒是否计入统计
String missLog = "";                 // 格式 "dayKey|HH:MM|类型,dayKey|HH:MM|类型,..." 最新在前

bool haveEpoch() { return staActive && timeClient.isTimeSet(); }
int dayKey() {
  if (haveEpoch()) return (int)((timeClient.getEpochTime() + 28800) / 86400);  // 北京时间日
  return (int)(millis() / 86400000UL);                                         // 开机第N天
}
void civilFromDays(int64_t z, int &y, int &m, int &d) {   // 1970-01-01 起天数 -> 公历日期
  z += 719468;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = (int)yoe + (int)era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  d = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp + (mp < 10 ? 3 : -9));
  y += (m <= 2);
}
const char* statTypeName(uint8_t t) {
  return t == 2 ? "吃药" : (t == 1 ? "活动" : "晚安");
}
void statSave() {
  Preferences prefs;
  prefs.begin("leban", false);
  prefs.putInt("stday", statDay);
  prefs.putInt("sttrg", statTrig);
  prefs.putInt("stcfm", statCfm);
  prefs.putString("misslog", missLog);
  prefs.end();
}
void missAdd(uint8_t type) {         // 漏接: 三轮未确认放弃时记一条
  char c[24];
  snprintf(c, sizeof(c), "%d|%02d:%02d|%u", dayKey(), sysHour, sysMinute, type);
  missLog = String(c) + (missLog.length() ? "," + missLog : "");
  // 裁剪到最近 MISS_MAX 条(最新在前, 超出丢弃最旧)
  int n = 0, p = 0;
  String cut = "";
  while (p < (int)missLog.length() && n < MISS_MAX) {
    int c2 = missLog.indexOf(',', p);
    if (c2 < 0) c2 = missLog.length();
    if (n) cut += ",";
    cut += missLog.substring(p, c2);
    n++;
    p = (c2 < (int)missLog.length()) ? c2 + 1 : missLog.length();
  }
  missLog = cut;
  Serial.printf("[统计] 漏接+1: %s\n", missLog.c_str());
}
String missDisplay() {               // 网页/串口展示: "MM-DD|HH:MM|吃药,..." 或 "第N天|HH:MM|吃药"
  String out = "";
  bool first = true;
  int p = 0;
  while (p < (int)missLog.length()) {
    int c2 = missLog.indexOf(',', p);
    if (c2 < 0) c2 = missLog.length();
    String tok = missLog.substring(p, c2);
    int b1 = tok.indexOf('|');
    int b2 = tok.indexOf('|', b1 + 1);
    if (b1 < 0 || b2 < 0) break;
    String dm;
    if (haveEpoch()) {
      int y, m, d;
      civilFromDays(tok.substring(0, b1).toInt(), y, m, d);
      char dc[8];
      snprintf(dc, sizeof(dc), "%02d-%02d", m, d);
      dm = String(dc);
    } else {
      dm = "第" + tok.substring(0, b1) + "天";
    }
    if (!first) out += ",";
    out += dm + "|" + tok.substring(b1 + 1, b2) + "|"
         + String(statTypeName((uint8_t)tok.substring(b2 + 1).toInt()));
    first = false;
    p = (c2 < (int)missLog.length()) ? c2 + 1 : missLog.length();
  }
  return out;
}
void statTick() {                    // 跨天自动重置今日计数
  static unsigned long lastCheck = 0;
  unsigned long now = millis();
  if (now - lastCheck < 10000) return;
  lastCheck = now;
  if (dayKey() != statDay) {
    statDay = dayKey();
    statTrig = 0;
    statCfm = 0;
    statSave();
    Serial.println("[统计] 新的一天, 今日计数清零");
  }
}

void triggerRemind(uint8_t type, unsigned long now, bool force = false) {
  oledWake(now);                                // 夜间灭屏时到点提醒先亮屏(免打扰时段也亮屏显示)
  motorAllStop();                               // 统一先停掉电机: 清调试状态机+斜坡, 防motorTick残留PWM
  remindType = type;
  remindLevel = 0;
  Serial.printf("[Trig] type=%u force=%d\n", type, force);
  encourage = (type == 2);
  statArmed = !force;                           // 只有自动时间表提醒才计入统计
  if (statArmed) { statTrig++; statSave(); }    // 今日提醒次数+1(演示/手动不计)
  remindQuiet = (!force && isQuietNow());       // 免打扰时段自动提醒: 仅视觉(手动/网页/演示不受限)
  appState = ST_REMIND;
  stateStart = now;
  rockPhase = ROCK_FWD; rockStart = now;
  oledNormal();
  gCorner = true;                               // 定时时段: 表情左上角显示当前时间
  exprFrame = -1;
  showRemindFace(type);
  if (!remindQuiet) voicePlay(type);            // 语音先行播报(免打扰/静音跳过)
  // 吃药提醒: 语音说完再晃动 (喇叭/电机浪涌错峰, 单电池防掉压); 免打扰则完全不晃
  rockWaitUntil = now + ((voiceMuted || remindQuiet) ? 0 : VOICE_FIRST_MS);   // 所有主动提醒统一留5秒反应窗
  if (remindQuiet) Serial.println("[Trig] 免打扰: 仅视觉提醒");
}
void backToIdle(unsigned long now) {
  appState = ST_IDLE;
  webHold = false;                                    // 回到待机 = 释放按住
  rockStop(); oledNormal(); if (!demoEnabled) faceTransit(); drawIdleFace(0, 0, 0, false, 0, 0, true, 0, false);  // 闭眼过场后睁眼回笑脸
  eyeMood = 0; eyeDx = 0; eyeDy = 0; eyeBlink = false;  // 同步眼睛帧防重画
  eyeYOff = 0; eyeTilt = 0; eyeCheeks = true;
  exprFrame = -1;
  gCorner = false;                                      // 离开提醒时段, 关角标
  remindQuiet = false;
  statArmed = false;
  idleClockMode = false; idlePhaseAt = now;             // 先看10秒笑脸再进时钟
  stateStart = now; nextDemoAt = now + DEMO_GAP_MS;   // 两轮演示间留白
}
void enterRespond(unsigned long now) {
  appState = ST_RESPOND;
  stateStart = now;
  rockStop();                       // 立即切断电机PWM, rockActive已清零(原500ms忙等是死代码,已删)
  oledNormal();
  if (!demoEnabled) faceTransit();
  drawRespondFace(0, encourage);
  exprFrame = 0;
  // 免打扰时段确认不出声: remindQuiet为本轮提醒标志, 夜间应答只记不响
  if (!voiceMuted && !remindQuiet) asrSendCmd("OK\n");
  if (statArmed) { statArmed = false; statCfm++; statSave(); }   // 今日确认+1
  Serial.println("[Respond] show face for 4s");
}
void enterMiss(unsigned long now) {       // 漏接: 3秒失落脸, 给"没被回应"一个视觉反馈
  appState = ST_MISS;
  stateStart = now;
  webHold = false;
  rockStop(); oledNormal();
  gCorner = true;
  exprFrame = -1;
  faceTransit();
  drawMissFace(0);
  Serial.println("[Miss] 三轮未确认, 失落表情3s");
}
void enterDemo(uint8_t kind, unsigned long now, bool hold) {   // hold=true 保持到下条命令, false 则 4 秒回待机
  appState = ST_DEMO;
  demoFaceKind = kind;
  stateStart = now;
  gCorner = true;
  webHold = hold;                 // 串口调试放 false(自动回), 网页点击放 true(按住看)
  exprFrame = -1;
  if (!demoEnabled) faceTransit();
  if (kind == 2) drawIdleFace(1, 0, 0, false, 0, 0, true, 0, false);
  else if (kind == 3) drawSleepyFace(0);
  else if (kind == 4) drawMissFace(0);
  else drawIdleFace(0, 0, 0, false, 0, 0, true, 0, false);
  Serial.printf("[Demo] %s%s\n", kind == 2 ? "大笑脸" : (kind == 3 ? "犯困" : (kind == 4 ? "失落" : "平常脸")), hold ? "(保持)" : "(4秒回待机)");
}
void enterPet(unsigned long now) {        // 空闲时被拍: 眯眼笑+轻蠕动一下(撒娇)
  appState = ST_PET;
  stateStart = now;
  petBack = false;
  oledNormal(); drawPetFace(0);     // ^ ^ 开心眼 + 弹跳
  exprFrame = 0;
  rockPhase = ROCK_FWD; rockStart = now;
  rockWantDir = MOT_FWD; rockWantPwm = 70;    // 斜坡轻蠕动(撒娇), 低力度防掉压
}
void enterPetBack(unsigned long now) {    // 手势DOWN: 后退蠕动一下(撒娇变体)
  appState = ST_PET;
  stateStart = now;
  petBack = true;
  oledNormal(); drawPetFace(0);
  exprFrame = 0;
  rockPhase = ROCK_FWD; rockStart = now;
  rockWantDir = MOT_BACK; rockWantPwm = 60;
}

// ==================== GY-9960 兼容模块(接近/悬停 + 可选方向手势) ====================
// 挂在OLED同一I2C总线(0x39), 4线: VCC3.3V/GND/SDA/SL, 探头朝前安装
// 仿版模块通常没有方向识别, 但接近感应可用: 手掌在窗前悬停=确认/撒娇
// 方向手势实测不精准(悬停精准, 方向误判多), 默认关闭; 只有悬停作为隔空确认
// 若以后换正版APDS-9960并调好方向算法, 可把此值改为1重新启用上挥确认/下挥后退
#define GESTURE_DIR_ENABLE 0
#define GEST_POLL_MS 40
#define PROX_HOLD_MS 160       // 悬停保持时间, 防手划过误触发
#define PROX_GUARD_MS 800      // 两次悬停动作最小间隔
unsigned long lastGestPoll = 0;
unsigned long lastDirAt = 0;
unsigned long lastProxAt = 0;
uint8_t proxBase = 0, proxNear = 150, proxFar = 90;
bool proxArmed = true;
unsigned long proxSince = 0;

void proxAction(unsigned long now) {
  if (appState == ST_REMIND || appState == ST_FORGOT) enterRespond(now);
  else if (appState == ST_IDLE && !rockActive) enterPet(now);
}
void proxTick(unsigned long now) {
  if (now < 3000) return;                     // 开机静默, 避开上电手势
  if (now - lastDirAt < 600) return;          // 方向手势刚触发, 避免同一动作二次确认
  uint8_t v = 0;
  if (!apds.readProximity(v)) return;
  if (v >= proxNear) {
    if (proxArmed && now - lastProxAt > PROX_GUARD_MS) {
      if (!proxSince) proxSince = now;
      if (now - proxSince >= PROX_HOLD_MS) {
        proxSince = 0; proxArmed = false; lastProxAt = now;
        Serial.printf("[Prox] v=%u base=%u\n", v, proxBase);
        proxAction(now);
      }
    }
  } else if (v <= proxFar) {
    proxSince = 0;
    if (now - lastProxAt > PROX_GUARD_MS) proxArmed = true;
  }
}
uint8_t apdsChipId() {                   // 读ID寄存器0x92: 0xAB正版 0x9C兼容 0xA8克隆 0x9E本机克隆
  Wire.beginTransmission(0x39);
  Wire.write(0x92);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(0x39, 1) != 1) return 0;
  return Wire.read();
}
void gestureInit() {                     // 检测失败静默降级, 不挡其他功能
  uint8_t chipId = apdsChipId();
  Serial.printf("[手势] chipID=0x%02X\n", chipId);
  for (int t = 0; t < 3; t++) {
    if (apds.init()) {
#if GESTURE_DIR_ENABLE
      dirGestureOK = apds.enableGestureSensor(false);   // INT未接, 用轮询
      proxOK = dirGestureOK;
#else
      proxOK = apds.enableProximitySensor(false);
#endif
      gestureOK = dirGestureOK || proxOK;
      break;
    }
    delay(100);
  }
  if (gestureOK && proxOK) {             // 自适应基线: 悬停阈值=基线+60/释放=基线+30
    delay(1500);                         // 等传感器上电稳定+首次转换完成, 否则基线只有个位数
    uint16_t sum = 0;
    for (int i = 0; i < 8; i++) { uint8_t v = 0; apds.readProximity(v); sum += v; delay(120); }
    proxBase = sum / 8;
    proxNear = (uint8_t)min(255, (int)proxBase + 60);
    proxFar  = (uint8_t)min(255, (int)proxBase + 30);
  }
  Serial.printf("[手势] %s 方向=%d 悬停=%d 基线=%u 阈值=%u/%u\n",
                gestureOK ? "OK(I2C 0x39)" : "未检测到, 功能停用", dirGestureOK, proxOK, proxBase, proxNear, proxFar);
}
void gestureTick(unsigned long now) {
  if (!gestureOK) return;
  if (now - lastGestPoll < GEST_POLL_MS) return;
  lastGestPoll = now;
  // 方向手势实测误判多, 已默认关闭(GESTURE_DIR_ENABLE=0); 这段仅在显式开启时编译
#if GESTURE_DIR_ENABLE
  if (dirGestureOK && apds.isGestureAvailable()) {
    int g = apds.readGesture();
    const char* gn = g == DIR_UP ? "UP" : g == DIR_DOWN ? "DOWN" : g == DIR_LEFT ? "LEFT"
                   : g == DIR_RIGHT ? "RIGHT" : "OTHER";   // 手势方向用库的DIR_*(与电机MOT_*分开)
    Serial.printf("[Gesture] %s\n", gn);
    if (g == DIR_UP || g == DIR_DOWN) lastDirAt = now;
    if (appState == ST_REMIND || appState == ST_FORGOT) {
      if (g == DIR_UP) enterRespond(now);       // 隔空确认(与按键/语音同一状态机入口)
    } else if (appState == ST_IDLE) {
      if (g == DIR_UP) enterPet(now);           // 前进撒娇
      else if (g == DIR_DOWN) enterPetBack(now);// 后退蠕动
      // LEFT/RIGHT 不响应: 原地旋转易跌落, 防跌落约束优先
    }
  }
#endif
  if (proxOK) proxTick(now);   // 悬停确认(当前唯一启用的隔空交互)
}

// 长按3秒(仅待机态): 静音开关 — 与tapped()独立检测互不冲突
// (提醒/遗忘阶段长按仍是确认, 不会误触静音; 单击确认路径保持原样)
bool tapHeldLong() {
  if (appState != ST_IDLE) return false;
  static bool fired = false;          // 本次按压期间是否已触发过长按
  static unsigned long lowSince = 0;
  unsigned long now = millis();
  if (digitalRead(TAP_PIN) == HIGH) { fired = false; lowSince = 0; return false; }
  if (lowSince == 0) lowSince = now;
  if (!fired && now - lowSince >= 3000) {
    fired = true;
    Serial.println("[LongPress] 3秒长按 -> 静音切换");
    return true;
  }
  return false;
}

void appTick(unsigned long now) {
  // webHold兜底解除: 网页/串口手动触发后若忘记点"回家", 60秒后自动释放, 防止永久卡在提醒/回应态
  if (webHold && now > manualLockUntil + 60000UL) {
    webHold = false;
    if (appState != ST_IDLE) backToIdle(now);
  }

  // 长按3秒(仅待机): 静音开关
  if (tapHeldLong()) voiceToggleMute();

  // 确认(按键/语音识别双通道共用同一状态机入口): 提醒/遗忘阶段=确认; 空闲时=撒娇回应
  // 两个通道必须先各自采样: 用||短路会让先触发的那路跳过另一路的防抖状态更新
  bool tapHit = tapped();
  bool voiceHit = voiceAck();
  if (tapHit || voiceHit) {
    if (appState == ST_REMIND || appState == ST_FORGOT) {
      enterRespond(now);
      return;
    }
    if (appState == ST_IDLE) {
      enterPet(now);
      return;
    }
  }

  switch (appState) {
    case ST_IDLE: {
      idleCycleTick(now);                // 笑脸10秒/大时钟40分钟轮换
      if (demoEnabled) {
        if (now < manualLockUntil) break;
        if (now - bootStart < DEMO_BOOT_MS) break;
        if (now >= nextDemoAt) {
          static const uint8_t seq[3] = {2, 1, 3};   // 吃药->活动->晚安
          triggerRemind(seq[demoSeq % 3], now, true);   // 演示: 不受免打扰限制
          demoSeq++;
        }
      } else {
        // 真实模式: 按软时钟检查可配置时间表(网页/串口可改, NVS存)
        for (int i = 0; i < schedCount; i++) {
          if (schedule[i].en && sysHour == schedule[i].h && sysMinute == schedule[i].m
              && lastTrigMin[i] != sysMinute) {
            lastTrigMin[i] = sysMinute;
            triggerRemind(schedule[i].type, now);
            break;
          }
        }
      }
      break;
    }

    case ST_REMIND: {
      bool isMed = (remindType == 2);
      // 只有吃药提醒做原地晃动; 活动/晚安为静态表情; 免打扰时段全部静止
      // 语音先说(约1.6秒), 说完才开始晃 — 与电机起步浪涌错峰
      if (isMed && !remindQuiet && now >= rockWaitUntil) rockTick(now, remindLevel);
      // 只有吃药才闪: 首次只动不闪, 遗忘重试阶段才1.5Hz慢闪(免打扰不闪)
      if (isMed && !remindQuiet && remindLevel >= 1) {
        if ((now / 350) % 2 == 0) oledInvert(); else oledNormal();
      }
      if (now - stateStart >= REMIND_MS && !webHold) {   // webHold=网页手动触发: 保持当前状态直到下一条命令
        Serial.printf("[RemindEnd] lv=%d\n", remindLevel);
        rockStop(); oledNormal();
        if (demoEnabled && remindLevel >= 1) {
          // 演示模式: 首次+一轮重试演完后, 自动模拟"老人已回应" -> 点赞/爱心
          // 这样6个表情无需拍击也能在答辩时全部展示
          enterRespond(now);
        } else if (remindLevel < 3) {
          remindLevel++;
          appState = ST_FORGOT;
          const uint32_t* iv = demoEnabled ? retryDemo : retryReal;
          nextRetryAt = now + iv[remindLevel - 1];
        } else {
          // 3次重试(1/3/5分钟)都未确认 -> 放弃本轮提醒, 回待机
          // (按需求只提醒三轮, 不做无限闹钟; 下个时间点再触发)
          Serial.println("[GiveUp] 3次重试未确认, 回待机");
          if (statArmed) { statArmed = false; missAdd(remindType); statSave(); }   // 记一条漏接
          enterMiss(now);                    // 先演3秒失落脸, 再回待机
        }
      }
      break;
    }

    case ST_FORGOT: {
      rockStop();
      if (now >= nextRetryAt) {                 // 重试时刻到, 再次提醒
        Serial.printf("[Retry] lv=%d\n", remindLevel);
        appState = ST_REMIND;
        stateStart = now;
        rockPhase = ROCK_FWD; rockStart = now;
        oledNormal();
        showRemindFace(remindType);
        remindQuiet = isQuietNow();      // 每轮重试重新判断是否进入免打扰
        if (!remindQuiet) voicePlay(remindType);   // 每轮重试重复语音(晃动力度由rockTick按level分级)
        rockWaitUntil = now + ((voiceMuted || remindQuiet) ? 0 : VOICE_FIRST_MS);   // 重试轮同样留5秒反应窗
      }
      break;
    }

    case ST_RESPOND: {
      oledNormal();   // 每轮都确认正常显示, 杜绝任何反色残留
      if (now - stateStart >= 4000 && !webHold) {   // webHold=网页手动触发: 保持显示直到下一条命令
        Serial.println("[Respond] -> idle");
        backToIdle(now);   // 回应显示4秒回笑脸(让表情看清)
      }
      break;
    }

    case ST_PET: {                                       // 撒娇: 爱心+轻蠕动2秒
      if (petBack) {                                   // 手势DOWN: 后退蠕动(单方向, 不循环)
        rockWantDir = MOT_BACK; rockWantPwm = 60;
        rockRamp(now);
      } else {
        rockTick(now, 0);
      }
      if (now - stateStart >= 2000) backToIdle(now);
      break;
    }

    case ST_MISS: {                                      // 漏接: 失落脸3秒
      oledNormal();
      if (now - stateStart >= 3000) backToIdle(now);
      break;
    }

    case ST_DEMO: {                                      // 单独展示静态表情, 网页/串口按住的保持到切换
      oledNormal();
      if (!webHold && now - stateStart >= 4000) backToIdle(now);
      break;
    }
  }
}

// 网页手动触发提醒/取消自动流程
void webTrigger(uint8_t type) {
  unsigned long now = millis();
  manualLockUntil = now + 20000;
  motorAllStop();
  webHold = true;                                  // 网页点的 = 按住当前状态不放
  triggerRemind(type, now, true);                  // 手动触发: 不受免打扰限制
}
void webCancel() {
  unsigned long now = millis();
  manualLockUntil = now + 20000;   // 手动接管后20秒内不自动演示
  motorAllStop();                  // 统一停: 清调试状态+电机残留
  backToIdle(now);
}
// 网页: 单独显示笑脸(大眼睛+眨眼+张望), 按住不放直到下一条命令
void webFaceIdle() {
  unsigned long now = millis();
  manualLockUntil = now + 20000;
  motorAllStop();
  appState = ST_IDLE;
  webHold = true;
  gCorner = false;
  idleClockMode = false;
  idlePhaseAt = now;
  drawIdleFace(0, 0, 0, false, 0, 0, true, 0, false);   // 立即画一帧, 后面 idleFaceTick 会接管
  eyeMood = 0; eyeDx = 0; eyeDy = 0; eyeBlink = false;
  eyeYOff = 0; eyeTilt = 0; eyeCheeks = true; exprFrame = -1;
}
// 网页: 笑脸<->大时钟 一键切换, 两边都按住不放
void webToggleIdle() {
  unsigned long now = millis();
  manualLockUntil = now + 20000;
  motorAllStop();
  appState = ST_IDLE;
  webHold = true;
  gCorner = false;
  if (idleClockMode) {            // 当前是时钟 -> 切笑脸
    idleClockMode = false;
    idlePhaseAt = now;
    drawIdleFace(0, 0, 0, false, 0, 0, true, 0, false);
    eyeMood = 0; eyeDx = 0; eyeDy = 0; eyeBlink = false;
    eyeYOff = 0; eyeTilt = 0; eyeCheeks = true; exprFrame = -1;
    Serial.println("[Web] 待机切换 -> 笑脸");
  } else {                        // 当前是笑脸(或其他状态) -> 切大时钟
    idleEnterClock(now);
    if (screenOK) drawClockBig(); // 立即显示, 不等下一分钟
    Serial.println("[Web] 待机切换 -> 大时钟");
  }
}
// 网页: 暂停/开启自动演示
void webSetAuto(bool on) {
  unsigned long now = millis();
  demoEnabled = on;
  if (!on) {                // 暂停: 立即中止正在演的提醒, 停车回笑脸
    manualLockUntil = now + 600000UL;
    motorAllStop();
    if (appState != ST_IDLE) backToIdle(now);
  } else {                  // 开启: 1.5秒后开始下一轮
    manualLockUntil = now;
    nextDemoAt = now + 1500;
    bootStart = 0;
  }
}
// 网页: 直接显示回应表情2秒 (thumb=true点赞 false爱心)
void webFace(bool thumb) {
  unsigned long now = millis();
  manualLockUntil = now + 20000;
  dbgDir = MOT_NONE; wiggleMode = false; activeDir = MOT_NONE; mState = 0;
  encourage = thumb;
  gCorner = true;                        // 回应表情也带左上角时间(贯穿除笑脸外)
  webHold = true;                                  // 网页点的 = 按住当前状态不放
  enterRespond(now);
}

// 网页: 单独展示某个静态表情(按住不放) 1=平常脸 2=大笑脸 3=犯困
void webDemo(uint8_t kind) {
  unsigned long now = millis();
  manualLockUntil = now + 20000;
  dbgDir = MOT_NONE; wiggleMode = false; activeDir = MOT_NONE; mState = 0;
  webHold = true;
  enterDemo(kind, now, true);
}
// ==================== 表情动画调度 (统一角色脸轻量动效) ====================
// 待机: 眨眼/张望 + 2s呼吸 + 每12s歪头; 提醒/回应/撒娇: 慢速帧动画
// (反色闪烁由提醒状态机独立控制, 与帧刷新互不影响)
void idleFaceTick(unsigned long now) {
  if (timeDirty) { eyeMood = -1; timeDirty = false; }   // 分钟跳变: 强制重画待机脸刷新右下角时间
  static unsigned long nextGlance = 0;
  static int glance = 0;
  static unsigned long nextBlink = 0, blinkEndAt = 0;
  static bool blinkOn = false, blinkTwice = false;
  int mood = wiggleMode ? 1 : 0;
  int dx = 0, dy = 0;
  if (mood == 0) {
    if (activeDir == MOT_LEFT)       dx = -9;
    else if (activeDir == MOT_RIGHT) dx = 9;
    else if (activeDir == MOT_FWD)   dy = -9;
    else if (activeDir == MOT_BACK)  dy = 8;
    else {                                     // 静止: 自主张望
      if (now >= nextGlance) {
        nextGlance = now + 2400 + random(3600);   // 2.4~6.0s 换一次视线(原1.0~2.2s太频繁, 显得焦躁)
        glance = random(5);
      }
      static const int8_t GX[5] = {0, -10, 10, 0, -9};
      static const int8_t GY[5] = {0, 0, 0, -9, 7};
      dx = GX[glance]; dy = GY[glance];
    }
  }
  bool lowNow = batLow || forceBatLow;
  static int lowFrame = -1;    // 犯困帧号, 与 eyeLid(眼皮高度)语义分开, 避免共用一个变量互相干扰
  if (lowNow && mood == 0) {   // 低电量: 整屏换成犯困脸(眼皮6帧打瞌睡, 眼珠固定), 不张望不眨眼
    int f = (int)((now / 600) % 6);
    if (f != lowFrame) {
      lowFrame = f;
      drawSleepyFace(f);
      drawLowBat();
      showOLED();
    }
    eyeMood = -1;              // 退出低电量时强制重画正常脸
    return;
  }
  lowFrame = -1;               // 已离开低电量, 下次进入从第0帧开始
  // 眨眼: 随机 1.8~5.5s 一次 + 20% 概率连眨两下; 原固定 (now%2200)<150 节奏机械
  if (nextBlink == 0) nextBlink = now + 2000;            // 开机先不眨
  if (mood == 0 && !blinkOn && now >= nextBlink) {
    blinkOn = true; blinkEndAt = now + 140; blinkTwice = (random(100) < 20);
  }
  if (blinkOn && now >= blinkEndAt) {
    blinkOn = false;
    if (blinkTwice) { blinkTwice = false; nextBlink = now + 130; }   // 连眨第二下
    else nextBlink = now + 1800 + (unsigned long)random(3700);
  }
  bool blink = blinkOn && (mood == 0);
  int lid = 0;
  static const int8_t BREATH[4] = {0, 1, 2, 1};      // 4档呼吸 0→1→2→1 周期4s; 原2s方波跳变生硬
  int yOff = BREATH[(now / 1000) & 3];
  unsigned long tiltPhase = now % 12000;
  int tilt = (tiltPhase < 2000) ? 2 : ((tiltPhase >= 6000 && tiltPhase < 8000) ? -2 : 0);   // ±2px 才看得出歪头
  bool cheeks = true;
  if (mood != eyeMood || dx != eyeDx || dy != eyeDy || blink != eyeBlink ||
      yOff != eyeYOff || tilt != eyeTilt || cheeks != eyeCheeks || lowNow != eyeBatLow ||
      lid != eyeLid) {
    eyeMood = mood; eyeDx = dx; eyeDy = dy; eyeBlink = blink;
    eyeYOff = yOff; eyeTilt = tilt; eyeCheeks = cheeks; eyeBatLow = lowNow; eyeLid = lid;
    drawIdleFace(mood, dx, dy, blink, yOff, tilt, cheeks, lid, true);
    if (lowNow) { drawLowBat(); showOLED(); }    // 低电量: 右上角电池角标(需重刷一帧)
  }
}

void faceAnimTick(unsigned long now) {
  if (appState == ST_IDLE) {
    if (!idleClockMode) idleFaceTick(now);   // 大时钟阶段: 整屏时间不画表情
    return;
  }
  if (appState == ST_REMIND || appState == ST_FORGOT) {
    if (remindType == 2) {   // 吃药: 前11帧动作140ms/帧, 结尾开心4帧保持800ms
      const unsigned long actionMs = 140, happyMs = 200;
      unsigned long cycle = 11 * actionMs + 4 * happyMs;
      unsigned long t = now % cycle;
      int f = (t < 11 * actionMs) ? (int)(t / actionMs)
                                  : 11 + (int)((t - 11 * actionMs) / happyMs);
      if (f != exprFrame) { exprFrame = f; drawRemindFace(2, f); }
      return;
    }
    int period = (remindType == 1) ? 500 : 900;
    int frames = (remindType == 3) ? 3 : 2;
    int f = (now / period) % frames;
    if (f != exprFrame) { exprFrame = f; drawRemindFace(remindType, f); }
    return;
  }
  if (appState == ST_RESPOND) {
    int f = (now / 400) & 1;
    if (f != exprFrame) { exprFrame = f; drawRespondFace(f, encourage); }
    return;
  }
  if (appState == ST_PET) {
    int f = (now / 600) & 1;
    if (f != exprFrame) { exprFrame = f; drawPetFace(f); }
    return;
  }
  if (appState == ST_MISS) {          // 漏接失落脸: 慢速两帧(泪滴下移)
    int f = (now / 700) & 1;
    if (f != exprFrame) { exprFrame = f; drawMissFace(f); }
    return;
  }
  if (appState == ST_DEMO) {          // 单独展示: 犯困只动眼皮, 大笑脸/平常脸带呼吸
    int f = (now / 650) & 1;
    if (f != exprFrame) {
      exprFrame = f;
      if (demoFaceKind == 3) drawSleepyFace(f);
      else if (demoFaceKind == 4) drawMissFace(f);
      else if (demoFaceKind == 2) drawIdleFace(1, 0, 0, false, f, 0, true, 0, false);
      else drawIdleFace(0, 0, 0, false, f, 0, true, 0, false);
    }
  }
}

// ==================== 串口调试命令 ====================
// T=触发吃药 K=模拟拍击 N=立即校时 C=看大时钟 F/B/L/R/S=行驶 1-6=逐个看表情
// M=静音开关 V=试播吃药语音 D=打印时间表 Q=免打扰开关 E=读电量 P=打印互动统计 X=模拟低电量
// 串口1-6共用: 停电机+按住当前状态不放
void serialOverride() {
  unsigned long now = millis();
  oledWake(now);
  motorAllStop();
  oledNormal();
  remindQuiet = false;
  webHold = true;
  manualLockUntil = now + 20000;
}
void printStaRssi() {   // 串口 W: 打印已连客户端的信号强度, 判断是不是信号弱在丢包
  wifi_sta_list_t list;
  if (esp_wifi_ap_get_sta_list(&list) == ESP_OK && list.num > 0) {
    for (int i = 0; i < list.num; i++)
      Serial.printf("[WiFi] 客户端%d RSSI=%d dBm\n", i + 1, list.sta[i].rssi);
  } else {
    Serial.println("[WiFi] 当前无客户端连接");
  }
}
void serialTick() {
  while (Serial.available()) {
    char c = Serial.read();
    unsigned long now = millis();
    switch (c) {
      case 'T': Serial.println("[串口] 触发吃药提醒"); webHold = true; webTrigger(2); break;
      case 'K': webHold = true; if (appState == ST_REMIND || appState == ST_FORGOT) enterRespond(now); break;
      case 'N': syncClockFromNTP(); break;
      case 'M': voiceToggleMute(); break;              // 静音开关
      case 'V': voicePlay(2); break;                   // 试播吃药语音
      case 'D': schedPrint(); break;                   // 打印提醒时间表
      case 'Q': quietOn = !quietOn; quietSave(); break;// 免打扰开/关
      case 'E': batRead(); Serial.printf("[BATT] %.0f mV (%d%%) %s\n", batMv, batPct(), batLow ? "LOW!" : "OK"); break;
      case 'P': Serial.printf("[统计] 今日提醒 %d 次 / 确认 %d 次\n", statTrig, statCfm);
                Serial.printf("[统计] 漏接记录: %s\n", missLog.length() ? missDisplay().c_str() : "无"); break;
      case 'X': forceBatLow = !forceBatLow; Serial.printf("[测试] forceBatLow=%d\n", forceBatLow); break;
      case 'W': printStaRssi(); break;                 // 客户端信号强度
      case 'Z': Serial.printf("[时间] 固件=%02d:%02d, 距上次发帧=%lu ms\n", sysHour, sysMinute, millis() - lastAsrTimeTx); break;   // 诊断: 主固件软时钟与发帧是否正常
      case 'O': if (oledSleep) { oledSleep = false; oledManual = false; if (screenOK) oledCmd(0xAF);
                 Serial.println("[OLED] 手动亮屏(恢复自动调度)"); }
                 else { oledSleep = true; oledManual = true; if (screenOK) oledCmd(0xAE);
                 Serial.println("[OLED] 手动灭屏(再发O亮屏)"); }
                 break;                    // O = 灭/亮切换, 不依赖免打扰时段, 也不被自动调度打断
      case 'q': quietOn = false; quietStartMin = 22 * 60; quietEndMin = 7 * 60; quietSave();
                Serial.println("[Quiet] 已恢复默认 22:00-07:00 关闭"); break;   // 撤销测试用的免打扰改动
      case '1': serialOverride(); gCorner = false; appState = ST_IDLE; idleClockMode = false; idlePhaseAt = now;
                drawIdleFace(0,0,0,false,0,0,true,0,false);
                eyeMood=0; eyeDx=0; eyeDy=0; eyeBlink=false; eyeYOff=0; eyeTilt=0; eyeCheeks=true; exprFrame=-1; break;
      case '2': serialOverride(); gCorner = true; appState = ST_REMIND; remindType = 2; remindQuiet = true; showRemindFace(2); break;
      case '3': serialOverride(); gCorner = true; appState = ST_REMIND; remindType = 1; remindQuiet = true; showRemindFace(1); break;
      case '4': serialOverride(); gCorner = true; appState = ST_REMIND; remindType = 3; remindQuiet = true; showRemindFace(3); break;
      case '5': serialOverride(); gCorner = true; appState = ST_RESPOND; encourage = true;  drawRespondFace(0, true);  exprFrame = 0; break;
      case '6': serialOverride(); gCorner = true; appState = ST_RESPOND; encourage = false; drawRespondFace(0, false); exprFrame = 0; break;
      case '7': serialOverride(); Serial.println("[串口] 失落脸(ST_MISS)"); enterMiss(now); break;   // 失落脸
      case '8': serialOverride(); enterDemo(3, now, false); break;   // 犯困(4秒回待机)
      case '9': serialOverride(); enterDemo(2, now, false); break;   // 大笑脸(4秒回待机)
      case 'C': webCancel(); idleEnterClock(now); break;   // 强制整屏大时钟
      case '[': fwdTrim -= 5; trimSave(); Serial.printf("[纠偏] fwdTrim=%d\n", fwdTrim); break;
      case ']': fwdTrim += 5; trimSave(); Serial.printf("[纠偏] fwdTrim=%d\n", fwdTrim); break;
      case 'F': case 'f': webCancel(); dbgDir = MOT_FWD;   break;
      case 'B': case 'b': webCancel(); dbgDir = MOT_BACK;  break;
      case 'L': case 'l': webCancel(); dbgDir = MOT_LEFT;  break;
      case 'R': case 'r': webCancel(); dbgDir = MOT_RIGHT; break;
      case 'S': case 's': webCancel(); break;
    }
  }
}

// ==================== WiFi 调试面板 ====================
const char HTML[] PROGMEM = R"===(<!DOCTYPE html><html lang="zh-CN"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<link rel="icon" href="data:,">
<title>乐伴 · 陪爸妈的小机器人</title>
<style>
:root{--bg:#F6F4F1;--card:#FFF;--line:#E2DDD6;--ink:#1A1A1A;--ink2:#5A5A5A;
      --brand:#B4451A;--brand-d:#8C3412;--ok:#2E7D32;--warn:#B3261E}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{overflow-x:hidden}
body{margin:0;background:var(--bg);color:var(--ink);font-size:19px;line-height:1.5;
     font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif;
     padding:18px 14px 44px}
.head{text-align:center;margin:0 auto 18px;max-width:420px}
.head h1{margin:0;font-size:26px;font-weight:600;letter-spacing:2px}
.head p{margin:6px 0 0;font-size:15px;color:var(--ink2)}
.big{display:block;width:100%;max-width:420px;margin:0 auto 16px;background:var(--brand);
     color:#fff;border:none;border-radius:14px;padding:24px 12px;font-size:22px;font-weight:600;
     font-family:inherit;cursor:pointer;box-shadow:0 3px 0 var(--brand-d);text-align:center}
.big:active{transform:translateY(3px);box-shadow:none}
.big span{display:block;font-size:14px;font-weight:400;margin-top:8px;opacity:.92;line-height:1.4}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;
      padding:14px;margin:0 auto 14px;max-width:420px}
.card h2{margin:0 0 12px;font-size:17px;font-weight:600;color:var(--ink2)}
.grid{display:grid;gap:10px}
.g2{grid-template-columns:1fr 1fr}
.g3{grid-template-columns:1fr 1fr 1fr}
button.n{background:#FFF;border:1px solid var(--line);color:var(--ink);border-radius:12px;
         padding:17px 4px;font-size:19px;font-family:inherit;cursor:pointer;min-height:60px}
button.n:active{background:#EFEAE3}
button.stop{color:var(--warn);border-color:#E9C6C2}
button.ghost{background:#F1EDE7}
.state{display:grid;grid-template-columns:1fr 1fr;gap:10px;font-size:17px;color:var(--ink2)}
.state b{display:block;color:var(--ink);font-size:19px;font-weight:600;margin-top:2px}
#status{max-width:420px;margin:14px auto 0;padding:14px;border-radius:10px;background:#EDE8E1;
        font-size:16px;text-align:center;min-height:22px}
.ok{color:var(--ok);font-weight:600}
.err{color:var(--warn);font-weight:600}
details{max-width:420px;margin:0 auto 14px;background:var(--card);border:1px solid var(--line);
        border-radius:12px;overflow:hidden}
summary{padding:17px 14px;font-size:19px;font-weight:600;cursor:pointer;list-style:none;position:relative}
summary::-webkit-details-marker{display:none}
summary:after{content:"展开";position:absolute;right:14px;top:50%;transform:translateY(-50%);
              font-size:15px;color:var(--ink2);font-weight:400}
details[open] summary:after{content:"收起"}
.dbody{padding:0 14px 14px}
input[type=range]{width:100%;height:34px;accent-color:var(--brand)}
input[type=time],select{background:#FFF;color:var(--ink);border:1px solid var(--line);
  border-radius:8px;padding:10px;font-size:17px;font-family:inherit}
.row{display:flex;gap:8px;align-items:center;margin:10px 0;font-size:17px}
.sched-row{display:flex;gap:8px;align-items:center;margin:8px 0;font-size:16px}
</style></head><body>

<div class="head">
<h1>乐伴</h1>
<p>陪爸妈的小机器人</p>
</div>

<button class="big" onclick="go('/pill','吃药提醒')">
按下开始吃药提醒
<span>机器人会说话、屏幕变脸；没人理它就晃动提醒</span>
</button>

<div class="card">
<h2>机器人现在</h2>
<div class="state">
<div>时间<b id="robottime">--:--</b></div>
<div>电量<b id="batt">--</b></div>
<div>屏幕<b id="oledst">--</b></div>
<div>声音<b id="mutest">--</b></div>
</div>
</div>

<div class="card">
<h2>其他提醒</h2>
<div class="grid g2">
<button class="n" onclick="go('/run','活动提醒')">活动提醒</button>
<button class="n" onclick="go('/moon','晚安提醒')">晚安提醒</button>
</div>
</div>

<div class="card">
<h2>让它动一动</h2>
<div class="grid g2">
<button class="n" onclick="go('/f','前进')">前进</button>
<button class="n" onclick="go('/b','后退')">后退</button>
<button class="n" onclick="go('/l','左转')">左转</button>
<button class="n" onclick="go('/r','右转')">右转</button>
</div>
<button class="n stop" style="width:100%;margin-top:10px" onclick="go('/s','停止')">停止</button>
<div class="row"><span style="white-space:nowrap">速度</span>
<input id="spd" type="range" min="80" max="240" step="10" value="180" oninput="spdShow()" onchange="saveSpd()">
<span id="spdval" style="min-width:46px;text-align:right">180</span></div>
</div>

<div class="card">
<h2>语音测试</h2>
<div class="grid g2">
<button class="n" onclick="go('/vp1','吃药语音')">吃药语音</button>
<button class="n" onclick="go('/vp2','活动语音')">活动语音</button>
<button class="n" onclick="go('/vp3','晚安语音')">晚安语音</button>
<button class="n" onclick="go('/vp4','回应语音')">回应语音</button>
</div>
<button class="n ghost" style="width:100%;margin-top:10px" onclick="go('/vmute','静音开关')">开关声音</button>
</div>

<div class="card">
<h2>屏幕</h2>
<button class="n ghost" style="width:100%" onclick="oledToggle()">点亮 / 熄灭屏幕</button>
</div>

<details>
<summary>表情预览</summary>
<div class="dbody">
<div class="grid g3">
<button class="n" onclick="go('/thumb','点赞')">点赞</button>
<button class="n" onclick="go('/heart','爱心')">爱心</button>
<button class="n" onclick="go('/face','平常脸')">平常脸</button>
<button class="n" onclick="go('/grin','大笑脸')">大笑脸</button>
<button class="n" onclick="go('/sleepy','犯困')">犯困</button>
<button class="n" onclick="go('/miss','失落')">失落</button>
</div>
<button class="n ghost" style="width:100%;margin-top:10px" onclick="toggleIdle()">切换 表情 / 时钟</button>
</div>
</details>

<details>
<summary>提醒时间表</summary>
<div class="dbody">
<div id="schedbox"></div>
<div class="grid g2" style="margin-top:12px">
<button class="n" onclick="saveSched()">保存</button>
<button class="n ghost" onclick="go('/scheddef','恢复默认')">恢复默认</button>
</div>
</div>
</details>

<details>
<summary>夜间免打扰</summary>
<div class="dbody">
<div class="row">
<input id="qs" type="time" value="22:00"><span>到</span>
<input id="qe" type="time" value="07:00">
</div>
<div class="row"><label><input id="qen" type="checkbox"> 这段时间不打扰</label></div>
<button class="n" style="width:100%" onclick="saveQuiet()">保存</button>
</div>
</details>

<details>
<summary>使用记录</summary>
<div class="dbody">
<div id="stats" style="font-size:17px;color:var(--ink)">今日提醒 0 次 · 确认 0 次</div>
<div id="missbox" style="font-size:16px;color:var(--ink2);margin:10px 0">漏接记录：暂无</div>
<button class="n ghost" style="width:100%" onclick="go('/missclear','清空漏接记录')">清空漏接记录</button>
</div>
</details>

<details>
<summary>答辩演示设置</summary>
<div class="dbody">
<div class="grid g2">
<button class="n" onclick="go('/auto1','开启自动演示')">开启自动演示</button>
<button class="n ghost" onclick="go('/auto0','暂停自动演示')">暂停自动演示</button>
</div>
<button class="n ghost" style="width:100%;margin-top:10px" onclick="syncTime()">用手机时间校时</button>
</div>
</details>

<div id="status">连上机器人后，请关闭手机移动数据。</div>

<script>
function say(msg,cls){var s=document.getElementById('status');if(!s)return;s.className=cls||'';s.textContent=msg;}
function go(c,name){
  say('正在发送：'+name);
  fetch(c,{cache:'no-store'}).then(function(r){
    if(!r.ok) throw new Error('bad'); return r.text();
  }).then(function(t){
    if(t && t.charAt(0)==='!'){ say(t.slice(1),'err'); return; }
    say('已发送：'+name,'ok');
  }).catch(function(){ say('没有送到，请关闭手机移动数据再试','err'); });
}
function setOledUI(on){
  var e=document.getElementById('oledst');
  if(e) e.textContent=on?'亮着':'已熄灭';
}
function oledToggle(){
  say('正在切换屏幕');
  fetch('/oled',{cache:'no-store'}).then(function(r){
    if(!r.ok) throw new Error('bad'); return r.text();
  }).then(function(t){
    var on=(t.trim()==='ON');
    setOledUI(on);
    say(on?'屏幕已点亮':'屏幕已熄灭','ok');
  }).catch(function(){ say('切换失败，请关闭手机移动数据再试','err'); });
}
function spdShow(){ document.getElementById('spdval').textContent=document.getElementById('spd').value; }
function toggleIdle(){
  say('正在切换');
  fetch('/toggleidle',{cache:'no-store'}).then(function(r){return r.text();})
  .then(function(t){ say((t==='CLOCK')?'已切换到：大时钟':'已切换到：笑脸','ok'); })
  .catch(function(){ say('没有送到，请关闭手机移动数据再试','err'); });
}
function saveSpd(){
  var v=document.getElementById('spd').value;
  fetch('/spd?val='+v,{cache:'no-store'}).then(function(r){return r.text();})
  .then(function(t){ document.getElementById('spdval').textContent=t; say('速度已保存：'+t,'ok'); });
}
function syncTime(){
  var d=new Date(), h=d.getHours(), m=d.getMinutes();
  say('正在校对时间');
  fetch('/settime?h='+h+'&m='+m,{cache:'no-store'}).then(function(r){return r.text();})
  .then(function(t){
    say('时间已校对：'+t,'ok');
    document.getElementById('robottime').textContent=t;
  }).catch(function(){ say('校对失败，请关闭手机移动数据再试','err'); });
}
var spdInit=false, schedInit=false, quietInit=false;
function p2(x){return (x<10?'0':'')+x;}
function buildSched(s){
  var box=document.getElementById('schedbox'); box.innerHTML='';
  for(var i=0;i<6;i++){
    var hh='09',mm='00',t=2,en=(i<5);
    if(s && s[i]){var part=s[i].split(':');
      if(part.length>=4){hh=part[0];mm=part[1];t=parseInt(part[2],10);en=(part[3]==='1');}}
    var row=document.createElement('div');
    row.className='sched-row';
    row.innerHTML='<input id="st'+i+'" type="time" value="'+hh+':'+mm+'">'
     +'<select id="ss'+i+'">'
     +'<option value="2"'+(t===2?' selected':'')+'>吃药</option>'
     +'<option value="1"'+(t===1?' selected':'')+'>活动</option>'
     +'<option value="3"'+(t===3?' selected':'')+'>晚安</option></select>'
     +'<label style="margin-left:auto"><input id="se'+i+'" type="checkbox"'+(en?' checked':'')+'> 开</label>';
    box.appendChild(row);
  }
}
function saveSched(){
  var blob=[];
  for(var i=0;i<6;i++){
    var tv=document.getElementById('st'+i).value||'';
    if(tv.length<5) continue;
    var hh=parseInt(tv.slice(0,2),10), mm=parseInt(tv.slice(3,5),10);
    if(isNaN(hh)||isNaN(mm)) continue;
    var t=parseInt(document.getElementById('ss'+i).value,10);
    var en=document.getElementById('se'+i).checked?1:0;
    blob.push(p2(hh)+':'+p2(mm)+':'+t+':'+en);
  }
  say('正在保存时间表');
  fetch('/schedsave?s='+encodeURIComponent(blob.join(',')),{cache:'no-store'}).then(function(r){return r.text();})
  .then(function(t){ say('已保存 '+t+' 条提醒','ok'); })
  .catch(function(){ say('保存失败','err'); });
}
function saveQuiet(){
  var s=document.getElementById('qs').value+'-'+document.getElementById('qe').value+(document.getElementById('qen').checked?':1':':0');
  say('正在保存免打扰设置');
  fetch('/quietsave?s='+encodeURIComponent(s),{cache:'no-store'}).then(function(r){return r.text();})
  .then(function(t){ say('免打扰已保存'+(t.slice(12)==='1'?'（已启用）':'（已关闭）'),'ok'); })
  .catch(function(){ say('保存失败','err'); });
}
var pollBusy=false;
function poll(){
  if(pollBusy || document.hidden) return;
  pollBusy=true;
  fetch('/wifistat',{cache:'no-store'}).then(function(r){return r.json();}).then(function(j){
    if(!spdInit && j.spd){spdInit=true;document.getElementById('spd').value=j.spd;spdShow();}
    if(j.time){document.getElementById('robottime').textContent=j.time;}
    if(!schedInit && j.sched){schedInit=true;buildSched(j.sched.split(','));}
    if(!quietInit && j.quiet){quietInit=true;
      document.getElementById('qs').value=j.quiet.slice(0,5);
      document.getElementById('qe').value=j.quiet.slice(6,11);
      document.getElementById('qen').checked=(j.quiet.length>=13&&j.quiet.charAt(12)==='1');}
    if(j.bat){
      var be=document.getElementById('batt');
      be.textContent=(j.bat/1000).toFixed(2)+'V  '+j.batp+'%';
      be.style.color=(j.low===1)?'#B3261E':'#1A1A1A';
    }
    if(j.mute!==undefined){
      var me=document.getElementById('mutest');
      if(me){ me.textContent=(j.mute===1)?'静音':'正常'; me.style.color=(j.mute===1)?'#B3261E':'#1A1A1A'; }
    }
    if(j.sttrg!==undefined){
      document.getElementById('stats').textContent='今日提醒 '+j.sttrg+' 次 · 确认 '+j.stcfm+' 次';
    }
    if(j.oled!==undefined) setOledUI(j.oled===1);
    if(j.missd!==undefined){
      var mb=document.getElementById('missbox');
      if(!j.missd){ mb.textContent='漏接记录：暂无'; }
      else{
        var arr=j.missd.split(',');
        mb.textContent='漏接记录：'+arr.map(function(x){var q=x.split('|');return q[1]+' '+q[2];}).join('、');
      }
    }
  }).catch(function(){}).then(function(){pollBusy=false;});
}
setInterval(poll,15000); poll();
document.addEventListener('visibilitychange',function(){ if(!document.hidden) poll(); });
syncTime();
</script>
</body></html>
)===";
#include "html_gz.h"   // 上面这段 HTML 已压成 gzip: 11048 -> 3604 字节
WebServer server(80);

void onWifiStat() {                  // 网页同步: 转速/时间/时间表/免打扰/电量
  char t[6];
  snprintf(t, sizeof(t), "%02d:%02d", sysHour, sysMinute);
  String j = "{\"spd\":" + String(maxSpeed) + ",\"time\":\"" + String(t) + "\"";
  j += ",\"sched\":\"" + schedToStr() + "\"";
  j += ",\"quiet\":\"" + quietToStr() + "\"";
  j += ",\"bat\":" + String((int)batMv) + ",\"batp\":" + String(batPct())
     + ",\"low\":" + (batLow ? "1" : "0");
  j += ",\"sttrg\":" + String(statTrig) + ",\"stcfm\":" + String(statCfm);
  j += ",\"mute\":" + String(voiceMuted ? 1 : 0);
  j += ",\"oled\":" + String(oledSleep ? 0 : 1);   // 1=亮 0=熄灭(含手动与夜间自动灭屏)
  j += ",\"missd\":\"" + missDisplay() + "\"";
  j += "}";
  sendClose(200, "application/json", j);
}

// WebServer 发完响应会进入 HC_WAIT_CLOSE, 最长等 HTTP_MAX_CLOSE_WAIT=5000ms,
// 这期间不 accept 新连接; 浏览器 HTTP/1.1 默认 keep-alive, 于是点击后要等 5~6 秒。
// 显式带 Connection: close, 浏览器读完立刻关连接, 等待立即结束。
void sendClose(int code, const char* type, const String& body) {
  server.sendHeader("Connection", "close");
  server.send(code, type, body);
  server.client().flush();     // 等 TCP 缓冲真正发完, 否则立刻 stop 会被 RST 丢弃, 浏览器重试→3秒
  server.client().stop();      // 主动断开: 不等 HTTP_MAX_CLOSE_WAIT 的 5 秒
}
void sendCloseP(int code, const char* type, const char* content) {
  server.sendHeader("Connection", "close");
  server.send_P(code, type, content);
  server.client().flush();
  server.client().stop();
}
void setupServer() {
  server.enableDelay(false);   // 去掉无连接时每轮 delay(1)
  server.on("/", []() {
    server.sendHeader("Connection", "close");
    server.sendHeader("Content-Encoding", "gzip");     // 首页走压缩, 11KB -> 3.6KB
    server.send_P(200, "text/html", (PGM_P)HTML_GZ, sizeof(HTML_GZ));
    server.client().stop();
  });
  server.on("/wifistat", onWifiStat);
  server.on("/pill", []() { webTrigger(2); sendClose(200, "text/plain", "PILL"); });
  server.on("/run",  []() { webTrigger(1); sendClose(200, "text/plain", "RUN"); });
  server.on("/moon", []() { webTrigger(3); sendClose(200, "text/plain", "MOON"); });
  server.on("/thumb",[]() { webFace(true);  sendClose(200, "text/plain", "THUMB"); });
  server.on("/heart",[]() { webFace(false); sendClose(200, "text/plain", "HEART"); });
  server.on("/home", []() { webCancel();  sendClose(200, "text/plain", "HOME"); });
  server.on("/face", []() { webFaceIdle(); sendClose(200, "text/plain", "FACE"); });
  server.on("/grin", []() { webDemo(2); sendClose(200, "text/plain", "GRIN"); });      // 大笑脸
  server.on("/sleepy", []() { webDemo(3); sendClose(200, "text/plain", "SLEEPY"); });  // 犯困
  server.on("/miss", []() { webDemo(4); sendClose(200, "text/plain", "MISS"); });      // 失落
  server.on("/toggleidle", []() { webToggleIdle(); sendClose(200, "text/plain", idleClockMode ? "CLOCK" : "FACE"); });
  server.on("/auto0",[]() { webSetAuto(false); sendClose(200, "text/plain", "AUTO0"); });
  server.on("/auto1",[]() { webSetAuto(true);  sendClose(200, "text/plain", "AUTO1"); });
  server.on("/f", []() { webCancel(); dbgDir = MOT_FWD;   sendClose(200, "text/plain", "F"); });
  server.on("/b", []() { webCancel(); dbgDir = MOT_BACK;  sendClose(200, "text/plain", "B"); });
  server.on("/l", []() { webCancel(); dbgDir = MOT_LEFT;  sendClose(200, "text/plain", "L"); });
  server.on("/r", []() { webCancel(); dbgDir = MOT_RIGHT; sendClose(200, "text/plain", "R"); });
  server.on("/s", []() { webCancel(); sendClose(200, "text/plain", "S"); });
  server.on("/wiggle", []() { webCancel(); wiggleMode = true; dbgDir = MOT_LEFT; sendClose(200, "text/plain", "W"); });
  server.on("/spd", []() {                       // 行驶转速滑块(存NVS断电不丢)
    int v = constrain(server.arg("val").toInt(), SPEED_MIN, SPEED_MAX);
    maxSpeed = v;
    Preferences prefs;
    prefs.begin("leban", false);
    prefs.putInt("spd", v);
    prefs.end();
    Serial.printf("[转速] maxSpeed=%d\n", maxSpeed);
    sendClose(200, "text/plain", String(v));
  });
  server.on("/vp1", []() { if (voiceMuted) { sendClose(200, "text/plain", "!🔇 静音中,请先点'静音开关'解除"); return; } voicePlay(2); sendClose(200, "text/plain", "VP1"); });
  server.on("/vp2", []() { if (voiceMuted) { sendClose(200, "text/plain", "!🔇 静音中,请先点'静音开关'解除"); return; } voicePlay(1); sendClose(200, "text/plain", "VP2"); });
  server.on("/vp3", []() { if (voiceMuted) { sendClose(200, "text/plain", "!🔇 静音中,请先点'静音开关'解除"); return; } voicePlay(3); sendClose(200, "text/plain", "VP3"); });
  server.on("/vp4", []() { if (voiceMuted) { sendClose(200, "text/plain", "!🔇 静音中,请先点'静音开关'解除"); return; } asrSendCmd("OK\n"); sendClose(200, "text/plain", "VP4"); });  // 回应语音走UART(voicePlay(4)已空实现)
  server.on("/vmute",[]() { voiceToggleMute(); sendClose(200, "text/plain", voiceMuted ? "MUTED" : "ON"); });
  server.on("/oled",[]() {               // 屏幕开/关(手动模式, 与串口 O 命令等效)
    if (oledSleep) { oledSleep = false; oledManual = false; if (screenOK) oledCmd(0xAF); }
    else { oledSleep = true; oledManual = true; if (screenOK) oledCmd(0xAE); }
    sendClose(200, "text/plain", oledSleep ? "OFF" : "ON");
  });
  server.on("/schedsave", []() {         // 网页保存提醒时间表
    String s = server.arg("s");
    if (s.length() == 0) { sendClose(400, "text/plain", "EMPTY"); return; }
    Preferences prefs; prefs.begin("leban", false);
    prefs.putString("sched", s); prefs.end();
    schedFromStr(s);
    Serial.printf("[Sched] 网页保存 %d 项\n", schedCount);
    sendClose(200, "text/plain", String(schedCount));
  });
  server.on("/scheddef", []() {          // 恢复默认时间表
    schedCount = 0;
    for (int i = 0; i < 5; i++) schedule[schedCount++] = schedDefaults[i];
    schedSave();
    sendClose(200, "text/plain", "DEF");
  });
  server.on("/quietsave", []() {         // 网页保存夜间免打扰
    quietFromStr(server.arg("s"));
    quietSave();
    sendClose(200, "text/plain", quietToStr());
  });
  server.on("/missclear", []() {        // 网页清空漏接记录(护工处理完老人漏接后)
    missLog = "";
    statTrig = 0; statCfm = 0;
    statSave();
    Serial.println("[统计] 漏接记录已清空");
    sendClose(200, "text/plain", "OK");
  });
  server.on("/settime", []() {            // 网页同步手机时间到机器人软时钟
    int h = constrain(server.arg("h").toInt(), 0, 23);
    int m = constrain(server.arg("m").toInt(), 0, 59);
    sysHour = h; sysMinute = m;
    lastMinuteTick = millis();            // 重置软时钟计时基准
    { Preferences p; p.begin("leban", false); p.putInt("clk_h", h); p.putInt("clk_m", m); p.end(); }   // 掉电/烧录重启后恢复
    for (int i = 0; i < MAX_SCHED; i++) lastTrigMin[i] = -1;   // 跳分钟后重置触发记录
    char t[6];
    snprintf(t, sizeof(t), "%02d:%02d", h, m);
    Serial.printf("[网页校时] %s\n", t);
    sendClose(200, "text/plain", String(t));
  });
}

// ==================== 开机 ====================
void setup() {
  Serial.begin(115200);
  {   // 掉电诊断: 打印上次复位原因 (9=brownout, 电池电压瞬跌重启的证据)
    int rr = esp_reset_reason();
    Serial.printf("\n[复位原因] %d %s\n", rr,
      rr == 9 ? "<- BROWNOUT: 电池电压瞬跌导致重启!" : "");
  }
  {   // 读回纠偏值/转速/静音/时间表/免打扰
    Preferences prefs;
    prefs.begin("leban", false);
    fwdTrim = prefs.getInt("trim", 0);
    maxSpeed = prefs.getInt("spd", 180);
    voiceMuted = prefs.getBool("mute", false);
    sysHour  = prefs.getInt("clk_h", sysHour);   // 恢复网页同步过的软时钟: 烧录/重启不再退回08:00
    sysMinute = prefs.getInt("clk_m", sysMinute);
    String sc = prefs.getString("sched", "");
    String qc = prefs.getString("quiet", "");
    statDay  = prefs.getInt("stday", 0);        // 提醒互动统计
    statTrig = prefs.getInt("sttrg", 0);
    statCfm  = prefs.getInt("stcfm", 0);
    missLog  = prefs.getString("misslog", "");
    prefs.end();
    Serial.printf("[纠偏] fwdTrim=%d  [转速] maxSpeed=%d  [静音] %d\n", fwdTrim, maxSpeed, voiceMuted);
    if (sc.length() > 0) schedFromStr(sc);
    if (schedCount == 0) {                       // 首次开机: 写入默认时间表
      for (int i = 0; i < 5; i++) schedule[schedCount++] = schedDefaults[i];
      schedSave();
    }
    schedPrint();
    if (qc.length() > 0) quietFromStr(qc);
    Serial.printf("[Quiet] %s\n", quietToStr().c_str());
    Serial.printf("[统计] 今日提醒 %d / 确认 %d, 漏接 %s\n", statTrig, statCfm, missLog.length() ? "有" : "无");
  }
  // Strapping保护: 电机脚先全部拉低, 跨过启动采样窗口
  pinMode(IN1, OUTPUT); digitalWrite(IN1, LOW);
  pinMode(IN2, OUTPUT); digitalWrite(IN2, LOW);
  pinMode(IN3, OUTPUT); digitalWrite(IN3, LOW);
  pinMode(IN4, OUTPUT); digitalWrite(IN4, LOW);
  delay(5);

  ledcAttach(IN1, PWM_FREQ, PWM_RES);
  ledcAttach(IN2, PWM_FREQ, PWM_RES);
  ledcAttach(IN3, PWM_FREQ, PWM_RES);
  ledcAttach(IN4, PWM_FREQ, PWM_RES);
  applyMotor(MOT_NONE, 0);

  pinMode(TAP_PIN, INPUT_PULLUP);   // 拍击按键

  // 语音模块: 触发线上电即高(避免开机误播), 确认线输入上拉
  digitalWrite(VP_MED, HIGH);   pinMode(VP_MED, OUTPUT);
  digitalWrite(VP_ACT, HIGH);   pinMode(VP_ACT, OUTPUT);
  digitalWrite(VP_SLEEP, HIGH); pinMode(VP_SLEEP, OUTPUT);
  // GPIO20 已改 UART TX(报时), 不再作触发脚; 空闲时由 UART 保持高
  pinMode(VP_ACK, INPUT_PULLUP);
  ASRTime.begin(ASR_TIME_BAUD, SERIAL_8N1, -1, VP_RESP);  // TX=GPIO21(与IN4互换后), RX不用
  asrTimeTick(millis());

  // 电池分压采样: GPIO0(ADC1_CH0), 11dB衰减量程约0-3.1V, 并联锂电配2:1分压(满电4.2V→2.1V)
  analogSetPinAttenuation(BATT_PIN, ADC_11db);
  batRead(); lastBatRead = millis();

  // Strapping 保护: GPIO9/10 是 C3 启动模式采样脚, 设为 PULLUP 防误进下载模式
  pinMode(GPIO_NUM_9,  INPUT_PULLUP);
  pinMode(GPIO_NUM_10, INPUT_PULLUP);
  // 语音触发线 GPIO5/6/7: 低电平150ms脉冲触发语音板, 待机必须稳定高电平。
  // 此前从未 pinMode, 本 core 的 digitalWrite 对未挂总线的引脚无效, 触发脚一直浮空,
  // 语音板被漂移电平拉低 -> 一直喊"该吃药/该喝水"。
  pinMode(5, OUTPUT); digitalWrite(5, HIGH);
  pinMode(6, OUTPUT); digitalWrite(6, HIGH);
  pinMode(7, OUTPUT); digitalWrite(7, HIGH);

  // OLED
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(400000);
  Wire.setTimeOut(25);   // 10ms 在电机噪声/中断抢占下偏紧, 25ms 兼顾不卡与容错
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() == 0) { oledAddr = 0x3C; screenOK = true; }
  else {
    Wire.beginTransmission(0x3D);
    if (Wire.endTransmission() == 0) { oledAddr = 0x3D; screenOK = true; }
  }
  Serial.printf("[OLED] addr=0x%02X screenOK=%d\n", oledAddr, screenOK ? 1 : 0);
  for (uint8_t a = 1; a < 127; a++) {          // 开机I2C扫描: 确认OLED/手势模块是否在线
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf("[I2C] 0x%02X\n", a);
  }
  if (screenOK) { initOLED(); drawLogo(); delay(2000); }   // 开机字标停留2秒

  gestureInit();                        // GY-9960 手势传感器(检测失败自动停用)

  // WiFi 热点
  Serial.println("WiFi AP starting...");
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  delay(200);
  WiFi.mode(WIFI_AP);
  WiFi.setTxPower(WIFI_POWER_11dBm);   // 11dBm 覆盖太差导致网页5~6秒才响应, 提到17dBm
  bool apOK = false;
  for (int t = 0; t < 3 && !apOK; t++) {
    apOK = WiFi.softAP("DeskRobot", "12345678", 1, 0, 4);
    Serial.printf("softAP attempt %d -> %s\n", t + 1, apOK ? "OK" : "FAIL");
    if (!apOK) { delay(500); WiFi.mode(WIFI_AP); }
  }
  setupServer();
  server.begin();
  Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());

  // STA联网校时(可选): 连不上自动回纯AP, 不影响任何功能
  tryStaConnect();
  if ((WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED) {
    staActive = true;
    timeClient.begin();
    syncClockFromNTP();
    lastNtpSync = millis();
  }

  // 睁眼开机动画: 字标期间闭着眼, 联网结束后睁开
  if (screenOK) { drawEyes(0, 0, 0, true); delay(350); drawEyes(0, 0, 0, false); }

  unsigned long now = millis();
  bootStart = now; nextDemoAt = now + DEMO_BOOT_MS;
  lastMinuteTick = now;
  idlePhaseAt = now;                 // 开机: 先亮10秒笑脸再进大时钟

  taskWdtInit();                     // 初始化收尾阶段再挂看门狗, 避免开机长延时误触发
}

// ==================== WiFi 自愈 ====================
// 电池供电下电机浪涌可能拽低电压导致WiFi掉线, 检测到AP丢失则自动重启
// (STA联网时用AP_STA模式恢复, 不影响NTP校时)
unsigned long lastWifiCheck = 0;
void wifiWatchdog(unsigned long now) {
  if (now - lastWifiCheck < 5000) return;
  lastWifiCheck = now;
  if (!(WiFi.getMode() & WIFI_AP) || !WiFi.softAPIP()) {
    Serial.println("[WiFi] AP lost, restarting...");
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(staActive ? WIFI_AP_STA : WIFI_AP);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    if (staActive && curSsid[0]) WiFi.begin(curSsid, curPwd);
    if (WiFi.softAP("DeskRobot", "12345678", 1, 0, 4))
      Serial.println("[WiFi] AP restored");
    else
      Serial.println("[WiFi] AP restore FAILED");
  }
}

// ==================== 任务看门狗 ====================
// SDK默认已开TWDT(5s). 这里改成10s并把loop任务挂进去:
// loop每轮喂一次, 真卡死(总线/协议栈异常)超时自动重启, 避免现场黑屏假死
void taskWdtInit() {
  esp_task_wdt_config_t cfg = {10000, 0, true};
  esp_task_wdt_reconfigure(&cfg);
  esp_task_wdt_add(NULL);
}

// ---------------- OLED 热插 / 掉线自恢复 ----------------
// 分步接线时屏幕常在板子上电之后才接上。原逻辑只在 setup() 探测一次 I2C,
// 那次没接好 screenOK 就永久为 false, 之后所有 if(screenOK) 全被跳过,
// 屏幕再也不亮, 只能复位。这里低频复检: 接上后重新初始化并强制重绘;
// 运行中拔掉再插回也能自动恢复。已点亮且在线时每2秒只多做1次空探测。
unsigned long lastOledProbe = 0;
byte oledMissCnt = 0;

void oledNightTick(unsigned long now) {   // 夜间灭屏调度: 免打扰+待机+无操作 -> 灭; 提醒/操作/时段结束 -> 亮
  if (oledManual) return;                 // 手动模式: O 命令直接控制, 自动调度让位
  if (demoEnabled || !screenOK) return;   // 演示模式不灭屏(答辩场景); 屏幕离线时交给热插检测
  if (!isQuietNow()) { if (oledSleep) oledWake(now); return; }   // 时段结束自动亮回
  bool busy = (appState != ST_IDLE);                             // 提醒/回应/失落执行中保持亮
  bool held = (now < manualLockUntil) || (now - oledWakeHold < 30000UL);
  if (busy || held) { if (oledSleep) oledWake(now); return; }
  if (!oledSleep) {                                              // 夜里无提醒无操作 30 秒 -> 灭屏省电防烧屏
    oledSleep = true;
    oledCmd(0xAE);
    Serial.println("[OLED] 夜间灭屏(免打扰时段)");
  }
}
void oledHotplugTick(unsigned long now) {
  if (now - lastOledProbe < 2000) return;      // 2秒一次, 避免 I2C 探测拖慢 loop
  lastOledProbe = now;

  byte a = 0;
  byte probe = screenOK ? oledAddr : 0x3C;
  Wire.beginTransmission(probe);
  if (Wire.endTransmission() == 0) a = probe;
  else if (!screenOK) {                       // 未点亮时再试备用地址 0x3D
    Wire.beginTransmission(0x3D);
    if (Wire.endTransmission() == 0) a = 0x3D;
  }

  if (screenOK) {
    if (a) { oledMissCnt = 0; return; }        // 在线, 清零误判计数
    if (++oledMissCnt < 3) return;            // 连续3次(6秒)无应答才判掉线
    screenOK = false; oledMissCnt = 0;
    Serial.println("[OLED] 屏幕离线, 等待重新接入");
    return;
  }

  if (!a) return;                             // 仍未接上, 下轮再试
  oledAddr = a;
  screenOK = true;
  initOLED();                                 // 重发初始化序列(电荷泵/开显示)
  eyeMood = -1; exprFrame = -1; lastClockMin = -1;  // 强制各状态机重绘当前帧
  Serial.printf("[OLED] 热插接入 addr=0x%02X, 已重新初始化\n", a);
}

void loop() {
  unsigned long now = millis();
  server.handleClient();
  serialTick();                                // 串口调试命令
  tickClock(now);
  oledHotplugTick(now);                        // 屏幕后接/掉线重连(分步接线必用)
  oledNightTick(now);                          // 夜间自动灭屏/唤醒调度
  appTick(now);
  faceAnimTick(now);                           // 待机眨眼/张望 + 提醒动画
  rockRamp(now);                               // 晃动斜坡在所有状态下都可软停
  voiceTick(now);                              // 语音触发线非阻塞释放
  muteFlashTick(now);                          // 静音反馈闪烁(非阻塞, 原300ms delay已移除)
  asrTimeTick(now);                            // 每秒向语音模块发 HHMM 时间帧
  batTick(now);                                // 低电量采样(待机且电机静止时)
  statTick();                                  // 互动统计跨天清零检查
  gestureTick(now);                            // GY-9960 隔空手势
  wifiWatchdog(now);                           // WiFi 自愈检测
  // NTP校时的 timeClient.update() 会阻塞约1s, 只在待机且电机静止时执行,
  // 避免卡在 rockRamp 软启动中途造成电机出力失控或掉压重启
  if (appState == ST_IDLE && !rockActive) ntpTick(now);
  if (appState == ST_IDLE && !rockActive) motorTick(now);   // 调试行驶(待机且晃动已停稳)
  esp_task_wdt_reset();                        // 喂狗: 本轮循环正常走完
}
