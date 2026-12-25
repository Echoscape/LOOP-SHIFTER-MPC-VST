![Loop Shifter](previews/banner.png)

# Loop Shifter 2.0 — ECHOSCAPE

A 4-track loop slicer and shuffler for MPC standalone, in the spirit of Loopmix.
Each track chops a loop into 8, 16 or 32 slices, plays them in sync with the MPC's tempo, and
lets you shuffle, scramble, reverse and stutter the slices. Version 2.0 adds a file browser
built in to the plugin, so you can load loops from the MPC's drives without leaving it.

## Previews

![Loop Shifter main screen](previews/catalog-screenshot.png)

![Built-in file browser](previews/browser-preview.png)

These pictures are drawn from the plugin's layout and colours by `tools/make_art.py`. They are
not photos of the hardware, so swap in real MPC screenshots once you have them.

**Audio** (a chiptune arp loop at 140 BPM, played through Loop Shifter's real slice engine):

| Preview | What you hear |
|---|---|
| [00-source-loop.mp3](previews/audio/00-source-loop.mp3) | The 2-bar loop on its own |
| [01-shuffle.mp3](previews/audio/01-shuffle.mp3) | **Shuffle**: Amount 60%, Reverse 20%, Stutter 25% |
| [02-scramble.mp3](previews/audio/02-scramble.mp3) | **Scramble**: every slice once, in a new order |
| [03-reverse-stutter.mp3](previews/audio/03-reverse-stutter.mp3) | Original order with some reverse and stutter steps |
| [04-performance.mp3](previews/audio/04-performance.mp3) | 12 bars of pad presses: original, two shuffles, scramble, 32 slices, back to the original |

To render them again: `g++ -std=c++17 -O2 -ISource tools/render_previews.cpp Source/core/SliceEngine.cpp -o render_previews && ./render_previews previews/audio`
(this writes WAVs, which you can convert to MP3 with ffmpeg).

## Finding it on the MPC

<img src="previews/mpc-browser-tile.png" width="270" alt="MPC browser tile">

- **MPC browser and search:** MPC OS shows a 270×110 tile for the plugin in **Sounds > INSTRUMENTS**
  when the plugin's folder contains `Plugin Skins/browser_images/soundsmode.png`. That file is in
  [`mpc/`](mpc/). The tile also needs a Default preset before tapping it opens the plugin; see
  [`mpc/README.md`](mpc/README.md).
- **OpenMPC Plugin Manager:** each catalog card shows the entry's `screenshot`, at 1280×628.
  [`catalog/loop-shifter.json`](catalog/loop-shifter.json) is a draft entry that points at
  `previews/catalog-screenshot.png`. To be listed, open a pull request adding it as
  `catalog/plugins/loop-shifter.json` to
  [open-mpc/mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins), after publishing a
  release zip that matches `asset_pattern`. The catalog only takes plugins whose source is public,
  and the screenshot link only works once this repo is public.

## The file browser

Tap a track's name (or **Browse**) to open it. It shows the same drives the MPC's own browser shows.

- **Drives:** every drive mounted under `/media` is listed: internal storage, the internal
  SD card, and any USB stick or SD card you plug in. Tap **Rescan** after plugging a drive in.
  The internal drive is labelled "Internal". Other drives keep their volume name, like they do on the MPC.
- **Navigating:** tap a folder to open it (one tap, like the MPC). **Up** goes to the parent
  folder but never above the drive. **Back** goes to the last folder you were in. On a keyboard,
  Backspace goes up, Enter loads and Space previews.
- **Preview:** with **Auto-preview** on, tapping a file plays it. **Preview/Stop** does it by hand.
  The preview has its own level parameter.
- **Load to track 1–4:** pick a track, then double-tap a file or press **Load**.
- **Search:** type in the search box to search the whole current drive, including subfolders.
  Every word has to match, so "dreamy loop" finds "Dreamy Keys Loop.flac". Results show which folder each file is in.
- **Favourites / Recent:** **+ Fav** stars the selected file, or the current folder if nothing is
  selected. Recent lists the last 30 loops you loaded. Both are saved, along with the last folder you were in.
- **File types:** WAV, AIFF, FLAC, OGG and MP3. Hidden and system files (like `.Trash`) are not shown.
  Tick **All files** to see everything.
- **Recall:** each track's file path and slice pattern are saved with your MPC project. If a file
  has moved, the track says "Missing: name". Tap it to find the file again.
- On a computer you can also drag files onto a track.

## Playing it

| Control | What it does |
|---|---|
| Step grid | Drag a cell up or down to change which slice it plays. Tap it to cycle the step FX: reverse, stutter, both, mute, none |
| Shuffle | Swaps random steps for random slices (how many depends on **Amount**), and rolls reverse/stutter using **Reverse** and **Stutter** |
| Scramble | Plays every slice exactly once, in a new order |
| Reset | Goes back to the original order |
| Slices / Bars | How many slices, and how long the loop is. Bars is guessed when you load a loop |

**MIDI from MPC pads:** notes 36–39 (C1–D#1) shuffle tracks 1–4. Notes 40–43 (E1–G1) reset them.
Each track also has a **Shuffle Trigger** parameter that you can put on a Q-Link or automate.

Slices play in time with the tempo by changing their pitch (like Loopmix's default mode). When the
MPC transport is stopped, the plugin is silent except for the browser preview.

## Building

```bash
git clone https://github.com/juce-framework/JUCE.git     # JUCE 7 or 8
cmake -S . -B build -DJUCE_DIR=./JUCE -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

That build makes the desktop VST3 and Standalone versions.

**For the MPC itself:** MPC OS standalone loads **VST2** plugins (the VST2 interface in Akai's MPC
Plugin SDK), not VST3. Point `LS_VST2_SDK` at the VST2 headers and cross-compile for the MPC's CPU
(aarch64 for the MPC Live 3 and other Gen2 models):

```bash
cmake -S . -B build-mpc -DJUCE_DIR=./JUCE -DLS_VST2_SDK=<path to VST2 headers> \
      -DCMAKE_TOOLCHAIN_FILE=<MPC aarch64 toolchain> -DCMAKE_BUILD_TYPE=Release
cmake --build build-mpc --target LoopShifter_VST
```

Open MPC's release workflow can then package the plugin into the `-mpc-aarch64.zip` that the
Plugin Manager installs. Its docs say to build against glibc 2.31 so the plugin loads on older MPC OS versions too.

The browser and slice engine don't need JUCE, and they have unit tests:

```bash
cmake -S . -B build-tests -DLS_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests
```

## Things to check on the hardware

- **Drive names:** the internal drive is labelled using the mount names `az01-internal` and
  `az01-internal-sd`. These names have not been checked on a current MPC OS version. If they are
  different, drives still show up, just under their raw folder names. You can change the labels in
  `BrowserModel::labelForDrive`, or add fixed folders with `configureDrives(...)`.
- **Saved settings:** favourites go in the plugin's app-data folder. If that folder is read-only on
  the MPC, they are saved to `ECHOSCAPE/LoopShifter/` on the first drive that can be written to.
- **Memory:** loops longer than 5 minutes are refused, so the MPC doesn't run low on RAM.

## Project layout

```
Source/core/BrowserModel.*   drives, folders, search, favourites (no JUCE)
Source/core/SliceEngine.*    slice playback and shuffling (no JUCE, safe on the audio thread)
Source/ui/BrowserPanel.*     touch-friendly browser screen
Source/PluginProcessor.*     parameters, loading in the background, preview, saving state
Source/PluginEditor.*        track strips and step grid
tests/core_tests.cpp         58 unit tests
tools/render_previews.cpp    renders the audio previews with the real engine
tools/make_art.py            draws the tile, catalog screenshot, browser preview and banner
previews/                    images and audio previews
mpc/                         files that ship in the MPC plugin folder (browser tile)
catalog/loop-shifter.json    draft OpenMPC catalog entry
```

## Support ECHOSCAPE

If you enjoy this, you can support ECHOSCAPE and find more music and plugins here:

- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)

## Downloads (version 1.0.0)

- [`ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen1.zip`](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen2.zip`](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit)
- [`ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-CLAP.zip): Windows 64-bit CLAP
- [`ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-VST3.zip): Windows 64-bit VST3

Install: copy the plugin folder from the MPC zip into a `VST2 Plugins` folder at the top of your MPC drive (see INSTALL.txt in each zip).
