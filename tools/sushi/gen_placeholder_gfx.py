#!/usr/bin/env python3
"""鮨屋ミニゲームの暫定ドット絵を生成する（Pillow が必要）。

生成物は graphics/sushi/*.png（16色インデックスPNG）。ビルド時に gbagfx が
.4bpp / .gbapal へ変換する。素材はこのスクリプトによる自作で、外部素材は使っていない。

    python3 tools/sushi/gen_placeholder_gfx.py
"""
import os
import sys
from PIL import Image

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "graphics", "sushi")

# ---- palettes (index 0 = transparent) ----
FOOD_PAL = [
    (255, 0, 255),   # 0 transparent
    (24, 16, 16),    # 1 outline
    (248, 248, 240), # 2 rice
    (200, 200, 192), # 3 rice shade
    (136, 16, 32),   # 4 maguro dark
    (208, 40, 56),   # 5 maguro
    (240, 128, 56),  # 6 salmon
    (255, 208, 168), # 7 salmon stripe
    (232, 240, 248), # 8 ika
    (152, 184, 216), # 9 ika line
    (248, 216, 48),  # 10 tamago
    (200, 152, 24),  # 11 tamago dark
    (32, 56, 40),    # 12 nori
    (64, 160, 48),   # 13 menegi
    (160, 224, 96),  # 14 menegi tip
    (152, 96, 48),   # 15 wood (hangiri)
]
UI_PAL = [
    (255, 0, 255),   # 0 transparent
    (24, 24, 24),    # 1 black
    (248, 248, 248), # 2 white
    (248, 216, 32),  # 3 cursor yellow
    (232, 120, 16),  # 4 cursor orange
    (64, 200, 72),   # 5 gauge green
    (240, 208, 40),  # 6 gauge yellow
    (224, 48, 40),   # 7 gauge red
    (72, 72, 80),    # 8 gauge empty
    (240, 240, 232), # 9 bubble
    (160, 160, 168), # 10 bubble edge
    (120, 120, 120), # 11 served gray
    (64, 176, 248),  # 12 "OK" label
    (0, 0, 0), (0, 0, 0), (0, 0, 0),
]
BG_PAL = [
    (40, 28, 24),    # 0 backdrop
    (232, 216, 176), # 1 wall
    (200, 184, 144), # 2 wall shade
    (107, 63, 31),   # 3 wood dark
    (143, 90, 46),   # 4 wood mid
    (185, 127, 69),  # 5 wood light
    (233, 201, 143), # 6 board
    (207, 168, 108), # 7 board shade
    (43, 58, 107),   # 8 noren
    (75, 95, 155),   # 9 noren light
    (248, 248, 248), # 10 white
    (176, 176, 192), # 11 plate
    (120, 120, 144), # 12 plate shade
    (58, 42, 32),    # 13 tray
    (16, 16, 16),    # 14 black
    (24, 32, 64),    # 15 hud navy
]


def new_img(w, h, pal):
    img = Image.new("P", (w, h), 0)
    flat = []
    for c in pal:
        flat.extend(c)
    img.putpalette(flat + [0] * (768 - len(flat)))
    return img


def rect(img, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            img.putpixel((x, y), c)


def outline_rect(img, x0, y0, x1, y1, fill, edge=1):
    rect(img, x0, y0, x1, y1, edge)
    rect(img, x0 + 1, y0 + 1, x1 - 1, y1 - 1, fill)


def ellipse(img, cx, cy, rx, ry, fill, edge=None, oy=0):
    for y in range(int(cy - ry), int(cy + ry) + 1):
        for x in range(int(cx - rx), int(cx + rx) + 1):
            d = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
            if d <= 1.0:
                img.putpixel((x, y + oy), fill)
    if edge is not None:
        for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
                if not (0 <= x < img.width and 0 <= y + oy < img.height):
                    continue
                if img.getpixel((x, y + oy)) != 0:
                    continue
                d = ((x - cx) / (rx + 1)) ** 2 + ((y - cy) / (ry + 1)) ** 2
                if d <= 1.0:
                    img.putpixel((x, y + oy), edge)


# ---------------- ingredients 32x32 x6 ----------------
def ingredient_sheet():
    img = new_img(32, 32 * 6, FOOD_PAL)
    # 0 shari: hangiri (wooden tub) + rice
    o = 0
    ellipse(img, 15.5, o + 20, 14, 9, 15, 1)
    ellipse(img, 15.5, o + 16, 12, 6, 2, None)
    ellipse(img, 15.5, o + 17, 10, 4, 3, None)
    ellipse(img, 15.5, o + 15, 9, 3, 2, None)
    for x in range(4, 28, 6):
        img.putpixel((x, o + 25), 1)
    # 1 maguro block
    o = 32
    outline_rect(img, 3, o + 9, 28, o + 24, 5)
    rect(img, 4, o + 20, 27, o + 23, 4)
    for x in range(6, 26, 5):
        img.putpixel((x, o + 13), 4); img.putpixel((x + 1, o + 14), 4)
    # 2 salmon block with white stripes
    o = 64
    outline_rect(img, 3, o + 9, 28, o + 24, 6)
    for i in range(0, 30, 5):
        for t in range(0, 15):
            x = 4 + i + t // 2
            y = o + 10 + t
            if 4 <= x <= 27 and y <= o + 23:
                img.putpixel((x, y), 7)
    # 3 ika: white with blue grid
    o = 96
    outline_rect(img, 3, o + 8, 28, o + 25, 8)
    for x in range(7, 27, 5):
        rect(img, x, o + 9, x, o + 24, 9)
    for y in range(o + 12, o + 24, 5):
        rect(img, 4, y, 27, y, 9)
    # 4 tamago: yellow block + nori belt
    o = 128
    outline_rect(img, 3, o + 8, 28, o + 25, 10)
    rect(img, 4, o + 21, 27, o + 24, 11)
    rect(img, 13, o + 8, 18, o + 25, 12)
    # 5 menegi: bundle of thin green sprouts
    o = 160
    for i, x in enumerate(range(6, 27, 2)):
        top = o + 4 + (i % 3)
        rect(img, x, top, x, o + 27, 13)
        img.putpixel((x, top), 14); img.putpixel((x, top + 1), 14)
    rect(img, 5, o + 17, 27, o + 20, 12)  # tied band
    img.save(os.path.join(OUT, "ingredients.png"))


# ---------------- sushi 16x16 x13 ----------------
# 0 シャリだけ / 1-5 鮨 / 6-10 提供済みの鮨（1-5 を網目に薄くし、緑の印を重ねる） / 11 会計済み / 12 時間切れ
CHECK_MARK = (
    "..........XX",
    ".........XX.",
    "XX......XX..",
    ".XX....XX...",
    "..XX..XX....",
    "...XXXX.....",
    "....XX......",
)
NOTE = (
    "....XXXXXX..",
    "....XXXXXX..",
    "....X....X..",
    "....X....X..",
    "....X....X..",
    "....X....X..",
    ".XXXX.XXXX..",
    "XXXXXXXXXX..",
    "XXXXXXXXXX..",
    ".XXX..XXX...",
)
ANGER = (
    "...XX..XX...",
    "...XX..XX...",
    "...XX..XX...",
    "XXXX....XXXX",
    "XXX......XXX",
    "............",
    "............",
    "XXX......XXX",
    "XXXX....XXXX",
    "...XX..XX...",
    "...XX..XX...",
    "...XX..XX...",
)


def stamp(img, rows, x0, y0, color):
    """rows の形を、黒い縁取り付きで置く"""
    dots = [(x0 + x, y0 + y) for y, row in enumerate(rows) for x, ch in enumerate(row) if ch == "X"]
    top = y0 // 16 * 16
    for (x, y) in dots:
        for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            if 0 <= x + dx < 16 and top <= y + dy < top + 16:
                img.putpixel((x + dx, y + dy), 1)
    for p in dots:
        img.putpixel(p, color)

def sushi_sheet():
    img = new_img(16, 16 * 13, FOOD_PAL)

    def rice(o):
        ellipse(img, 7.5, o + 11, 6, 3, 2, 1)
        img.putpixel((5, o + 12), 3); img.putpixel((9, o + 13), 3)

    for k in range(6):
        o = 16 * k
        rice(o)
        if k == 1:      # maguro
            ellipse(img, 7.5, o + 8, 7, 3, 5, 1)
            rect(img, 3, o + 9, 11, o + 9, 4)
        elif k == 2:    # salmon
            ellipse(img, 7.5, o + 8, 7, 3, 6, 1)
            for x in (4, 7, 10):
                img.putpixel((x, o + 7), 7); img.putpixel((x + 1, o + 8), 7)
        elif k == 3:    # ika（シャリと見分けやすいよう、青みの格子を濃く入れる）
            ellipse(img, 7.5, o + 8, 7, 3, 8, 1)
            for x in (3, 5, 7, 9, 11):
                for y in (o + 6, o + 7, o + 8, o + 9, o + 10):
                    if img.getpixel((x, y)) == 8:
                        img.putpixel((x, y), 9)
            rect(img, 2, o + 8, 13, o + 8, 9)
        elif k == 4:    # tamago
            ellipse(img, 7.5, o + 7, 7, 3, 10, 1)
            rect(img, 6, o + 4, 9, o + 13, 12)
        elif k == 5:    # menegi (nori band)
            for x in range(2, 14, 2):
                rect(img, x, o + 2, x, o + 9, 13)
                img.putpixel((x, o + 2), 14)
            rect(img, 6, o + 3, 9, o + 13, 12)
    for k in range(1, 6):
        for y in range(16):
            for x in range(16):
                if (x + y) % 2 == 0:
                    img.putpixel((x, 16 * (k + 5) + y), img.getpixel((x, 16 * k + y)))
        stamp(img, CHECK_MARK, 2, 16 * (k + 5) + 5, 13)
    stamp(img, NOTE, 3, 16 * 11 + 3, 10)
    stamp(img, ANGER, 2, 16 * 12 + 2, 5)
    img.save(os.path.join(OUT, "sushi.png"))


# ---------------- cursor 32x32 x2 (bracket, down arrow) ----------------
def cursor_sheet():
    img = new_img(32, 64, UI_PAL)
    for (x, y, dx, dy) in ((0, 0, 1, 1), (31, 0, -1, 1), (0, 31, 1, -1), (31, 31, -1, -1)):
        for i in range(8):
            img.putpixel((x + dx * i, y), 1); img.putpixel((x, y + dy * i), 1)
            img.putpixel((x + dx * i, y + dy), 3); img.putpixel((x + dx, y + dy * i), 3)
            if i < 6:
                img.putpixel((x + dx * (i + 1), y + dy * 2), 4); img.putpixel((x + dx * 2, y + dy * (i + 1)), 4)
    # arrow
    o = 32
    for r in range(8):
        for x in range(16 - (8 - r), 16 + (8 - r)):
            img.putpixel((x, o + 14 + r), 3 if r < 6 else 4)
        img.putpixel((16 - (8 - r) - 1, o + 14 + r), 1)
        img.putpixel((16 + (8 - r), o + 14 + r), 1)
    rect(img, 12, o + 6, 19, o + 13, 3)
    rect(img, 11, o + 6, 11, o + 13, 1); rect(img, 20, o + 6, 20, o + 13, 1)
    rect(img, 11, o + 5, 20, o + 5, 1)
    img.save(os.path.join(OUT, "cursor.png"))


# ---------------- gauge 32x8 x12 (fill level 0..8, "OK", "FULL", "FAST") ----------------
GLYPHS = {
    "O": ("111", "101", "101", "101", "111"),
    "K": ("101", "101", "110", "101", "101"),
    "F": ("111", "100", "110", "100", "100"),
    "U": ("101", "101", "101", "101", "111"),
    "L": ("100", "100", "100", "100", "111"),
    "A": ("010", "101", "111", "101", "101"),
    "S": ("111", "100", "111", "001", "111"),
    "T": ("111", "010", "010", "010", "010"),
}


def label(img, o, text, fill):
    outline_rect(img, 4, o, 27, o + 7, fill)
    x = 16 - (4 * len(text) - 1) // 2
    for ch in text:
        for dy, row in enumerate(GLYPHS[ch]):
            for dx, bit in enumerate(row):
                if bit == "1":
                    img.putpixel((x + dx, o + 1 + dy), 2)
        x += 4


def gauge_sheet():
    img = new_img(32, 8 * 12, UI_PAL)
    for lv in range(9):
        o = 8 * lv
        outline_rect(img, 0, o + 1, 31, o + 6, 8)
        w = (30 * lv) // 8
        col = 5 if lv >= 5 else (6 if lv >= 3 else 7)
        if w > 0:
            rect(img, 1, o + 2, w, o + 5, col)
    label(img, 8 * 9, "OK", 12)
    label(img, 8 * 10, "FULL", 7)
    label(img, 8 * 11, "FAST", 4)
    img.save(os.path.join(OUT, "gauge.png"))


# ---------------- rank 32x32 x6 (enum SushiRank: -, D, C, B, A, S) ----------------
RANK_GLYPHS = (
    ((".....", ".....", ".....", "#####", ".....", ".....", "....."), 11),
    (("####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."), 12),
    ((".####", "#....", "#....", "#....", "#....", "#....", ".####"), 5),
    (("####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."), 6),
    ((".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"), 4),
    ((".####", "#....", "#....", ".###.", "....#", "....#", "####."), 3),
)


def rank_sheet():
    img = new_img(32, 32 * len(RANK_GLYPHS), UI_PAL)
    for i, (rows, color) in enumerate(RANK_GLYPHS):
        on = {(6 + 4 * x + dx, 32 * i + 2 + 4 * y + dy)
              for y, row in enumerate(rows) for x, ch in enumerate(row) if ch == "#"
              for dx in range(4) for dy in range(4)}
        for (x, y) in on:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    img.putpixel((x + dx, y + dy), 2)
        for (x, y) in on:
            img.putpixel((x, y), color)
    img.save(os.path.join(OUT, "rank.png"))


# ---------------- order bubble 64x32 ----------------
def bubble_sheet():
    img = new_img(64, 32, UI_PAL)
    outline_rect(img, 2, 2, 61, 23, 9, 10)
    for c in ((2, 2), (61, 2), (2, 23), (61, 23)):
        img.putpixel(c, 0)
    for r in range(6):
        for x in range(28 - (5 - r), 28 + (5 - r) + 1):
            img.putpixel((x, 24 + r), 9 if x not in (28 - (5 - r), 28 + (5 - r)) else 10)
    rect(img, 23, 23, 33, 23, 9)
    img.save(os.path.join(OUT, "bubble.png"))


# ---------------- BG tiles 8x8 (128px wide = 16 tiles/row) ----------------
BG_TILES = [
    "empty", "wall", "wall_beam", "noren_top", "noren_body", "counter_top",
    "counter_edge", "counter_front", "board", "board_top", "board_bottom", "board_side",
    "plate_tl", "plate_t", "plate_bl", "plate_b", "tray", "tray_slot_tl", "tray_slot_t",
    "tray_slot_l", "tray_slot_fill", "hud", "floor",
]


def bg_tiles():
    n = len(BG_TILES)
    rows = (n + 15) // 16
    img = new_img(128, 8 * rows, BG_PAL)

    def tile(i):
        return (i % 16) * 8, (i // 16) * 8

    def t_rect(i, x0, y0, x1, y1, c):
        bx, by = tile(i)
        rect(img, bx + x0, by + y0, bx + x1, by + y1, c)

    for i, name in enumerate(BG_TILES):
        if name == "empty":
            continue
        if name == "wall":
            t_rect(i, 0, 0, 7, 7, 1); img.putpixel((tile(i)[0] + 3, tile(i)[1] + 5), 2)
        elif name == "wall_beam":
            t_rect(i, 0, 0, 7, 7, 3); t_rect(i, 1, 0, 1, 7, 4)
        elif name == "noren_top":
            t_rect(i, 0, 0, 7, 7, 8); t_rect(i, 0, 0, 7, 1, 3); t_rect(i, 0, 5, 7, 5, 9)
        elif name == "noren_body":
            t_rect(i, 0, 0, 7, 7, 8); t_rect(i, 7, 0, 7, 7, 0); t_rect(i, 3, 2, 4, 3, 10)
        elif name == "counter_top":
            t_rect(i, 0, 0, 7, 7, 5); t_rect(i, 0, 3, 5, 3, 4)
        elif name == "counter_edge":
            t_rect(i, 0, 0, 7, 7, 4); t_rect(i, 0, 0, 7, 1, 3)
        elif name == "counter_front":
            t_rect(i, 0, 0, 7, 7, 4); t_rect(i, 2, 2, 6, 2, 3); t_rect(i, 0, 6, 3, 6, 3)
        elif name == "board":
            t_rect(i, 0, 0, 7, 7, 6); t_rect(i, 1, 4, 5, 4, 7)
        elif name == "board_top":
            t_rect(i, 0, 0, 7, 7, 6); t_rect(i, 0, 0, 7, 0, 14); t_rect(i, 0, 1, 7, 1, 10)
        elif name == "board_bottom":
            t_rect(i, 0, 0, 7, 7, 6); t_rect(i, 0, 6, 7, 6, 7); t_rect(i, 0, 7, 7, 7, 14)
        elif name == "board_side":
            t_rect(i, 0, 0, 7, 7, 6); t_rect(i, 0, 0, 0, 7, 14); t_rect(i, 1, 0, 1, 7, 7)
        elif name == "plate_tl":
            t_rect(i, 2, 4, 7, 7, 11); t_rect(i, 2, 3, 7, 3, 12); t_rect(i, 1, 4, 1, 7, 12)
            t_rect(i, 4, 5, 7, 7, 10)
        elif name == "plate_t":
            t_rect(i, 0, 4, 7, 7, 11); t_rect(i, 0, 3, 7, 3, 12); t_rect(i, 0, 5, 7, 7, 10)
        elif name == "plate_bl":
            t_rect(i, 2, 0, 7, 3, 11); t_rect(i, 1, 0, 1, 3, 12); t_rect(i, 2, 4, 7, 4, 12)
            t_rect(i, 4, 0, 7, 2, 10)
        elif name == "plate_b":
            t_rect(i, 0, 0, 7, 3, 11); t_rect(i, 0, 4, 7, 4, 12); t_rect(i, 0, 0, 7, 2, 10)
        elif name == "tray":
            t_rect(i, 0, 0, 7, 7, 13)
        elif name == "tray_slot_tl":
            t_rect(i, 0, 0, 7, 7, 13); t_rect(i, 1, 1, 7, 1, 4); t_rect(i, 1, 1, 1, 7, 4)
        elif name == "tray_slot_t":
            t_rect(i, 0, 0, 7, 7, 13); t_rect(i, 0, 1, 7, 1, 4)
        elif name == "tray_slot_l":
            t_rect(i, 0, 0, 7, 7, 13); t_rect(i, 1, 0, 1, 7, 4)
        elif name == "tray_slot_fill":
            t_rect(i, 0, 0, 7, 7, 13)
        elif name == "hud":
            t_rect(i, 0, 0, 7, 7, 15)
        elif name == "floor":
            t_rect(i, 0, 0, 7, 7, 2); t_rect(i, 0, 7, 7, 7, 1)
    img.save(os.path.join(OUT, "bg_tiles.png"))
    return BG_TILES


def main():
    os.makedirs(OUT, exist_ok=True)
    ingredient_sheet()
    sushi_sheet()
    cursor_sheet()
    gauge_sheet()
    rank_sheet()
    bubble_sheet()
    names = bg_tiles()
    for i, n in enumerate(names):
        print(f"{i:2d} {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
