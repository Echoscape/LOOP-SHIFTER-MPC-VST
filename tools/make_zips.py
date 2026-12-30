#!/usr/bin/env python3
"""Splits the finished build into one zip per MPC generation, in releases/."""
import json, os, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "ECHOSCAPE - VST - Loop Shifter"
BUILD, OUT = os.path.join(ROOT, "build", NAME), os.path.join(ROOT, "releases")
GENERATIONS = {
    "Gen1": ("arm32", "file64", "MPC Live, Live II, One, One+, X, X SE, Key 61, Key 37 and Force (32-bit)"),
    "Gen2": ("arm64", "file32", "MPC Live III, MPC XL and later 64-bit MPCs"),
}
INSTALL = """ECHOSCAPE Loop Shifter {version} - MPC standalone, {gen}
============================================================

For: {models}

Needs MPC OS 3.10.1 or later with External Plugin Support turned on:
  Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support.

Install
  1. Unzip.
  2. Copy the folder "{name}" into a folder named "VST2 Plugins"
     at the top of your MPC's drive (internal drive, SD card or USB stick). Create the folder if needed.
     Updating? Delete the old "{name}" folder first.
  3. Restart the MPC, then load Loop Shifter on a plugin track and press play.

Play
  REMIX   Your four loops, drawn as 16 coloured slices each. Colours run from cyan to pink when a loop plays in order;
          a remix mixes them up. Tap 1 to 11 (or pads C# to B) for a remix, ORIGINAL (pad C) for the loops as they are.
          NEW REMIXES makes 11 more, GO BACK returns to the last ones. WILD sets how far they go.
          KEEP leaves one loop as it was while the others are remixed.
  PADS    (the PADS button on REMIX, or press REMIX again) Turn on MPCe PADS here and MPE for the track. Then hold a pad:
          its note picks the remix, its corner shuffles, repeats, reverses or thins it out until you let go.
          HIT keeps the corner you strike, SLIDE blends as your finger moves. Double-tap a corner to give it another twist.
  CABLES  (press REMIX a third time) Six cables from a source (LFOs, bar, drum beat, pads, mod wheel) to a target.
          Double-tap the squares to choose, drag the cable for how much. Everything starts unplugged.
  LOOP n  How one loop is remixed, how it sounds, which of its four loops plays and how long that is.
  LOAD    Tap through your drives to a WAV, then tap the slot it should go in.
  MIX     Levels, swing, echo and reverb.
  Projects made with 2.1 and 2.2 open as they were.

ECHOSCAPE - https://www.thumpermusic.us
"""

version = json.load(open(os.path.join(BUILD, "plugin.json")))["version"]
for gen, (arch, drop, models) in GENERATIONS.items():
    path = os.path.join(OUT, "Loop_Shifter_%s_MPC_%s_%s.zip" % (version, gen, "32bit" if arch == "arm32" else "64bit"))
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for folder, _, files in os.walk(BUILD):
            for f in sorted(files):
                full = os.path.join(folder, f)
                rel = os.path.join(NAME, os.path.relpath(full, BUILD))
                if f.endswith(".so") and arch not in f:
                    continue
                if rel == os.path.join(NAME, "plugin.json"):
                    info = json.load(open(full))
                    info.pop(drop, None)
                    z.writestr(rel, json.dumps(info, indent=2))
                else:
                    z.write(full, rel)
        z.writestr("INSTALL.txt", INSTALL.format(version=version, gen=gen, models=models, name=NAME))
    print(os.path.basename(path), "%.1f MB" % (os.path.getsize(path) / 1e6))
