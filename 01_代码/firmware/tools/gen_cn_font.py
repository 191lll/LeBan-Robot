# -*- coding: utf-8 -*-
"""生成 16×16 中文点阵头文件（MSB-first，给 Adafruit_GFX drawBitmap 用）"""
import os
from PIL import Image, ImageDraw, ImageFont

CHARS = "等待提醒中已确认免打扰漏服未对时语音离线"
FONT = r"C:\Windows\Fonts\simhei.ttf"
OUT = r"C:\Users\lzq19\Desktop\仁爱杯\firmware\leban_pill\cn_font.h"
PREVIEW = r"C:\Users\lzq19\Desktop\仁爱杯\firmware\tools\cn_font_preview.png"

chars = []
for ch in CHARS:
    if ch not in chars:
        chars.append(ch)

font = ImageFont.truetype(FONT, 15)
glyphs = []

for ch in chars:
    img = Image.new("1", (16, 16), 0)
    d = ImageDraw.Draw(img)
    bbox = d.textbbox((0, 0), ch, font=font)
    w = bbox[2] - bbox[0]
    h = bbox[3] - bbox[1]
    x = (16 - w) // 2 - bbox[0]
    y = (16 - h) // 2 - bbox[1]
    d.text((x, y), ch, font=font, fill=1)
    px = img.load()
    rows = []
    for yy in range(16):
        b0 = b1 = 0
        for xx in range(8):
            if px[xx, yy]:
                b0 |= (1 << (7 - xx))
        for xx in range(8, 16):
            if px[xx, yy]:
                b1 |= (1 << (15 - xx))
        rows.append((b0, b1))
    glyphs.append((ch, rows))

with open(OUT, "w", encoding="utf-8") as f:
    f.write("// 自动生成，勿手改。16x16 中文点阵，MSB-first（Adafruit_GFX drawBitmap）\n")
    f.write("#pragma once\n#include <Arduino.h>\n\n")
    f.write("struct CnGlyph { const char* s; const uint8_t bmp[32]; };\n\n")
    f.write("const CnGlyph CN_TABLE[] = {\n")
    for ch, rows in glyphs:
        data = []
        for b0, b1 in rows:
            data.append("0x%02X,0x%02X" % (b0, b1))
        f.write('  {"%s", {%s}},\n' % (ch, ",".join(data)))
    f.write("};\n")
    f.write("const int CN_COUNT = %d;\n" % len(glyphs))

# 预览图：把字模按位还原，验证位序正确
cols = 10
rows_n = (len(glyphs) + cols - 1) // cols
scale = 4
pv = Image.new("1", (cols * 16 * scale, rows_n * 16 * scale), 0)
for i, (ch, rows) in enumerate(glyphs):
    cx = (i % cols) * 16 * scale
    cy = (i // cols) * 16 * scale
    for yy, (b0, b1) in enumerate(rows):
        for xx in range(8):
            if b0 & (1 << (7 - xx)):
                for dy in range(scale):
                    for dx in range(scale):
                        pv.putpixel((cx + xx * scale + dx, cy + yy * scale + dy), 1)
        for xx in range(8):
            if b1 & (1 << (7 - xx)):
                for dy in range(scale):
                    for dx in range(scale):
                        pv.putpixel((cx + (xx + 8) * scale + dx, cy + yy * scale + dy), 1)
pv.save(PREVIEW)

print("字符数:", len(glyphs), "->", "".join(ch for ch, _ in glyphs))
print("头文件:", OUT)
print("预览图:", PREVIEW)
