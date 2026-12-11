#!/usr/bin/env python3
"""Phase 1 画面の配置を、ゲームと同じ座標・素材でPC上に再現する（Pillow が必要）。
ROMの実行画面ではない。文字・NPCは灰色の箱で代用する。

    python3 tools/sushi/layout_preview.py out.png [focus]
    focus: ingredient | plate | seat
"""
import os
import sys
from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
G = os.path.join(ROOT, "graphics", "sushi")

T = {n: i for i, n in enumerate([
    "empty", "wall", "wall_beam", "noren_top", "noren_body", "counter_top",
    "counter_edge", "counter_front", "board", "board_top", "board_bottom", "board_side",
    "plate_tl", "plate_t", "plate_bl", "plate_b", "tray", "tray_slot_tl", "tray_slot_t",
    "tray_slot_l", "tray_slot_fill", "hud", "floor"])}


def load(name):
    return Image.open(os.path.join(G, name + ".png"))


def frame(img, w, h, idx):
    return img.crop((0, h * idx, w, h * idx + h)).convert("RGBA")


def keyed(im):
    # index 0 (magenta) -> transparent
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if (r, g, b) == (255, 0, 255):
                px[x, y] = (0, 0, 0, 0)
    return im


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "layout.png"
    focus = sys.argv[2] if len(sys.argv) > 2 else "ingredient"
    tiles = load("bg_tiles").convert("RGBA")
    scene = Image.new("RGBA", (240, 160))
    m = [[T["empty"]] * 30 for _ in range(20)]
    flip = [[False] * 30 for _ in range(20)]

    def fill(x, y, w, h, t, f=False):
        for j in range(y, y + h):
            for i in range(x, x + w):
                m[j][i] = T[t]; flip[j][i] = f

    fill(0, 0, 30, 2, "hud"); fill(0, 2, 30, 1, "noren_top"); fill(0, 3, 30, 1, "noren_body")
    fill(0, 4, 30, 5, "wall"); fill(0, 2, 1, 7, "wall_beam"); fill(29, 2, 1, 7, "wall_beam", True)
    fill(0, 9, 30, 1, "counter_edge"); fill(0, 10, 30, 1, "counter_top"); fill(0, 11, 30, 3, "counter_front")
    for bx in (1, 8):
        fill(bx, 11, 6, 1, "board_top"); fill(bx, 12, 6, 1, "board"); fill(bx, 13, 6, 1, "board_bottom")
        fill(bx, 12, 1, 1, "board_side"); fill(bx + 5, 12, 1, 1, "board_side", True)
    for p in range(3):
        x = 16 + 4 * p
        fill(x, 12, 1, 1, "plate_tl"); fill(x + 1, 12, 1, 1, "plate_t"); fill(x + 2, 12, 1, 1, "plate_t", True); fill(x + 3, 12, 1, 1, "plate_tl", True)
        fill(x, 13, 1, 1, "plate_bl"); fill(x + 1, 13, 1, 1, "plate_b"); fill(x + 2, 13, 1, 1, "plate_b", True); fill(x + 3, 13, 1, 1, "plate_bl", True)
    fill(0, 14, 30, 1, "counter_edge"); fill(0, 15, 30, 5, "tray")
    for j in range(20):
        for i in range(30):
            t = m[j][i]
            tile = tiles.crop(((t % 16) * 8, (t // 16) * 8, (t % 16) * 8 + 8, (t // 16) * 8 + 8))
            if flip[j][i]:
                tile = tile.transpose(Image.FLIP_LEFT_RIGHT)
            scene.paste(tile, (i * 8, j * 8))

    def put(im, cx, cy):
        im = keyed(im)
        scene.alpha_composite(im, (cx - im.width // 2, cy - im.height // 2))

    ing = load("ingredients"); su = load("sushi"); cur = load("cursor"); ga = load("gauge"); bu = load("bubble")
    orders = [[1, 1], [2, 3, 4], [5]]
    d = ImageDraw.Draw(scene)
    for s in range(3):
        x = 40 + 80 * s
        put(bu.convert("RGBA"), x, 26)
        n = len(orders[s])
        for j, k in enumerate(orders[s]):
            put(frame(su, 16, 16, k), x + (2 * j - (n - 1)) * 9, 23)
        d.rectangle((x - 8, 56 - 16, x + 7, 56 + 15), fill=(150, 150, 160), outline=(40, 40, 40))  # NPC placeholder
        lv = [8, 6, 3][s]
        put(frame(ga, 32, 8, lv), x + 24, 66)
    put(frame(su, 16, 16, 0), 32, 96)
    put(frame(su, 16, 16, 4), 88, 96); put(frame(ga, 32, 8, 4), 88, 108)
    for p, k in enumerate([1, 3, 0]):
        if k:
            put(frame(su, 16, 16, k), 144 + 32 * p, 100)
    for i in range(6):
        put(frame(ing, 32, 32, i), 20 + 40 * i, 136)
    if focus == "plate":
        put(frame(cur, 32, 32, 0), 144, 102)
    elif focus == "seat":
        put(frame(cur, 32, 32, 0), 120, 56)
        put(frame(cur, 32, 32, 1), 176, 80)
    else:
        put(frame(cur, 32, 32, 0), 60, 136)
    # HUD text placeholders
    for x0, w in ((4, 60), (72, 100), (180, 50)):
        d.rectangle((x0, 3, x0 + w, 12), outline=(200, 200, 220))
    scene.convert("RGB").resize((480, 320), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
