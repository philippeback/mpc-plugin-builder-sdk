#!/usr/bin/env python3
"""gen_eurovox_skin.py — Armada Music / ASOT 2000s Vocal Trance Rack skin generator
for EuroVox (plugins/EuroVox/skins/).

Pure Python 3.9+ stdlib only (no external Pillow dependency).
All vertical FilmStrip PNGs strictly obey height <= 4096 px (32-bit MPC OpenGL ES cap).
Uses tools/gen_ui.py (gen_ui.Obj + gen_ui.dump_json) to preserve duplicate "version" keys.
"""

import math
import os
import struct
import sys
import zlib

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PLUGIN_DIR = os.path.dirname(SCRIPT_DIR)
SDK_ROOT   = os.path.dirname(os.path.dirname(PLUGIN_DIR))
SKINS_DIR  = os.path.join(PLUGIN_DIR, "skins")

sys.path.insert(0, os.path.join(SDK_ROOT, "tools"))
import gen_ui  # noqa: E402


# ---------------------------------------------------------------------------
# Armada Music / ASOT 2000s Vocal Trance Palette
# ---------------------------------------------------------------------------
PAL = {
    "bg_top":      (10, 15, 29, 255),      # #0A0F1D Midnight Sapphire
    "bg_bot":      (17, 26, 48, 255),      # #111A30 Deep Cobalt Slate
    "bay_bg":      (7, 11, 22, 255),       # #070B16 Recessed Telemetry Bay
    "bay_edge":    (36, 58, 96, 255),      # #243A60 Titanium Sapphire Rim
    "card_bg":     (14, 22, 42, 255),      # #0E162A Control Bay Card
    "card_edge":   (30, 48, 82, 255),      # #1E3052 Card Hairline
    "cyan":        (0, 200, 255, 255),     # #00C8FF ASOT Electric Azure
    "cyan_hi":     (96, 232, 255, 255),    # #60E8FF Bright Cyan Core
    "gold":        (255, 166, 32, 255),    # #FFA620 Armada Sunburst Gold
    "gold_hi":     (255, 214, 112, 255),   # #FFD670 Warm Gold Highlight
    "magenta":     (255, 46, 122, 255),    # #FF2E7A Armind Rose-Crimson
    "magenta_hi":  (255, 130, 178, 255),   # #FF82B2 Bright Rose Highlight
    "ice":         (242, 246, 255, 255),   # #F2F6FF Crisp Ice White
    "silver":      (168, 188, 216, 255),   # #A8BCD8 Steel Silver
    "track":       (34, 46, 72, 255),      # #222E48 Unfilled Arc Track
    "body_dark":   (15, 21, 36, 255),      # #0F1524 Knob Body Dark
    "body_mid":    (26, 36, 58, 255),      # #1A243A Knob Body Mid
    "body_light":  (54, 72, 108, 255),     # #36486C Knob Rim Lit
    "outline":     (5, 8, 15, 255),        # #05080F Deep Outline
}

STYLE = {
    "background": "ff0a0f1d",
    "accent":     "ff00c8ff",
    "text":       "fff2f6ff",
    "muted":      "ffa8bcd8",
}


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(4))


def with_alpha(c, a):
    return (c[0], c[1], c[2], int(round(a)))


# ---------------------------------------------------------------------------
# Fast Pure-Python RGBA Canvas & PNG Encoder
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, w, h, fill=(0, 0, 0, 0)):
        self.w = w
        self.h = h
        r, g, b, a = fill
        self.buf = bytearray([r, g, b, a]) * (w * h)

    def copy(self):
        c = Canvas.__new__(Canvas)
        c.w = self.w
        c.h = self.h
        c.buf = bytearray(self.buf)
        return c

    def blend_px(self, x, y, r, g, b, a):
        if x < 0 or y < 0 or x >= self.w or y >= self.h or a <= 0:
            return
        idx = (y * self.w + x) * 4
        if a >= 255:
            self.buf[idx] = r
            self.buf[idx + 1] = g
            self.buf[idx + 2] = b
            self.buf[idx + 3] = 255
            return
        sa = a / 255.0
        da = self.buf[idx + 3] / 255.0
        out_a = sa + da * (1.0 - sa)
        if out_a <= 1e-6:
            return
        inv = 1.0 / out_a
        k = da * (1.0 - sa)
        self.buf[idx]     = int(min(255, max(0, (r * sa + self.buf[idx]     * k) * inv + 0.5)))
        self.buf[idx + 1] = int(min(255, max(0, (g * sa + self.buf[idx + 1] * k) * inv + 0.5)))
        self.buf[idx + 2] = int(min(255, max(0, (b * sa + self.buf[idx + 2] * k) * inv + 0.5)))
        self.buf[idx + 3] = int(min(255, max(0, out_a * 255.0 + 0.5)))

    def add_px(self, x, y, r, g, b, strength):
        if x < 0 or y < 0 or x >= self.w or y >= self.h or strength <= 0.0:
            return
        idx = (y * self.w + x) * 4
        if self.buf[idx + 3] == 0:
            # Allow soft bloom halo onto transparent background
            a = int(min(255, max(0, strength * 255.0 + 0.5)))
            self.buf[idx]     = int(min(255, max(0, r + 0.5)))
            self.buf[idx + 1] = int(min(255, max(0, g + 0.5)))
            self.buf[idx + 2] = int(min(255, max(0, b + 0.5)))
            self.buf[idx + 3] = a
            return
        self.buf[idx]     = int(min(255, max(0, self.buf[idx]     + r * strength + 0.5)))
        self.buf[idx + 1] = int(min(255, max(0, self.buf[idx + 1] + g * strength + 0.5)))
        self.buf[idx + 2] = int(min(255, max(0, self.buf[idx + 2] + b * strength + 0.5)))
        self.buf[idx + 3] = int(min(255, max(self.buf[idx + 3], strength * 255.0 + 0.5)))

    def fill_rect(self, x0, y0, w, h, color):
        r, g, b, a = color
        xa = max(0, int(x0))
        ya = max(0, int(y0))
        xb = min(self.w, int(x0 + w))
        yb = min(self.h, int(y0 + h))
        if xb <= xa or yb <= ya:
            return
        if a == 255:
            row = bytes([r, g, b, 255]) * (xb - xa)
            for y in range(ya, yb):
                i = (y * self.w + xa) * 4
                self.buf[i:i + len(row)] = row
        else:
            for y in range(ya, yb):
                for x in range(xa, xb):
                    self.blend_px(x, y, r, g, b, a)

    def stroke_rect(self, x0, y0, w, h, color, t=1):
        self.fill_rect(x0, y0, w, t, color)
        self.fill_rect(x0, y0 + h - t, w, t, color)
        self.fill_rect(x0, y0, t, h, color)
        self.fill_rect(x0 + w - t, y0, t, h, color)

    def fill_sdf(self, bbox, sdf, color_fn):
        x0 = max(0, int(math.floor(bbox[0])))
        y0 = max(0, int(math.floor(bbox[1])))
        x1 = min(self.w, int(math.ceil(bbox[2])) + 1)
        y1 = min(self.h, int(math.ceil(bbox[3])) + 1)
        is_fn = callable(color_fn)
        for y in range(y0, y1):
            py = y + 0.5
            for x in range(x0, x1):
                px = x + 0.5
                d = sdf(px, py)
                if d < 0.5:
                    cov = 1.0 if d <= -0.5 else (0.5 - d)
                    col = color_fn(px, py) if is_fn else color_fn
                    self.blend_px(x, y, col[0], col[1], col[2], int(col[3] * cov))

    def draw_rrect(self, x, y, w, h, rad, color_fn):
        cx, cy = x + w * 0.5, y + h * 0.5
        hx, hy = w * 0.5 - rad, h * 0.5 - rad

        def sdf(px, py):
            qx = abs(px - cx) - hx
            qy = abs(py - cy) - hy
            return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rad

        self.fill_sdf((x - 1, y - 1, x + w + 1, y + h + 1), sdf, color_fn)

    def draw_rrect_outline(self, x, y, w, h, rad, thick, color):
        cx, cy = x + w * 0.5, y + h * 0.5
        hx, hy = w * 0.5 - rad, h * 0.5 - rad

        def sdf(px, py):
            qx = abs(px - cx) - hx
            qy = abs(py - cy) - hy
            d = math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rad
            return abs(d + thick * 0.5) - thick * 0.5

        self.fill_sdf((x - 1, y - 1, x + w + 1, y + h + 1), sdf, color)

    def draw_circle(self, cx, cy, r, color_fn):
        self.fill_sdf((cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1),
                      lambda px, py: math.hypot(px - cx, py - cy) - r, color_fn)

    def draw_arc(self, cx, cy, r_in, r_out, a_from, a_to, color):
        if a_to < a_from:
            a_from, a_to = a_to, a_from
        if a_to - a_from < 1e-4:
            return
        r_mid = 0.5 * (r_in + r_out)
        cap_r = 0.5 * (r_out - r_in)

        def sdf(px, py):
            dx, dy = px - cx, py - cy
            d = math.hypot(dx, dy)
            ang = math.atan2(dx, -dy)
            s_ring = max(d - r_out, r_in - d)
            if (a_from <= ang <= a_to or
                    (a_to > math.pi and ang < a_to - 2.0 * math.pi) or
                    (a_from < -math.pi and ang > a_from + 2.0 * math.pi)):
                return s_ring
            d0 = math.hypot(px - (cx + r_mid * math.sin(a_from)), py - (cy - r_mid * math.cos(a_from))) - cap_r
            d1 = math.hypot(px - (cx + r_mid * math.sin(a_to)),   py - (cy - r_mid * math.cos(a_to))) - cap_r
            return min(d0, d1)

        self.fill_sdf((cx - r_out - 1, cy - r_out - 1, cx + r_out + 1, cy + r_out + 1), sdf, color)

    def draw_capsule(self, x0, y0, x1, y1, width, color):
        vx, vy = x1 - x0, y1 - y0
        ll = vx * vx + vy * vy or 1.0
        half_w = width * 0.5
        pad = width + 1.5

        def sdf(px, py):
            t = max(0.0, min(1.0, ((px - x0) * vx + (py - y0) * vy) / ll))
            return math.hypot(px - (x0 + vx * t), py - (y0 + vy * t)) - half_w

        self.fill_sdf((min(x0, x1) - pad, min(y0, y1) - pad, max(x0, x1) + pad, max(y0, y1) + pad), sdf, color)

    def draw_aa_line(self, x0, y0, x1, y1, thick, color):
        self.draw_capsule(x0, y0, x1, y1, thick, color)

    def blit_from(self, src, dst_x, dst_y):
        for y in range(src.h):
            dy = dst_y + y
            if dy < 0 or dy >= self.h:
                continue
            si = y * src.w * 4
            di = (dy * self.w + dst_x) * 4
            self.buf[di:di + src.w * 4] = src.buf[si:si + src.w * 4]

    def save_png(self, path):
        stride = self.w * 4
        raw = bytearray()
        for y in range(self.h):
            raw.append(1)  # Sub filter for fast, compact compression
            row = self.buf[y * stride:(y + 1) * stride]
            filt = bytearray(stride)
            filt[0:4] = row[0:4]
            for i in range(4, stride):
                filt[i] = (row[i] - row[i - 4]) & 0xFF
            raw.extend(filt)
        comp = zlib.compress(bytes(raw), 6)

        def chunk(tag, data):
            body = tag + data
            return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

        ihdr = struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0)
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", comp) + chunk(b"IEND", b"")
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        with open(path, "wb") as f:
            f.write(png)


# ---------------------------------------------------------------------------
# Crisp 5x7 Pixel Font for Faceplate Badges & Scale Markings
# ---------------------------------------------------------------------------
FONT_5X7 = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01110"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    "J": ["00111", "00010", "00010", "00010", "10010", "10010", "01100"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "Q": ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "01010", "01010", "00100"],
    "W": ["10001", "10001", "10001", "10101", "10101", "11011", "10001"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00110", "01000", "10000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "6": ["01110", "10000", "11110", "10001", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00001", "01110"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    "+": ["00000", "00100", "00100", "11111", "00100", "00100", "00000"],
    "/": ["00001", "00010", "00010", "00100", "01000", "01000", "10000"],
    ":": ["00000", "00100", "00100", "00000", "00100", "00100", "00000"],
    ".": ["00000", "00000", "00000", "00000", "00000", "00100", "00100"],
    ",": ["00000", "00000", "00000", "00000", "00100", "00100", "01000"],
    "&": ["01100", "10010", "10100", "01000", "10101", "10010", "01101"],
    ">": ["10000", "01000", "00100", "00010", "00100", "01000", "10000"],
    "(": ["00100", "01000", "10000", "10000", "10000", "01000", "00100"],
    ")": ["00100", "00010", "00001", "00001", "00001", "00010", "00100"],
    "|": ["00100", "00100", "00100", "00100", "00100", "00100", "00100"],
    "%": ["11001", "11010", "00010", "00100", "01000", "01011", "10011"],
    ";": ["00000", "00100", "00100", "00000", "00100", "00100", "01000"],
    " ": ["00000"] * 7,
}


def draw_text(canvas, cx, cy, text, color, scale=2, align="center"):
    cw = 6 * scale
    total_w = max(0, len(text) * cw - scale)
    if align == "left":
        x0 = int(cx)
    elif align == "right":
        x0 = int(cx - total_w)
    else:
        x0 = int(cx - total_w * 0.5)
    y0 = int(cy - (7 * scale) * 0.5)
    for ci, ch in enumerate(text.upper()):
        glyph = FONT_5X7.get(ch)
        if not glyph:
            continue
        gx = x0 + ci * cw
        for ry, row in enumerate(glyph):
            for rx, bit in enumerate(row):
                if bit == "1":
                    canvas.fill_rect(gx + rx * scale, y0 + ry * scale, scale, scale, color)


# ---------------------------------------------------------------------------
# Armada-Era Background Faceplates (1280 x 628)
# ---------------------------------------------------------------------------
def make_base_chassis():
    c = Canvas(1280, 628, PAL["bg_top"])
    # Vertical sapphire gradient + subtle Ibiza horizon glow at upper bay
    for y in range(628):
        t = y / 627.0
        base = mix(PAL["bg_top"], PAL["bg_bot"], t * 0.85)
        # Subtle warm/cyan brushed sheen near y = 40..120
        glow = math.exp(-((y - 70.0) / 140.0) ** 2) * 0.14
        row_col = mix(base, (22, 48, 88, 255), glow)
        c.fill_rect(0, y, 1280, 1, row_col)

    # Top anodized hairline & Armada gold/cyan accent bar
    c.fill_rect(0, 0, 1280, 3, PAL["cyan"])
    c.fill_rect(0, 3, 420, 2, PAL["gold"])
    c.fill_rect(0, 625, 1280, 3, (6, 10, 20, 255))
    return c


def draw_armada_emblem(c, x, y):
    """Crisp geometric Armada-inspired twin wing/chevron emblem."""
    for i in range(3):
        dx = i * 9
        c.draw_aa_line(x + dx, y + 18, x + 12 + dx, y + 2, 2.5, PAL["gold"] if i == 0 else PAL["cyan"])
        c.draw_aa_line(x + 12 + dx, y + 2, x + 22 + dx, y + 18, 2.5, PAL["gold"] if i == 0 else PAL["cyan"])


def gen_bg_main(out_dir):
    c = make_base_chassis()
    # Left/Center Telemetry & Trance Gate Bay (y = 14..226)
    c.draw_rrect(22, 14, 944, 212, 8.0, PAL["bay_bg"])
    c.draw_rrect_outline(22, 14, 944, 212, 8.0, 1.5, PAL["bay_edge"])
    draw_armada_emblem(c, 42, 28)
    draw_text(c, 92, 38, "EUROVOX", PAL["ice"], scale=3, align="left")
    draw_text(c, 260, 39, "ARMADA 92-02 VOCAL & TRANCE ENGINE", PAL["gold"], scale=2, align="left")
    c.fill_rect(42, 60, 904, 1, (28, 44, 76, 255))
    draw_text(c, 44, 82, "16-STEP PPQ TRANCE GATE CHASER", PAL["silver"], scale=2, align="left")
    draw_text(c, 742, 82, "STUT", PAL["silver"], scale=2, align="right")

    # Beat ruler ticks (steps 1, 5, 9, 13) under playhead
    for s in range(16):
        cx = 46 + s * 55 + 27
        lbl = str(s + 1)
        col = PAL["cyan_hi"] if (s % 4 == 0) else (88, 112, 148, 255)
        draw_text(c, cx, 198, lbl, col, scale=2, align="center")

    # Right Dual Meter Bay (y = 14..226)
    c.draw_rrect(982, 14, 274, 212, 8.0, PAL["bay_bg"])
    c.draw_rrect_outline(982, 14, 274, 212, 8.0, 1.5, PAL["bay_edge"])
    c.fill_rect(1119, 26, 1, 188, (26, 40, 68, 255))

    # Row 0 Quick Macro Rack Backdrop
    c.draw_rrect(16, 248, 1248, 204, 8.0, PAL["card_bg"])
    c.draw_rrect_outline(16, 248, 1248, 204, 8.0, 1.0, PAL["card_edge"])
    for col in range(1, 4):
        sx = 23 + col * 320 - 21
        c.fill_rect(sx, 264, 1, 172, (24, 38, 66, 255))

    # Row 1 Performance Backdrop
    c.draw_rrect(16, 478, 1248, 132, 8.0, PAL["card_bg"])
    c.draw_rrect_outline(16, 478, 1248, 132, 8.0, 1.0, PAL["card_edge"])
    for col in range(1, 4):
        sx = 23 + col * 320 - 21
        c.fill_rect(sx, 492, 1, 104, (24, 38, 66, 255))

    c.save_png(os.path.join(out_dir, "bg_main.png"))


def gen_bg_sculpt(out_dir):
    c = make_base_chassis()
    row_y = [30, 178, 326, 474]
    tags = [
        ("B1  PRE & DYNAMICS", PAL["cyan"]),
        ("B2  CHAR & GRIT",    PAL["gold"]),
        ("B3  GATE & STUTTER", PAL["magenta"]),
        ("B4  DUCKED SPACE",   PAL["cyan_hi"]),
    ]
    for r, (label, col) in enumerate(tags):
        ry = row_y[r]
        c.draw_rrect(16, ry - 8, 1248, 132, 8.0, PAL["card_bg"])
        c.draw_rrect_outline(16, ry - 8, 1248, 132, 8.0, 1.0, PAL["card_edge"])
        # Left vertical section color accent
        c.fill_rect(18, ry - 2, 4, 120, col)
        # Subtle label tucked cleanly in top header strip (outside slots)
        draw_text(c, 32, ry - 15, label, col, scale=1, align="left")
        for col_i in range(1, 4):
            sx = 23 + col_i * 320 - 21
            c.fill_rect(sx, ry + 8, 1, 100, (24, 38, 66, 255))

    c.save_png(os.path.join(out_dir, "bg_sculpt.png"))


def gen_bg_setup(out_dir):
    c = make_base_chassis()
    # Top header banner
    c.draw_rrect(22, 18, 1236, 62, 8.0, PAL["bay_bg"])
    c.draw_rrect_outline(22, 18, 1236, 62, 8.0, 1.5, PAL["bay_edge"])
    draw_armada_emblem(c, 42, 38)
    draw_text(c, 92, 48, "EUROVOX SETUP", PAL["ice"], scale=3, align="left")
    draw_text(c, 370, 49, "PING-PONG DELAY / DATTORRO PRE-DELAY / GATE ROUTING", PAL["gold"], scale=2, align="left")

    # Control row bay
    c.draw_rrect(16, 102, 1248, 132, 8.0, PAL["card_bg"])
    c.draw_rrect_outline(16, 102, 1248, 132, 8.0, 1.0, PAL["card_edge"])
    for col_i in range(1, 4):
        sx = 23 + col_i * 320 - 21
        c.fill_rect(sx, 118, 1, 100, (24, 38, 66, 255))

    # Signal flow & hardware notes bay (y = 266..596)
    c.draw_rrect(22, 266, 1236, 330, 8.0, PAL["bay_bg"])
    c.draw_rrect_outline(22, 266, 1236, 330, 8.0, 1.5, PAL["bay_edge"])
    draw_text(c, 44, 294, "SIGNAL ARCHITECTURE & LIVE PERFORMANCE NOTES", PAL["cyan"], scale=2, align="left")
    c.fill_rect(44, 314, 1192, 1, (28, 44, 76, 255))

    notes = [
        ("STAGE 1 PRE",    "HPF 80-300HZ -> MC RADIO DIODE -> 5.5/7.5KHZ DE-ESSER -> APHEX AIR -> VCA SLAM", PAL["silver"]),
        ("STAGE 2 CHAR",   "H3000 MICROPITCH 8/18MS HAAS DETUNE + AKAI S1000 ZOH SRR / 12-BIT CRUNCH", PAL["silver"]),
        ("STAGE 3 GATE",   "OPTION A PPQ STUTTER (-48DBFS SILENCE ARM + 1-BAR RECAPTURE) + 16-STEP GATE", PAL["silver"]),
        ("STAGE 4 SPACE",  "MONO-LEFT ZERO-COMB PING-PONG + DATTORRO HALL + VOICE DUCK / 4X4 PPQ PUMP", PAL["silver"]),
        ("MPC SAMPLE FX",  "NORMAL KNOBS: M:PRES / M:WIDE / M:SPACE  |  SHIFT: M:GATE / STUTTER / GATEPAT", PAL["gold"]),
        ("GATE ROUTING",   "FULL CHOPS DRY+WET TOGETHER; WETONLY KEEPS LEAD VOCALS DRY WHILE CHOPPING TAILS", PAL["cyan_hi"]),
    ]
    for idx, (tag, body, col) in enumerate(notes):
        ny = 348 + idx * 40
        draw_text(c, 48, ny, tag, PAL["gold"] if idx < 4 else col, scale=2, align="left")
        draw_text(c, 246, ny, body, col, scale=2 if len(body) <= 80 else 1, align="left")

    c.save_png(os.path.join(out_dir, "bg_setup.png"))


# ---------------------------------------------------------------------------
# FilmStrip Knobs (all strictly <= 4096 px tall)
# ---------------------------------------------------------------------------
SWEEP = math.radians(270.0)


# ---------------------------------------------------------------------------
# Bespoke EuroVox Bank 0 Macro FilmStrips (132 x 132 x 29 = 3828 px <= 4096)
# ---------------------------------------------------------------------------
MACRO_SIZE = 132
MACRO_FRAMES = 29

# Per-macro palette: (pos_rgb, pos_hi_rgb, neg_rgb, neg_hi_rgb, label_argb)
MACRO_SPECS = [
    # 0: M:PRES  — Condenser Mic + Air Sheen Crown (ASOT Electric Azure / Warm Amber)
    {
        "strip": "euro_macro_0.png",
        "key": "knobMacro0",
        "param_name": "M:PRES",
        "param_idx": 1,
        "pos": (0, 200, 255, 255),
        "pos_hi": (148, 244, 255, 255),
        "neg": (232, 136, 26, 255),
        "neg_hi": (255, 208, 118, 255),
        "val_argb": "ff4ad8ff",
        "focus_argb": "ff00c8ff",
    },
    # 1: M:WIDE  — Stereo MicroPitch Orbit Rings + Wing Chevrons (Armada Gold / Cobalt)
    {
        "strip": "euro_macro_1.png",
        "key": "knobMacro1",
        "param_name": "M:WIDE",
        "param_idx": 2,
        "pos": (255, 174, 32, 255),
        "pos_hi": (255, 234, 140, 255),
        "neg": (46, 152, 255, 255),
        "neg_hi": (140, 212, 255, 255),
        "val_argb": "ffffc24d",
        "focus_argb": "ffffb020",
    },
    # 2: M:GATE  — Trance Gate Chopper Bars + Slew Snap (Armind Rose / Soft Cyan)
    {
        "strip": "euro_macro_2.png",
        "key": "knobMacro2",
        "param_name": "M:GATE",
        "param_idx": 3,
        "pos": (255, 46, 122, 255),
        "pos_hi": (255, 158, 198, 255),
        "neg": (0, 188, 242, 255),
        "neg_hi": (136, 234, 255, 255),
        "val_argb": "ffff6ea4",
        "focus_argb": "ffff2e7a",
    },
    # 3: M:SPACE — Dattorro Hall Ripples + Ping-Pong Echo Orbs (Ice Aqua / Armada Gold)
    {
        "strip": "euro_macro_3.png",
        "key": "knobMacro3",
        "param_name": "M:SPACE",
        "param_idx": 4,
        "pos": (0, 226, 255, 255),
        "pos_hi": (184, 248, 255, 255),
        "neg": (244, 164, 34, 255),
        "neg_hi": (255, 222, 132, 255),
        "val_argb": "ff78f0ff",
        "focus_argb": "ff22e6ff",
    },
]


def _smoothstep(e0, e1, x):
    if abs(e1 - e0) < 1e-6:
        return 0.0 if x < e0 else 1.0
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def _draw_glow_arc(canvas, cx, cy, r_in, r_out, a_from, a_to, color, hi_color, glow_str):
    if a_to < a_from:
        a_from, a_to = a_to, a_from
    if a_to - a_from < 1e-4:
        return
    r_mid = 0.5 * (r_in + r_out)
    pad = 6.5
    x0 = max(0, int(math.floor(cx - r_out - pad)))
    y0 = max(0, int(math.floor(cy - r_out - pad)))
    x1 = min(canvas.w, int(math.ceil(cx + r_out + pad)) + 1)
    y1 = min(canvas.h, int(math.ceil(cy + r_out + pad)) + 1)
    cap_r = 0.5 * (r_out - r_in)
    ax0, ay0 = cx + r_mid * math.sin(a_from), cy - r_mid * math.cos(a_from)
    ax1, ay1 = cx + r_mid * math.sin(a_to),   cy - r_mid * math.cos(a_to)

    for y in range(y0, y1):
        py = y + 0.5
        dy = py - cy
        for x in range(x0, x1):
            px = x + 0.5
            dx = px - cx
            d = math.hypot(dx, dy)
            if d < r_in - pad or d > r_out + pad:
                continue
            ang = math.atan2(dx, -dy)
            if (a_from <= ang <= a_to or
                    (a_to > math.pi and ang + 2.0 * math.pi <= a_to) or
                    (a_from < -math.pi and ang - 2.0 * math.pi >= a_from)):
                sd = max(d - r_out, r_in - d)
            else:
                sd = min(math.hypot(px - ax0, py - ay0), math.hypot(px - ax1, py - ay1)) - cap_r
            if sd < 5.5 and glow_str > 0.01:
                g = max(0.0, 1.0 - max(0.0, sd) / 5.5)
                g = g * g * 0.34 * glow_str
                canvas.add_px(x, y, color[0], color[1], color[2], g)
            if sd < 0.5:
                cov = 1.0 if sd <= -0.5 else (0.5 - sd)
                # Subtle brighter ridge along ring midline
                core_t = max(0.0, 1.0 - abs(d - r_mid) / max(0.5, cap_r))
                c = mix(color, hi_color, core_t * 0.48)
                canvas.blend_px(x, y, c[0], c[1], c[2], int(255 * cov))


def _blend_well_masked(dst, src, cx, cy, mask_r):
    """Composite src icon layer clipped smoothly inside circular well r <= mask_r."""
    for y in range(dst.h):
        py = y + 0.5
        dy = py - cy
        row_i = y * dst.w * 4
        for x in range(dst.w):
            a = src.buf[row_i + x * 4 + 3]
            if a == 0:
                continue
            px = x + 0.5
            d = math.hypot(px - cx, dy)
            if d >= mask_r + 0.8:
                continue
            m = _smoothstep(mask_r + 0.8, mask_r - 0.8, d)
            dst.blend_px(x, y, src.buf[row_i + x * 4], src.buf[row_i + x * 4 + 1], src.buf[row_i + x * 4 + 2], int(a * m))


def _draw_capsule_glow(canvas, x0, y0, x1, y1, width, color, glow_str=0.0, glow_rad=4.5):
    if glow_str > 0.01:
        vx, vy = x1 - x0, y1 - y0
        ll = vx * vx + vy * vy or 1.0
        half_w = width * 0.5
        pad = half_w + glow_rad + 1.0
        xa = max(0, int(math.floor(min(x0, x1) - pad)))
        ya = max(0, int(math.floor(min(y0, y1) - pad)))
        xb = min(canvas.w, int(math.ceil(max(x0, x1) + pad)) + 1)
        yb = min(canvas.h, int(math.ceil(max(y0, y1) + pad)) + 1)
        for y in range(ya, yb):
            py = y + 0.5
            for x in range(xa, xb):
                px = x + 0.5
                t = max(0.0, min(1.0, ((px - x0) * vx + (py - y0) * vy) / ll))
                sd = math.hypot(px - (x0 + vx * t), py - (y0 + vy * t)) - half_w
                if 0.0 <= sd < glow_rad:
                    g = 1.0 - sd / glow_rad
                    canvas.add_px(x, y, color[0], color[1], color[2], g * g * 0.40 * glow_str)
    canvas.draw_capsule(x0, y0, x1, y1, width, color)


def _draw_ellipse_ring(canvas, ecx, ecy, rx, ry, thick, color, glow_str=0.0):
    pad = thick + (5.0 if glow_str > 0.01 else 1.5)
    xa = max(0, int(math.floor(ecx - rx - pad)))
    ya = max(0, int(math.floor(ecy - ry - pad)))
    xb = min(canvas.w, int(math.ceil(ecx + rx + pad)) + 1)
    yb = min(canvas.h, int(math.ceil(ecy + ry + pad)) + 1)
    inv_rx = 1.0 / max(1.0, rx)
    inv_ry = 1.0 / max(1.0, ry)
    scale_d = min(rx, ry)
    half_t = thick * 0.5
    for y in range(ya, yb):
        py = y + 0.5
        ny = (py - ecy) * inv_ry
        for x in range(xa, xb):
            px = x + 0.5
            nx = (px - ecx) * inv_rx
            # Normalized ellipse distance approximation scaled to pixels
            e = math.hypot(nx, ny)
            if e < 1e-4:
                continue
            grad = math.hypot(nx * inv_rx, ny * inv_ry)
            dist = abs(e - 1.0) * (e / grad) if grad > 1e-6 else abs(e - 1.0) * scale_d
            sd = dist - half_t
            if glow_str > 0.01 and sd < 4.5:
                g = max(0.0, 1.0 - max(0.0, sd) / 4.5)
                canvas.add_px(x, y, color[0], color[1], color[2], g * g * 0.36 * glow_str)
            if sd < 0.5:
                cov = 1.0 if sd <= -0.5 else (0.5 - sd)
                canvas.blend_px(x, y, color[0], color[1], color[2], int(color[3] * cov))


def _render_macro_emblem(macro_idx, m, active_col, active_hi, cx, cy, size):
    """Render the unique animated inner centerpiece icon for EuroVox macro 0..3."""
    icon = Canvas(size, size, (0, 0, 0, 0))
    act = 0.5 + 0.5 * m          # 0..1 across full bipolar sweep
    pos = max(0.0, m)            # 0..1 positive half
    neg = max(0.0, -m)           # 0..1 negative half
    mag = abs(m)
    metal_hi = (166, 188, 220, 255)
    metal_mid = (72, 92, 128, 255)
    metal_dk = (28, 40, 62, 255)

    if macro_idx == 0:
        # M:PRES — Studio Condenser Mic + Radiating Air Sheen Crown + HPF Rise Line
        # Soft radiating crown rays over capsule top
        n_rays = 7
        for i in range(n_rays):
            ang = math.radians(-84.0 + i * (168.0 / (n_rays - 1)))
            r_in = 17.5
            r_out = 21.0 + 18.0 * (act ** 0.85) * (1.0 - 0.16 * abs(i - 3) / 3.0)
            x0 = cx + math.sin(ang) * r_in
            y0 = (cy - 4.0) - math.cos(ang) * r_in
            x1 = cx + math.sin(ang) * r_out
            y1 = (cy - 4.0) - math.cos(ang) * r_out
            ray_col = mix((84, 72, 58, 175), active_col, 0.25 + 0.75 * act)
            ray_col = with_alpha(ray_col, 115 + 140 * act)
            _draw_capsule_glow(icon, x0, y0, x1, y1, 1.8 + 1.1 * pos, ray_col, glow_str=0.25 + 0.85 * pos, glow_rad=4.0)

        # Air halo arch wrapping capsule crown
        if act > 0.18:
            _draw_glow_arc(icon, cx, cy - 4.0, 17.0, 18.8 + 0.8 * pos,
                           math.radians(-100), math.radians(100),
                           with_alpha(active_col, int(90 + 150 * act)), active_hi, 0.2 + 0.75 * pos)

        # Shockmount U-cradle & stand post
        _draw_glow_arc(icon, cx, cy - 1.0, 14.2, 16.8, math.radians(105), math.radians(255), metal_hi, PAL["ice"], 0.0)
        icon.draw_capsule(cx, cy + 16.0, cx, cy + 26.5, 3.0, metal_hi)
        icon.draw_capsule(cx - 10.0, cy + 26.5, cx + 10.0, cy + 26.5, 2.8, metal_hi)

        # Subtle rising HPF contour flanking the mic base (kept inside well)
        hpf_x = cx - 25.0 + 7.5 * act
        hpf_col = with_alpha(active_col if m >= 0 else PAL["gold"], 120 + 110 * mag)
        icon.draw_capsule(cx - 26.0, cy + 24.5, hpf_x, cy + 24.5, 1.5, with_alpha(PAL["silver"], 80))
        icon.draw_capsule(hpf_x, cy + 24.5, hpf_x + 6.0, cy + 19.0, 1.7, hpf_col)
        icon.draw_capsule(hpf_x + 6.0, cy + 19.0, cx + 26.0, cy + 19.0, 1.3, with_alpha(PAL["silver"], 60))

        # Condenser microphone pill body
        cap_w, cap_h = 20.0, 30.0
        cap_x, cap_y = cx - cap_w * 0.5, cy - 19.0
        icon.draw_rrect(cap_x, cap_y, cap_w, cap_h, 9.5,
                        lambda px, py: mix(metal_hi, metal_dk, (px - cap_x) / cap_w * 0.85))
        # Inner luminous capsule filament core
        fil_col = mix((105, 86, 62, 255), active_hi, 0.25 + 0.75 * act)
        fil_alpha = int(120 + 135 * act)
        icon.draw_rrect(cx - 5.2, cy - 14.5, 10.4, 15.0, 5.0, with_alpha(fil_col, fil_alpha))
        # Horizontal machined grille slats across upper headbasket
        for g in range(4):
            gy = cy - 13.0 + g * 4.0
            icon.fill_rect(cx - 7.5, gy, 15.0, 1.4, (14, 22, 38, 220))
        # Lower collar band + crisp outline
        icon.fill_rect(cap_x + 1.0, cy + 2.0, cap_w - 2.0, 2.0, with_alpha(active_col, 190))
        icon.draw_rrect_outline(cap_x, cap_y, cap_w, cap_h, 9.5, 1.6, mix(metal_hi, active_hi, 0.30 + 0.45 * pos))

    elif macro_idx == 1:
        # M:WIDE — Twin Detuned Stereo MicroPitch Rings + Armada Wing Chevrons
        # Subtle horizon guideline
        icon.draw_capsule(cx - 38.0, cy, cx + 38.0, cy, 1.2, with_alpha(PAL["silver"], 52))

        spread = 2.8 + 13.5 * act          # horizontal center shift per ring
        rx = 11.0 + 7.2 * act              # ellipse width grows as sound widens
        ry = 17.0 + 2.2 * act
        left_col = mix(active_col, (255, 214, 112, 255), 0.35 * pos) if m >= 0 else active_col
        right_col = active_hi if m >= 0 else active_col
        glow = 0.22 + 0.85 * act

        _draw_ellipse_ring(icon, cx - spread, cy, rx, ry, 2.3 + 0.7 * pos, with_alpha(left_col, int(145 + 110 * act)), glow)
        _draw_ellipse_ring(icon, cx + spread, cy, rx, ry, 2.3 + 0.7 * pos, with_alpha(right_col, int(145 + 110 * act)), glow)

        # Crisp L / R Armada Wing Chevrons pushing outward
        wing_dx = 14.0 + 17.0 * act
        wing_h = 10.0 + 6.0 * act
        wing_w = 5.5 + 3.0 * act
        wcol = with_alpha(active_hi, int(130 + 125 * act))
        _draw_capsule_glow(icon, cx - wing_dx, cy, cx - wing_dx + wing_w, cy - wing_h, 2.0, wcol, 0.45 * act, 3.8)
        _draw_capsule_glow(icon, cx - wing_dx, cy, cx - wing_dx + wing_w, cy + wing_h, 2.0, wcol, 0.45 * act, 3.8)
        _draw_capsule_glow(icon, cx + wing_dx, cy, cx + wing_dx - wing_w, cy - wing_h, 2.0, wcol, 0.45 * act, 3.8)
        _draw_capsule_glow(icon, cx + wing_dx, cy, cx + wing_dx - wing_w, cy + wing_h, 2.0, wcol, 0.45 * act, 3.8)

        # Harmonic grit spark ticks above/below wide field when pushed positive
        if pos > 0.2:
            sp_r = 21.0 + 9.0 * pos
            scol = with_alpha(active_hi, int(210 * pos))
            for sy in (-1.0, 1.0):
                icon.draw_capsule(cx, cy + sy * (sp_r - 3.0), cx, cy + sy * (sp_r + 3.0), 1.6, scol)
                icon.draw_capsule(cx - 8.0 * pos, cy + sy * (sp_r - 1.5), cx - 8.0 * pos, cy + sy * (sp_r + 1.5), 1.3, with_alpha(active_col, int(170 * pos)))
                icon.draw_capsule(cx + 8.0 * pos, cy + sy * (sp_r - 1.5), cx + 8.0 * pos, cy + sy * (sp_r + 1.5), 1.3, with_alpha(active_col, int(170 * pos)))

        # Center mono vocal anchor core
        icon.draw_circle(cx, cy, 5.8, metal_dk)
        icon.draw_circle(cx, cy, 4.2 + 0.8 * pos, mix(active_col, PAL["ice"], 0.45 + 0.35 * act))
        icon.draw_circle(cx, cy, 1.8, PAL["ice"])

    elif macro_idx == 2:
        # M:GATE — Rhythmic Trance-Gate Chopper Bars + Top/Bottom Rails
        rail_y_top = cy - 23.0
        rail_y_bot = cy + 23.0
        rail_col = mix(metal_mid, active_col, 0.16 + 0.30 * pos)
        icon.draw_capsule(cx - 30.0, rail_y_top, cx + 30.0, rail_y_top, 1.6, rail_col)
        icon.draw_capsule(cx - 30.0, rail_y_bot, cx + 30.0, rail_y_bot, 1.6, rail_col)

        # Smooth transition from flat open sustain ribbon (-100%) -> pulse (0%) -> razor trance chop (+100%)
        if neg > 0.05:
            rib_h = 15.0 + 4.0 * neg
            rib_a = int(165 * (neg ** 0.75))
            icon.draw_rrect(cx - 28.5, cy - rib_h * 0.5, 57.0, rib_h, 4.5, with_alpha(active_col, rib_a))
            if neg > 0.35:
                icon.draw_capsule(cx - 24.0, cy, cx + 24.0, cy, 1.8, with_alpha(active_hi, int(190 * neg)))

        # 5 chopper bars: fade cleanly into the open ribbon when neg -> 1, sharpen into pillars as act -> 1
        xs = [-24.0, -12.0, 0.0, 12.0, 24.0]
        corner_r = 4.2 - 3.0 * act    # smooth rounded slew (-) -> razor square chop (+)
        bar_vis = _smoothstep(0.0, 0.48, act)
        if bar_vis > 0.02:
            for idx, dx in enumerate(xs):
                bx = cx + dx
                is_open_step = (idx % 2 == 0)
                if is_open_step:
                    half_h = 8.0 + 12.5 * act
                    col_fill = mix(with_alpha(active_col, 165), active_col, act)
                    col_fill = with_alpha(col_fill, int(col_fill[3] * bar_vis))
                    bar_glow = (0.20 + 0.90 * pos) * bar_vis
                    bw = 7.4 + 1.4 * pos
                    top_y = cy - half_h
                    icon.draw_rrect(bx - bw * 0.5, top_y, bw, half_h * 2.0, max(1.0, corner_r),
                                    lambda px, py, cf=col_fill, ah=active_hi, bv=bar_vis, ty=top_y, hh=half_h:
                                    with_alpha(mix(ah, cf, min(1.0, abs(py - (ty + hh)) / max(1.0, hh)) * 0.65),
                                               int(cf[3] * (0.85 + 0.15 * bv))))
                    if pos > 0.15:
                        _draw_capsule_glow(icon, bx - bw * 0.42, top_y + 1.0, bx + bw * 0.42, top_y + 1.0, 1.5,
                                           with_alpha(PAL["ice"], int(225 * pos)), bar_glow * 0.75, 3.8)
                        _draw_capsule_glow(icon, bx - bw * 0.42, cy + half_h - 1.0, bx + bw * 0.42, cy + half_h - 1.0, 1.5,
                                           with_alpha(active_hi, int(200 * pos)), bar_glow * 0.6, 3.2)
                else:
                    half_h = 8.0 * (1.0 - act) + 2.2
                    bw = 7.0
                    c_even = (48, 28, 48, int(190 * bar_vis)) if act > 0.65 else with_alpha(active_col, int((135 - 70 * act) * bar_vis))
                    icon.draw_rrect(bx - bw * 0.5, cy - half_h, bw, half_h * 2.0, max(0.8, corner_r * 0.7), c_even)

        # Center hairline axis ticking through cut gaps
        icon.draw_capsule(cx - 29.0, cy, cx + 29.0, cy, 1.0, with_alpha(PAL["ice"], int(32 + 40 * pos)))

    else:
        # M:SPACE — Concentric Dattorro Hall Ripples + Curved Ping-Pong Echo Orbs
        core_y = cy + 2.0
        # 4 expanding cathedral ripples (visible progressively as act increases)
        for ri in range(4):
            thresh = ri * 0.22
            if act > thresh:
                vis = min(1.0, (act - thresh) / 0.40)
                rad = 8.5 + ri * 7.6 + 2.4 * act
                thick = max(1.1, 2.2 - ri * 0.30)
                ring_col = with_alpha(mix(active_col, active_hi, 0.30 if ri == 0 else 0.0),
                                      int((195 - ri * 34) * vis))
                _draw_ellipse_ring(icon, cx, core_y, rad, rad * 0.88, thick, ring_col,
                                   glow_str=(0.65 - ri * 0.14) * vis * (0.35 + 0.65 * pos))

        # Subtle curved ping-pong throw arc
        _draw_glow_arc(icon, cx, core_y + 18.0, 29.0, 30.6, math.radians(-58), math.radians(58),
                       with_alpha(active_col, int(60 + 135 * act)), active_hi, 0.20 * act)

        # Counter-bouncing Ping-Pong echo orbs flanking outward along the throw arc
        dx_orb = 6.0 + 20.5 * act
        dy_orb = -10.5 + (dx_orb * dx_orb) / 145.0
        orb_r = 3.2 + 2.0 * act
        for sgn in (-1.0, 1.0):
            ox, oy = cx + sgn * dx_orb, core_y + dy_orb
            if pos > 0.25:
                gx, gy = cx + sgn * (dx_orb + 7.5 * pos), core_y + dy_orb + 2.6 * pos
                icon.draw_circle(gx, gy, 1.9 + 0.8 * pos, with_alpha(active_col, int(175 * pos)))
            # Soft bloom around echo orb
            icon.draw_circle(ox, oy, orb_r + 2.8, with_alpha(active_col, int(65 + 75 * pos)))
            icon.draw_circle(ox, oy, orb_r, mix(active_col, active_hi, 0.50))
            icon.draw_circle(ox - 0.8, oy - 0.8, orb_r * 0.38, PAL["ice"])

        # Central luminous vocal core
        icon.draw_circle(cx, core_y, 9.0 + 3.0 * pos, with_alpha(active_col, int(45 + 65 * act)))
        icon.draw_circle(cx, core_y, 5.4 + 1.8 * act, mix(active_col, PAL["ice"], 0.45 + 0.30 * act))
        icon.draw_circle(cx - 1.2, core_y - 1.2, 2.2 + 0.6 * act, PAL["ice"])

    return icon


def render_euro_macro_strip(out_path, macro_idx, spec):
    size = MACRO_SIZE
    frames = MACRO_FRAMES
    assert size * frames <= 4096, f"{out_path}: {size}*{frames}={size*frames} > 4096!"
    strip = Canvas(size, size * frames, (0, 0, 0, 0))
    cx = cy = size * 0.5
    zero_norm = 0.50
    ring_in, ring_out = 55.8, 60.6
    bezel_out, bezel_in = 52.8, 46.2
    well_r = 46.0

    # 1. Pre-render static recessed socket, machined titanium bezel, track & ticks
    static = Canvas(size, size, (0, 0, 0, 0))

    # Outer concave ambient pocket shadow fading smoothly into #0E162A bay
    for y in range(size):
        py = y + 0.5
        dy = py - cy
        for x in range(size):
            px = x + 0.5
            dx = px - cx
            d = math.hypot(dx, dy)
            if d < 65.5:
                # Pocket floor shadow behind outer arc
                p_a = _smoothstep(65.5, 58.0, d) * 0.82
                directional = 0.88 + 0.12 * max(-1.0, min(1.0, (dx + dy) / 65.0))
                static.blend_px(x, y, 4, 7, 15, int(255 * p_a * directional))
                # Deep recessed concave inner well (#060A14 center -> #0B1222 rim)
                if d < well_r + 1.0:
                    w_m = _smoothstep(well_r + 1.0, well_r - 0.6, d)
                    t_r = min(1.0, d / well_r)
                    # Subtle top-left studio dish depth
                    bg_c = mix((13, 21, 38, 255), (5, 8, 17, 255), 0.35 + 0.65 * t_r)
                    static.blend_px(x, y, bg_c[0], bg_c[1], bg_c[2], int(255 * w_m))

    # Engraved dim 270-deg arc groove
    static.draw_arc(cx, cy, ring_in, ring_out, -SWEEP * 0.5, SWEEP * 0.5, (24, 34, 54, 255))
    static.draw_arc(cx, cy, ring_in - 0.8, ring_in, -SWEEP * 0.5, SWEEP * 0.5, (8, 12, 22, 220))

    # Machined anodized titanium-sapphire stepped bezel ring
    def bezel_col(px, py):
        d = math.hypot(px - cx, py - cy)
        ang = math.atan2(py - cy, px - cx)
        lit = 0.5 - 0.5 * math.cos(ang + 0.78 * math.pi)
        # Subtle stepped ridge brightness
        ridge = math.exp(-((d - (bezel_in + 3.6)) / 1.8) ** 2) * 0.38
        base = mix((20, 29, 48, 255), (72, 92, 128, 255), lit * 0.78 + ridge)
        return base

    static.draw_arc(cx, cy, bezel_in, bezel_out, -math.pi, math.pi, bezel_col)
    static.draw_arc(cx, cy, bezel_out - 0.9, bezel_out + 0.6, -math.pi, math.pi, (5, 8, 15, 220))
    static.draw_arc(cx, cy, bezel_in - 0.5, bezel_in + 1.0, -math.pi, math.pi, (10, 16, 28, 235))

    # Precision outer radial scale ticks (-100%, -50%, 0%, +50%, +100%)
    for ti, tu in enumerate((0.0, 0.25, 0.5, 0.75, 1.0)):
        ta = -SWEEP * 0.5 + SWEEP * tu
        is_ctr = (ti == 2)
        tr0 = ring_out + (0.4 if is_ctr else 1.2)
        tr1 = ring_out + (4.2 if is_ctr else 3.4)
        static.draw_capsule(
            cx + math.sin(ta) * tr0, cy - math.cos(ta) * tr0,
            cx + math.sin(ta) * tr1, cy - math.cos(ta) * tr1,
            2.4 if is_ctr else 1.3,
            PAL["ice"] if is_ctr else with_alpha(PAL["silver"], 175)
        )

    # Fine concentric inner calibration hairline
    static.draw_arc(cx, cy, well_r - 4.0, well_r - 3.3, -math.pi, math.pi, with_alpha(PAL["silver"], 30))

    # 2. Render each animated frame
    for i in range(frames):
        u = i / float(frames - 1)
        m = 2.0 * u - 1.0
        a = -SWEEP * 0.5 + SWEEP * u
        za = -SWEEP * 0.5 + SWEEP * zero_norm
        pos_col, pos_hi = spec["pos"], spec["pos_hi"]
        neg_col, neg_hi = spec["neg"], spec["neg_hi"]
        active_col = pos_col if m >= -0.001 else neg_col
        active_hi = pos_hi if m >= -0.001 else neg_hi
        mag = abs(m)

        f = static.copy()

        # Soft ambient accent pool inside the concave well proportional to |m|
        wash_r = 40.0
        wash_str = 0.08 + 0.20 * mag
        for y in range(max(0, int(cy - wash_r)), min(size, int(cy + wash_r) + 1)):
            dy = (y + 0.5) - cy
            for x in range(max(0, int(cx - wash_r)), min(size, int(cx + wash_r) + 1)):
                d = math.hypot((x + 0.5) - cx, dy)
                if d < wash_r:
                    g = (1.0 - d / wash_r)
                    f.add_px(x, y, active_col[0], active_col[1], active_col[2], g * g * wash_str)

        # Subtle accent glint along inner bezel lip
        f.draw_arc(cx, cy, bezel_in, bezel_in + 1.2, -math.pi, math.pi,
                   with_alpha(active_col, int(35 + 110 * mag)))

        # Glowing bipolar 270-deg halo arc
        if m < -0.015:
            _draw_glow_arc(f, cx, cy, ring_in, ring_out, a, za, neg_col, neg_hi, 0.35 + 0.65 * mag)
        elif m > 0.015:
            _draw_glow_arc(f, cx, cy, ring_in, ring_out, za, a, pos_col, pos_hi, 0.35 + 0.65 * mag)

        # Unique animated centerpiece emblem clipped cleanly inside well_r
        emblem = _render_macro_emblem(macro_idx, m, active_col, active_hi, cx, cy, size)
        _blend_well_masked(f, emblem, cx, cy, well_r - 1.2)

        # Subtle top-left curved glass reflection glint across well
        for y in range(int(cy - well_r), int(cy - 6)):
            py = y + 0.5
            for x in range(int(cx - well_r), int(cx + well_r)):
                px = x + 0.5
                d = math.hypot(px - cx, py - cy)
                if d < well_r - 2.0:
                    # Crescent highlight near top-left rim
                    d_off = math.hypot(px - (cx + 12.0), py - (cy + 16.0))
                    if d_off > well_r - 2.0 and py < cy - 8.0:
                        k = _smoothstep(well_r - 2.0, well_r - 12.0, d) * _smoothstep(cy - 8.0, cy - 30.0, py)
                        f.add_px(x, y, 220, 240, 255, k * 0.095)

        # Crisp glowing bezel position pip at angle a (never blocks the emblem!)
        px0 = cx + math.sin(a) * (bezel_in + 0.8)
        py0 = cy - math.cos(a) * (bezel_in + 0.8)
        px1 = cx + math.sin(a) * (ring_out + 0.6)
        py1 = cy - math.cos(a) * (ring_out + 0.6)
        pip_col = PAL["ice"] if mag < 0.03 else active_hi
        _draw_capsule_glow(f, px0, py0, px1, py1, 3.6, with_alpha(PAL["outline"], 180), 0.0)
        _draw_capsule_glow(f, px0, py0, px1, py1, 2.2, pip_col, 0.55 + 0.45 * mag, 3.5)

        strip.blit_from(f, 0, i * size)

    strip.save_png(out_path)


def render_knob_strip(out_path, size, frames, mode, zero_norm=0.5):
    """mode: 'macro_bi' | 'cyan' | 'magenta' | 'trim_bi'"""
    assert size * frames <= 4096, f"{out_path}: {size}*{frames}={size*frames} > 4096!"
    strip = Canvas(size, size * frames, (0, 0, 0, 0))
    cx = cy = size * 0.5
    r = size * 0.5
    ring_out = r - 2.0
    ring_in  = r - max(5.0, size * 0.105)
    body_r   = ring_in - max(3.5, size * 0.065)
    face_r   = body_r - max(2.0, size * 0.038)

    # Pre-render static chassis + dial body
    static = Canvas(size, size, (0, 0, 0, 0))
    static.draw_arc(cx, cy, ring_in, ring_out, -SWEEP * 0.5, SWEEP * 0.5, PAL["track"])
    static.draw_circle(cx, cy + 1.5, body_r + 1.2, with_alpha(PAL["outline"], 175))

    def rim_col(px, py):
        ang = math.atan2(py - cy, px - cx)
        t = 0.5 - 0.5 * math.cos(ang + 0.75 * math.pi)
        return mix(PAL["body_light"], PAL["body_dark"], t)

    static.draw_circle(cx, cy, body_r, rim_col)

    def face_col(px, py):
        d = math.hypot(px - cx, py - cy) / max(1.0, face_r)
        base = mix(PAL["body_mid"], PAL["body_dark"], d * 0.75)
        vert = (py - (cy - face_r)) / max(1.0, 2.0 * face_r)
        return mix(mix(base, PAL["body_light"], 0.22), base, vert)

    static.draw_circle(cx, cy, face_r, face_col)
    # Subtle concentric machined groove
    static.draw_arc(cx, cy, face_r * 0.72, face_r * 0.75, -math.pi, math.pi, with_alpha(PAL["outline"], 110))

    if mode in ("macro_bi", "trim_bi"):
        za = -SWEEP * 0.5 + SWEEP * zero_norm
        x0 = cx + math.sin(za) * (ring_in - 1.0)
        y0 = cy - math.cos(za) * (ring_in - 1.0)
        x1 = cx + math.sin(za) * (ring_out + 1.0)
        y1 = cy - math.cos(za) * (ring_out + 1.0)
        static.draw_capsule(x0, y0, x1, y1, 2.0, PAL["silver"])

    for i in range(frames):
        u = i / float(frames - 1)
        a = -SWEEP * 0.5 + SWEEP * u
        f = static.copy()

        if mode == "macro_bi":
            za = -SWEEP * 0.5 + SWEEP * zero_norm
            if u < zero_norm - 0.01:
                f.draw_arc(cx, cy, ring_in, ring_out, a, za, PAL["gold"])
                ptr_col = PAL["gold_hi"]
            elif u > zero_norm + 0.01:
                f.draw_arc(cx, cy, ring_in, ring_out, za, a, PAL["cyan"])
                ptr_col = PAL["cyan_hi"]
            else:
                ptr_col = PAL["ice"]
        elif mode == "trim_bi":
            za = -SWEEP * 0.5 + SWEEP * zero_norm
            if u < zero_norm - 0.01:
                f.draw_arc(cx, cy, ring_in, ring_out, a, za, PAL["cyan"])
                ptr_col = PAL["cyan_hi"]
            elif u > zero_norm + 0.01:
                f.draw_arc(cx, cy, ring_in, ring_out, za, a, PAL["gold"])
                ptr_col = PAL["gold_hi"]
            else:
                ptr_col = PAL["ice"]
        elif mode == "magenta":
            if u > 0.005:
                f.draw_arc(cx, cy, ring_in, ring_out, -SWEEP * 0.5, a, PAL["magenta"])
            ptr_col = PAL["magenta_hi"] if u > 0.05 else PAL["ice"]
        else:
            if u > 0.005:
                f.draw_arc(cx, cy, ring_in, ring_out, -SWEEP * 0.5, a, PAL["cyan"])
            ptr_col = PAL["cyan_hi"] if u > 0.05 else PAL["ice"]

        px0 = cx + math.sin(a) * (face_r * 0.34)
        py0 = cy - math.cos(a) * (face_r * 0.34)
        px1 = cx + math.sin(a) * (face_r - 2.5)
        py1 = cy - math.cos(a) * (face_r - 2.5)
        pw  = max(2.6, face_r * 0.115)
        f.draw_capsule(px0, py0, px1, py1, pw + 1.6, with_alpha(PAL["outline"], 170))
        f.draw_capsule(px0, py0, px1, py1, pw, ptr_col)

        strip.blit_from(f, 0, i * size)

    strip.save_png(out_path)


# ---------------------------------------------------------------------------
# Segmented GR Meters, Gate Playhead, Stutter Lamp & Routing Switch
# ---------------------------------------------------------------------------
def gen_gr_meter(out_path, is_duck=False):
    # 33 frames of 36 x 120 -> 36 x 3960 <= 4096
    w, h, nframes = 36, 120, 33
    strip = Canvas(w, h * nframes, (0, 0, 0, 0))
    segs = 16
    pad_y = 6
    step_y = (h - 2 * pad_y) / float(segs)
    seg_h = max(3, int(step_y - 2))

    for i in range(nframes):
        f = Canvas(w, h, (9, 14, 26, 255))
        f.stroke_rect(0, 0, w, h, PAL["bay_edge"], 1)
        lit_count = int(round((i / float(nframes - 1)) * segs))
        for s in range(segs):
            sy = int(pad_y + s * step_y + 1)
            lit = s < lit_count
            if is_duck:
                if s < 10:
                    col = PAL["magenta"] if lit else (42, 16, 30, 255)
                else:
                    col = PAL["gold"] if lit else (42, 30, 14, 255)
            else:
                if s < 6:
                    col = PAL["cyan"] if lit else (12, 32, 46, 255)
                elif s < 12:
                    col = PAL["gold"] if lit else (42, 30, 14, 255)
                else:
                    col = PAL["magenta"] if lit else (42, 16, 30, 255)
            f.fill_rect(6, sy, w - 12, seg_h, col)
        strip.blit_from(f, 0, i * h)

    strip.save_png(out_path)


GATE_MASKS = (0x3333, 0xAAAA, 0x5555, 0xB6B6, 0xADAD, 0x9249,
              0x9496, 0xBBBB, 0xE3E2, 0xCA3A, 0x9292, 0xF0AE)  # synced with EuroVoxDsp.h kGateMasks


def gen_gate_pattern(out_path):
    # 12 frames of 880 x 72 -> 880 x 864 <= 4096. Frame i = pattern P(i+1), driven by Param 13.
    # Open steps glow cyan, closed steps are dark; bit 15 = step 1 (MSB-first, same as DSP).
    fw, fh, nframes = 880, 72, 12
    strip = Canvas(fw, fh * nframes, (0, 0, 0, 0))
    cell_w = 55
    for frame in range(nframes):
        f = Canvas(fw, fh, (9, 14, 26, 255))
        f.stroke_rect(0, 0, fw, fh, PAL["bay_edge"], 1)
        mask = GATE_MASKS[frame]
        for s in range(16):
            bx = 4 + s * cell_w
            is_beat = (s % 4 == 0)
            if (mask >> (15 - s)) & 1:
                f.draw_rrect(bx + 2, 10, 45, 52, 5.0, (0, 92, 132, 255))
                f.draw_rrect_outline(bx + 2, 10, 45, 52, 5.0, 1.5, PAL["cyan"])
                f.fill_rect(bx + 10, 14, 29, 3, PAL["cyan_hi"])
            else:
                bg_col = (18, 28, 50, 255) if is_beat else (11, 17, 30, 255)
                bd_col = (44, 70, 112, 255) if is_beat else (24, 36, 62, 255)
                f.draw_rrect(bx + 2, 10, 45, 52, 5.0, bg_col)
                f.draw_rrect_outline(bx + 2, 10, 45, 52, 5.0, 1.0, bd_col)
        strip.blit_from(f, 0, frame * fh)
    strip.save_png(out_path)


def gen_gate_playhead(out_path):
    # 17 frames of 880 x 72 -> 880 x 1224 <= 4096 (0=idle, 1..16=step 0..15).
    # Transparent overlay drawn ABOVE gate_pattern.png: only the active step is painted.
    fw, fh, nframes = 880, 72, 17
    strip = Canvas(fw, fh * nframes, (0, 0, 0, 0))
    cell_w = 55

    for frame in range(1, nframes):
        f = Canvas(fw, fh, (0, 0, 0, 0))
        bx = 4 + (frame - 1) * cell_w
        f.draw_rrect(bx + 1, 8, 47, 56, 6.0, with_alpha(PAL["cyan_hi"], 120))
        f.draw_rrect_outline(bx + 1, 8, 47, 56, 6.0, 3.0, PAL["ice"])
        f.fill_rect(bx + 9, 10, 31, 4, PAL["gold_hi"])
        strip.blit_from(f, 0, frame * fh)

    strip.save_png(out_path)


def gen_stut_lamp(out_path):
    # 2 frames of 72 x 32 -> 72 x 64
    w, h = 72, 32
    strip = Canvas(w, h * 2, (0, 0, 0, 0))
    for st in range(2):
        f = Canvas(w, h, (0, 0, 0, 0))
        if st == 0:
            f.draw_rrect(1, 1, w - 2, h - 2, 6.0, (16, 24, 44, 255))
            f.draw_rrect_outline(1, 1, w - 2, h - 2, 6.0, 1.5, (44, 62, 98, 255))
            draw_text(f, w * 0.5, h * 0.5, "IDLE", PAL["silver"], scale=2)
        else:
            f.draw_rrect(1, 1, w - 2, h - 2, 6.0, PAL["magenta"])
            f.draw_rrect_outline(1, 1, w - 2, h - 2, 6.0, 1.5, PAL["magenta_hi"])
            draw_text(f, w * 0.5, h * 0.5, "HOLD", PAL["ice"], scale=2)
        strip.blit_from(f, 0, st * h)
    strip.save_png(out_path)


def gen_seg2_buttons(out_dir):
    # 122 x 40 on/off buttons for gen_ui-compatible 2-way GateRte switch
    w, h = 122, 40
    for on, fname in ((True, "seg2_on.png"), (False, "seg2_off.png")):
        c = Canvas(w, h, (0, 0, 0, 0))
        c.draw_rrect(1, 3, w - 2, h - 4, 8.0, with_alpha(PAL["outline"], 160))
        if on:
            c.draw_rrect(1, 1, w - 2, h - 4, 8.0,
                         lambda px, py: mix(PAL["cyan"], (0, 130, 190, 255), (py - 1.0) / (h - 4.0)))
            c.draw_rrect_outline(1, 1, w - 2, h - 4, 8.0, 1.2, PAL["cyan_hi"])
        else:
            c.draw_rrect(1, 1, w - 2, h - 4, 8.0,
                         lambda px, py: mix(PAL["body_light"], PAL["body_dark"], (py - 1.0) / (h - 4.0)))
            c.draw_rrect_outline(1, 1, w - 2, h - 4, 8.0, 1.0, (40, 56, 86, 255))
        c.save_png(os.path.join(out_dir, fname))


# ---------------------------------------------------------------------------
# TUI.json & Q-Links.json Builder (via gen_ui.Obj — preserves duplicate keys)
# ---------------------------------------------------------------------------
def image_regular(filename):
    return gen_ui.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", filename))


def image_filmstrip(filename, num_frames):
    return gen_ui.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"),
                      ("image", filename), ("numFrames", num_frames), ("handleName", "Data"))


def static_label(text, colour="ffa8bcd8", height=20.0, justification="left"):
    return gen_ui.obj(
        ("version", 1),
        ("textStyle", gen_ui.obj(
            ("version", 1),
            ("font", gen_ui.obj(("version", 1), ("name", "Titillium Web"), ("style", "Bold"), ("height", float(height)))),
            ("colour", colour), ("justification", justification), ("case", "Original"),
        )),
        ("type", "Text"), ("handleName", "Invalid"), ("text", text),
    )


def value_label(colour="fff2f6ff", height=22.0, justification="horizontallyCentred"):
    return gen_ui.obj(
        ("version", 1),
        ("textStyle", gen_ui.obj(
            ("version", 1),
            ("font", gen_ui.obj(("version", 1), ("name", "Titillium Web"), ("style", "Bold"), ("height", float(height)))),
            ("colour", colour), ("justification", justification), ("case", "Original"),
        )),
        ("type", "Value"), ("handleName", "Data"),
    )


def make_macro_knob_comp(spec, overlay_name="knob overlay bipolar"):
    w, h = 278, 188
    sz = MACRO_SIZE
    kx = (w - sz) // 2
    children = [
        gen_ui.entry("focus", "Focus", gen_ui.focus_data(spec["focus_argb"]),
                     "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed"),
        gen_ui.entry("name", "Label",
                     gen_ui.label_data("Name", STYLE["muted"], 24.0, "horizontallyCentred"),
                     "0 1 %d 26" % w, "No", "Show", "Always"),
        gen_ui.entry("knob", "Knob",
                     gen_ui.knob_filmstrip_data(spec["strip"], MACRO_FRAMES),
                     "%d 27 %d %d" % (kx, sz, sz), "No", "Show", "Always"),
        gen_ui.entry("value", "Label",
                     gen_ui.label_data("Value", spec["val_argb"], 26.0, "horizontallyCentred"),
                     "0 160 %d 28" % w, "No", "Show", "Always"),
    ]
    return gen_ui.component_definition(gen_ui.control_actions(overlay_name), children, "00000000")


def make_slot_knob_comp(img_file, frames, overlay_name):
    w, h = 278, 116
    sz = 96
    kx = 10
    ky = (h - sz) // 2
    tx = kx + sz + 12
    tw = w - tx - 10
    children = [
        gen_ui.entry("focus", "Focus", gen_ui.focus_data(STYLE["accent"]),
                     "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed"),
        gen_ui.entry("knob", "Knob",
                     gen_ui.knob_filmstrip_data(img_file, frames),
                     "%d %d %d %d" % (kx, ky, sz, sz), "No", "Show", "Always"),
        gen_ui.entry("name", "Label",
                     gen_ui.label_data("Name", STYLE["muted"], 24.0, "left"),
                     "%d 14 %d 34" % (tx, tw), "No", "Show", "Always"),
        gen_ui.entry("value", "Label",
                     gen_ui.label_data("Value", STYLE["text"], 28.0, "left"),
                     "%d 54 %d 42" % (tx, tw), "No", "Show", "Always"),
    ]
    return gen_ui.component_definition(gen_ui.control_actions(overlay_name), children, "00000000")


def make_radio2_comp():
    w, h = 278, 116
    width, xs = 122, [15, 141]
    children = [
        gen_ui.entry("focus", "Focus", gen_ui.focus_data(STYLE["accent"]),
                     "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed"),
        gen_ui.entry("name", "Label",
                     gen_ui.label_data("Name", STYLE["muted"], 24.0),
                     "15 10 248 34", "No", "Show", "Always"),
    ]
    for i, x in enumerate(xs):
        children.append(gen_ui.entry("seg %d" % i, "Button",
                                     gen_ui.button_data("seg2_on.png", "seg2_off.png", i, 2),
                                     "%d 56 %d 40" % (x, width), "No", "Show", "Always"))
    return gen_ui.component_definition(gen_ui.control_actions("menu overlay", double_click=False), children, "00000000")


def build_skin(out_dir):
    defs = [
        ("sliderWithFocus",      gen_ui.slider_component(STYLE, "knob overlay")),
        ("knobMacro0",           make_macro_knob_comp(MACRO_SPECS[0], "knob overlay bipolar")),
        ("knobMacro1",           make_macro_knob_comp(MACRO_SPECS[1], "knob overlay bipolar")),
        ("knobMacro2",           make_macro_knob_comp(MACRO_SPECS[2], "knob overlay bipolar")),
        ("knobMacro3",           make_macro_knob_comp(MACRO_SPECS[3], "knob overlay bipolar")),
        ("knobCyan",             make_slot_knob_comp("knob_cyan.png",    41, "knob overlay")),
        ("knobCyanMenu",         make_slot_knob_comp("knob_cyan.png",    41, "menu overlay")),
        ("knobMagenta",          make_slot_knob_comp("knob_magenta.png", 41, "knob overlay")),
        ("knobMagentaMenu",      make_slot_knob_comp("knob_magenta.png", 41, "menu overlay")),
        ("knobTrimBi",           make_slot_knob_comp("knob_trim_bi.png", 41, "knob overlay bipolar")),
        ("radio2",               make_radio2_comp()),
        ("knob overlay",         gen_ui.overlay_component("KnobOverlay", gen_ui.knob_overlay_data(False), STYLE["background"])),
        ("knob overlay bipolar", gen_ui.overlay_component("KnobOverlay", gen_ui.knob_overlay_data(True),  STYLE["background"])),
        ("menu overlay",         gen_ui.overlay_component("MenuOverlay", gen_ui.menu_overlay_data(),      STYLE["background"])),
    ]

    slot_x = [23, 343, 663, 983]

    # --- TAB 1: MAIN ---
    # Telemetry widgets strictly above y=230 and placed BEFORE interactive controls
    t1_children = [
        gen_ui.entry("gate_pattern", "Image", image_filmstrip("gate_pattern.png", 12),
                     "46 106 880 72", "No", "Show", "Always", remap=[("Data", "Parameter 13")]),
        gen_ui.entry("gate_playhead", "Image", image_filmstrip("gate_playhead.png", 17),
                     "46 106 880 72", "No", "Show", "Always", remap=[("Data", "Parameter 27")]),
        gen_ui.entry("gate_step_val", "Label", value_label("ff00c8ff", 20.0, "right"),
                     "754 68 88 30", "No", "Show", "Always", remap=[("Data", "Parameter 27")]),
        gen_ui.entry("stut_lamp", "Image", image_filmstrip("stut_lamp.png", 2),
                     "854 68 72 32", "No", "Show", "Always", remap=[("Data", "Parameter 28")]),

        gen_ui.entry("lbl_comp_gr", "Label", static_label("COMP GR", "ffa8bcd8", 18.0, "horizontallyCentred"),
                     "994 24 116 24", "No", "Show", "Always"),
        gen_ui.entry("meter_comp_gr", "Image", image_filmstrip("meter_comp_gr.png", 33),
                     "1034 54 36 120", "No", "Show", "Always", remap=[("Data", "Parameter 25")]),
        gen_ui.entry("val_comp_gr", "Label", value_label("ff00c8ff", 20.0, "horizontallyCentred"),
                     "994 182 116 28", "No", "Show", "Always", remap=[("Data", "Parameter 25")]),

        gen_ui.entry("lbl_duck_gr", "Label", static_label("DUCK GR", "ffa8bcd8", 18.0, "horizontallyCentred"),
                     "1128 24 116 24", "No", "Show", "Always"),
        gen_ui.entry("meter_duck_gr", "Image", image_filmstrip("meter_duck_gr.png", 33),
                     "1168 54 36 120", "No", "Show", "Always", remap=[("Data", "Parameter 26")]),
        gen_ui.entry("val_duck_gr", "Label", value_label("ffff2e7a", 20.0, "horizontallyCentred"),
                     "1128 182 116 28", "No", "Show", "Always", remap=[("Data", "Parameter 26")]),
    ]

    t1_controls = [
        # Row 0 (Q-Link Bank 0: Bank 0 Macros)
        (0, 0, "M:PRES",   "knobMacro0",      1),
        (0, 1, "M:WIDE",   "knobMacro1",      2),
        (0, 2, "M:GATE",   "knobMacro2",      3),
        (0, 3, "M:SPACE",  "knobMacro3",      4),
        # Row 1 (Q-Link Bank 1: Live Performance + Master Trim)
        (1, 0, "Stutter",  "knobMagentaMenu", 16),
        (1, 1, "DuckPmp",  "knobMagenta",     20),
        (1, 2, "GatePat",  "knobCyanMenu",    13),
        (1, 3, "Out Trim", "knobTrimBi",      0),
    ]
    for r, c, name, comp_def, pidx in t1_controls:
        y = 256 if r == 0 else 486
        h = 188 if r == 0 else 116
        t1_children.append(gen_ui.entry(
            name, comp_def, gen_ui.obj(("version", 1), ("handleName", "Data")),
            "%d %d 278 %d" % (slot_x[c], y, h), "Yes", "Hide", "Always",
            remap=[("Data", "Parameter %d" % pidx)]
        ))

    t1_qrects = [
        "13 246 1254 208",
        "13 476 1254 136",
    ]
    tab1 = gen_ui.obj(
        ("version", 1), ("tabName", "MAIN"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
        ("componentDefinition", gen_ui.component_definition([], t1_children, STYLE["background"], bg_image="bg_main.png")),
        ("qlinkBoundsData", t1_qrects),
    )

    # --- TAB 2: SCULPT ---
    sculpt_y = [30, 178, 326, 474]
    t2_controls = [
        (0, 0, "HPF",     "knobCyan",        5),
        (0, 1, "AirExc",  "knobCyan",        6),
        (0, 2, "DeEss",   "knobCyan",        7),
        (0, 3, "Slam",    "knobCyan",        8),
        (1, 0, "MPitch",  "knobCyan",        9),
        (1, 1, "Width",   "knobCyan",        10),
        (1, 2, "MCRadio", "knobCyan",        11),
        (1, 3, "12Bit",   "knobCyan",        12),
        (2, 0, "GatePat", "knobCyanMenu",    13),
        (2, 1, "GateDpt", "knobCyan",        14),
        (2, 2, "GateSlw", "knobCyan",        15),
        (2, 3, "Stutter", "knobMagentaMenu", 16),
        (3, 0, "DlyMix",  "knobCyan",        17),
        (3, 1, "HallDec", "knobCyan",        18),
        (3, 2, "HallMix", "knobCyan",        19),
        (3, 3, "DuckPmp", "knobMagenta",     20),
    ]
    t2_children = []
    for r, c, name, comp_def, pidx in t2_controls:
        t2_children.append(gen_ui.entry(
            name, comp_def, gen_ui.obj(("version", 1), ("handleName", "Data")),
            "%d %d 278 116" % (slot_x[c], sculpt_y[r]), "Yes", "Hide", "Always",
            remap=[("Data", "Parameter %d" % pidx)]
        ))
    t2_qrects = ["13 %d 1254 136" % (sculpt_y[r] - 10) for r in range(4)]
    tab2 = gen_ui.obj(
        ("version", 1), ("tabName", "SCULPT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
        ("componentDefinition", gen_ui.component_definition([], t2_children, STYLE["background"], bg_image="bg_sculpt.png")),
        ("qlinkBoundsData", t2_qrects),
    )

    # --- TAB 3: SETUP ---
    setup_y = 110
    t3_controls = [
        (0, 0, "DlyDiv",  "knobCyanMenu", 21),
        (0, 1, "DlyFdbk", "knobCyan",     22),
        (0, 2, "PreDly",  "knobCyan",     23),
        (0, 3, "GateRte", "radio2",       24),
    ]
    t3_children = []
    for r, c, name, comp_def, pidx in t3_controls:
        t3_children.append(gen_ui.entry(
            name, comp_def, gen_ui.obj(("version", 1), ("handleName", "Data")),
            "%d %d 278 116" % (slot_x[c], setup_y), "Yes", "Hide", "Always",
            remap=[("Data", "Parameter %d" % pidx)]
        ))
        if comp_def == "radio2":
            for ci, (choice, bx) in enumerate(zip(("Full", "WetOnly"), (15, 141))):
                t3_children.append(gen_ui.entry(
                    "%s seg %d" % (name, ci), "Label",
                    gen_ui.label_data("Text", STYLE["text"], 22.0, "horizontallyCentred verticallyCentred", choice),
                    "%d %d 122 40" % (slot_x[c] + bx, setup_y + 56),
                    "No", "Hide", "Always", remap=[("Data", "Parameter %d" % pidx)]
                ))
    t3_qrects = ["13 100 1254 136"]
    tab3 = gen_ui.obj(
        ("version", 1), ("tabName", "SETUP"), ("fnKeyIndex", 2), ("fnKeySubIndex", 0),
        ("componentDefinition", gen_ui.component_definition([], t3_children, STYLE["background"], bg_image="bg_setup.png")),
        ("qlinkBoundsData", t3_qrects),
    )

    # Discrete replacementStrings strictly synced with EuroVox.cpp
    replacements = [
        gen_ui.obj(("key", "Parameter 13"), ("value", ["P01", "P02", "P03", "P04", "P05", "P06", "P07", "P08", "P09", "P10", "P11", "P12"])),
        gen_ui.obj(("key", "Parameter 16"), ("value", ["Off", "1/8", "1/16", "1/32", "1/16T"])),
        gen_ui.obj(("key", "Parameter 21"), ("value", ["1/8", "1/8D", "1/4", "1/16"])),
        gen_ui.obj(("key", "Parameter 24"), ("value", ["Full", "WetOnly"])),
    ]

    page_data = gen_ui.obj(
        ("version", 1),
        ("componentDefinitions", gen_ui.obj(
            ("version", 2),
            ("importFiles", []),
            ("localComponentDefinitions", [gen_ui.obj(("key", k), ("value", v)) for k, v in defs]),
        )),
        ("replacementStrings", replacements),
        ("info", gen_ui.obj(("version", 1), ("type", "CompleteDescription"))),
        ("tabs", [tab1, tab2, tab3]),
    )
    tui = gen_ui.obj(("pageData", page_data))

    def make_qmap(controls):
        assigned = {}
        for r, c, _name, _def, pidx in controls:
            assigned[gen_ui.slot_qlink(r, c)] = pidx
        return gen_ui.Obj(("Q-Link %d" % q, assigned.get(q, -1)) for q in range(1, 17))

    qlinks = gen_ui.obj(
        ("version", 4),
        ("info", gen_ui.obj(("version", 1), ("type", "CompleteDescription"))),
        ("Screen Mode Q-Links", gen_ui.obj(
            ("version", 4),
            ("map", [
                gen_ui.obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", make_qmap(t1_controls))),
                gen_ui.obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", make_qmap(t2_controls))),
                gen_ui.obj(("Tab", 3), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", make_qmap(t3_controls))),
            ]),
        )),
        ("Program Mode Q-Links", gen_ui.Obj([
            ("Q-Link 1", 1),  ("Q-Link 2", 2),  ("Q-Link 3", 3),  ("Q-Link 4", 4),
            ("Q-Link 5", 16), ("Q-Link 6", 20), ("Q-Link 7", 13), ("Q-Link 8", 0),
            ("Q-Link 9", 5),  ("Q-Link 10", 6), ("Q-Link 11", 7), ("Q-Link 12", 8),
            ("Q-Link 13", 9), ("Q-Link 14", 10),("Q-Link 15", 17),("Q-Link 16", 19),
        ])),
    )

    with open(os.path.join(out_dir, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(gen_ui.dump_json(tui) + "\n")
    with open(os.path.join(out_dir, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(gen_ui.dump_json(qlinks) + "\n")


def _obj_get(o, key, default=None):
    for k, v in o:
        if k == key:
            return v
    return default


def _obj_set(o, key, val):
    for i, (k, _) in enumerate(o):
        if k == key:
            o[i] = (key, val)
            return
    o.append((key, val))


def _make_desktop_macro_def(spec):
    w, h = 278, 188
    sz = MACRO_SIZE
    kx = (w - sz) // 2
    return gen_ui.obj(
        ("key", spec["key"]),
        ("value", gen_ui.obj(
            ("version", 2),
            ("actions", []),
            ("backgroundData", gen_ui.obj(
                ("version", 1),
                ("focussed", gen_ui.obj(("version", 1), ("colour", "00000000"), ("image", ""))),
                ("unfocussed", gen_ui.obj(("version", 1), ("colour", "00000000"), ("image", ""))),
            )),
            ("ignoreMousePresses", False),
            ("disableCoarseDataWheel", False),
            ("componentsData", [
                gen_ui.obj(
                    ("version", 2),
                    ("componentData", gen_ui.obj(
                        ("version", 1), ("name", "name"), ("type", "Label"),
                        ("data", gen_ui.label_data("Name", STYLE["muted"], 24.0, "horizontallyCentred")),
                    )),
                    ("handle remapping", gen_ui.obj(("version", 1), ("map", []))),
                    ("bounds", gen_ui.obj(
                        ("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                        ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "0 1 %d 26" % w),
                    )),
                ),
                gen_ui.obj(
                    ("version", 2),
                    ("componentData", gen_ui.obj(
                        ("version", 1), ("name", "knob"), ("type", "GuiKnob"),
                        ("data", gen_ui.obj(
                            ("version", 3), ("sliderStyle", "Vertical"), ("sensitivityScale", 1),
                            ("filmStrip", spec["strip"]), ("numFrames", MACRO_FRAMES),
                            ("showsTooltip", False), ("handleName", "Data"),
                        )),
                    )),
                    ("handle remapping", gen_ui.obj(("version", 1), ("map", []))),
                    ("bounds", gen_ui.obj(
                        ("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                        ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d 27 %d %d" % (kx, sz, sz)),
                    )),
                ),
                gen_ui.obj(
                    ("version", 2),
                    ("componentData", gen_ui.obj(
                        ("version", 1), ("name", "value"), ("type", "Label"),
                        ("data", gen_ui.label_data("Value", spec["val_argb"], 26.0, "horizontallyCentred")),
                    )),
                    ("handle remapping", gen_ui.obj(("version", 1), ("map", []))),
                    ("bounds", gen_ui.obj(
                        ("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                        ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "0 160 %d 28" % w),
                    )),
                ),
            ]),
        )),
    )


def update_gui_popout_macros(out_dir):
    import json
    popout_path = os.path.join(out_dir, "GUI-Popout.json")
    if not os.path.isfile(popout_path):
        return
    with open(popout_path, "r", encoding="utf-8") as f:
        doc = json.loads(f.read(), object_pairs_hook=gen_ui.Obj)
    page_data = _obj_get(doc, "pageData")
    comp_defs = _obj_get(page_data, "componentDefinitions")
    local_defs = _obj_get(comp_defs, "localComponentDefinitions")
    macro_keys = {s["key"] for s in MACRO_SPECS}
    filtered = [d for d in local_defs if _obj_get(d, "key") not in (macro_keys | {"knobMacroBi"})]
    new_defs = [_make_desktop_macro_def(s) for s in MACRO_SPECS] + filtered
    _obj_set(comp_defs, "localComponentDefinitions", new_defs)

    name_to_key = {s["param_name"]: s["key"] for s in MACRO_SPECS}

    def walk(obj):
        if isinstance(obj, gen_ui.Obj):
            cd = _obj_get(obj, "componentData")
            if isinstance(cd, gen_ui.Obj):
                nm = _obj_get(cd, "name")
                tp = _obj_get(cd, "type")
                if nm in name_to_key and tp in ({"knobMacroBi"} | macro_keys):
                    _obj_set(cd, "type", name_to_key[nm])
            for _, v in obj:
                walk(v)
        elif isinstance(obj, list):
            for it in obj:
                walk(it)

    walk(page_data)
    with open(popout_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(gen_ui.dump_json(doc) + "\n")


def main():
    os.makedirs(SKINS_DIR, exist_ok=True)
    print("Generating Armada-era EuroVox skin assets ->", SKINS_DIR)
    gen_bg_main(SKINS_DIR)
    gen_bg_sculpt(SKINS_DIR)
    gen_bg_setup(SKINS_DIR)

    for idx, spec in enumerate(MACRO_SPECS):
        render_euro_macro_strip(os.path.join(SKINS_DIR, spec["strip"]), idx, spec)
    old_macro = os.path.join(SKINS_DIR, "knob_macro_bi.png")
    if os.path.isfile(old_macro):
        os.remove(old_macro)
    render_knob_strip(os.path.join(SKINS_DIR, "knob_cyan.png"),     96,  41, "cyan",     0.00)
    render_knob_strip(os.path.join(SKINS_DIR, "knob_magenta.png"),  96,  41, "magenta",  0.00)
    render_knob_strip(os.path.join(SKINS_DIR, "knob_trim_bi.png"),  96,  41, "trim_bi",  0.60)

    gen_gr_meter(os.path.join(SKINS_DIR, "meter_comp_gr.png"), is_duck=False)
    gen_gr_meter(os.path.join(SKINS_DIR, "meter_duck_gr.png"), is_duck=True)
    gen_gate_pattern(os.path.join(SKINS_DIR, "gate_pattern.png"))
    gen_gate_playhead(os.path.join(SKINS_DIR, "gate_playhead.png"))
    gen_stut_lamp(os.path.join(SKINS_DIR, "stut_lamp.png"))
    gen_seg2_buttons(SKINS_DIR)

    build_skin(SKINS_DIR)
    update_gui_popout_macros(SKINS_DIR)
    print("Done! Skins written to", SKINS_DIR)


if __name__ == "__main__":
    main()
