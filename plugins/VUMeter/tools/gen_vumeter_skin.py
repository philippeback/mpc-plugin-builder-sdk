#!/usr/bin/env python3
"""gen_vumeter_skin.py - Generate all custom PNG assets, TUI.json, and Q-Links.json
for the VUMeter MPC plugin into plugins/VUMeter/skins/.

Zero external dependencies (Python 3.9+ stdlib only).
All vertical FilmStrip PNGs strictly obey height <= 4096 px (32-bit MPC OpenGL ES cap).
"""

import math
import os
import struct
import sys
import zlib

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PLUGIN_DIR = os.path.dirname(SCRIPT_DIR)
SDK_ROOT = os.path.dirname(os.path.dirname(PLUGIN_DIR))
SKINS_DIR = os.path.join(PLUGIN_DIR, "skins")

sys.path.insert(0, os.path.join(SDK_ROOT, "tools"))
import gen_ui
import make_ui_kit


# ---------------------------------------------------------------------------
# Fast pure-Python RGBA canvas + PNG encoder
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, w, h, fill=(0, 0, 0, 0)):
        self.w = w
        self.h = h
        r, g, b, a = fill
        self.buf = bytearray([r, g, b, a]) * (w * h)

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
        self.buf[idx] = int(min(255, max(0, (r * sa + self.buf[idx] * da * (1.0 - sa)) * inv + 0.5)))
        self.buf[idx + 1] = int(min(255, max(0, (g * sa + self.buf[idx + 1] * da * (1.0 - sa)) * inv + 0.5)))
        self.buf[idx + 2] = int(min(255, max(0, (b * sa + self.buf[idx + 2] * da * (1.0 - sa)) * inv + 0.5)))
        self.buf[idx + 3] = int(min(255, max(0, out_a * 255.0 + 0.5)))

    def fill_rect(self, x0, y0, w, h, color):
        r, g, b, a = color
        xa = max(0, int(x0))
        ya = max(0, int(y0))
        xb = min(self.w, int(x0 + w))
        yb = min(self.h, int(y0 + h))
        if a == 255:
            row = bytes([r, g, b, 255]) * (xb - xa)
            for y in range(ya, yb):
                i = (y * self.w + xa) * 4
                self.buf[i:i + len(row)] = row
        else:
            for y in range(ya, yb):
                for x in range(xa, xb):
                    self.blend_px(x, y, r, g, b, a)

    def draw_aa_line(self, x0, y0, x1, y1, thickness, color, soft=1.0):
        r, g, b, a = color
        dx, dy = x1 - x0, y1 - y0
        seg_len2 = dx * dx + dy * dy
        if seg_len2 < 1e-6:
            return
        pad = thickness * 0.5 + soft + 1.5
        xa = max(0, int(min(x0, x1) - pad))
        xb = min(self.w - 1, int(max(x0, x1) + pad))
        ya = max(0, int(min(y0, y1) - pad))
        yb = min(self.h - 1, int(max(y0, y1) + pad))
        half_t = thickness * 0.5
        for y in range(ya, yb + 1):
            py = y + 0.5
            for x in range(xa, xb + 1):
                px = x + 0.5
                t = ((px - x0) * dx + (py - y0) * dy) / seg_len2
                if t < 0.0:
                    t = 0.0
                elif t > 1.0:
                    t = 1.0
                cx = x0 + t * dx
                cy = y0 + t * dy
                d = math.hypot(px - cx, py - cy)
                if d < half_t + soft:
                    cov = 1.0 if d <= half_t else max(0.0, 1.0 - (d - half_t) / soft)
                    self.blend_px(x, y, r, g, b, int(a * cov))

    def draw_tapered_line(self, x0, y0, x1, y1, w0, w1, color, soft=1.1):
        r, g, b, a = color
        dx, dy = x1 - x0, y1 - y0
        seg_len2 = dx * dx + dy * dy
        if seg_len2 < 1e-6:
            return
        pad = max(w0, w1) * 0.5 + soft + 2.0
        xa = max(0, int(min(x0, x1) - pad))
        xb = min(self.w - 1, int(max(x0, x1) + pad))
        ya = max(0, int(min(y0, y1) - pad))
        yb = min(self.h - 1, int(max(y0, y1) + pad))
        for y in range(ya, yb + 1):
            py = y + 0.5
            for x in range(xa, xb + 1):
                px = x + 0.5
                t = ((px - x0) * dx + (py - y0) * dy) / seg_len2
                if t < 0.0 or t > 1.0:
                    continue
                cx = x0 + t * dx
                cy = y0 + t * dy
                half_t = 0.5 * (w0 + (w1 - w0) * t)
                d = math.hypot(px - cx, py - cy)
                if d < half_t + soft:
                    cov = 1.0 if d <= half_t else max(0.0, 1.0 - (d - half_t) / soft)
                    self.blend_px(x, y, r, g, b, int(a * cov))

    def draw_circle(self, cx, cy, radius, color, soft=1.2):
        r, g, b, a = color
        xa = max(0, int(cx - radius - soft - 1))
        xb = min(self.w - 1, int(cx + radius + soft + 1))
        ya = max(0, int(cy - radius - soft - 1))
        yb = min(self.h - 1, int(cy + radius + soft + 1))
        for y in range(ya, yb + 1):
            dy = (y + 0.5) - cy
            for x in range(xa, xb + 1):
                d = math.hypot((x + 0.5) - cx, dy)
                if d < radius + soft:
                    cov = 1.0 if d <= radius else max(0.0, 1.0 - (d - radius) / soft)
                    self.blend_px(x, y, r, g, b, int(a * cov))

    def draw_arc(self, cx, cy, radius, deg0, deg1, thickness, color):
        steps = max(24, int(abs(deg1 - deg0) * 1.5))
        prev = None
        for i in range(steps + 1):
            ang = math.radians(deg0 + (deg1 - deg0) * (i / steps))
            px = cx + math.sin(ang) * radius
            py = cy - math.cos(ang) * radius
            if prev is not None:
                self.draw_aa_line(prev[0], prev[1], px, py, thickness, color, soft=0.9)
            prev = (px, py)

    def blit_from(self, src, dst_x, dst_y):
        for y in range(src.h):
            dy = dst_y + y
            if dy < 0 or dy >= self.h:
                continue
            si = y * src.w * 4
            di = (dy * self.w + dst_x) * 4
            self.buf[di:di + src.w * 4] = src.buf[si:si + src.w * 4]

    def save_png(self, path):
        raw = bytearray()
        stride = self.w * 4
        for y in range(self.h):
            raw.append(0)
            i = y * stride
            raw.extend(self.buf[i:i + stride])
        comp = zlib.compress(bytes(raw), 6)

        def chunk(tag, data):
            return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

        ihdr = struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0)
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", comp) + chunk(b"IEND", b"")
        with open(path, "wb") as f:
            f.write(png)


# Minimal crisp 5x7 pixel font for faceplate scale markings
FONT_5X7 = {
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00110", "01000", "10000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    "+": ["00000", "00100", "00100", "11111", "00100", "00100", "00000"],
    "V": ["10001", "10001", "10001", "10001", "01010", "01010", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    " ": ["00000"] * 7,
}


def draw_text(canvas, cx, cy, text, color, scale=2):
    cw = 6 * scale
    total_w = len(text) * cw - scale
    x0 = int(cx - total_w / 2)
    y0 = int(cy - (7 * scale) / 2)
    for ci, ch in enumerate(text):
        glyph = FONT_5X7.get(ch)
        if not glyph:
            continue
        gx = x0 + ci * cw
        for ry, row in enumerate(glyph):
            for rx, bit in enumerate(row):
                if bit == "1":
                    canvas.fill_rect(gx + rx * scale, y0 + ry * scale, scale, scale, color)


# ---------------------------------------------------------------------------
# VU Meter Geometry Constants (shared by faceplates & needle strip)
# ---------------------------------------------------------------------------
# Faceplate: 576 x 268 placed at (40, 18) and (664, 18)
# Needle strip: 560 x 170 (24 frames -> 560 x 4080 <= 4096 px!) placed at (48, 86) and (672, 86)
# Pivot in faceplate coords: (288, 286) -> in needle strip coords: (280, 218)
FP_W, FP_H = 576, 268
PIVOT_X, PIVOT_Y = 288.0, 294.0
ARC_R = 212.0
DEG_MIN, DEG_MAX = -45.0, 45.0

VU_MIN_SQRT = math.sqrt(0.1000000)
VU_MAX_SQRT = math.sqrt(1.4125375)


def vu_db_to_deg(db):
    s = math.sqrt(10.0 ** (db / 20.0))
    u = max(0.0, min(1.0, (s - VU_MIN_SQRT) / (VU_MAX_SQRT - VU_MIN_SQRT)))
    return DEG_MIN + u * (DEG_MAX - DEG_MIN)


# ---------------------------------------------------------------------------
# Asset Generators
# ---------------------------------------------------------------------------
def gen_background(out_dir):
    c = Canvas(1280, 628, (22, 22, 24, 255))
    # Subtle brushed horizontal gradient for studio chassis
    for y in range(628):
        shade = 20 + int(6 * math.sin(y * 0.015))
        if y > 368:
            shade -= 3
        c.fill_rect(0, y, 1280, 1, (shade, shade, shade + 2, 255))
    # Subtle meter bay recessed frame
    c.fill_rect(28, 10, 1224, 346, (14, 14, 16, 255))
    c.fill_rect(28, 10, 1224, 2, (48, 48, 52, 255))
    c.fill_rect(28, 354, 1224, 2, (42, 42, 46, 255))
    # Divider accent line above control deck
    c.fill_rect(23, 366, 1234, 2, (110, 74, 22, 255))
    c.save_png(os.path.join(out_dir, "bg_meter.png"))


def gen_faceplates(out_dir):
    themes = {
        "cream": {
            "bg": (236, 224, 194, 255),
            "edge": (196, 178, 140, 255),
            "bezel": (30, 29, 28, 255),
            "ink": (36, 32, 28, 255),
            "red": (205, 34, 34, 255),
            "badge": (92, 82, 66, 255),
        },
        "dark": {
            "bg": (28, 30, 34, 255),
            "edge": (18, 19, 22, 255),
            "bezel": (12, 12, 14, 255),
            "ink": (228, 232, 238, 255),
            "red": (235, 52, 62, 255),
            "badge": (140, 146, 158, 255),
        },
        "amber": {
            "bg": (56, 36, 14, 255),
            "edge": (32, 20, 8, 255),
            "bezel": (18, 14, 10, 255),
            "ink": (255, 204, 112, 255),
            "red": (255, 72, 44, 255),
            "badge": (224, 156, 62, 255),
        },
        "neon": {
            "bg": (14, 22, 32, 255),
            "edge": (8, 12, 20, 255),
            "bezel": (8, 10, 16, 255),
            "ink": (64, 228, 255, 255),
            "red": (255, 48, 128, 255),
            "badge": (120, 200, 224, 255),
        },
    }

    major_ticks = [-20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3]
    labeled_ticks = [-20, -10, -7, -5, -3, 0, 3]

    for name, pal in themes.items():
        c = Canvas(FP_W, FP_H, pal["bezel"])
        # Inner illuminated meter face with soft radial lamp vignette
        bx, by, bw, bh = 10, 10, FP_W - 20, FP_H - 20
        bg_r, bg_g, bg_b, _ = pal["bg"]
        ed_r, ed_g, ed_b, _ = pal["edge"]
        for y in range(by, by + bh):
            ny = (y - (by + bh * 0.35)) / (bh * 0.75)
            for x in range(bx, bx + bw):
                nx = (x - (bx + bw * 0.5)) / (bw * 0.55)
                v = min(1.0, math.hypot(nx, ny) * 0.82)
                r = int(bg_r + (ed_r - bg_r) * v)
                g = int(bg_g + (ed_g - bg_g) * v)
                b = int(bg_b + (ed_b - bg_b) * v)
                idx = (y * FP_W + x) * 4
                c.buf[idx] = r
                c.buf[idx + 1] = g
                c.buf[idx + 2] = b
                c.buf[idx + 3] = 255

        # Inner bezel highlight/shadow
        c.fill_rect(bx, by, bw, 2, (0, 0, 0, 100))
        c.fill_rect(bx, by + bh - 2, bw, 2, (255, 255, 255, 30))

        # Scale arcs: black/ink from -20 to 0 VU, thick red from 0 to +3 VU
        deg_zero = vu_db_to_deg(0.0)
        c.draw_arc(PIVOT_X, PIVOT_Y, ARC_R, DEG_MIN, deg_zero, 2.4, pal["ink"])
        c.draw_arc(PIVOT_X, PIVOT_Y, ARC_R, deg_zero, DEG_MAX, 5.2, pal["red"])
        c.draw_arc(PIVOT_X, PIVOT_Y, ARC_R - 8.0, deg_zero, DEG_MAX, 1.8, pal["red"])

        # Major ticks & numerals
        for db in major_ticks:
            ang = math.radians(vu_db_to_deg(db))
            col = pal["red"] if db > 0 else pal["ink"]
            r0 = ARC_R - 4.0
            r1 = ARC_R + (18.0 if db in labeled_ticks else 11.0)
            thick = 2.6 if db in (0, 3, -20) else 1.8
            c.draw_aa_line(
                PIVOT_X + math.sin(ang) * r0, PIVOT_Y - math.cos(ang) * r0,
                PIVOT_X + math.sin(ang) * r1, PIVOT_Y - math.cos(ang) * r1,
                thick, col, soft=0.8
            )
            if db in labeled_ticks:
                rt = ARC_R + 34.0
                lbl = f"+{db}" if db > 0 else str(db)
                draw_text(c, PIVOT_X + math.sin(ang) * rt, PIVOT_Y - math.cos(ang) * rt, lbl, col, scale=2)

        # Center "VU" emblem
        draw_text(c, PIVOT_X, 178, "VU", pal["badge"], scale=3)
        c.save_png(os.path.join(out_dir, f"faceplate_{name}.png"))


def gen_needle_strip(out_dir):
    # 24 frames of 560 x 170 -> total 560 x 4080 (strictly <= 4096 px!)
    fw, fh, nframes = 560, 170, 24
    strip = Canvas(fw, fh * nframes, (0, 0, 0, 0))
    # Needle overlay placed at (48, 86) over faceplate at (40, 18) -> offset (8, 68)
    px = PIVOT_X - 8.0
    py = PIVOT_Y - 68.0
    tip_r = ARC_R + 14.0
    base_r = 46.0

    for i in range(nframes):
        frame = Canvas(fw, fh, (0, 0, 0, 0))
        u = i / (nframes - 1)
        ang = math.radians(DEG_MIN + u * (DEG_MAX - DEG_MIN))
        sx = math.sin(ang)
        cy = math.cos(ang)

        x0 = px + sx * base_r
        y0 = py - cy * base_r
        x1 = px + sx * tip_r
        y1 = py - cy * tip_r

        # Soft directional drop shadow (+5px X, +6px Y)
        frame.draw_tapered_line(x0 + 5.0, y0 + 6.0, x1 + 5.0, y1 + 6.0, 6.0, 2.2, (0, 0, 0, 95), soft=3.5)
        # Main tapered needle (high-contrast dark charcoal body + orange-red tip)
        frame.draw_tapered_line(x0, y0, x1, y1, 4.4, 1.6, (26, 24, 24, 245), soft=1.0)
        # Bright orange/amber upper indicator tip so needle reads clearly on both Cream and Dark themes
        xm = px + sx * (tip_r - 44.0)
        ym = py - cy * (tip_r - 44.0)
        frame.draw_tapered_line(xm, ym, x1, y1, 2.8, 1.4, (245, 92, 32, 255), soft=0.9)
        # Pivot dome centered on the true needle pivot (px, py) so the needle and its
        # shadow always emerge cleanly from the hub across the full -45..+45 deg sweep.
        frame.draw_circle(px, py, 90.0, (24, 24, 26, 255), soft=1.5)
        frame.draw_circle(px, py, 84.0, (54, 54, 58, 255), soft=1.5)

        strip.blit_from(frame, 0, i * fh)

    strip.save_png(os.path.join(out_dir, "needle_strip.png"))


def gen_peak_led(out_dir):
    # 2 frames of 32 x 32 -> 32 x 64
    w, h = 32, 32
    strip = Canvas(w, h * 2, (0, 0, 0, 0))
    for state in range(2):
        f = Canvas(w, h, (0, 0, 0, 0))
        f.draw_circle(16, 16, 12, (16, 14, 14, 255), soft=1.0)
        if state == 0:
            f.draw_circle(16, 16, 9, (68, 22, 24, 255), soft=1.0)
            f.draw_circle(13, 13, 2.5, (110, 58, 60, 160), soft=1.0)
        else:
            f.draw_circle(16, 16, 14, (255, 36, 48, 90), soft=4.0)
            f.draw_circle(16, 16, 9.5, (255, 42, 54, 255), soft=1.0)
            f.draw_circle(13, 13, 3.0, (255, 210, 210, 230), soft=1.0)
        strip.blit_from(f, 0, state * h)
    strip.save_png(os.path.join(out_dir, "peak_led.png"))


def gen_corr_bar(out_dir):
    # 25 frames of 576 x 36 -> 576 x 900 (frame 12 = center 0.0)
    w, h, nframes = 576, 36, 25
    strip = Canvas(w, h * nframes, (0, 0, 0, 0))
    pad_x = 16
    bar_w = w - 2 * pad_x
    center_x = w // 2

    # Tick positions along [-1, +1] -> [0..1]
    major_fracs = [0.0, 0.25, 0.5, 0.75, 1.0]        # -1, -0.5, 0, +0.5, +1
    minor_fracs = [0.125, 0.375, 0.625, 0.875]        # -0.75, -0.25, +0.25, +0.75

    for i in range(nframes):
        f = Canvas(w, h, (16, 16, 18, 255))
        f.fill_rect(0, 0, w, 1, (58, 58, 64, 255))
        f.fill_rect(0, h - 1, w, 1, (40, 40, 44, 255))
        # Track groove
        f.fill_rect(pad_x, 12, bar_w, 12, (28, 28, 32, 255))
        # Subtle zone tint guides (red left, green right)
        f.fill_rect(pad_x, 25, bar_w // 2, 2, (120, 34, 38, 255))
        f.fill_rect(center_x, 25, bar_w // 2, 2, (34, 118, 72, 255))

        # Minor quarter ticks (top & bottom)
        for frac in minor_fracs:
            tx = int(pad_x + frac * bar_w)
            f.fill_rect(tx, 5, 1, 5, (92, 92, 100, 255))
            f.fill_rect(tx, 27, 1, 5, (92, 92, 100, 255))

        # Major ticks at -1, -0.5, 0, +0.5, +1
        for frac in major_fracs:
            tx = int(pad_x + frac * bar_w)
            is_zero = abs(frac - 0.5) < 1e-4
            col = (210, 210, 218, 255) if is_zero else (140, 140, 150, 255)
            tw = 2 if is_zero else 1
            f.fill_rect(tx - (tw // 2), 3, tw, 8, col)
            f.fill_rect(tx - (tw // 2), 25, tw, 8, col)

        # Active fill from center to position
        u = i / (nframes - 1)  # 0..1
        pos_x = int(pad_x + u * bar_w)
        if pos_x < center_x:
            col = (232, 54, 62, 255)  # out of phase red
            f.fill_rect(pos_x, 12, center_x - pos_x, 12, col)
        elif pos_x > center_x:
            col = (46, 214, 122, 255)  # correlated emerald
            f.fill_rect(center_x, 12, pos_x - center_x, 12, col)

        # Center 0 divider line on top of bar
        f.fill_rect(center_x - 1, 10, 2, 16, (200, 200, 208, 220))
        # Bright cursor pip
        f.fill_rect(max(pad_x, pos_x - 4), 8, 8, 20, (255, 255, 255, 245))
        strip.blit_from(f, 0, i * h)
    strip.save_png(os.path.join(out_dir, "corr_bar.png"))


def gen_crest_bar(out_dir):
    # 25 frames of 576 x 36 -> 576 x 900 (0..24 dB segmented density meter)
    w, h, nframes = 576, 36, 25
    strip = Canvas(w, h * nframes, (0, 0, 0, 0))
    segs = 24
    pad_x = 14
    seg_step = (w - 2 * pad_x) / segs
    seg_w = int(seg_step - 4)

    for i in range(nframes):
        f = Canvas(w, h, (16, 16, 18, 255))
        f.fill_rect(0, 0, w, 1, (54, 54, 58, 255))
        f.fill_rect(0, h - 1, w, 1, (40, 40, 44, 255))
        for s in range(segs):
            sx = int(pad_x + s * seg_step + 2)
            lit = s < i
            if s < 10:
                col = (255, 162, 26, 255) if lit else (48, 36, 22, 255)
            elif s < 18:
                col = (56, 208, 152, 255) if lit else (22, 44, 36, 255)
            else:
                col = (64, 188, 255, 255) if lit else (22, 38, 48, 255)
            f.fill_rect(sx, 10, seg_w, 16, col)
        strip.blit_from(f, 0, i * h)
    strip.save_png(os.path.join(out_dir, "crest_bar.png"))


# ---------------------------------------------------------------------------
# TUI.json & Q-Links.json Builder (using gen_ui.Obj for duplicate "version" keys)
# ---------------------------------------------------------------------------
def image_data_regular(filename):
    return gen_ui.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", filename))


def image_data_filmstrip(filename, num_frames):
    return gen_ui.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"),
                      ("image", filename), ("numFrames", num_frames), ("handleName", "Data"))


def static_label_data(text, colour="ff9a9aa2", height=20.0, justification="left"):
    return gen_ui.obj(
        ("version", 1),
        ("textStyle", gen_ui.obj(
            ("version", 1),
            ("font", gen_ui.obj(("version", 1), ("name", "Titillium Web"), ("style", "Bold"), ("height", float(height)))),
            ("colour", colour), ("justification", justification), ("case", "Original")
        )),
        ("type", "Text"), ("handleName", "Invalid"), ("text", text)
    )


def value_label_data(colour="ffffd48a", height=24.0, justification="right"):
    return gen_ui.obj(
        ("version", 1),
        ("textStyle", gen_ui.obj(
            ("version", 1),
            ("font", gen_ui.obj(("version", 1), ("name", "Titillium Web"), ("style", "Bold"), ("height", float(height)))),
            ("colour", colour), ("justification", justification), ("case", "Original")
        )),
        ("type", "Value"), ("handleName", "Data")
    )


def build_skin(out_dir):
    style = {
        "background": "ff161618",
        "accent": "ffffa21a",
        "text": "ffffffff",
        "muted": "ff9e9ea6",
    }

    # Reusable kit component definitions
    defs = [
        ("sliderWithFocus", gen_ui.slider_component(style, "knob overlay")),
        ("knobUni", gen_ui.knob_component(style, "knob overlay", ("knob_uni.png", 127, 90), 127, bipolar=False)),
        ("knobBi", gen_ui.knob_component(style, "knob overlay bipolar", ("knob_bi.png", 127, 90), 127, bipolar=True)),
        ("knobUniMenu", gen_ui.knob_component(style, "menu overlay", ("knob_uni.png", 127, 90), 127, bipolar=False)),
        ("toggle", gen_ui.toggle_component(style, "knob overlay")),
        ("knob overlay", gen_ui.overlay_component("KnobOverlay", gen_ui.knob_overlay_data(False), style["background"])),
        ("knob overlay bipolar", gen_ui.overlay_component("KnobOverlay", gen_ui.knob_overlay_data(True), style["background"])),
        ("menu overlay", gen_ui.overlay_component("MenuOverlay", gen_ui.menu_overlay_data(), style["background"])),
    ]

    # --- TAB 1: METER ---
    tab1_children = []

    # 1. Dual VU Faceplates (4 themes via IndexedEnabling on Parameter 20)
    theme_names = ["cream", "dark", "amber", "neon"]
    for idx, tname in enumerate(theme_names):
        inv = ["IndexedEnabling/%d/4/Parameter 20" % idx]
        tab1_children.append(gen_ui.entry(
            f"fp_l_{tname}", "Image", image_data_regular(f"faceplate_{tname}.png"),
            "40 18 576 268", "No", "Show", "Always", invalidating=inv
        ))
        tab1_children.append(gen_ui.entry(
            f"fp_r_{tname}", "Image", image_data_regular(f"faceplate_{tname}.png"),
            "664 18 576 268", "No", "Show", "Always", invalidating=inv
        ))

    # 2. Dual VU Needles (24-frame FilmStrips, 560 x 170 native, <= 4096 px tall)
    tab1_children.append(gen_ui.entry(
        "needle_l", "Image", image_data_filmstrip("needle_strip.png", 24),
        "48 86 560 170", "No", "Show", "Always", remap=[("Data", "Parameter 12")]
    ))
    tab1_children.append(gen_ui.entry(
        "needle_r", "Image", image_data_filmstrip("needle_strip.png", 24),
        "672 86 560 170", "No", "Show", "Always", remap=[("Data", "Parameter 13")]
    ))

    # 3. Dual Peak/Clip LEDs (top-right inside each meter housing)
    tab1_children.append(gen_ui.entry(
        "peak_l", "Image", image_data_filmstrip("peak_led.png", 2),
        "568 34 32 32", "No", "Show", "Always", remap=[("Data", "Parameter 14")]
    ))
    tab1_children.append(gen_ui.entry(
        "peak_r", "Image", image_data_filmstrip("peak_led.png", 2),
        "1192 34 32 32", "No", "Show", "Always", remap=[("Data", "Parameter 15")]
    ))

    # 4. Channel tags & live dB numeric readouts inside meter corners
    tab1_children.append(gen_ui.entry("lbl_ch_l", "Label", static_label_data("L / MID", "ff888890", 18.0, "left"), "58 250 100 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_ch_r", "Label", static_label_data("R / SIDE", "ff888890", 18.0, "left"), "682 250 100 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("read_l", "Label", value_label_data("ffffb84d", 22.0, "right"), "470 248 130 28", "No", "Show", "Always", remap=[("Data", "Parameter 18")]))
    tab1_children.append(gen_ui.entry("read_r", "Label", value_label_data("ffffb84d", 22.0, "right"), "1094 248 130 28", "No", "Show", "Always", remap=[("Data", "Parameter 19")]))

    # 5. Telemetry Bars: Phase Correlation (left) + Dynamic Crest Factor (right)
    tab1_children.append(gen_ui.entry("lbl_corr_m1",  "Label", static_label_data("-1",          "ffe84a54", 18.0, "left"),                "44 288 36 26",  "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_corr_m05", "Label", static_label_data("-0.5",        "ffb87074", 16.0, "horizontallyCentred"), "164 288 56 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_corr_c",   "Label", static_label_data("CORRELATION", "ffd8d8e0", 18.0, "horizontallyCentred"), "240 288 176 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_corr_p05", "Label", static_label_data("+0.5",        "ff70b890", 16.0, "horizontallyCentred"), "436 288 56 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_corr_p1",  "Label", static_label_data("+1",          "ff3ad47e", 18.0, "right"),               "576 288 36 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("read_corr",    "Label", value_label_data("ffffffff", 18.0, "right"),                               "502 288 70 26", "No", "Show", "Always", remap=[("Data", "Parameter 16")]))
    tab1_children.append(gen_ui.entry(
        "corr_bar", "Image", image_data_filmstrip("corr_bar.png", 25),
        "40 316 576 36", "No", "Show", "Always", remap=[("Data", "Parameter 16")]
    ))

    tab1_children.append(gen_ui.entry("lbl_crest_l", "Label", static_label_data("0 dB",         "ff9a9aa4", 18.0, "left"),                "668 288 54 26",  "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("lbl_crest_c", "Label", static_label_data("CREST FACTOR", "ffd8d8e0", 18.0, "horizontallyCentred"), "840 288 200 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry("read_crest",  "Label", value_label_data("ffffb84d", 18.0, "right"),                                "1058 288 106 26","No", "Show", "Always", remap=[("Data", "Parameter 17")]))
    tab1_children.append(gen_ui.entry("lbl_crest_r", "Label", static_label_data("24 dB",        "ff40bcff", 18.0, "right"),               "1176 288 60 26", "No", "Show", "Always"))
    tab1_children.append(gen_ui.entry(
        "crest_bar", "Image", image_data_filmstrip("crest_bar.png", 25),
        "664 316 576 36", "No", "Show", "Always", remap=[("Data", "Parameter 17")]
    ))

    # 6. Interactive Control Deck (2 Rows of 4 Controls = 2 Row-Major Q-Link Groups)
    slot_x = [23, 343, 663, 983]
    deck_y = [384, 505]
    tab1_controls = [
        # Row 0 (Q-Link Group 1): Calibration & Metering Mode
        (0, 0, "Trim",       "knobBi",      0),
        (0, 1, "Ref Level",  "knobUni",     1),
        (0, 2, "Meter Mode", "knobUniMenu", 2),
        (0, 3, "Chan Mode",  "knobUniMenu", 3),
        # Row 1 (Q-Link Group 2): Monitoring & Theme
        (1, 0, "Filter",     "knobUniMenu", 4),
        (1, 1, "Audition",   "toggle",      5),
        (1, 2, "Mono",       "toggle",      9),
        (1, 3, "Theme",      "knobUniMenu", 20),
    ]
    for r, c, name, comp_def, pidx in tab1_controls:
        tab1_children.append(gen_ui.entry(
            name, comp_def, gen_ui.obj(("version", 1), ("handleName", "Data")),
            f"{slot_x[c]} {deck_y[r]} 278 107", "Yes", "Hide", "Always",
            remap=[("Data", f"Parameter {pidx}")]
        ))

    tab1_qlink_bounds = [
        "13 376 1254 123",
        "13 497 1254 123",
    ]
    tab1 = gen_ui.obj(
        ("version", 1),
        ("tabName", "METER"),
        ("fnKeyIndex", 0),
        ("fnKeySubIndex", 0),
        ("componentDefinition", gen_ui.component_definition([], tab1_children, style["background"], bg_image="bg_meter.png")),
        ("qlinkBoundsData", tab1_qlink_bounds),
    )

    # --- TAB 2: SETUP ---
    tab2_children = [
        gen_ui.entry("setup_hdr", "Label", static_label_data("CALIBRATION & MONITOR UTILITIES", "ffffa21a", 24.0, "left"), "23 14 600 32", "No", "Show", "Always"),
    ]
    setup_y = [66, 204]
    tab2_controls = [
        # Row 0 (Q-Link Group 1): Peak LED & Monitor Dim
        (0, 0, "Peak LED",  "knobUni",     6),
        (0, 1, "Peak Hold", "knobUniMenu", 7),
        (0, 2, "Clip Rst",  "toggle",      8),
        (0, 3, "Dim -20",   "toggle",      10),
        # Row 1 (Q-Link Group 2): Correlation Toggle
        (1, 0, "Corr Mtr",  "toggle",      11),
    ]
    for r, c, name, comp_def, pidx in tab2_controls:
        tab2_children.append(gen_ui.entry(
            name, comp_def, gen_ui.obj(("version", 1), ("handleName", "Data")),
            f"{slot_x[c]} {setup_y[r]} 278 107", "Yes", "Hide", "Always",
            remap=[("Data", f"Parameter {pidx}")]
        ))

    tab2_children.append(gen_ui.entry(
        "setup_note1", "Label",
        static_label_data("0 VU = Ref Level (AES17 / 1 kHz sine peak). Default -18 dBFS; -14 dBFS for modern pop/hip-hop.", "ff9a9aa4", 20.0, "left"),
        "23 360 1200 30", "No", "Show", "Always"
    ))
    tab2_children.append(gen_ui.entry(
        "setup_note2", "Label",
        static_label_data("IEC 60268-17 300ms analog VU ballistics (1.25% overshoot). Zero-FLOP bypass when Trim=0 dB & Audition=Off.", "ff9a9aa4", 20.0, "left"),
        "23 398 1200 30", "No", "Show", "Always"
    ))

    tab2_qlink_bounds = [
        "13 56 1254 127",
        "13 194 298 127",
    ]
    tab2 = gen_ui.obj(
        ("version", 1),
        ("tabName", "SETUP"),
        ("fnKeyIndex", 1),
        ("fnKeySubIndex", 0),
        ("componentDefinition", gen_ui.component_definition([], tab2_children, style["background"])),
        ("qlinkBoundsData", tab2_qlink_bounds),
    )

    # replacementStrings for every discrete parameter (keeps menus & Q-Link text synced)
    replacements = [
        gen_ui.obj(("key", "Parameter 2"),  ("value", ["VU", "VU Fast", "PPM DIN", "PPM BBC", "Peak"])),
        gen_ui.obj(("key", "Parameter 3"),  ("value", ["Stereo", "M/S", "Sum", "Diff"])),
        gen_ui.obj(("key", "Parameter 4"),  ("value", ["Off", "Sub <120", "Mid", "Air >3k"])),
        gen_ui.obj(("key", "Parameter 5"),  ("value", ["Off", "On"])),
        gen_ui.obj(("key", "Parameter 7"),  ("value", ["Off", "1.5s", "3.0s", "Inf"])),
        gen_ui.obj(("key", "Parameter 8"),  ("value", ["Off", "Reset"])),
        gen_ui.obj(("key", "Parameter 9"),  ("value", ["Off", "On"])),
        gen_ui.obj(("key", "Parameter 10"), ("value", ["Off", "On"])),
        gen_ui.obj(("key", "Parameter 11"), ("value", ["Off", "On"])),
        gen_ui.obj(("key", "Parameter 20"), ("value", ["Cream", "Dark", "Amber", "Neon"])),
    ]

    page_data = gen_ui.obj(
        ("version", 1),
        ("componentDefinitions", gen_ui.obj(
            ("version", 2),
            ("importFiles", []),
            ("localComponentDefinitions", [gen_ui.obj(("key", k), ("value", v)) for k, v in defs])
        )),
        ("replacementStrings", replacements),
        ("info", gen_ui.obj(("version", 1), ("type", "CompleteDescription"))),
        ("tabs", [tab1, tab2]),
    )
    tui = gen_ui.obj(("pageData", page_data))

    # --- Q-Links.json ---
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
                gen_ui.obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", make_qmap(tab1_controls))),
                gen_ui.obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", make_qmap(tab2_controls))),
            ])
        )),
        ("Program Mode Q-Links", gen_ui.Obj([
            ("Q-Link 1", 0), ("Q-Link 2", 1), ("Q-Link 3", 2), ("Q-Link 4", 3),
            ("Q-Link 5", 4), ("Q-Link 6", 5), ("Q-Link 7", 9), ("Q-Link 8", 20),
            ("Q-Link 9", 6), ("Q-Link 10", 7), ("Q-Link 11", 8), ("Q-Link 12", 10),
            ("Q-Link 13", 11), ("Q-Link 14", -1), ("Q-Link 15", -1), ("Q-Link 16", -1),
        ])),
    )

    with open(os.path.join(out_dir, "TUI.json"), "w", encoding="utf-8") as f:
        f.write(gen_ui.dump_json(tui) + "\n")
    with open(os.path.join(out_dir, "Q-Links.json"), "w", encoding="utf-8") as f:
        f.write(gen_ui.dump_json(qlinks) + "\n")


def main():
    os.makedirs(SKINS_DIR, exist_ok=True)
    print("Rendering UI kit (amber theme) ->", SKINS_DIR)
    make_ui_kit.render_kit(SKINS_DIR, theme_name="amber", only=["knob_uni", "knob_bi", "toggle_on", "toggle_off"], quiet=True)

    print("Generating custom VU meter PNG assets...")
    gen_background(SKINS_DIR)
    gen_faceplates(SKINS_DIR)
    gen_needle_strip(SKINS_DIR)
    gen_peak_led(SKINS_DIR)
    gen_corr_bar(SKINS_DIR)
    gen_crest_bar(SKINS_DIR)

    print("Generating TUI.json and Q-Links.json...")
    build_skin(SKINS_DIR)
    print("Done! Skins written to", SKINS_DIR)


if __name__ == "__main__":
    main()
