#!/usr/bin/env python3
"""Scatterz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (seven knobs, four round buttons with their lamps, two footswitches) and its deck: the taps of the
          chosen mode, Level and four Q-Link columns of four.
  SHIFT   the second functions on a wide panel: the mod matrix, times, morph and shaping; four Q-Link columns.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--page shift]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, overlay_component)  # noqa: E402
import art         # noqa: E402
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
CHASSIS2 = os.path.join(HERE, "chassis_shift")
CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (236, 240, 248)
SS = 4

PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS, COLUMNS = T.CHOICES, T.BOOLS, T.COLUMNS

DEMO, DEMO_TEXT = T.DEFAULTS, dict(T.TEXTS)
DEMO2 = {"Space": .62, "Mix": .60, "Preamp": .55, "Filter": .64, "Dwell": .82, "Rate": .55, "Amount": .46, "Mode": 2 / 3.0, "Wave": 1, "Sync": .5, "Aux Mode": 1,
         "Aux": 1, "Engage": 1, "Grit": .6, "FM Amount": .3, "Spread": .9, "Mod Dwell": .8, "Mod Filter": .2, "Smear": .5, "Duck": .4, "Trails": 1, "Mono In": 1, "Dry Kill": 1, "Level": .7}
DEMO2_TEXT = {"Space": "1/8", "Mix": "60", "Preamp": "+7.8 dB", "Filter": "1.2 kHz", "Dwell": "82", "Rate": "1.91 Hz", "Amount": "46", "Grit": "60", "FM Amount": "30",
              "Spread": "90", "Mod Dwell": "60", "Mod Filter": "-60", "Smear": "50", "Duck": "40", "Level": "+1.2 dB"}


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


TAPS = (396, 662, 1194, 1726, 2790, 3328)          # the six taps of the delay memory, in stages (src/sz_engine.h)


def taps_of(mode):
    """What each mode does to one hit: [(time 0..1, height 0..1, side -1..1)]."""
    if mode == 0:
        return [(t / 3400.0, 1 - .12 * i, (-1) ** i) for i, t in enumerate(TAPS)]
    if mode == 1:
        out = []
        for g, k in ((0, 1.0), (1, .5), (2, .26)):
            out += [((t / 3400.0 + g) / 3.0, (1 - .07 * i) * k, (-1) ** (i + g)) for i, t in enumerate(TAPS)]
        return out
    if mode == 2:
        mat = (1193, 1723, 2789, 3323)
        hits = {}
        for a in mat:
            for b in (0,) + mat:
                for c in (0,) + mat:
                    hits[a + b + c] = .92 ** ((a + b + c) / 400.0)
        return [(t / 10100.0, h, (-1) ** i) for i, (t, h) in enumerate(sorted(hits.items()))]
    return [((i + .7) / 17.0, .12 + .88 * (i / 15.0) ** 1.6, (-1) ** i) for i in range(16)]


def taps_strip():
    """The echoes of one hit in the chosen mode, as a comb: left is up, right is down."""
    x, y, w, h = F.DIAL
    a, b = CH.at(x + 62, y + 9), CH.at(x + w - 12, y + h - 9)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    bw, bh = box[2:]
    strip = Image.new("RGBA", (bw, bh * 4), (240, 196, 100, 0))
    for m in range(4):
        im = Image.new("RGBA", (bw * SS, bh * SS), (240, 196, 100, 0))
        d = ImageDraw.Draw(im)
        mid = bh * SS / 2
        d.line([(0, mid), (bw * SS, mid)], fill=(120, 126, 140, 255), width=SS)
        d.polygon([(0, mid - 9 * SS), (11 * SS, mid), (0, mid + 9 * SS)], fill=(238, 238, 234, 255))
        wide = 3.4 if m == 2 else 9.0
        for t, level, side in taps_of(m):
            u = (20 + t * (bw - 28)) * SS
            half = max(4.0, level ** .7 * (bh / 2 - 1)) * SS
            top, bot = (mid - half, mid + half * .7) if side > 0 else (mid - half * .7, mid + half)
            col = (240, 196, 100) if m != 3 else (240, int(196 - 110 * level), int(100 - 30 * level))
            d.rounded_rectangle([u - wide * SS / 2, top, u + wide * SS / 2, bot], radius=wide * SS / 2, fill=col + (int(130 + 125 * min(1, level)),))
        strip.paste(im.resize((bw, bh), Image.LANCZOS), (0, m * bh))
    return strip, box


def lamp_strip(p):
    """The lamps of a list as one film strip: frame k = lamp k lit."""
    parts = [CH.patch("led", "lamp %s %d" % (p, i)) for i in range(len(CHOICES[p]))]
    x0, y0 = min(b[0] for _, _, b in parts), min(b[1] for _, _, b in parts)
    x1, y1 = max(b[0] + b[2] for _, _, b in parts), max(b[1] + b[3] for _, _, b in parts)
    strip = Image.new("RGBA", (x1 - x0, (y1 - y0) * len(parts)), (0, 0, 0, 0))
    for k in range(len(parts)):                                      # every lamp's dark face, then the lit one
        one = Image.new("RGBA", (x1 - x0, y1 - y0), (0, 0, 0, 0))
        for j, (im, n, b) in sorted(enumerate(parts), key=lambda e: e[0] == k):
            one.alpha_composite(stomp3d.frame(im, 1 if j == k else 0, n), (b[0] - x0, b[1] - y0))
        strip.paste(one, (0, k * (y1 - y0)))
    return strip, [x0, y0, x1 - x0, y1 - y0]


# ------------------------------------------------------------------------------------------------------------------
# Layout table (FLAT page positions; tools/face3d.py builds the 3D scene from it)
# ------------------------------------------------------------------------------------------------------------------
def pill(size, pill_w, pill_h=34, text=None, track=.4):
    """A printed choice; the chosen one sits in a cream pill (the touch area round it stays finger size)."""
    def draw(w, on):
        ink = F.PILL_INK if on else F.WHITE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def key(wg, p, x, y, off, on, wid=None, **more):
    wg.append(dict(kind="button", param=p, cx=x, cy=y, w=132, h=48, sizes=[21], text=off, text_on=on, lit=(150, 168, 214), ink=F.BONE, ink_on=F.PILL_INK,
                   off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=10, pad_y=10, pure=1.0, glow=.5, **more))
    if wid:
        wg[-1]["id"] = wid


def words(wg, p, x, y, names, size, cell):
    left = x - cell * len(names) / 2
    for i, t in enumerate(names):
        wg.append(dict(kind="legend", param=p, idx=i, n=len(names), x=left + i * cell, y=y - 25, w=int(cell), h=50, text=t, size=size, track=.4,
                       draw_img=pill(size, int(cell) - 6, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=p.upper(), label_at=(x, y - 40))


def key(wg, p, x, y, off, on, wid=None, **more):
    wg.append(dict(kind="button", param=p, cx=x, cy=y, w=132, h=48, sizes=[21], text=off, text_on=on, lit=(240, 196, 100), ink=F.WHITE, ink_on=F.PILL_INK,
                   off="key_%s_off.png" % p.lower().replace(" ", "_"), on="key_%s_on.png" % p.lower().replace(" ", "_"), pad=10, pad_y=10, pure=1.0, glow=.5, **more))
    if wid:
        wg[-1]["id"] = wid


def words(wg, p, x, y, names, size, cell, per=None, idx0=0):
    """A row (or rows of `per`) of printed choices, the chosen one in a cream pill."""
    per = per or len(names)
    rows = (len(names) + per - 1) // per
    for i, t in enumerate(names):
        left = x - cell * per / 2
        cy = y + (i // per - (rows - 1) / 2) * 48
        wg.append(dict(kind="legend", param=p, idx=i, n=len(names), x=left + (i % per) * cell, y=cy - 24, w=int(cell), h=48, text=t, size=size, track=.4,
                       draw_img=pill(size, int(cell) - 6, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=p.upper(), label_at=(x, y - 24 * rows - 14))


def knob(wg, p, x, y, style="deck", wid=None):
    vx, kx = (44, F.KX - 8) if style == "shift" else (F.VX, F.KX)        # the wide panel has room for longer names
    wg.append(dict(kind="knob", param=p, cx=x + kx, cy=y, wx=x + vx, wy=y + 15, size=F.DECK_KNOB, style=style, ww=F.WIN_W, wh=F.WIN_H,
                   label=p.upper(), label_at=(x + vx, y - 19)))
    if style == "shift":
        wg[-1]["ww"] = 128                                        # as wide as the longest name, so the Q-Link frame sits evenly
    if wid:
        wg[-1]["id"] = wid


def face_widgets():
    wg = []
    for row, y, d, style in ((F.TOP, F.TOP_Y, F.D_BIG, "big"), (F.MID, F.MID_Y, F.D_SMALL, "small")):
        for p, x in row:
            wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=d, style=style))
    for p, spots in F.LAMPS.items():                     # one of a row lit: its picture is one film strip, see extra_widgets()
        for i, (x, y) in enumerate(spots):
            wg.append(dict(kind="lamp", id="lamp %s %d" % (p, i), param=p, cx=x, cy=y, r=F.LED_R, color=(255, 190, 110), off=(176, 160, 128)))
    for p, color in (("Aux", (60, 190, 255)), ("Engage", (255, 70, 60))):
        at = F.LEDS[p]
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=at[0], cy=at[1], r=6.4, strip="led_%s.png" % p.lower(), frames=2, glow_box=46, colors=[color], off=(104, 108, 116)))
    for p, x in (("Aux", F.FOOT_X[0]), ("Engage", F.FOOT_X[1])):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    A, B, C, D = F.COLS
    R1, R2, R3, R4 = F.ROWS
    knob(wg, "Space", A, R1)
    knob(wg, "Dwell", A, R2)
    words(wg, "Mode", A, R3 + 6, ("X1", "X2", "MATRIX", "NONLIN"), 19, 88, per=2)
    words(wg, "Sync", A, R4 + 16, ("OFF", "BEAT", "DOT"), 19, 58)
    for p, y in zip(COLUMNS[1], F.ROWS):
        knob(wg, p, B, y)
    knob(wg, "Rate", C, R1)
    knob(wg, "Amount", C, R2)
    words(wg, "Wave", C, R3 + 10, ("SINE", "RANDOM"), 20, 88)
    knob(wg, "FM Amount", C, R4)
    knob(wg, "Spread", D, R1)
    words(wg, "Aux Mode", D, R2 + 10, ("MORPH", "FREEZE"), 20, 88)
    for p, y, off, on in (("Aux", R3, "AUX OFF", "AUX ON"), ("Engage", R4, "BYPASSED", "ENGAGED")):
        key(wg, p, D, y + 13, off, on, wid="deck " + p)
        wg[-1].update(label="AUX SWITCH" if p == "Aux" else "ENGAGE", label_at=(D, y - 24))
    knob(wg, "Level", F.COLS[3], 82)
    return wg


def shift_widgets():
    wg = []
    for x, col in zip(F.SCOLS, T.SHIFT):
        for p, y in zip(col, F.ROWS):
            if p == "Dry Kill":
                key(wg, p, x, y + 13, "DRY KEPT", "DRY KILLED")
                wg[-1].update(label="DRY KILL", label_at=(x, y - 24))
            else:
                knob(wg, p, x, y, "shift")
    key(wg, "Mono In", F.SCOLS[2], 92, "STEREO IN", "MONO IN")
    wg[-1].update(label="INPUT", label_at=(F.SCOLS[2], 55))
    key(wg, "Trails", F.SCOLS[3], 92, "CUT TAILS", "TRAILS ON")
    wg[-1].update(label="BYPASS", label_at=(F.SCOLS[3], 55))
    return wg


def extra_widgets():
    film, box = taps_strip()
    out = [dict(kind="film", name="taps", param="Mode", box=box, strip="taps.png", frames=4, film=film)]
    for p in F.LAMPS:
        n = len(CHOICES[p])
        film, box = lamp_strip(p)
        out.append(dict(kind="film", name=p + " lamps", param=p, box=box, strip="lamps_%s.png" % p.lower().replace(" ", "_"), frames=n, film=film))
    for p, (x, y) in F.BUTTONS.items():                  # a tap on the round button (or its lamps) steps to the next choice
        n = len(CHOICES[p])
        w, h, cy = {"Aux Mode": (130, 52, 366), "Mode": (152, 52, 366), "Wave": (112, 52, 366), "Sync": (178, 52, 430)}[p]
        for i in range(n):
            out.append(dict(kind="next", param=p, idx=i, n=n, box=CH.rect(x - 24, cy - h / 2, w, h)))
    return out


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))




def is_face(w):
    return str(w.get("id", "")).startswith(("face", "stomp", "lamp")) or w["kind"] == "ledover"


def frames_of(ws, cols, ch):
    parts = [w for w in ws if not is_face(w)]
    return [skin.qrect(parts, c, pad=0, ch=ch, side=0) for c in cols]


def shift_frames(ws, cols, ch, room=7):
    """The SHIFT page's Q-Link frames: round every control and printed word of a column, with room to spare."""
    out = []
    for x, col in zip(F.SCOLS, cols):
        boxes = []
        for w in ws:
            if w["param"] in col:
                bx, by, bw, bh = w.get("cell") or w.get("box") or (w["x"], w["y"], w["w"], w["h"])
                boxes.append((bx, by, bx + bw, by + bh))
        boxes += [t for t in ch.a["texts"] if abs((t[0] + t[2]) / 2 - x) < 150 and t[1] > F.HEAD_Y + 20]
        x0, y0 = int(min(b[0] for b in boxes)) - room, int(min(b[1] for b in boxes)) - room
        x1, y1 = int(math.ceil(max(b[2] for b in boxes))) + room, int(math.ceil(max(b[3] for b in boxes))) + room
        out.append("%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0))
    return out


def no_repeats(definitions, names):
    """A component name used twice (also on another page) shows stray values on the MPC: stop."""
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def page_children(ws, extra):
    children = []
    for w in extra:
        if w["kind"] == "film":
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "ledover": 0.5, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted([w_ for w_ in ws if w_["kind"] != "lamp"], key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    for w in extra:
        if w["kind"] == "next":
            children.append(entry("%s next %d" % (w["param"], w["idx"]), "Button", button_data("clear.png", "clear.png", (w["idx"] + 1) % w["n"], w["n"]), R % tuple(w["box"]),
                                  "No", "Hide", "Always", remap=[("Data", H(w["param"]))], invalidating=["IndexedEnabling/%d/%d/%s" % (w["idx"], w["n"], H(w["param"]))]))
    return children


def build_tui(face, shift, extra, cell_defs, rects, rects2):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    children = page_children(face, extra)
    second = page_children(shift, [])
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], children, BGC, bg_image="bg_pedal.png")), ("qlinkBoundsData", rects)),
            obj(("version", 1), ("tabName", "SHIFT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], second, BGC, bg_image="bg_shift.png")), ("qlinkBoundsData", rects2))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 2), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff120f0c", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    no_repeats([k for k, _ in defs], [dict(dict(c)["componentData"])["name"] for c in children + second + bchildren])
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(cols)))
               for i, cols in enumerate((COLUMNS, T.SHIFT, bent_spec.qlink_columns(bent_spec.SPEC)))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS)))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, ws, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] == "film":
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in ws:
        if w["kind"] == "lamp":
            continue
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        names = [p["name"] for p in json.load(f)["params"]]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        # the bake's legibility gate reads the choices as words (width, size, neighbours), not as pictures
        ws = shift_widgets() if a.page == "shift" else face_widgets()
        F.build([{k: v for k, v in w.items() if k != "draw_img"} for w in ws], a.page or "pedal").export(a.scene)
        return
    global CH
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 248, 252), edge=(2, 2, 6, 120))
    dot = dict(color=(246, 248, 252), edge=(2, 2, 6, 120))
    pointers = {"big": dict(line, width=7.8, edge=None), "small": dict(line, width=4.6, edge=None), "deck": dict(line, width=3.6, edge=None), "shift": dict(line, width=3.6, edge=None)}
    pages = []
    for chassis, widgets, bgname in ((CHASSIS, face_widgets(), "bg_pedal.png"), (CHASSIS2, shift_widgets(), "bg_shift.png")):
        CH = stomp3d.Chassis(chassis)
        ws = skin.place(CH, [w for w in widgets if w["kind"] != "lamp"])
        ex = extra_widgets() if bgname == "bg_pedal.png" else []
        skin.save_parts(CH, ws, save, pointers, FONT_SEMI)
        for w in ex:
            if w["kind"] == "film":
                save(w["strip"], w["film"])
        bg = CH.background()
        bg.convert("RGB").save(os.path.join(a.out, bgname), optimize=True)
        cols = COLUMNS if bgname == "bg_pedal.png" else T.SHIFT
        pages.append((ws, ex, bg, frames_of(ws, cols, CH) if bgname == "bg_pedal.png" else shift_frames(ws, cols, CH)))
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    (face, extra, bg, rects), (shift, _, bg2, rects2) = pages
    cells = dict(skin.defs(face, VALUE_COL, height=25.0))
    cells.update(skin.defs(shift, VALUE_COL, height=25.0))
    for name, data in (("TUI.json", build_tui(face, shift, extra, cells, rects, rects2)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = lambda: bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)  # noqa: E731
        for name, im in (("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                         ("PEDAL (played)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)),
                         ("SHIFT", render_preview(bg2, shift, [], assets)), ("SHIFT (Q-Links)", render_preview(bg2, shift, [], assets, rects2, DEMO2, DEMO2_TEXT)), ("BENT", bent())):
            im.convert("RGB").save(os.path.join(a.preview, "Scatterz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
