#!/usr/bin/env python3
"""檢查 QEMU screendump 的畫面上,某一列字元格是否正好畫著指定文字。

用法: tools/fb-check.py <screen.ppm> <font8x8.c> <列號>:<文字> ...
  列號以 8x8 字元格為單位,可用負數從底部算(-1 = 最後一列)。
  依 font8x8.c 的點陣逐像素比對:亮的像素該亮、暗的該暗。全部符合才回傳 0。
"""
import re
import sys


def load_ppm(path):
    data = open(path, 'rb').read()
    tokens, pos = [], 0
    while len(tokens) < 4:                       # P6 w h maxval
        m = re.compile(rb'\s*(#[^\n]*\n\s*)*(\S+)').match(data, pos)
        tokens.append(m.group(2))
        pos = m.end()
    w, h = int(tokens[1]), int(tokens[2])
    return w, h, data[pos + 1:]


def load_font(path):
    rows = re.findall(r'\{\s*((?:0x[0-9A-Fa-f]{2}\s*,?\s*){8})\}', open(path).read())
    return [[int(b, 16) for b in re.findall(r'0x[0-9A-Fa-f]{2}', r)] for r in rows]


def main():
    ppm, fontfile, specs = sys.argv[1], sys.argv[2], sys.argv[3:]
    w, h, px = load_ppm(ppm)
    font = load_font(fontfile)
    nrows = h // 8
    lit = lambda x, y: sum(px[(y * w + x) * 3:(y * w + x) * 3 + 3]) > 3 * 128
    ok = True
    for spec in specs:
        row_s, text = spec.split(':', 1)
        row = int(row_s) % nrows
        bad = 0
        for i, ch in enumerate(text):
            glyph = font[ord(ch) & 0x7F]
            for gy in range(8):
                for gx in range(8):
                    want = bool(glyph[gy] & (1 << gx))
                    if lit(i * 8 + gx, row * 8 + gy) != want:
                        bad += 1
        print(('[PASS]' if bad == 0 else '[FAIL]') + f' 第 {row} 列: {text!r}' +
              ('' if bad == 0 else f'({bad} 個像素不符)'))
        ok = ok and bad == 0
    sys.exit(0 if ok else 1)


main()
