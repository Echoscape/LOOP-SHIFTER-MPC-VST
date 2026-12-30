#!/usr/bin/env python3
"""build_skins.py - builds Loop Shifter's MPC touch UI into ../skins/.

  F1 REMIX     the four loops as 16 coloured slices each, 12 remixes, Wild and Evolve, New Remixes / Go Back, Keep and Mute
  F2-F5 LOOP n one loop: its slices, how it is remixed, its sound, which of its four loops plays and how long that is
  F6 LOAD      browse the drives on the left, tap a slot on the right
  F7 MIX       levels, swing, echo, reverb, and how playback follows the MPC
  F1 again, or the PADS button on REMIX: PADS (2.3), what the corners of an MPCe pad do to the remix;
  then CABLES (2.3), the mod matrix; then the SDK's own MPE page, which the build adds as F1's fourth

The pictures are drawn by art/pages.js (node skin/art/render.js) into images/, with their places in layout.json.

Usage (after a native build, so build/params.json exists):
    python3 skin/build_skins.py
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
WHITE, SOFT, CYAN = "fff4f3ff", "ffb9b6e6", "ff35e6ff"

# ---------------------------------------------------------------- order-preserving JSON
# The MPC's skin parser reads keys in order and relies on duplicate "version" keys, so the
# files are handled as lists of (key, value) pairs, never as dicts.

class Obj(list):
    pass


def load_pairs(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f, object_pairs_hook=lambda pairs: Obj(pairs))


def dump_pairs(value, indent=0):
    pad = "  " * indent
    if isinstance(value, Obj):
        if not value:
            return "{}"
        items = ["%s  %s: %s" % (pad, json.dumps(k), dump_pairs(v, indent + 1)) for k, v in value]
        return "{\n" + ",\n".join(items) + "\n" + pad + "}"
    if isinstance(value, list):
        if not value:
            return "[]"
        items = ["%s  %s" % (pad, dump_pairs(v, indent + 1)) for v in value]
        return "[\n" + ",\n".join(items) + "\n" + pad + "]"
    return json.dumps(value)


def get(obj, key):
    for k, v in obj:
        if k == key:
            return v
    raise KeyError(key)


def setk(obj, key, value):
    for i, (k, v) in enumerate(obj):
        if k == key:
            obj[i] = (k, value)
            return
    obj.append((key, value))


def O(*pairs):
    return Obj(list(pairs))

# ---------------------------------------------------------------- component helpers

def bounds(x, y, w, h, focus="No", when=None, hide=False):
    pairs = [("version", 2 if when else 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", "Hide" if hide else "Show"),
             ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h))]
    if when:
        pairs.append(("additionalInvalidatingHandles", list(when)))
    return Obj(pairs)


def entry(name, kind, data, b, handle=None):
    remap = [O(("key", "Data"), ("value", handle))] if handle else []
    return O(("version", 2), ("componentData", O(("version", 1), ("name", name), ("type", kind), ("data", data))),
             ("handle remapping", O(("version", 1), ("map", remap))), ("bounds", b))


def text_style(height, colour, just, style="Bold"):
    return O(("version", 1), ("font", O(("version", 1), ("name", "Titillium Web"), ("style", style), ("height", float(height)))),
             ("colour", colour), ("justification", just), ("case", "Original"))


def background(colour="0"):
    side = lambda: O(("version", 1), ("colour", colour), ("image", ""))
    return O(("version", 1), ("focussed", side()), ("unfocussed", side()))


def component(children, actions=(), colour="0", ignore=False):
    return O(("version", 2), ("actions", list(actions)), ("backgroundData", background(colour)), ("ignoreMousePresses", ignore),
             ("disableCoarseDataWheel", False), ("componentsData", children))


def action(on, handler, extra=""):
    return O(("version", 1), ("onAction", on), ("handler", handler), ("handleName", "Data"), ("additionalData", extra))


def overlay(kind, *extra):
    lost = O(("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"), ("handleName", "Focus Lost"), ("additionalData", ""))
    first = 2 if kind == "KnobOverlay" else 1
    data = O(("version", first), ("version", 1), ("actions", [lost]), *extra, ("handleName", "Data"))
    return component([entry("overlay", kind, data, bounds(0, 0, 1280, 800))], colour="ff120b3a", ignore=True)


def touch(overlay_name):
    """Touching a control brings its Q-Links up; a double tap opens the big editor or the list."""
    return [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", overlay_name), action("Enter Pressed", "Show Overlay", overlay_name)]


def focus_ring(w, h):
    e = entry("focus", "Focus", O(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", "fff4f3ff"), ("backgroundInset", 4.0),
                                  ("outlineThickness", 2.0)), bounds(0, 0, w, h))
    setk(get(e, "bounds"), "whenVisible", "WhenFocussed")
    return e


def fader(pic, drag, pop="knob overlay"):
    w, h = pic["w"], pic["h"]
    knob = O(("version", 3), ("knobType", "FilmStrip"), ("filmStrip", pic["name"] + ".png"), ("numFrames", pic["frames"]), ("invert", False),
             ("dragOrientation", drag), ("handleName", "Data"))
    return component([focus_ring(w, h), entry("fader", "Knob", knob, bounds(0, 0, w, h))], touch(pop))


class Pages:
    def __init__(self, params, layout):
        self.index = {p["name"]: p["index"] for p in params}
        self.pics = {p["name"]: p for p in layout}
        self.defs = [("knob overlay", overlay("KnobOverlay", ("overlayType", "Knob With Header"), ("scaleType", "Linear"),
                                              ("polarityType", "Unipolar"), ("showMinusSign", True))),
                     ("menu overlay", overlay("MenuOverlay", ("withNumbers", False)))]
        self.items = []

    def p(self, name):
        return "Parameter %d" % self.index[name]

    def when(self, step, count, name):
        return "IndexedEnabling/%d/%d/%s" % (step, count, self.p(name))

    def picture(self, name, when=None, x=None, y=None):
        q = dict(self.pics[name])
        q["x"], q["y"] = q["x"] if x is None else x, q["y"] if y is None else y
        self.items.append(entry(name, "Image", O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", name + ".png")),
                                bounds(q["x"], q["y"], q["w"], q["h"], when=when)))

    def follow(self, name, param, x=None, y=None):
        """A picture strip that shows the frame of a parameter's step; one strip can be used in many places."""
        q = dict(self.pics[name])
        q["x"], q["y"] = q["x"] if x is None else x, q["y"] if y is None else y
        self.items.append(entry(name, "Image", O(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", name + ".png"),
                                                 ("numFrames", q["frames"]), ("handleName", self.p(param))), bounds(q["x"], q["y"], q["w"], q["h"])))

    def pick(self, name, param, step, count, when=None):
        """One choice of several."""
        q = self.pics[name + "_off"]
        self.items.append(entry(name, "Button", O(("version", 2), ("onImage", name + "_on.png"), ("offImage", name + "_off.png"), ("buttonId", step),
                                                  ("numButtonsInGroup", count), ("handleName", self.p(param)), ("gestureBehaviour", "Instant")),
                                bounds(q["x"], q["y"], q["w"], q["h"], when=when)))

    def switch(self, name, param):
        """On or off, flipped by a tap."""
        self.pick(name, param, 1, 1)

    def press(self, name, param, when=None):
        """A button that acts once per tap."""
        q = self.pics[name + "_off"]
        self.items.append(entry(name, "Button", O(("version", 2), ("onImage", name + "_on.png"), ("offImage", name + "_off.png"), ("buttonId", 1),
                                                  ("numButtonsInGroup", 2), ("handleName", "ResetOnGestureEnd/" + self.p(param)), ("gestureBehaviour", "Hold")),
                                bounds(q["x"], q["y"], q["w"], q["h"], when=when)))

    def go(self, name, sub):
        """A button that opens another page of the same function key."""
        q = self.pics[name + "_off"]
        self.items.append(entry(name, "Button", O(("version", 2), ("onImage", name + "_off.png"), ("offImage", name + "_off.png"), ("buttonId", sub),
                                                  ("numButtonsInGroup", 4), ("handleName", "Data"), ("gestureBehaviour", "Instant")),
                                bounds(q["x"], q["y"], q["w"], q["h"]), "CurrentSubTab"))

    def slide(self, name, param, drag, x=None, y=None, pop="knob overlay", when=None):
        """A strip that is dragged; pop is what a double tap opens. One strip can be used in many places."""
        q = self.pics[name]
        if name not in [k for k, _ in self.defs]:
            self.defs.append((name, fader(q, drag, pop)))
        self.items.append(entry(name, name, O(("version", 1), ("handleName", "Data")),
                                bounds(q["x"] if x is None else x, q["y"] if y is None else y, q["w"], q["h"], "Yes", when=when), self.p(param)))

    def value(self, param, x, y, w, h, height, colour, just="horizontallyCentred verticallyCentred", style="Bold", when=None):
        self.items.append(entry(param, "Label", O(("version", 1), ("textStyle", text_style(height, colour, just, style)), ("type", "Value"),
                                                  ("handleName", self.p(param))), bounds(x, y, w, h, when=when, hide=True)))

    def tab(self, number, name, sub=0):
        root = component(self.items, colour="ff0a0726")
        self.items = []
        return O(("version", 1), ("tabName", name), ("fnKeyIndex", number), ("fnKeySubIndex", sub), ("componentDefinition", root), ("qlinkBoundsData", []))


CORNERS = ["Top Left", "Top Right", "Low Left", "Low Right"]
SOUND = ["Shuffle", "Reverse", "Density", "Pitch", "Dynamics", "Repeat", "Tune", "Level", "Pan", "Filter", "Crush", "Delay", "Reverb"]
MIXER = ["T1 Level", "T2 Level", "T3 Level", "T4 Level", "Output", "Swing", "Evolve", "Delay Fdbk", "Verb Size"]


def lane(g, track, row):
    """One loop on row `row`: its name, its bar, 16 slices, Keep and Mute."""
    y = 86 + row * 84
    g.value("Loop Text %d" % (track + 1), 24, y + 2, 166, 38, 36, WHITE, "left verticallyCentred")
    g.value("Bar Text %d" % (track + 1), 68, y + 38, 124, 34, 32, SOFT, "left verticallyCentred", "SemiBold")
    for s in range(16):
        x = 204 + s * 50 + (s >> 2) * 6
        g.follow("slice", "Slice Colour %d" % (track * 16 + s + 1), x, y)
        g.follow("wave", "Slice Shape %d" % (track * 16 + s + 1), x, y)
    g.picture("muted", [g.when(1, 2, "T%d Mute" % (track + 1))], y=y)
    g.switch("keep%d" % row, "T%d Keep" % (track + 1))
    g.switch("mute%d" % row, "T%d Mute" % (track + 1))


def tabs(g):
    left, right = "left verticallyCentred", "right verticallyCentred"
    # REMIX
    g.picture("bg_remix")
    g.follow("playhead", "Playhead")
    for t in range(4):
        lane(g, t, t)
    for i in range(12):
        g.pick("remix%d" % i, "Variation", i, 12)
    for name, x in (("Wild", 812), ("Evolve", 1042)):
        g.value(name, x + 118, 430, 90, 40, 40, WHITE, right)
        g.slide(name.lower(), name, "Horizontal")
    g.press("new", "New Remixes")
    g.press("back", "Last Remixes")
    g.go("to_pads", 1)
    yield g.tab(0, "REMIX")
    # LOOP 1 to 4
    for t in range(4):
        g.picture("bg_loop%d" % (t + 1))
        g.follow("playhead", "Playhead")
        lane(g, t, 0)
        for i, name in enumerate(SOUND):
            x, w = (16 + i * 102, 102) if i < 6 else (640 + (i - 6) * 89, 89)
            g.slide("knob%d" % i, "T%d %s" % (t + 1, name), "Vertical")
            g.value("T%d %s" % (t + 1, name), x, 436, w, 36, 34, WHITE)
        for s in range(4):
            g.picture("picked", [g.when(s, 4, "T%d Loop" % (t + 1))], 30 + s * 184)
            g.value("Slot Text %d" % (t * 4 + s + 1), 34 + s * 184, 530, 170, 72, 38, WHITE)
        for s in range(4):
            g.pick("pick%d" % s, "T%d Loop" % (t + 1), s, 4)
            g.pick("bars%d" % s, "T%d Bars" % (t + 1), s, 4)
        yield g.tab(1 + t, "LOOP %d" % (t + 1))
    # LOAD
    g.picture("bg_load")
    g.press("up", "Folder Up")
    g.value("Path Text", 134, 12, 440, 52, 40, WHITE, left)
    g.follow("star", "Folder Starred")
    g.press("star_tap", "Star Folder")
    for r in range(6):
        y = 76 + r * 79
        g.picture("row_chosen", [g.when(3, 4, "Row Icon %d" % (r + 1))], y=y)
        g.follow("row_icon", "Row Icon %d" % (r + 1), y=y + 6)
        g.value("Row Text %d" % (r + 1), 92, y + 4, 540, 64, 46, WHITE, left)
        g.press("row%d" % r, "Row %d" % (r + 1))
    g.press("list_back", "List Back")
    g.press("list_more", "List More")
    for t in range(4):
        for s in range(4):
            x, y = 718 + s * 138, 76 + t * 98
            g.picture("now", [g.when(s, 4, "T%d Loop" % (t + 1))], x, y)
            g.value("Slot Text %d" % (t * 4 + s + 1), x + 4, y + 8, 124, 76, 33, WHITE)
            g.press("slot%d_%d" % (t, s), "Load Slot %d" % (t * 4 + s + 1))
    g.switch("listen", "Audition")
    g.switch("auto", "Auto Bars")
    yield g.tab(5, "LOAD")
    # MIX
    g.picture("bg_mix")
    for i, name in enumerate(MIXER):
        g.slide("mix%d" % i, name, "Vertical")
        g.value(name, 16 + i * 139, 362, 133, 42, 40, WHITE)
    for i in range(6):
        g.pick("echo%d" % i, "Delay Time", i, 6)
    for i in range(2):
        g.pick("play%d" % i, "Play Mode", i, 2)
        g.pick("sync%d" % i, "Loop Sync", i, 2)
    yield g.tab(6, "MIX")
    # PADS
    g.picture("bg_pads")
    g.follow("playhead", "Playhead", x=440)
    for c in range(64):
        s, y = c % 16, 86 + (c // 16) * 84
        x = 444 + s * 50 + (s >> 2) * 6
        g.follow("slice", "Slice Colour %d" % (c + 1), x, y)
        g.follow("wave", "Slice Shape %d" % (c + 1), x, y)
    g.follow("pad", "Pad Corner")
    for c, name in enumerate(CORNERS):
        q = g.pics["twist"]
        g.slide("twist", name, "Vertical", g.pics["pad"]["x"] + (c % 2) * q["w"], g.pics["pad"]["y"] + (c // 2) * q["h"], "menu overlay")
    g.switch("pads", "MPCe Pads")
    for i, name in enumerate(("hit", "slide")):
        g.pick(name, "Pad Style", i, 2)
    for i, name in enumerate(("Pad X", "Pad Y", "Pad Press")):
        g.value(name, 1160, 437 + i * 33, 90, 34, 32, WHITE, right)
    g.go("to_mpe", 3)
    g.go("to_cables", 2)
    yield g.tab(0, "PADS", 1)
    # CABLES
    g.picture("bg_cables")
    for i in range(6):
        x, y = 14 + i // 3 * 634, 76 + i % 3 * 134
        f, to, amount = ("Cable %d %s" % (i + 1, n) for n in ("From", "To", "Amount"))
        ends = ["NonZero/" + g.p(f), "NonZero/" + g.p(to)]
        g.slide("source", f, "Vertical", x + 14, y + 6, "menu overlay")
        g.slide("target", to, "Vertical", x + 516, y + 6, "menu overlay")
        g.slide("cable", amount, "Horizontal", x + 112, y + 10, when=ends)
        g.value(f, x + 16, y + 90, 210, 36, 30, WHITE, left, "SemiBold")
        g.value(to, x + 442, y + 90, 160, 36, 30, WHITE, right, "SemiBold")
        g.value(amount, x + 239, y + 90, 140, 36, 34, WHITE, when=ends)
    for l in range(2):
        g.slide("shape", "LFO %d Shape" % (l + 1), "Vertical", 150 + l * 634, 496, "menu overlay")
        g.slide("rate", "LFO %d Rate" % (l + 1), "Vertical", 390 + l * 634, 496, "menu overlay")
    g.go("from_cables", 1)
    yield g.tab(0, "CABLES", 2)


# The Q-Links, top row of knobs first. On an MPC with four knobs the top row comes up first.
QLINKS = ([["Variation", "Wild", "Evolve", "Swing", "T1 Shuffle", "T2 Shuffle", "T3 Shuffle", "T4 Shuffle",
            "T1 Level", "T2 Level", "T3 Level", "T4 Level", "T1 Repeat", "T2 Repeat", "T3 Repeat", "T4 Repeat"]]
          + [["T%d %s" % (t, n) for n in SOUND[:6] + ["Loop", "Bars"] + SOUND[6:]] + ["Wild"] for t in range(1, 5)]
          + [["File", "Audition", "Auto Bars", None, "T1 Loop", "T2 Loop", "T3 Loop", "T4 Loop", "T1 Bars", "T2 Bars", "T3 Bars", "T4 Bars"],
             MIXER[:4] + ["Output", "Swing", "Evolve", None, "Delay Fdbk", "Verb Size", "Delay Time", None, "Play Mode", "Loop Sync"]])
SECOND = [(2, CORNERS[:2] + ["MPCe Pads", "Pad Style"] + CORNERS[2:]),
          (3, ["Cable %d %s" % (r + c, n) for r in (1, 2, 3) for c in (0, 3) for n in ("From", "Amount")] + ["LFO 1 Shape", "LFO 1 Rate", "LFO 2 Shape", "LFO 2 Rate"])]
KNOB_ORDER = [13, 14, 15, 16, 9, 10, 11, 12, 5, 6, 7, 8, 1, 2, 3, 4]


def knobs(index, names):
    at = dict(zip(KNOB_ORDER, names))
    return O(*[("Q-Link %d" % n, index[at[n]] if at.get(n) else -1) for n in range(1, 17)])


def main():
    params_path = os.path.join(PROJECT, "build", "params.json")
    if not os.path.exists(params_path):
        sys.exit("build/params.json not found: run  python tools/build.py <project> --target native  first")
    params = json.load(open(params_path))["params"]
    layout = json.load(open(os.path.join(HERE, "layout.json")))
    g = Pages(params, layout)
    pages = list(tabs(g))
    steps = {"Variation": ["Original"] + ["Remix %d" % i for i in range(1, 12)], "Delay Time": ["1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2"],
             "Play Mode": ["With the MPC", "While a pad is held"], "Loop Sync": ["Keep the pitch", "Pitch follows tempo"],
             "Audition": ["Off", "On"], "Auto Bars": ["Off", "On"]}
    for t in range(1, 5):
        steps["T%d Loop" % t] = ["Loop %d" % i for i in range(1, 5)]
        steps["T%d Bars" % t] = ["1 bar", "2 bars", "4 bars", "8 bars"]
    for p in params:
        if p["index"] >= g.index["MPCe Pads"] and p["kind"] in ("choice", "bool") and not p["name"].startswith("MPE"):
            steps[p["name"]] = p["choices"]
    info = lambda: O(("version", 1), ("type", "CompleteDescription"))
    tui = O(("pageData", O(("version", 1),
                           ("componentDefinitions", O(("version", 2), ("importFiles", []),
                                                      ("localComponentDefinitions", [O(("key", k), ("value", v)) for k, v in g.defs]))),
                           ("replacementStrings", [O(("key", g.p(n)), ("value", steps[n])) for n in sorted(steps, key=g.index.get)]),
                           ("info", info()), ("tabs", pages))))
    ql = O(("version", 4), ("info", info()),
           ("Screen Mode Q-Links", O(("version", 4), ("map", [O(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                                                               ("Q-Links", knobs(g.index, n))) for i, n in enumerate(QLINKS)]
                                                              + [O(("Tab", 1), ("SubTab", t), ("Bank Direction", "RowTopDown"), ("Q-Links", knobs(g.index, n))) for t, n in SECOND]))),
           ("Program Mode Q-Links", knobs(g.index, QLINKS[0])))
    dest = os.path.join(PROJECT, "skins")
    shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "images"), dest)
    open(os.path.join(dest, "TUI.json"), "w").write(dump_pairs(tui) + "\n")
    open(os.path.join(dest, "Q-Links.json"), "w").write(dump_pairs(ql) + "\n")
    print("skins written to", dest)


if __name__ == "__main__":
    main()
