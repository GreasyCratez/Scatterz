"""Scatterz's pages as stomp3d scenes, in flat page positions: a portrait pedal in textured matte black printed in white, cyan, amber
and red, and its black deck on the butcher-block desk (PEDAL), and the wide black panel of the second functions (SHIFT).
make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis/ and tools/chassis_shift/.
The face keeps the places and kinds of controls of the pedal it is a study of; words, art and lettering are our own.
MIT, (c) 2026 GreasyCratez.
"""
import os
import random
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

# ---- paint -------------------------------------------------------------------------------------------------------
BLACK = (24, 25, 27)                # the textured enamel
WHITE = (236, 237, 234)
GREY = (168, 171, 176)              # the second functions
CYAN = (64, 182, 232)
AMBER = (240, 196, 100)
RED = (234, 68, 72)
PANEL = (27, 29, 33)                # the deck: the same black, a shade off
HEAD = (240, 196, 100)
RULE = (74, 78, 88)
GLASS = (8, 9, 11)
PILL, PILL_INK = (230, 231, 228), (18, 19, 22)

# ---- the pedal ----------------------------------------------------------------------------------------------------
PEDAL = (24, 34, 446, 576)
TOP_Y, MID_Y = 130, 263
D_BIG, D_SMALL = 94, 72
TOP = (("Space", 96), ("Mix", 249), ("Preamp", 399))
MID = (("Filter", 82), ("Dwell", 194), ("Rate", 308), ("Amount", 415))
SUB = {"Space": "SPREAD", "Mix": "DRY KILL", "Preamp": "LEVEL", "Filter": "RISE", "Dwell": "FALL", "Rate": "FM RATE", "Amount": "FM AMOUNT"}
# the buttons: name, x, y; the LEDs of each choice (each word stands under its button, as on the pedal)
BUTTONS = {"Aux Mode": (56, 357), "Mode": (188, 357), "Wave": (366, 357), "Sync": (188, 427)}
LAMPS = {"Aux Mode": ((90, 353), (90, 379)), "Mode": ((219, 353), (277, 353), (219, 379), (277, 379)), "Wave": ((399, 353), (399, 379)),
         "Sync": ((231, 425), (279, 425), (327, 425))}
BUTTON_D, LED_R = 22, 5.2
ICON_DX = 27                          # pictogram centre, right of its lamp
FOOT_X, FOOT_Y, FOOT_D = (92, 402), 514, 76
LEDS = {"Aux": (92, 430), "Engage": (402, 430)}
WORD = (146, 498, 202, 37)          # x, y, w, h of the name
ART = (142, 466, 352, 566)          # where the collision may go
MARK = (247, 586, 76)
JACKS = (172, 390)
CTRL = 274                  # collars on the top edge

# ---- the deck ----------------------------------------------------------------------------------------------------
DECK = (492, 14, 764, 600)
COLS = (590, 780, 971, 1161)
RULES = (684.5, 875.5, 1066)
ROWS = (216, 322, 428, 534)
HEAD_Y = 154
DECK_KNOB = 56
KX, VX = -52, 36
WIN_W, WIN_H = 98, 29
DIAL = (512, 34, 566, 92)
# ---- the second page ----------------------------------------------------------------------------------------------
WIDE = (24, 14, 1232, 600)
SCOLS = (178, 486, 794, 1102)
SRULES = (332, 640, 948)


def styles():
    # the family's scooped knob (as Wallz): glossy black flutes seen from above, a conic aluminium disc, the white mark on the black rim
    black = dict(shape="scoop", skirt=(10, 10, 11), cap_color=(172, 174, 178), rough=.20, coat=.65, skirt_metal=0.0, cap_metal=1.0, cap_rough=.33,
                 spin=.80, conic=1, flutes=8, depth=.10)
    deck = dict(black, height=.25, disc=.55, pointer="line")
    return {"big": dict(black, height=.34, disc=.60), "small": dict(black, height=.29, disc=.55, pointer="line"), "deck": deck, "shift": deck}


def _pedal(sc):
    pr, K, d = sc.print, stomp3d.K, sc.print.d
    t = dict(track=.7, bold=.22)
    # the wrinkle of the matte paint
    rng = random.Random(177)
    px, py, pw, ph = PEDAL
    for _ in range(7000):
        x, y, r = rng.uniform(px + 8, px + pw - 8), rng.uniform(py + 8, py + ph - 8), rng.uniform(.3, .7)
        d.ellipse([x - r, y - r, x + r, y + r], fill=(58, 60, 64) if rng.random() < .5 else (12, 12, 14))
    # along the top edge, under the jacks
    for x, up, word in ((JACKS[0], True, "OUT (STEREO)"), (JACKS[1], False, "IN (STEREO)")):
        w = stomp3d.text_width(SEMI, 18, word, .7)
        left = x - (w + 20) / 2
        s = -1 if up else 1
        d.polygon([(left, 62 - 6 * s), (left + 14, 62 - 6 * s), (left + 7, 62 + 6 * s)], fill=WHITE)
        pr.text((left + 20, 62), word, SEMI, 18, WHITE, anchor="lm", **t)
    for name, x in TOP:
        pr.text((x, 196), name.upper(), SEMI, 23, WHITE, **t)
        pr.text((x, 214), SUB[name], SEMI, 17.5, GREY, **t)
    for name, x in MID:
        pr.text((x, 316), name.upper(), SEMI, 21, WHITE, **t)
        pr.text((x, 335), SUB[name], SEMI, 17.5, GREY, **t)
    # ---- row three: AUX in cyan, MODE in amber, WAVE in red ----
    pr.text((BUTTONS["Aux Mode"][0], 381), "AUX", SEMI, 18, CYAN, **t)
    for (x, y), word in zip(LAMPS["Aux Mode"], ("MORPH", "FREEZE")):
        pr.text((x + 15, y), word, SEMI, 17, CYAN, anchor="lm", track=.5, bold=.2)
    pr.text((BUTTONS["Mode"][0], 381), "MODE", SEMI, 18, AMBER, **t)
    for i, (x, y) in enumerate(LAMPS["Mode"]):
        art.mode_icon(d, x + ICON_DX, y, i, AMBER)
        pr.note("mode icon %d" % i, (x + ICON_DX - 11, y - 9, x + ICON_DX + 11, y + 9), None, AMBER)
    pr.text((BUTTONS["Wave"][0], 381), "WAVE", SEMI, 18, RED, **t)
    for i, (x, y) in enumerate(LAMPS["Wave"]):
        art.wave_icon(d, x + ICON_DX, y, i, RED)
        pr.note("wave icon %d" % i, (x + ICON_DX - 12, y - 8, x + ICON_DX + 12, y + 8), None, RED)
    # the coloured rules, the page names set into them
    for x0, x1, col, word in ((44, 152, CYAN, "SHIFT"), (176, 312, AMBER, None), (350, 450, RED, "MATRIX")):
        if word:
            w = stomp3d.text_width(SEMI, 17, word, .5) / 2 + 7
            mid = (x0 + x1) / 2
            d.line([(x0, 403), (mid - w, 403)], fill=col, width=1.6)
            d.line([(mid + w, 403), (x1, 403)], fill=col, width=1.6)
            pr.text((mid, 403), word, SEMI, 17, col, track=.5, bold=.2)
        else:
            d.line([(x0, 401), (x1, 401)], fill=col, width=1.6)
    # sync, where the pedal keeps its stores: its word under the button, the choices under their lamps
    pr.text((BUTTONS["Sync"][0], 449), "SYNC", SEMI, 18, WHITE, **t)
    for (x, y), word in zip(LAMPS["Sync"], ("OFF", "BEAT", "DOT")):
        pr.text((x, y + 22), word, SEMI, 17, GREY, track=.5, bold=.2)
    pr.text((FOOT_X[0], 576), "AUX", SEMI, 23, CYAN, **t)
    pr.text((FOOT_X[1], 576), "ENGAGE", SEMI, 23, WHITE, **t)
    # ---- the collision and the name ----
    plate = art.collision((stomp3d.W * K, stomp3d.HT * K), K, ART, WORD)
    im = Image.new("RGBA", plate.size, (244, 244, 240, 0))
    im.putalpha(plate)
    pr.im.alpha_composite(im)
    x, y, w, h = WORD
    pr.note("SCATTERZ", (x, y, x + w, y + h), None, WHITE, wide=True)
    pr.mark(gc_mark, *MARK, AMBER)


def _column_heads(pr, cols, rules, heads):
    for x, t in zip(cols, heads):
        pr.text((x, HEAD_Y), t, BOLD, 20, HEAD, track=2.4)
    for x in rules:
        pr.d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)


def _labels(pr, widgets):
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, WHITE, track=.6)


def _deck(sc, widgets):
    pr, d = sc.print, sc.print.d
    _column_heads(pr, COLS, RULES, ("SPACE", "TONE", "MOVE", "PLAY"))
    _labels(pr, widgets)
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
    pr.text((x + 34, y + h / 2), "TAPS", SEMI, 17.5, AMBER, track=2, angle=90)


def _shift(sc, widgets):
    pr, d = sc.print, sc.print.d
    _column_heads(pr, SCOLS, SRULES, ("MOD MATRIX", "MATRIX + TIMES", "MORPH ADDS", "SHAPE"))
    _labels(pr, widgets)
    pr.text((60, 66), "SHIFT", BOLD, 34, WHITE, anchor="lm", track=3)
    pr.text((62, 101), "the second function of every knob", SEMI, 19, GREY, anchor="lm", track=.6)
    for x0, x1, col in ((52, 164, CYAN), (174, 286, AMBER), (296, 408, RED)):
        d.line([(x0, 124), (x1, 124)], fill=col, width=2.6)


def build(widgets, page="pedal"):
    if page == "shift":
        sc = stomp3d.Scene(slabs=[dict(id="wide", rect=list(WIDE), height=.40, radius=16, color=PANEL, finish="powder", bevel=.07)],
                           styles=styles(), camera=dict(zoom=.985, sy=-.010), key=.92)
        _shift(sc, widgets)
    else:
        sc = stomp3d.Scene(
            slabs=[dict(id="pedal", rect=list(PEDAL), height=.82, radius=22, color=BLACK, finish="powder", finish_opts=dict(bump=.55, scale=90), bevel=.07, collars=JACKS + (CTRL,)),
                   dict(id="deck", rect=list(DECK), height=.40, radius=16, color=PANEL, finish="powder", bevel=.07)],
            styles=styles(), camera=dict(zoom=.985, sy=-.010))
        _pedal(sc)
        _deck(sc, widgets)
        x, y, w, h = DIAL
        sc.screen(x + w / 2, y + h / 2, w, h, (84, 88, 96), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
        for name, (x, y) in BUTTONS.items():
            sc.push("btn " + name, x, y, BUTTON_D, black=True)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(80, 84, 94), key=(52, 56, 66))
    return sc
