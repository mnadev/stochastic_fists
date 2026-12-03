#!/usr/bin/env python3
"""Stochastic Fists brand asset generator.

Rebuilds every logo/icon asset from hand-placed pixel grids (watch assets)
and a vector master (store assets):

  resources/images/menu_icon.png      25x25 launcher icon, transparent bg (black
                                      glyph: the launcher shows icons in grey)
  resources/images/logo.png           48x48 color hero (drawn on black screen)
  resources/images/logo~bw.png        48x48 B/W hero (drawn on black screen)
  resources/images/logo~emery.png     64x64 color hero for Pebble Time 2
  assets/brand/logo.svg               vector master (transparent)
  assets/store/icon-144.png           144x144 store icon (black tile)
  assets/store/icon-48.png            48x48 store icon (black tile)
  assets/store/banner-720x320.png     720x320 store header
  assets/brand/preview.png            review sheet

Watch assets are pure pixel art: only palette colors, alpha strictly 0/255,
no antialiasing, no downscaling. Store/brand assets may be anti-aliased.

Palette (Pebble 64-color safe):
  Glove red  #FF0000   Shadow red #AA0000   White #FFFFFF
  Black      #000000   Gold       #FFAA00 (accents only)

Logo concept: a red boxing glove seen from the front (punching at the
viewer) whose knuckle pad is a die face with white pips. Rounded-square die
body with the thumb merged into its left side and the wrist cuff attached
underneath. Pip face: FIVE (quincunx)
at every size -- the most instantly recognizable die face; it stays legible
down to 25x25 because the pips are chunky 3x3 blocks.
"""

import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RES = os.path.join(ROOT, "resources", "images")
BRAND = os.path.join(ROOT, "assets", "brand")
STORE = os.path.join(ROOT, "assets", "store")

RED = (255, 0, 0, 255)
SHADOW = (170, 0, 0, 255)
WHITE = (255, 255, 255, 255)
BLACK = (0, 0, 0, 255)
GOLD = (255, 170, 0, 255)
CLEAR = (0, 0, 0, 0)

COLOR_ALLOWED = {RED[:3], SHADOW[:3], WHITE[:3], BLACK[:3], GOLD[:3]}
BW_ALLOWED = {WHITE[:3], BLACK[:3]}

PIP_FACE = "five"  # quincunx at every size; see docstring for why


# --------------------------------------------------------------------------
# watch assets: the glove is two regions, the mitt (die body + thumb) and the
# cuff, so the thumb merges into one silhouette and the cuff attaches under
# the mitt. Every coordinate is a hand-placed literal per size.
# --------------------------------------------------------------------------

def new_canvas(s):
    return Image.new("RGBA", (s, s), CLEAR)


class RoundedRect:
    """Pixel membership for a rounded rectangle (inclusive box).

    Pillow's rounded_rectangle drops a middle column on narrow 1-bit shapes,
    which split the thumb from the mitt, so the geometry is done by hand.
    """

    def __init__(self, box, radius):
        self.box, self.radius = box, radius

    def __contains__(self, xy):
        x, y = xy
        x0, y0, x1, y1 = self.box
        if not (x0 <= x <= x1 and y0 <= y <= y1):
            return False
        r = self.radius
        cx = min(max(x, x0 + r), x1 - r)
        cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r * 0.6


# Round pip stamps (X = pip pixel).
PIP_STAMPS = {
    3: ["XXX", "XXX", "XXX"],
    6: [".XXXX.", "XXXXXX", "XXXXXX", "XXXXXX", "XXXXXX", ".XXXX."],
    8: ["..XXXX..", ".XXXXXX.", "XXXXXXXX", "XXXXXXXX",
        "XXXXXXXX", "XXXXXXXX", ".XXXXXX.", "..XXXX.."],
}

# Per size: die body, thumb and cuff as (box, radius); five-face pips as
# (center, spacing, stamp size); cuff stripe rows; gold stitches; shading
# width; and how far down the thumb the crease runs.
LAYOUTS = {
    25: dict(body=([7, 1, 23, 17], 4), thumb=([1, 7, 10, 17], 4),
             cuff=([10, 16, 20, 23], 2), pips=((15.5, 9.5), 4, 3), stripe=[20],
             stitches=[], shade=1, crease=0.75),
    48: dict(body=([13, 1, 46, 34], 8), thumb=([3, 13, 21, 34], 8),
             cuff=([19, 32, 40, 46], 3), pips=((30, 18), 8, 6), stripe=[39, 40, 41],
             stitches=[(23, 36), (24, 36), (29, 36), (30, 36), (35, 36), (36, 36)],
             shade=2, crease=0.45),
    64: dict(body=([17, 2, 61, 46], 11), thumb=([5, 18, 28, 46], 11),
             cuff=([26, 43, 52, 62], 3), pips=((39.5, 24.5), 11, 8),
             stripe=[52, 53, 54, 55],
             stitches=[(31, 48), (32, 48), (38, 48), (39, 48), (45, 48), (46, 48)],
             shade=2, crease=0.45),
}

# Colors per style: mitt, cuff, outline, crease, stripe, pips.
STYLES = {
    # red glove with a black outline: reads on any launcher background
    "color": (RED, WHITE, BLACK, SHADOW, RED, WHITE),
    # black glove with a white halo: reads on white and on black launchers
    "bw_dark": (BLACK, BLACK, WHITE, WHITE, WHITE, WHITE),
    # white glove for the app's black home screen
    "bw_light": (WHITE, WHITE, BLACK, BLACK, BLACK, BLACK),
}


def draw_glove(size, style):
    L = LAYOUTS[size]
    body = RoundedRect(*L["body"])
    thumb = RoundedRect(*L["thumb"])
    cuff = RoundedRect(*L["cuff"])
    mitt_c, cuff_c, line_c, crease_c, stripe_c, pip_c = STYLES[style]
    thumb_top, thumb_bottom = L["thumb"][0][1], L["thumb"][0][3]
    crease_end = thumb_top + (thumb_bottom - thumb_top) * L["crease"]

    def region(x, y):
        if not (0 <= x < size and 0 <= y < size):
            return None
        if (x, y) in body or (x, y) in thumb:
            return "mitt"
        return "cuff" if (x, y) in cuff else None

    img = new_canvas(size)
    px = img.load()
    for y in range(size):
        for x in range(size):
            r = region(x, y)
            if r is None:
                continue
            around = [region(x + 1, y), region(x - 1, y), region(x, y + 1), region(x, y - 1)]
            if style == "color" and None in around:
                px[x, y] = line_c  # silhouette outline
            elif r == "cuff" and "mitt" in around:
                px[x, y] = line_c  # where the cuff meets the mitt
            elif (r == "mitt" and (x, y) not in body and (x + 1, y) in body
                  and y < crease_end):
                px[x, y] = crease_c  # where the thumb tip leaves the mitt
            else:
                px[x, y] = mitt_c if r == "mitt" else cuff_c

    if style == "color":
        # darker red hugging the die body's right and bottom edges
        n = L["shade"]
        for y in range(size):
            xs = [x for x in range(size) if (x, y) in body and px[x, y] == RED]
            for x in xs[-n:]:
                px[x, y] = SHADOW
        for x in range(size):
            ys = [y for y in range(size) if (x, y) in body and px[x, y] in (RED, SHADOW)
                  and region(x, y + 1) != "cuff"]
            for y in ys[-n:]:
                px[x, y] = SHADOW
    elif style == "bw_dark":
        # white halo ring around the black silhouette
        for y in range(size):
            for x in range(size):
                if region(x, y) is None and any(region(x + dx, y + dy)
                                                for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                    px[x, y] = WHITE

    for y in L["stripe"]:
        for x in range(size):
            if region(x, y) == "cuff" and region(x - 1, y) == "cuff" and region(x + 1, y) == "cuff":
                px[x, y] = stripe_c
    if style == "color":
        for p in L["stitches"]:
            px[p] = GOLD

    (cx, cy), spacing, stamp_size = L["pips"]
    stamp = PIP_STAMPS[stamp_size]
    for ox, oy in ((-1, -1), (1, -1), (0, 0), (-1, 1), (1, 1)):
        x0 = int(cx + ox * spacing - stamp_size / 2 + 0.5)
        y0 = int(cy + oy * spacing - stamp_size / 2 + 0.5)
        for j, row in enumerate(stamp):
            for i, ch in enumerate(row):
                if ch == "X":
                    px[x0 + i, y0 + j] = pip_c
    return img


# --------------------------------------------------------------------------
# validation: pixel purity for watch assets
# --------------------------------------------------------------------------

def check_pixels(path, allowed, label):
    img = Image.open(path).convert("RGBA")
    bad_alpha = bad_color = 0
    for px in img.getdata():
        r, g, b, a = px
        if a not in (0, 255):
            bad_alpha += 1
        elif a == 255 and (r, g, b) not in allowed:
            bad_color += 1
    ok = bad_alpha == 0 and bad_color == 0
    print(f"  [{'PASS' if ok else 'FAIL'}] {label}: "
          f"{img.size} bad_alpha={bad_alpha} bad_color={bad_color}")
    return ok


# --------------------------------------------------------------------------
# vector master
# --------------------------------------------------------------------------

LOGO_SVG = """\
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 240 240">
  <!-- Stochastic Fists vector master: a glove seen from the front whose
       knuckle pad is a die (five face). Shapes are stroked first and filled
       after, so the outline only runs around the outside of the silhouette. -->
  <defs>
    <clipPath id="bodyIn">
      <rect x="64" y="8" width="164" height="164" rx="40"/>
    </clipPath>
    <clipPath id="cuffIn">
      <rect x="98" y="160" width="98" height="72" rx="12"/>
    </clipPath>
  </defs>
  <g stroke="#000000" stroke-width="16" stroke-linejoin="round">
    <rect x="98" y="160" width="98" height="72" rx="12"/>
    <rect x="20" y="68" width="92" height="104" rx="46"/>
    <rect x="64" y="8" width="164" height="164" rx="40"/>
  </g>
  <!-- cuff: white band, red wrap stripe, gold stitching -->
  <rect x="98" y="160" width="98" height="72" rx="12" fill="#FFFFFF"/>
  <g clip-path="url(#cuffIn)">
    <rect x="98" y="196" width="98" height="16" fill="#FF0000"/>
    <rect x="112" y="182" width="10" height="5" fill="#FFAA00"/>
    <rect x="142" y="182" width="10" height="5" fill="#FFAA00"/>
    <rect x="172" y="182" width="10" height="5" fill="#FFAA00"/>
  </g>
  <!-- mitt: the thumb and die body as one red shape -->
  <rect x="20" y="68" width="92" height="104" rx="46" fill="#FF0000"/>
  <rect x="64" y="8" width="164" height="164" rx="40" fill="#FF0000"/>
  <line x1="100" y1="173" x2="194" y2="173" stroke="#000000" stroke-width="6"/>
  <!-- single-tone shade on the right and bottom of the die -->
  <g clip-path="url(#bodyIn)">
    <rect x="216" y="8" width="12" height="164" fill="#AA0000"/>
    <rect x="64" y="160" width="164" height="12" fill="#AA0000"/>
  </g>
  <!-- crease where the thumb tip leaves the mitt -->
  <path d="M 66 74 Q 60 96 66 116" stroke="#AA0000" stroke-width="7" fill="none"
        stroke-linecap="round"/>
  <!-- five-face pips -->
  <g fill="#FFFFFF">
    <circle cx="105" cy="49" r="15"/>
    <circle cx="187" cy="49" r="15"/>
    <circle cx="146" cy="90" r="15"/>
    <circle cx="105" cy="131" r="15"/>
    <circle cx="187" cy="131" r="15"/>
  </g>
</svg>
"""


# --------------------------------------------------------------------------
# store assets (rendered from the SVG; anti-aliasing allowed here)
# --------------------------------------------------------------------------

def rsvg(svg_path, out_path, size):
    subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size),
                    svg_path, "-o", out_path], check=True)


def rounded_tile(size, radius):
    """Black rounded-square tile, supersampled for smooth corners."""
    big = 4
    t = Image.new("RGBA", (size * big, size * big), CLEAR)
    ImageDraw.Draw(t).rounded_rectangle(
        [0, 0, size * big - 1, size * big - 1], radius=radius * big, fill=BLACK)
    return t.resize((size, size), Image.LANCZOS)


def store_icon(px):
    tile = rounded_tile(px, int(px * 0.22))
    tmp = os.path.join(STORE, f".glyph-{px}.png")
    glyph_px = int(px * 0.76)
    rsvg(os.path.join(BRAND, "logo.svg"), tmp, glyph_px)
    glyph = Image.open(tmp).convert("RGBA")
    os.remove(tmp)
    tile.alpha_composite(glyph, ((px - glyph_px) // 2, (px - glyph_px) // 2))
    return tile


def find_condensed_bold():
    cands = [
        "/System/Library/Fonts/Avenir Next Condensed.ttc",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Helvetica.ttc",
    ]
    for path in cands:
        if not os.path.exists(path):
            continue
        for i in range(12):
            try:
                f = ImageFont.truetype(path, 40, index=i)
                name = " ".join(f.getname()).lower()
            except Exception:
                continue
            if "condensed" in name and ("bold" in name or "demi" in name
                                        or "heavy" in name):
                return path, i, " ".join(f.getname())
    for path in cands:
        if os.path.exists(path):
            try:
                f = ImageFont.truetype(path, 40, index=0)
                return path, 0, " ".join(f.getname())
            except Exception:
                continue
    return None, None, "default-bitmap"


def tracked_text(d, xy, text, font, fill, tracking):
    """Draw text with extra letter spacing."""
    x, y = xy
    for ch in text:
        d.text((x, y), ch, font=font, fill=fill)
        x += d.textlength(ch, font=font) + tracking
    return x


def store_banner():
    W, H = 720, 320
    img = Image.new("RGBA", (W, H), BLACK)
    d = ImageDraw.Draw(img)

    tmp = os.path.join(STORE, ".banner-glyph.png")
    rsvg(os.path.join(BRAND, "logo.svg"), tmp, 232)
    glyph = Image.open(tmp).convert("RGBA")
    os.remove(tmp)
    img.alpha_composite(glyph, (44, 44))

    path, index, name = find_condensed_bold()
    print(f"  banner font: {name} ({path} index {index})")
    big = ImageFont.truetype(path, 118, index=index)
    mid = ImageFont.truetype(path, 52, index=index)
    tag_path = "/System/Library/Fonts/Helvetica.ttc"
    tag_font = ImageFont.truetype(tag_path, 30) if os.path.exists(tag_path) \
        else ImageFont.load_default()

    tracked_text(d, (300, 40), "STOCHASTIC", mid, WHITE, 6)
    d.text((296, 92), "FISTS", font=big, fill=RED)
    d.line([304, 218, 660, 218], fill=GOLD, width=4)  # gold ring-tape rule
    d.text((302, 232), "Combos you can feel.", font=tag_font, fill=GOLD)
    return img


# --------------------------------------------------------------------------
# preview sheet
# --------------------------------------------------------------------------

def scale_nn(img, n):
    return img.resize((img.width * n, img.height * n), Image.NEAREST)


def store_thumb(path, max_w=280):
    img = Image.open(path).convert("RGBA")
    if img.width > max_w:
        img = img.resize((max_w, int(img.height * max_w / img.width)),
                         Image.LANCZOS)
    return img


def build_preview(watch):
    BG = (20, 20, 20, 255)
    FG = WHITE
    REDBG = RED
    try:
        label_font = ImageFont.truetype("/System/Library/Fonts/Helvetica.ttc", 16)
        small_font = ImageFont.truetype("/System/Library/Fonts/Helvetica.ttc", 13)
    except Exception:
        label_font = small_font = ImageFont.load_default()

    W = 780
    y = 12
    sections = []

    img = Image.new("RGBA", (W, 4000), BG)
    d = ImageDraw.Draw(img)

    def text(line, font=label_font, fill=FG):
        nonlocal y
        d.text((16, y), line, font=font, fill=fill)
        y += 24 if font == label_font else 20

    def swatch_row(name, path, scales=(1, 4)):
        nonlocal y
        im = Image.open(path).convert("RGBA")
        text(f"{name}  ({im.width}x{im.height})  pip face: {PIP_FACE}")
        for bg_name, bg in (("black", BLACK), ("white", WHITE), ("red", REDBG)):
            x = 16
            d.text((x, y + 4), bg_name, font=small_font, fill=(170, 170, 170, 255))
            x += 64
            for n in scales:
                cell = scale_nn(im, n)
                pad = 6
                cw, ch = cell.width + pad * 2, cell.height + pad * 2
                d.rectangle([x, y, x + cw - 1, y + ch - 1], fill=bg)
                img.alpha_composite(cell, (x + pad, y + pad))
                d.text((x, y + ch + 2), f"{n}x", font=small_font,
                       fill=(170, 170, 170, 255))
                x += cw + 18
            y += max(scale_nn(im, n).height for n in scales) + 44
        y += 6

    text("STOCHASTIC FISTS — logo review sheet")
    text(f"watch assets: pixel art, palette-only, alpha 0/255",
         font=small_font)
    y += 4
    for name, path in watch:
        swatch_row(name, path)

    text("STORE ASSETS (anti-aliased renders from assets/brand/logo.svg)")
    y += 4
    for name in ("assets/store/icon-144.png", "assets/store/icon-48.png"):
        p = os.path.join(ROOT, name)
        text(f"{name}", font=small_font)
        thumb = store_thumb(p)
        d.rectangle([16, y, 16 + thumb.width + 11, y + thumb.height + 11],
                    fill=(0, 0, 0, 255))
        img.alpha_composite(thumb, (22, y + 6))
        y += thumb.height + 30
    bp = os.path.join(ROOT, "assets/store/banner-720x320.png")
    text("assets/store/banner-720x320.png", font=small_font)
    banner = Image.open(bp).convert("RGBA")
    bw = 720
    bh = int(banner.height * bw / banner.width)
    img.alpha_composite(banner.resize((bw, bh), Image.LANCZOS), (16, y))
    y += bh + 20

    img = img.crop((0, 0, W, y + 12))
    # flatten onto opaque bg for viewers that dislike alpha
    flat = Image.new("RGBA", img.size, BG)
    flat.alpha_composite(img)
    return flat.convert("RGB")


# --------------------------------------------------------------------------
# main
# --------------------------------------------------------------------------

def main():
    os.makedirs(RES, exist_ok=True)
    os.makedirs(BRAND, exist_ok=True)
    os.makedirs(STORE, exist_ok=True)

    print("watch assets:")
    watch = [
        # The launcher draws icons in greyscale next to black system glyphs, so
        # the launcher icon is a black glyph on every watch.
        ("resources/images/menu_icon.png", draw_glove(25, "bw_dark"), BW_ALLOWED),
        ("resources/images/logo.png", draw_glove(48, "color"), COLOR_ALLOWED),
        ("resources/images/logo~bw.png", draw_glove(48, "bw_light"), BW_ALLOWED),
        ("resources/images/logo~emery.png", draw_glove(64, "color"), COLOR_ALLOWED),
    ]
    ok = True
    for rel, im, allowed in watch:
        p = os.path.join(ROOT, rel)
        im.save(p)
        ok &= check_pixels(p, allowed, rel)

    print("vector master:")
    svg_path = os.path.join(BRAND, "logo.svg")
    with open(svg_path, "w") as f:
        f.write(LOGO_SVG)
    print(f"  wrote {svg_path}")

    print("store assets:")
    for px, name in ((144, "icon-144.png"), (48, "icon-48.png")):
        p = os.path.join(STORE, name)
        store_icon(px).save(p)
        print(f"  wrote {p} ({px}x{px})")
    bp = os.path.join(STORE, "banner-720x320.png")
    store_banner().save(bp)
    print(f"  wrote {bp} (720x320)")

    print("preview:")
    pv = os.path.join(BRAND, "preview.png")
    build_preview([(rel, os.path.join(ROOT, rel)) for rel, _, _ in watch]) \
        .save(pv)
    print(f"  wrote {pv}")

    print("RESULT:", "ALL PASS" if ok else "FAILURES -- see above")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
