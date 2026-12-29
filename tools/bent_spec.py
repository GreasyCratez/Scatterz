"""bent_spec.py - Scatterz's BENT page: what goes on the reverb board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the reverb's workings with the lid off: the DSP in the middle with its clock beside it, and the six taps of its
delay memory fanning out to the output. The bends:
  STICK   a tap latches up                        -> a shard of the echo repeats on itself
  SLIP    the clock divider skips                 -> the room drops an octave and snaps back
  WIRES   two matrix wires swapped                -> feedback taken from the wrong place
  DROP    an address line broken                  -> echoes read from the wrong spot
  BACK    the read counter runs the wrong way     -> the pieces come back backwards
  STARVE  the preamp's supply sags                -> it gates, leans and spits
  CROSS   the two sides soldered across           -> left feeds right, right feeds left
  BEND    the toggle that switches all of it in (down = the stock pedal)
Matte-black solder mask with cyan edges, a swift in the copper (it never lands), REV GC-177.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file
registers a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

CHIP = (640, 286)
bb.MASKS["collider"] = dict(sub=(5, 6, 8), pour=(24, 26, 30), hi=(34, 40, 48), hi2=(58, 84, 100), hatch=(44, 62, 76),
                            panel=(11, 12, 15), line=(232, 234, 230), dim=(204, 208, 212), edge=(2, 2, 3), bevel=(64, 182, 232))

# ---- the swift -----------------------------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "swift":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    cur = lambda a, b, c, e: [tuple(q) for q in bb.bezier(a, b, c, e, 30)]  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    # the two long sickle wings, swept back
    poly(cur((74, 58), (60, 20), (26, -2), (-22, -6)) + cur((-22, -6), (22, 14), (40, 40), (56, 76)))
    poly(cur((74, 82), (92, 118), (86, 150), (60, 184)) + cur((60, 184), (68, 140), (60, 114), (50, 88)))
    # the body: a short cigar, head to the right
    poly(cur((118, 62), (92, 46), (50, 62), (30, 96)) + cur((30, 96), (66, 98), (104, 92), (118, 62)))
    # the forked tail
    poly([(44, 84), (-14, 122), (20, 104), (6, 146), (50, 96)])
    # beak and eye
    poly([(114, 58), (132, 52), (118, 70)])
    d.ellipse([at(100, 60), at(108, 68)], fill=0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
TAPS = [(806, 130 + 62 * k) for k in range(6)]


def parts(d, lyr):
    _ = lyr
    for r in (96, 132, 168):                                                        # the burst round the chip
        for a in range(0, 360, 90):
            d.arc([bb.P(CHIP[0] - r), bb.P(CHIP[1] - r), bb.P(CHIP[0] + r), bb.P(CHIP[1] + r)], a + 14 + r % 23, a + 58 + r % 23, fill=(150, 196, 214, 150), width=int(bb.P(1.4)))
    bb.dip(d, CHIP[0], CHIP[1], 8, 116, 62, ("DSP", "32k x 16"), socket=False, print_size=15)
    bb.crystal(d, CHIP[0], CHIP[1] - 92, "CLOCK", 74, 24)
    for k, (x, y) in enumerate(TAPS):
        bb.ceramic(d, x, y, 12, str(k + 1))
    bb.silk_text(d, (806, 96), "TAPS", 14, anchor="mm")
    bb.dip(d, 470, 112, 8, 96, 30, ("MATRIX",), socket=False, print_size=13)
    bb.film_box(d, 468, 420, 56, 26, "RAM")
    bb.glass_diode(d, 462, 520, (206, 110, 44), (30, 30, 30))
    bb.trimpot(d, 560, 510, 28, 65)
    bb.silk_text(d, (560, 540), "SUPPLY", 13, anchor="mm")


SPEC = dict(
    mask="collider",
    title="SCATTERZ",
    rev="REV GC-177",
    mascot=("swift", 556, 372, 0.9),
    seed=177,
    top=[
        dict(kind="knob", param="Stick", name="Stick", pad_dx=LPAD, to=(470, 112),
             path=[lpad(0), (364, lpad(0)[1]), (380, lpad(0)[1] - 16), (380, 128), (396, 112), (420, 112)]),
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(600, 194),
             path=[lpad(1), (364, lpad(1)[1]), (384, lpad(1)[1] - 20), (390, 194), (600, 194)]),
        dict(kind="knob", param="Wires", name="Wires", pad_dx=LPAD, to=(440, 420),
             path=[lpad(2), (366, lpad(2)[1]), (386, 420), (440, 420)]),
        dict(kind="knob", param="Drop", name="Drop", pad_dx=LPAD, to=(440, 520),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 536), (398, 520), (440, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Back", name="Back", pad_dx=RPAD, to=(806, 130),
             path=[rpad(0), (840, rpad(0)[1]), (822, rpad(0)[1] + 16), (822, 130), (806, 130)]),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=RPAD, to=(806, 316),
             path=[rpad(1), (900, rpad(1)[1]), (878, rpad(1)[1] + 22), (878, 300), (862, 316), (806, 316)]),
        dict(kind="knob", param="Cross", name="Cross", pad_dx=RPAD, to=(806, 440),
             path=[rpad(2), (914, rpad(2)[1]), (898, rpad(2)[1] + 16), (898, 424), (882, 440), (806, 440)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(640, 208), (640, 252)],
        [(700, 270), (744, 270), (806, 192)],
        [(700, 286), (806, 254)],
        [(700, 302), (806, 316)],
        [(700, 318), (744, 330), (806, 378)],
        [(580, 270), (540, 230), (540, 112), (520, 112)],
        [(580, 302), (540, 340), (540, 420), (500, 420)],
        [(490, 520), (530, 520)],
    ],
    vias=[(744, 270), (744, 330), (540, 230), (540, 340)],
    parts=parts,
    tape=[],
    wires=[((500, 112), (620, 60), (760, 70), (806, 130), (236, 236, 236)), ((494, 432), (520, 480), (640, 500), (700, 316), (64, 182, 232))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 530, -5),
    notes=[
        (398, 50, "tap sticks", 19, -3),
        (402, 212, "skips a beat", 18, -3),
        (396, 448, "swapped!", 19, -2),
        (426, 562, "line broke", 19, -3),
        (846, 52, "counts down", 17, -3),
        (820, 278, "hungry", 18, -3),
        (822, 468, "sides joined", 17, -3),
    ],
    arrows=[],
    skulls=[(736, 146, 11)],
    stars=[(574, 90), (930, 560)],
    tag=(664, 440),
    legend=(612, 570),
)

PRODUCT = "Scatterz"
TABS = ["PEDAL", "SHIFT", "BENT"]
ACTIVE = 2
DEMO = {"Stick": (0.35, "35 %"), "Slip": (0.2, "20 %"), "Wires": (0.6, "60 %"), "Drop": (0.0, "0 %"),
        "Back": (0.7, "70 %"), "Starve": (0.25, "25 %"), "Cross": (0.45, "45 %"), "Bend": (1, "")}
