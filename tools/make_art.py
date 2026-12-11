#!/usr/bin/env python3
"""Draws Loop Shifter's store / browser artwork as SVG and renders PNGs.

    python3 tools/make_art.py            # needs rsvg-convert and the Inter font

Outputs
  previews/mpc-browser-tile.png       270x110  MPC Sounds > INSTRUMENTS tile
  mpc/Plugin Skins/browser_images/soundsmode.png   (same tile, where MPC OS looks for it)
  previews/catalog-screenshot.png     1280x628 OpenMPC catalog / Plugin Manager card
  previews/browser-preview.png        1280x628 the built-in file browser
  previews/banner.png                 1280x640 GitHub social preview / README header

The UI images are drawn from the editor's layout and colours (Source/ui/Theme.h),
not captured from hardware.
"""
import math, os, random, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BG, PANEL, CELL = "#101014", "#1a1a21", "#262630"
TEXT, DIM = "#eeeef5", "#8a8a9a"
PINK, CYAN, FOLDER, REV, STUT = "#ff5fd2", "#5ff3ff", "#ffc75f", "#8f7bff", "#ffa04d"
FONT = "Inter Display, Inter, DejaVu Sans, sans-serif"


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def text(x, y, s, size, fill=TEXT, weight=400, anchor="start", extra=""):
    return (f'<text x="{x}" y="{y}" font-family="{FONT}" font-size="{size}" font-weight="{weight}" '
            f'fill="{fill}" text-anchor="{anchor}" {extra}>{esc(s)}</text>')


def rect(x, y, w, h, fill, r=0, extra=""):
    return f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{r}" fill="{fill}" {extra}/>'


def defs():
    return f'''<defs>
  <linearGradient id="brand" x1="0" y1="0" x2="1" y2="0">
    <stop offset="0" stop-color="{PINK}"/><stop offset="1" stop-color="{CYAN}"/>
  </linearGradient>
  <linearGradient id="fade" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="{BG}" stop-opacity="0"/><stop offset="1" stop-color="{BG}" stop-opacity="0.95"/>
  </linearGradient>
  <radialGradient id="glow" cx="0.5" cy="0.5" r="0.5">
    <stop offset="0" stop-color="{PINK}" stop-opacity="0.35"/><stop offset="1" stop-color="{PINK}" stop-opacity="0"/>
  </radialGradient>
</defs>'''


def wave_peaks(n, seed):
    """Deterministic loop-like envelope: kicks on the beat, hats between."""
    rnd = random.Random(seed)
    out = []
    for i in range(n):
        beat = (i % (n // 8)) / (n // 8)
        v = 0.25 + 0.75 * math.exp(-beat * 6) + 0.15 * rnd.random()
        out.append(min(1.0, v))
    return out


def slice_blocks(x, y, w, h, slices, order, colours, gap=3, offsets=None, radius=3):
    """Draws a loop's waveform cut into slices, each slice moved to its new step."""
    peaks = wave_peaks(slices * 12, 11)
    per = len(peaks) // slices
    cw = (w - gap * (slices - 1)) / slices
    parts = []
    for step, src in enumerate(order):
        cx = x + step * (cw + gap)
        dy = offsets[step] if offsets else 0
        col = colours[src % len(colours)]
        parts.append(rect(cx, y + dy, cw, h, CELL, radius))
        seg = peaks[src * per:(src + 1) * per]
        bw = cw / len(seg)
        for k, p in enumerate(seg):
            bh = p * (h - 8)
            parts.append(rect(cx + k * bw + bw * 0.15, y + dy + (h - bh) / 2, bw * 0.7, bh, col, 1))
    return "".join(parts)


def svg(w, h, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
            f'{defs()}{body}</svg>')


def render(svg_text, out_png, w, h):
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    tmp = out_png[:-4] + ".svg"
    with open(tmp, "w") as f:
        f.write(svg_text)
    subprocess.run(["rsvg-convert", "-w", str(w), "-h", str(h), tmp, "-o", out_png], check=True)
    os.remove(tmp)


# --------------------------------------------------------------------- tile
def tile():
    W, H = 270, 110
    order = [0, 5, 2, 9, 4, 1, 14, 7, 8, 3, 10, 15, 12, 6, 13, 11]
    offs = [0, -6, 4, -10, 2, 8, -4, 6, -8, 3, -2, 9, -6, 5, -9, 1]
    b = rect(0, 0, W, H, BG)
    b += f'<ellipse cx="60" cy="10" rx="160" ry="70" fill="url(#glow)"/>'
    b += slice_blocks(10, 18, W - 20, 34, 16, order, [PINK, CYAN, PINK, "#c77dff"], gap=2, offsets=offs, radius=2)
    b += rect(0, 46, W, 64, "url(#fade)")
    b += text(12, 86, "LOOP SHIFTER", 27, "url(#brand)", 900, extra='letter-spacing="0.5"')
    b += text(13, 101, "ECHOSCAPE  ·  SLICE SHUFFLER", 9.5, DIM, 700, extra='letter-spacing="1.6"')
    return svg(W, H, b)


# ------------------------------------------------------------- UI screenshot
TRACKS = [
    ("Chiptune Arp 140bpm", 16, 2, 0.6),
    ("Slushwave Keys Loop", 16, 4, 0.35),
    ("PlugnB Guitar 92bpm", 8, 2, 0.8),
    ("Hyperpop Drums 160", 32, 1, 0.5),
]


def knob(cx, cy, r, value, label):
    a0, a1 = math.radians(135), math.radians(135 + 270 * value)
    def pt(a, rr): return cx + rr * math.cos(a), cy + rr * math.sin(a)
    sx, sy = pt(math.radians(135), r)
    ex, ey = pt(math.radians(405), r)
    vx, vy = pt(a1, r)
    large = 1 if 270 * value > 180 else 0
    s = f'<path d="M{sx:.1f},{sy:.1f} A{r},{r} 0 1 1 {ex:.1f},{ey:.1f}" stroke="{CELL}" stroke-width="5" fill="none" stroke-linecap="round"/>'
    if value > 0.01:
        s += f'<path d="M{sx:.1f},{sy:.1f} A{r},{r} 0 {large} 1 {vx:.1f},{vy:.1f}" stroke="{PINK}" stroke-width="5" fill="none" stroke-linecap="round"/>'
    tx, ty = pt(a1, r - 9)
    s += f'<line x1="{cx}" y1="{cy}" x2="{tx:.1f}" y2="{ty:.1f}" stroke="{CYAN}" stroke-width="3" stroke-linecap="round"/>'
    s += text(cx, cy + r + 16, label, 11, DIM, 500, "middle")
    return s


def button(x, y, w, h, label, fill=CELL, col=TEXT, size=13, weight=600):
    return rect(x, y, w, h, fill, 6) + text(x + w / 2, y + h / 2 + size * 0.36, label, size, col, weight, "middle")


def strip(x, y, w, h, idx, name, slices, bars, amount, playing):
    rnd = random.Random(idx * 31 + 3)
    s = rect(x, y, w, h, PANEL, 8)
    s += text(x + 20, y + 30, str(idx + 1), 22, PINK if idx % 2 == 0 else CYAN, 800, "middle")
    s += button(x + 38, y + 10, w - 38 - 100, 28, name, CELL, TEXT, 13, 500)
    s += button(x + w - 92, y + 10, 82, 28, "Browse")
    # grid
    gx, gy = x + 10, y + 46
    gw = w - 10 - 470 - 10
    gh = h - 46 - 10
    cols = min(slices, 16)
    rows = (slices + cols - 1) // cols
    cw, ch = gw / cols, gh / rows
    order = list(range(slices))
    for i in range(slices):
        if rnd.random() < amount:
            order[i] = rnd.randrange(slices)
    for i in range(slices):
        cx, cy = gx + (i % cols) * cw + 2, gy + (i // cols) * ch + 2
        moved = order[i] != i
        fill = PINK if i == playing else ("#30303b" if moved else CELL)
        s += rect(cx, cy, cw - 4, ch - 4, fill, 4)
        if i % 4 == 0 and i != playing:
            s += rect(cx, cy, 2, ch - 4, DIM, 0, 'opacity="0.4"')
        flag = rnd.random()
        if flag < 0.18 and i != playing:
            s += rect(cx, cy + ch - 9, (cw - 4) / 2, 5, REV)
        elif flag < 0.33 and i != playing:
            s += rect(cx + (cw - 4) / 2, cy + ch - 9, (cw - 4) / 2, 5, STUT)
        tcol = BG if i == playing else TEXT
        s += text(cx + (cw - 4) / 2, cy + (ch - 4) / 2 + 5, str(order[i] + 1), min(15, ch * 0.4), tcol, 700 if moved else 500, "middle")
    # controls
    cx0 = x + w - 470
    bw = 470 / 4
    for k, (lab, f, c) in enumerate([("Shuffle", "#7a2a66", TEXT), ("Scramble", CELL, TEXT), ("Reset", CELL, TEXT)]):
        s += button(cx0 + 6 + k * bw, y + 48, bw - 12, 30, lab, f, c)
    s += rect(cx0 + 6 + 3 * bw + 4, y + 55, 16, 16, CELL, 3) + text(cx0 + 6 + 3 * bw + 28, y + 68, "Mute", 13, TEXT, 500)
    kw = 470 / 7
    ky = y + 92
    for k, (lab, val) in enumerate([("Slices", str(slices)), ("Bars", str(bars))]):
        bx = cx0 + k * kw + 6
        s += text(bx + 2, ky + 2, lab, 11, DIM, 500)
        s += rect(bx, ky + 8, kw - 12, 26, CELL, 5) + text(bx + 10, ky + 26, val, 13, TEXT, 600)
        s += f'<path d="M{bx + kw - 26},{ky + 18} l5,6 l5,-6" stroke="{DIM}" stroke-width="2" fill="none"/>'
    vals = [("Amount", amount), ("Reverse", 0.2 + 0.1 * idx), ("Stutter", 0.3 - 0.05 * idx), ("Level", 0.55), ("Pan", 0.5)]
    for k, (lab, v) in enumerate(vals):
        s += knob(cx0 + (k + 2) * kw + kw / 2, ky + 18, 15, v, lab)
    return s


def ui_screenshot():
    W, H = 1280, 628
    b = rect(0, 0, W, H, BG)
    b += text(18, 36, "LOOP SHIFTER", 24, PINK, 800)
    b += text(205, 35, "ECHOSCAPE", 13, DIM, 600, extra='letter-spacing="1"')
    b += text(W - 580, 35, "Grid: drag = change slice, tap = FX", 13, DIM, 400)
    b += text(W - 318, 35, "Master", 13, DIM, 400)
    b += rect(W - 262, 25, 150, 6, CELL, 3) + rect(W - 262, 25, 112, 6, PINK, 3)
    b += f'<circle cx="{W - 150}" cy="28" r="8" fill="{CYAN}"/>'
    b += button(W - 98, 12, 86, 32, "Browse Files")
    top, sh = 54, (H - 54 - 8) / 4
    playing = [6, 6, 3, 13]
    for i, (name, slices, bars, amt) in enumerate(TRACKS):
        b += strip(10, top + i * sh + 3, W - 20, sh - 6, i, name, slices, bars, amt, playing[i])
    return svg(W, H, b)


# ------------------------------------------------------------ browser preview
def wave_icon(x, y, h):
    s = ""
    for i in range(6):
        bh = h * (0.3 + 0.7 * abs(math.sin(i * 1.7 + 0.6)))
        s += rect(x + i * 4, y + (h - bh) / 2, 2.5, bh, CYAN)
    return s


def folder_icon(x, y, h):
    return rect(x, y + 3, 24, h - 3, FOLDER, 2) + rect(x, y, 10, 5, FOLDER, 1.5)


def browser_preview():
    W, H = 1280, 628
    b = rect(0, 0, W, H, BG)
    b += rect(0, 52, 170, H - 112, "#1e1e26")
    # top bar
    b += button(8, 10, 70, 34, "Back") + button(84, 10, 70, 34, "Up")
    b += text(166, 33, "Internal / Samples / Loops / Slushwave", 16, TEXT, 700)
    b += rect(W - 396, 10, 300, 34, CELL, 6) + text(W - 384, 32, "Search this drive...", 16, DIM, 400)
    b += button(W - 88, 10, 80, 34, "Close")
    # sidebar
    b += text(12, 70, "DRIVES", 12, DIM, 700)
    y = 80
    for lab, active in [("Internal", True), ("Internal SD", False), ("MY USB", False)]:
        b += button(8, y, 154, 40, lab, "#7a2a66" if active else CELL)
        y += 44
    y += 12
    for lab in ["Favourites", "Recent"]:
        b += button(8, y, 154, 40, lab); y += 44
    y += 8
    b += button(8, y, 154, 34, "Rescan"); y += 40
    b += rect(10, y + 7, 16, 16, CELL, 3) + text(34, y + 20, "All files", 13, TEXT, 500)
    # list
    rows = [
        (True, "Ambient Pads", ">"), (True, "Melodic", ">"),
        (False, "Dreamy Keys Loop 140bpm.wav", "1.8 MB"), (False, "Dreamy Pad Swell.wav", "2.4 MB"),
        (False, "Glass Bells Chop 128bpm.aif", "1.1 MB"), (False, "Lofi Arp Loop 140bpm.wav", "1.6 MB"),
        (False, "Slushwave Keys Loop.flac", "* 3.0 MB"), (False, "Tape Choir 90bpm.wav", "2.2 MB"),
        (False, "Vapor Lead 140bpm.mp3", "640 KB"), (False, "Wobble Chords 2.wav", "1.4 MB"),
        (False, "Wobble Chords 10.wav", "1.4 MB"),
    ]
    lx, lw, ly, rh = 176, W - 182, 52, 44
    for i, (folder, name, right) in enumerate(rows):
        yy = ly + i * rh
        if yy + rh > H - 60: break
        sel = i == 2
        b += rect(lx, yy, lw, rh, "#5a2a52" if sel else (PANEL if i % 2 else "#1d1d24"))
        b += folder_icon(lx + 10, yy + 11, 22) if folder else wave_icon(lx + 10, yy + 11, 22)
        b += text(lx + 44, yy + 28, name, 17, TEXT, 400)
        b += text(lx + lw - 12, yy + 27, right, 14, DIM, 400, "end")
    # bottom bar
    by = H - 52
    b += button(8, by, 90, 44, "Stop", CELL) + button(104, by, 76, 44, "+ Fav")
    b += rect(192, by + 14, 16, 16, PINK, 3) + text(216, by + 27, "Auto-preview", 13, TEXT, 500)
    b += text(330, by + 27, "Dreamy Keys Loop 140bpm.wav   1.8 MB", 13, DIM, 400)
    b += text(W - 322, by + 27, "Load to track:", 13, DIM, 500, "end")
    for k in range(4):
        b += button(W - 312 + k * 48, by, 44, 44, str(k + 1), PINK if k == 1 else CELL, BG if k == 1 else TEXT, 15, 700)
    b += button(W - 118, by, 110, 44, "Load", "#b3428f")
    return svg(W, H, b)


# ------------------------------------------------------------------- banner
def banner():
    W, H = 1280, 640
    order = [0, 5, 2, 9, 4, 1, 14, 7, 8, 3, 10, 15, 12, 6, 13, 11]
    offs = [0, -30, 18, -44, 10, 36, -18, 26, -38, 14, -8, 40, -26, 22, -40, 6]
    b = rect(0, 0, W, H, BG)
    b += f'<ellipse cx="300" cy="120" rx="620" ry="320" fill="url(#glow)"/>'
    b += slice_blocks(70, 150, W - 140, 150, 16, order, [PINK, CYAN, PINK, "#c77dff"], gap=8, offsets=offs, radius=8)
    b += rect(0, 300, W, 340, "url(#fade)")
    b += text(70, 440, "LOOP SHIFTER", 112, "url(#brand)", 900, extra='letter-spacing="2"')
    b += text(74, 492, "4-track slice shuffler for MPC standalone", 30, TEXT, 600)
    b += text(74, 540, "ECHOSCAPE  ·  v2.0  ·  built-in file browser", 20, DIM, 700, extra='letter-spacing="2"')
    return svg(W, H, b)


def main():
    pv = os.path.join(ROOT, "previews")
    render(tile(), os.path.join(pv, "mpc-browser-tile.png"), 270, 110)
    skin = os.path.join(ROOT, "mpc", "Plugin Skins", "browser_images")
    os.makedirs(skin, exist_ok=True)
    shutil.copy(os.path.join(pv, "mpc-browser-tile.png"), os.path.join(skin, "soundsmode.png"))
    render(ui_screenshot(), os.path.join(pv, "catalog-screenshot.png"), 1280, 628)
    render(browser_preview(), os.path.join(pv, "browser-preview.png"), 1280, 628)
    render(banner(), os.path.join(pv, "banner.png"), 1280, 640)
    print("artwork written to previews/ and mpc/Plugin Skins/browser_images/")


if __name__ == "__main__":
    sys.exit(main())
