/* ================================================
 * ScreenTest_S3
 * ESP32-S3 SuperMini 单独测试 0.96寸 SSD1306 128x64 OLED (I2C)
 * ------------------------------------------------
 * 接线:
 *   OLED VCC -> 3V3   (必须3.3V, 不要接5V)
 *   OLED GND -> GND
 *   OLED SDA -> GPIO8
 *   OLED SCL -> GPIO9
 * 串口: 115200
 * 现象:
 *   1) 串口打印芯片型号/主频 + I2C扫描结果(正常应看到 0x3C)
 *   2) 屏幕每2.5秒轮换一张测试图:
 *      边框+对角线 -> 8x8棋盘 -> 笑脸 -> 渐变柱
 *   3) 屏幕掉线会自动重新扫描, 插回后自动恢复显示
 * 说明:
 *   不依赖Adafruit库, 直接发SSD1306命令, 与主程序LeBan_Robot同一套初始化序列
 *   测屏时不接电机/语音/手势, 避免干扰
 * ================================================ */
#include <Wire.h>
#include <math.h>

#define OLED_SDA 8
#define OLED_SCL 9

uint8_t oledAddr = 0x3C;
bool screenOK = false;
uint8_t buf[1024];

// ---------------- 显存绘制 ----------------
void clearBuf() { memset(buf, 0, 1024); }

void px(int x, int y) {
  if (x < 0 || x > 127 || y < 0 || y > 63) return;
  buf[(y / 8) * 128 + x] |= (1 << (y & 7));
}

void pxBlack(int x, int y) {
  if (x < 0 || x > 127 || y < 0 || y > 63) return;
  buf[(y / 8) * 128 + x] &= ~(1 << (y & 7));
}

void fillRect(int x, int y, int w, int h, int c) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      if (c) px(x + i, y + j);
      else pxBlack(x + i, y + j);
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

void fillCircle(int cx, int cy, int r, int c) {
  for (int dy = -r; dy <= r; dy++) {
    int dx = (int)sqrt((float)(r * r - dy * dy));
    fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

// ---------------- 测试图 ----------------
void drawPattern(uint8_t p) {
  clearBuf();
  switch (p) {
    case 0:  // 边框+对角线: 检查整屏128x64是否都能点亮, 有没有缺行缺列
      for (int x = 0; x < 128; x++) { px(x, 0); px(x, 63); }
      for (int y = 0; y < 64; y++) { px(0, y); px(127, y); }
      drawLine(1, 1, 126, 62);
      drawLine(126, 1, 1, 62);
      fillRect(3, 3, 6, 6, 1);
      fillRect(119, 3, 6, 6, 1);
      fillRect(3, 55, 6, 6, 1);
      fillRect(119, 55, 6, 6, 1);
      break;

    case 1:  // 8x8棋盘: 检查对比度、残影和刷新
      for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++)
          if (((x / 8) + (y / 8)) & 1) px(x, y);
      break;

    case 2:  // 笑脸: 检查像素完整性和圆形边缘
      fillCircle(64, 32, 30, 1);
      fillCircle(64, 33, 27, 0);
      fillCircle(52, 26, 6, 1);
      fillCircle(76, 26, 6, 1);
      for (int x = 44; x <= 84; x++) {
        float t = (x - 64) / 20.0f;
        int y = 38 + (int)(10.0f * (1.0f - t * t));
        px(x, y); px(x, y + 1);
      }
      break;

    default:  // 渐变柱: 检查亮度均匀性和扫描方向
      for (int x = 0; x < 128; x++) {
        int h = (x + 1) / 2;
        for (int y = 63 - h; y <= 63; y++) px(x, y);
      }
      break;
  }
}

// ---------------- SSD1306 驱动 ----------------
void oledCmd(uint8_t c) {
  Wire.beginTransmission(oledAddr);
  Wire.write(0x00); Wire.write(c);
  Wire.endTransmission();
}

bool initOLED() {
  uint8_t cmds[] = {0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
    0x20,0x00,0xA1,0xC8,0xDA,0x12,0x81,0x9F,0xD9,0xF1,0xDB,0x40,0xA4,0xA6,0xAF};
  // 0x81 0x9F: 对比度略降, 与主程序一致, 避免刷新电流尖峰
  for (int i = 0; i < (int)sizeof(cmds); i++) {
    Wire.beginTransmission(oledAddr);
    Wire.write(0x00); Wire.write(cmds[i]);
    if (Wire.endTransmission() != 0) return false;
  }
  return true;
}

bool showOLED() {
  for (int p = 0; p < 8; p++) {
    oledCmd(0xB0 + p); oledCmd(0x00); oledCmd(0x10);
    Wire.beginTransmission(oledAddr);
    Wire.write(0x40);
    for (int c = 0; c < 64; c++) Wire.write(buf[p * 128 + c]);
    if (Wire.endTransmission() != 0) return false;
    Wire.beginTransmission(oledAddr);
    Wire.write(0x40);
    for (int c = 64; c < 128; c++) Wire.write(buf[p * 128 + c]);
    if (Wire.endTransmission() != 0) return false;
  }
  return true;
}

// ---------------- I2C 扫描 ----------------
bool scanOLED() {
  bool found = false;
  uint8_t total = 0;
  Serial.println("I2C扫描:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  发现设备 0x%02X\n", a);
      total++;
      if (a == 0x3C || a == 0x3D) { oledAddr = a; found = true; }
    }
  }
  if (total == 0) Serial.println("  没有发现任何设备");
  return found;
}

// ---------------- 主流程 ----------------
uint8_t pattern = 0;
unsigned long lastSwitch = 0;
unsigned long lastScan = 0;

void showPattern(uint8_t p) {
  const char* names[] = {
    "边框+对角线(整屏/缺行缺列)",
    "8x8棋盘(对比度/残影)",
    "笑脸(像素完整性)",
    "渐变柱(亮度均匀性)"
  };
  Serial.printf("测试图%d: %s\n", p + 1, names[p]);
  drawPattern(p);
  if (!showOLED()) {
    Serial.println("写入失败: 屏幕可能掉线, 2秒后重新扫描");
    screenOK = false;
    return;
  }
  lastSwitch = millis();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== LeBan OLED 单独测试 (ESP32-S3 SuperMini) ===");
  Serial.printf("芯片: %s, %d核, %d MHz\n", ESP.getChipModel(), ESP.getChipCores(), getCpuFrequencyMhz());
  Serial.printf("接线: SDA=GPIO%d SCL=GPIO%d, OLED必须3.3V供电\n", OLED_SDA, OLED_SCL);

  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(100000);
  delay(100);

  if (scanOLED() && initOLED()) {
    screenOK = true;
    Serial.printf("SSD1306初始化成功, 地址0x%02X\n", oledAddr);
    showPattern(0);
    pattern = 1;
  } else {
    Serial.println("未找到OLED(0x3C/0x3D), 请检查VCC/GND/SDA/SCL是否插对插牢");
  }
}

void loop() {
  if (!screenOK) {
    if (millis() - lastScan > 2000) {
      lastScan = millis();
      if (scanOLED() && initOLED()) {
        screenOK = true;
        Serial.printf("SSD1306已连接, 地址0x%02X\n", oledAddr);
        showPattern(0);
        pattern = 1;
      }
    }
    return;
  }

  if (millis() - lastSwitch > 2500) {
    showPattern(pattern);
    pattern = (pattern + 1) % 4;
  }
}
