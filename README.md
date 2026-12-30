# Loop Shifter 2.3 — ECHOSCAPE

![Loop Shifter](art/browser-tile-270x110.png)

A **4-track loop remixer and sequencer** that runs natively on MPC standalone hardware (MPC OS 3.10.1+, External Plugin Support on).

Each track slices its loop into 16th notes and re-sequences the slices, locked to the MPC's tempo. Amount knobs set how far the remix goes. **12 variations** sit on your pads as remix keys, with C as the untouched loop. Per-track effects and a shared delay and reverb finish it off.

It ships with 16 built-in loops (drums, bass, chords, percussion; 120 BPM, A minor), so it plays straight away. Load any WAV from the MPC's drives into any slot without leaving the plugin. You see all four loops as coloured slices, and what the remix did to them. **Version 2.3 adds MPCe pad corners and a mod matrix.**

## Download

| Zip | For |
|---|---|
| [Loop_Shifter_2.3.0_MPC_Gen1_32bit.zip](releases/Loop_Shifter_2.3.0_MPC_Gen1_32bit.zip) | MPC X / X SE, Live, Live II, One, One+, Key 61, Key 37, Force (32-bit) |
| [Loop_Shifter_2.3.0_MPC_Gen2_64bit.zip](releases/Loop_Shifter_2.3.0_MPC_Gen2_64bit.zip) | MPC Live III, MPC XL (64-bit) |
| [Loop_Shifter_2.1.0_Windows_VST3.zip](releases/Loop_Shifter_2.1.0_Windows_VST3.zip) | 64-bit Windows 10/11 VST3 hosts |
| [Loop_Shifter_2.1.0_CLAP_Windows_Linux.zip](releases/Loop_Shifter_2.1.0_CLAP_Windows_Linux.zip) | 64-bit CLAP hosts on Windows and Linux |

The Windows and Linux downloads are still 2.1.

**MPC:** copy the folder `ECHOSCAPE - VST - Loop Shifter` into `VST2 Plugins` at the top of a USB drive or SD card (or the internal drive), then restart. Needs MPC OS 3.10.1 or later with Preferences > Enhancements (Beta) > **Enable Enhancements** and **External Plugin Support** turned on. It's listed under External Plugins, and with its own tile in Sounds > INSTRUMENTS.
**Windows VST3:** copy `Loop Shifter.vst3` into `C:\Program Files\Common Files\VST3\`. **CLAP:** Windows `C:\Program Files\Common Files\CLAP\`, Linux `~/.clap/`. Copy the whole folder from the zip: the built-in loop folder travels with the plugin.

## Screens

| | |
|---|---|
| ![REMIX](art/screen-remix.png) | ![LOOP 1](art/screen-loop.png) |
| ![PADS](art/screen-pads.png) | ![CABLES](art/screen-cables.png) |
| ![LOAD](art/screen-load.png) | ![MIX](art/screen-mix.png) |

These are drawn from the skin files by `tools/preview.py`, not photographed on an MPC.

## Where it came from

This repo used to hold **Loop Shifter 2.0**, a JUCE build with a full file browser. 2.1 merges the two Loop Shifters into one plugin built with the MPC Plugin SDK:

- **From 1.0 (SDK):** the remix engine, 12 pad variations, Evolve, Remix, Swing, per-track shuffle / reverse / density / pitch / dynamics / ratchets, filter, crush, delay and reverb, 16 built-in loops, and ready-to-install builds for every MPC.
- **From 2.0 (JUCE):** the file browser: the MPC's drives, folder navigation, natural sorting, Favourites, Recent and loaded files saved with the project (`src/BrowserModel.*` is 2.0's browser code), plus the MPC browser tile.
- The 2.0 JUCE source, its previews and its notes are kept on the [`juce-2.0`](../../tree/juce-2.0) branch.
- Not carried over from 2.0 (an MPC plugin screen can't show them): the on-screen step grid, text search, drag and drop, and AIFF / FLAC / OGG / MP3 files (2.1 loads WAV only).

## Quick start

1. Load **Loop Shifter** on a plugin track and press Play on the MPC. The loops play in sync.
2. Tap a remix, **1** to **11**, or play the pads: **C** = Original, **C#** to **B** = remixes 1 to 11 (any octave).
3. Tap **NEW REMIXES** for 11 more. **GO BACK** returns to the ones before.
4. Like one loop as it was? Tap its **KEEP**. Want more or less change? Move **WILD**.

While the MPC is stopped, holding a pad plays the loops from the top, so you can audition.

## Reading the slices

Every loop is a row of 16 slices, one bar at a time.

- **Colour and number** say where in the loop the slice came from. A loop in order runs smoothly from cyan to pink, 1 to 16. A remix breaks the colours up. In loops of 2 bars or more, the numbers start again at each bar.
- **The white shape** is what you hear: tall is loud, a wedge is a hit, a block is a held sound. A wedge facing the other way plays backwards, and two to four small ones are repeats.
- **A yellow arrow** is a pitch jump up or down. **An empty box** is silence.
- The white bar above the rows is the step playing now.

## Pages

**REMIX**: the four loops, the remixes, and

| Control | Does |
|---|---|
| Wild | Scales every loop's remix amounts at once. 50% is the amounts as set on the LOOP pages, 0% is the loops untouched. |
| Evolve | Re-rolls a few steps every bar so the remix keeps drifting |
| New Remixes / Go Back | A new set of 11, or the set before (up to 32 back, while the plugin stays loaded). The set is saved with the project. |
| Keep | This loop plays as it was, whichever remix is on |
| Mute | Silences the loop |

**PADS** (the PADS button on REMIX, or press the REMIX key again): what the four corners of an MPCe pad do. Off until you switch it on.

1. Turn on **MPCe PADS** here, and MPE for the track in the MPC's own settings. Without both the MPC sends no pad position.
2. Hold a pad. Its note picks the remix, as always. The corner you strike twists it until you let go, and the slices on the page show how.
3. **HIT** keeps the corner you strike. **SLIDE** follows your finger: further into a corner is more of it, the middle is none.

| Twist | Does, while the pad is held |
|---|---|
| Shuffle | Nearly every step plays another slice |
| Repeat | Most steps repeat two to four times |
| Reverse | Every slice runs backwards |
| Thin Out | About two thirds of the steps drop out, never the bar's first |
| Octave Up / Octave Down | Every slice an octave higher or lower |
| Freeze | Each loop repeats the slice it was on |
| Original | The loops untouched |
| Nothing | Just the remix |

The first four are the corners as they come; double-tap a corner to change it. A loop on Keep is never twisted.

**CABLES** (press the REMIX key a third time): the mod matrix. Six cables, each from a source to a target; drag a cable for how much, up (pink) or down (cyan).

- **Sources:** LFO 1 and 2, Bar (rises over each bar), Loop 1 Beat (follows the drums, also when loop 1 is muted), Step Random, Pad Press, Pad Left-Right, Pad Up-Down, Mod Wheel.
- **Targets:** Volume, each loop's volume, Tune, Filter, Crush, Echo, Reverb, Wild, Shuffle, Reverse, Density, Repeat.
- For pumping: Loop 1 Beat to Loop 2, dragged down.

With the pads off and nothing plugged in, 2.3 sounds exactly like 2.2.

**LOOP 1 to 4**: one loop each.

| Control | Does |
|---|---|
| Shuffle | Chance that a step plays a different slice |
| Reverse | Chance that a slice plays backwards |
| Density | 100% = every step plays; lower = gaps |
| Pitch | Chance of a jump of +12, −12, +7, −5 or +24 semitones |
| Dynamics | Random step volume |
| Repeat | Chance of ratchets (2–4 retriggers inside a step) |
| Tune / Level / Pan | ±12 semitones, level and pan |
| Filter | Left = low-pass, right = high-pass, centre = off |
| Crush | Bit and sample-rate reduction |
| Delay / Reverb | Send amounts |
| Which loop plays | One of the four loops in this loop's slots |
| Length in bars | 1, 2, 4 or 8. It sets how many slices there are. |

The amounts are chances applied to a fixed random table, so a remix always plays the same way. Turning one *morphs* it rather than randomising it.

**LOAD**: your own WAVs.

1. On the left, tap a place (starred folders, recent, plugin loops, or any drive the MPC has mounted), then folders, until you reach a loop. **UP** goes back a folder, and the star keeps a folder at hand.
2. Tap the loop. With **LISTEN FIRST** on, it plays.
3. Tap the slot it should go in, on the right. It starts playing there. With **AUTO LENGTH** on, its bars are worked out from the file and the tempo.

*Built-in loop* in the list of places puts a slot back as it came.

- The files you load are saved with the project and with plugin presets, and load again when you reopen them. If a file has moved, that slot falls back to its built-in loop.
- Starred folders and recent files are kept in `Loop Shifter Places.txt` in the plugin folder.
- Loops are mixed to mono and capped at 16 s. WAV only (any bit depth and sample rate). Files over 80 MB are skipped.
- All file work happens on a background thread, so browsing and loading never interrupt the audio.

**MIX**: levels, swing, evolve, echo time and amount, reverb size, whether it plays with the MPC or only while a pad is held, and whether loops keep their pitch or follow the tempo.

## Your own loops (built in to the plugin folder)

The LOAD page is the easy way. You can also replace the built-in loops for good: put WAVs at `Content/Loops/Track1/1.wav` … `Track4/4.wav` inside the plugin folder, then restart the MPC. They show up in **Plugin Loops** on the LOAD page too. See `Content/Loops/HOW TO ADD LOOPS.txt`.

## Built-in programs

Fresh Remix · Glitch Hop · Ambient Drift · Lo-Fi Chop · Straight Loops

## Building from source

This repo is an [MPC Plugin SDK](https://github.com/Echoscape/mpc-plugin-builder-sdk) project.

1. Copy this repo's `plugin.json`, `src/`, `skins/`, `Content/` and `assets/` into `plugins/Loop Shifter/` of the SDK.
2. In the SDK folder: `python tools/build.py "plugins/Loop Shifter"`. The first build downloads the compiler.
3. The MPC folder appears in `plugins/Loop Shifter/build/`.

Desktop versions: `ports/vst3.cpp` and `ports/clap.cpp` include the plugin source and the shared wrappers in `ports/common/`; build them with any C++17 compiler against the VST3 or CLAP headers, adding `src/BrowserModel.cpp`.

The touch pages are drawn, not generated: `node skin/art/render.js` draws the pictures (Playwright with Chromium), `python3 skin/build_skins.py` writes `skins/` from them, and `python3 tools/preview.py <folder>` shows the pages. `python3 tools/make_zips.py` packs both MPC zips.

Tests: see the top of [`tests/pages_test.cpp`](tests/pages_test.cpp) and [`tests/browse_test.cpp`](tests/browse_test.cpp).

## Status

- **2.2.0**: new interface. The engine is 2.1's: with a 2.1 project, five programs compared over 4 bars each come out sample for sample the same. A test drives the new pages the way an MPC's screen does, with every tap arriving twice (38 checks, also clean under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer); 2.1's browser test still passes, and host_sim passes 19 of 19. **The new pages have not been run on MPC hardware yet.**
- **2.1.0**: adds the BROWSE page. A browser test drives it like a user would, against a test folder tree: place list, folders, Up, natural sort ("Loop 2" before "Loop 10"), WAV-only lists, Prev/Next wrapping, Audition on/off and following the file, Load into a chosen track and slot, Auto Bars at 44.1 and 48 kHz, Favourites, Recent, and saving and restoring loaded files with a project (including 1.0 projects and moved files). 31 of 31 checks pass, clean under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer.
- host_sim: 19/19 checks with the transport stopped, at block sizes 37/128/512 and 44.1/48 kHz (state save and restore, the parameter-0 quirk, NaN, denormals, clipping). With the transport running there's one expected warning: the loops keep playing after all-notes-off, because Transport mode follows the MPC's play button, not notes.
- 1.0 driven test (8 bars, Orig → Var 1 → Var 3 + pitch → MIDI-selected Var 6 with Remix and ratchets): Orig repeats bar for bar (correlation 0.99), variations repeat exactly and differ from Orig, level stays within about 1.5 dB, no clicks. CPU about 0.7% of one desktop core.
- 1.0 projects open in 2.1 unchanged; the new parameters are added after the old ones.
- The MPC browser tile is in `Plugin Skins/browser_images/`. The 2.0 notes said the MPC only opens a plugin from its tile once it has at least one saved preset: if tapping the tile does nothing, load Loop Shifter from External Plugins once and save a preset called `Default`.
- **Not yet run on MPC hardware.** The MPC's drive paths (`/media/...`) follow what the MPC's own file system uses; tell us if a drive doesn't show up.
- Windows VST3 and CLAP (Windows and Linux) builds use the same engine and browser, starting from your home folder on a computer. In a DAW, Place / Folder / File show the names as their value text; Prev and Next may not move the File knob on screen in every host until you touch it.

## Licence

MIT. The built-in loops are synthesized by the plugin itself, so there are no third-party samples. The reverb is a Freeverb-style design (public-domain algorithm by Jezar at Dreampoint). The browser model (`src/BrowserModel.*`) comes from the Loop Shifter 2.0 JUCE build.

## Also in this repo: Loop Shifter 2 (separate plugin)

[`dist/`](dist/) holds the release zips of **Loop Shifter 2** 1.0.0, a different plugin (a 16-step sequencer per track with step glitch effects and a live glitch override). It installs as its own folder, `ECHOSCAPE - VST - Loop Shifter 2`, so it can sit next to Loop Shifter on the same MPC.

- [MPC Gen1 (32-bit)](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen1.zip) · [MPC Gen2 (64-bit)](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-MPC-Gen2.zip) · [Windows VST3](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-VST3.zip) · [Windows CLAP](dist/ECHOSCAPE-Loop-Shifter-2-v1.0.0-Windows-CLAP.zip)

## Support ECHOSCAPE

If you enjoy this, you can support ECHOSCAPE and find more music and plugins here:

- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)
