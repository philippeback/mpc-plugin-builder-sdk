#!/usr/bin/env python3
"""render_doc_previews.py — Render pixel-accurate 1280x628 tab preview PNGs for
EuroVox's COURSE.marp.md training deck from plugins/EuroVox/skins/.

Pure Python 3.9+ stdlib only (zero Pillow dependency).
Outputs:
  - plugins/EuroVox/doc/main_preview.png
  - plugins/EuroVox/doc/sculpt_preview.png
  - plugins/EuroVox/doc/setup_preview.png
"""

import os
import struct
import sys
import zlib

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PLUGIN_DIR = os.path.dirname(SCRIPT_DIR)
SKINS_DIR  = os.path.join(PLUGIN_DIR, "skins")
DOC_DIR    = os.path.join(PLUGIN_DIR, "doc")

sys.path.insert(0, SCRIPT_DIR)
import gen_eurovox_skin as skin  # noqa: E402


# Extend 5x7 font for formatted value strings (%, J, Q, Z)
FONT = dict(skin.FONT_5X7)
FONT.update({
    "%": ["11001", "11010", "00010", "00100", "01000", "01011", "10011"],
    "J": ["00111", "00010", "00010", "00010", "10010", "10010", "01100"],
    "Q": ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
})


def draw_txt(canvas, cx, cy, text, color, scale=2, align="center"):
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
        glyph = FONT.get(ch)
        if not glyph:
            continue
        gx = x0 + ci * cw
        for ry, row in enumerate(glyph):
            for rx, bit in enumerate(row):
                if bit == "1":
                    canvas.fill_rect(gx + rx * scale, y0 + ry * scale, scale, scale, color)


def read_png_canvas(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"Not a PNG: {path}"
    pos = 8
    w = h = 0
    idat = bytearray()
    while pos < len(data):
        length, tag = struct.unpack(">I4s", data[pos:pos + 8])
        payload = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if tag == b"IHDR":
            w, h, bit_depth, color_type, _, _, _ = struct.unpack(">IIBBBBB", payload)
            assert bit_depth == 8 and color_type == 6, f"Expected RGBA8 in {path}"
        elif tag == b"IDAT":
            idat.extend(payload)
        elif tag == b"IEND":
            break

    raw = zlib.decompress(bytes(idat))
    c = skin.Canvas(w, h)
    stride = w * 4
    rpos = 0
    for y in range(h):
        filt = raw[rpos]
        rpos += 1
        row = bytearray(raw[rpos:rpos + stride])
        rpos += stride
        if filt == 1:
            for i in range(4, stride):
                row[i] = (row[i] + row[i - 4]) & 0xFF
        elif filt != 0:
            raise ValueError(f"Unsupported PNG filter {filt} in {path}")
        c.buf[y * stride:(y + 1) * stride] = row
    return c


def blit_frame(dst, strip, frame_idx, num_frames, dst_x, dst_y):
    fh = strip.h // num_frames
    y0 = frame_idx * fh
    for y in range(fh):
        dy = dst_y + y
        if dy < 0 or dy >= dst.h:
            continue
        src_row = (y0 + y) * strip.w * 4
        for x in range(strip.w):
            dx = dst_x + x
            if dx < 0 or dx >= dst.w:
                continue
            si = src_row + x * 4
            a = strip.buf[si + 3]
            if a > 0:
                dst.blend_px(dx, dy, strip.buf[si], strip.buf[si + 1], strip.buf[si + 2], a)


def draw_qlink_focus(c, x, y, w, h, focus_slot_x=None, focus_slot_y=None, focus_slot_w=278, focus_slot_h=116):
    if focus_slot_x is not None:
        c.draw_rrect(focus_slot_x, focus_slot_y, focus_slot_w, focus_slot_h, 6.0, (255, 255, 255, 16))
        c.draw_rrect_outline(focus_slot_x, focus_slot_y, focus_slot_w, focus_slot_h, 6.0, 1.5, skin.PAL["cyan"])
    c.draw_rrect_outline(x, y, w, h, 8.0, 2.0, (0, 200, 255, 195))


def draw_slot_knob(c, strip, nframes, norm, x, y, label, val_text):
    idx = max(0, min(nframes - 1, int(round(norm * (nframes - 1)))))
    blit_frame(c, strip, idx, nframes, x + 10, y + 10)
    draw_txt(c, x + 118, y + 30, label, skin.PAL["silver"], scale=2, align="left")
    draw_txt(c, x + 118, y + 74, val_text, skin.PAL["ice"], scale=3, align="left")


def draw_macro_knob(c, strip, nframes, norm, x, y, label, val_text, val_color=None):
    idx = max(0, min(nframes - 1, int(round(norm * (nframes - 1)))))
    sz = strip.w
    kx = x + (278 - sz) // 2
    draw_txt(c, x + 139, y + 14, label, skin.PAL["silver"], scale=2, align="center")
    blit_frame(c, strip, idx, nframes, kx, y + 27)
    draw_txt(c, x + 139, y + 174, val_text, val_color or skin.PAL["ice"], scale=2, align="center")


def main():
    os.makedirs(DOC_DIR, exist_ok=True)
    imgs = {
        name: read_png_canvas(os.path.join(SKINS_DIR, name))
        for name in (
            "bg_main.png", "bg_sculpt.png", "bg_setup.png",
            "euro_macro_0.png", "euro_macro_1.png", "euro_macro_2.png", "euro_macro_3.png",
            "knob_cyan.png", "knob_magenta.png", "knob_trim_bi.png",
            "meter_comp_gr.png", "meter_duck_gr.png", "gate_pattern.png", "gate_playhead.png", "stut_lamp.png",
            "seg2_on.png", "seg2_off.png",
        )
    }

    slot_x = [23, 343, 663, 983]

    # 1. MAIN Tab Preview (Preset 03: 01 Uplifting Diva + live macros & meters)
    m = imgs["bg_main.png"].copy()
    blit_frame(m, imgs["gate_pattern.png"], 4, 12, 46, 106)   # GatePat P05
    blit_frame(m, imgs["gate_playhead.png"], 5, 17, 46, 106)
    draw_txt(m, 838, 82, "S05", skin.PAL["cyan"], scale=2, align="right")
    blit_frame(m, imgs["stut_lamp.png"], 0, 2, 854, 68)

    draw_txt(m, 1052, 36, "COMP GR", skin.PAL["silver"], scale=2, align="center")
    blit_frame(m, imgs["meter_comp_gr.png"], 9, 33, 1034, 54)
    draw_txt(m, 1052, 196, "-6.8DB", skin.PAL["cyan"], scale=2, align="center")

    draw_txt(m, 1186, 36, "DUCK GR", skin.PAL["silver"], scale=2, align="center")
    blit_frame(m, imgs["meter_duck_gr.png"], 18, 33, 1168, 54)
    draw_txt(m, 1186, 196, "-13.5DB", skin.PAL["magenta"], scale=2, align="center")

    draw_qlink_focus(m, 13, 246, 1254, 208, slot_x[0], 256, 278, 188)
    draw_macro_knob(m, imgs["euro_macro_0.png"], skin.MACRO_FRAMES, 0.635, slot_x[0], 256, "M:PRES",  "+27%", (74, 216, 255, 255))
    draw_macro_knob(m, imgs["euro_macro_1.png"], skin.MACRO_FRAMES, 0.565, slot_x[1], 256, "M:WIDE",  "+13%", (255, 194, 77, 255))
    draw_macro_knob(m, imgs["euro_macro_2.png"], skin.MACRO_FRAMES, 0.500, slot_x[2], 256, "M:GATE",  "0%",   (255, 110, 164, 255))
    draw_macro_knob(m, imgs["euro_macro_3.png"], skin.MACRO_FRAMES, 0.700, slot_x[3], 256, "M:SPACE", "+40%", (120, 240, 255, 255))

    draw_slot_knob(m, imgs["knob_magenta.png"],  41, 0.00, slot_x[0], 486, "STUTTER",  "OFF")
    draw_slot_knob(m, imgs["knob_magenta.png"],  41, 0.82, slot_x[1], 486, "DUCKPMP",  "P:64%")
    draw_slot_knob(m, imgs["knob_cyan.png"],     41, 0.38, slot_x[2], 486, "GATEPAT",  "P05")
    draw_slot_knob(m, imgs["knob_trim_bi.png"],  41, 0.60, slot_x[3], 486, "OUT TRIM", "0.0DB")
    m.save_png(os.path.join(DOC_DIR, "main_preview.png"))

    # 2. SCULPT Tab Preview (Preset 03: 01 Uplifting Diva full 16-knob rack)
    sc = imgs["bg_sculpt.png"].copy()
    sculpt_y = [30, 178, 326, 474]
    draw_qlink_focus(sc, 13, 20, 1254, 136, slot_x[0], sculpt_y[0], 278, 116)
    rack = [
        (0, 0, "knob_cyan.png",    0.50, "HPF",     "155HZ"),
        (0, 1, "knob_cyan.png",    0.58, "AIREXC",  "58%"),
        (0, 2, "knob_cyan.png",    0.52, "DEESS",   "52%"),
        (0, 3, "knob_cyan.png",    0.66, "SLAM",    "66%"),
        (1, 0, "knob_cyan.png",    0.52, "MPITCH",  "10.4CT"),
        (1, 1, "knob_cyan.png",    0.38, "WIDTH",   "38%"),
        (1, 2, "knob_cyan.png",    0.00, "MCRADIO", "0%"),
        (1, 3, "knob_cyan.png",    0.00, "12BIT",   "0%"),
        (2, 0, "knob_cyan.png",    0.38, "GATEPAT", "P05"),
        (2, 1, "knob_cyan.png",    0.00, "GATEDPT", "0%"),
        (2, 2, "knob_cyan.png",    0.45, "GATESLW", "7.3MS"),
        (2, 3, "knob_magenta.png", 0.00, "STUTTER", "OFF"),
        (3, 0, "knob_cyan.png",    0.42, "DLYMIX",  "42%"),
        (3, 1, "knob_cyan.png",    0.86, "HALLDEC", "5.79S"),
        (3, 2, "knob_cyan.png",    0.58, "HALLMIX", "58%"),
        (3, 3, "knob_magenta.png", 0.82, "DUCKPMP", "P:64%"),
    ]
    for r, c, img_name, norm, lbl, val in rack:
        draw_slot_knob(sc, imgs[img_name], 41, norm, slot_x[c], sculpt_y[r], lbl, val)
    sc.save_png(os.path.join(DOC_DIR, "sculpt_preview.png"))

    # 3. SETUP Tab Preview
    su = imgs["bg_setup.png"].copy()
    draw_qlink_focus(su, 13, 100, 1254, 136, slot_x[0], 110, 278, 116)
    draw_slot_knob(su, imgs["knob_cyan.png"], 41, 0.38, slot_x[0], 110, "DLYDIV",  "1/8D")
    draw_slot_knob(su, imgs["knob_cyan.png"], 41, 0.58, slot_x[1], 110, "DLYFDBK", "49%")
    draw_slot_knob(su, imgs["knob_cyan.png"], 41, 0.70, slot_x[2], 110, "PREDLY",  "70MS")

    # GateRte 2-way segmented switch
    rx, ry = slot_x[3], 110
    draw_txt(su, rx + 15, ry + 26, "GATERTE", skin.PAL["silver"], scale=2, align="left")
    blit_frame(su, imgs["seg2_on.png"],  0, 1, rx + 15,  ry + 56)
    blit_frame(su, imgs["seg2_off.png"], 0, 1, rx + 141, ry + 56)
    draw_txt(su, rx + 15 + 61,  ry + 76, "FULL",    skin.PAL["ice"], scale=2, align="center")
    draw_txt(su, rx + 141 + 61, ry + 76, "WETONLY", skin.PAL["ice"], scale=2, align="center")
    su.save_png(os.path.join(DOC_DIR, "setup_preview.png"))

    print("Rendered main_preview.png, sculpt_preview.png, setup_preview.png ->", DOC_DIR)


if __name__ == "__main__":
    main()
