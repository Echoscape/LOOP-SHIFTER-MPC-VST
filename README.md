# Loop Shifter 2.1 — ECHOSCAPE

![Loop Shifter](art/browser-tile-270x110.png)

A **4-track loop remixer and sequencer** that runs natively on MPC standalone hardware (MPC OS 3.10.1+, External Plugin Support on).

Each track slices its loop into 16th notes and re-sequences the slices, locked to the MPC's tempo. Amount knobs set how far the remix goes. **12 variations** sit on your pads as remix keys, with C as the untouched loop. Per-track effects and a shared delay and reverb finish it off.

It ships with 16 built-in loops (drums, bass, chords, percussion; 120 BPM, A minor), so it plays straight away. **Version 2.1 adds a file browser inside the plugin**: load any WAV from the MPC's drives into any track's loop slot without leaving the plugin, and audition files before you load them.

## Download

| Zip | For |
|---|---|
| [Loop_Shifter_2.1.0_MPC_Gen1_32bit.zip](releases/Loop_Shifter_2.1.0_MPC_Gen1_32bit.zip) | MPC X / X SE, Live, Live II, One, One+, Key 61, Key 37, Force (32-bit) |
| [Loop_Shifter_2.1.0_MPC_Gen2_64bit.zip](releases/Loop_Shifter_2.1.0_MPC_Gen2_64bit.zip) | MPC Live III, MPC XL (64-bit) |
| [Loop_Shifter_2.1.0_Windows_VST3.zip](releases/Loop_Shifter_2.1.0_Windows_VST3.zip) | 64-bit Windows 10/11 VST3 hosts |
| [Loop_Shifter_2.1.0_CLAP_Windows_Linux.zip](releases/Loop_Shifter_2.1.0_CLAP_Windows_Linux.zip) | 64-bit CLAP hosts on Windows and Linux |

**MPC:** copy the folder `ECHOSCAPE - VST - Loop Shifter` into `VST2 Plugins` at the top of a USB drive or SD card (or the internal drive), then restart. Needs MPC OS 3.10.1 or later with Preferences > Enhancements (Beta) > **Enable Enhancements** and **External Plugin Support** turned on. It's listed under External Plugins, and with its own tile in Sounds > INSTRUMENTS.
**Windows VST3:** copy `Loop Shifter.vst3` into `C:\Program Files\Common Files\VST3\`. **CLAP:** Windows `C:\Program Files\Common Files\CLAP\`, Linux `~/.clap/`. Copy the whole folder from the zip: the built-in loop folder travels with the plugin.

## Screens

| | |
|---|---|
| ![MAIN](art/screen-main.png) | ![BROWSE](art/screen-browse.png) |
| ![TRACK 1](art/screen-track-1.png) | ![TRACK 2](art/screen-track-2.png) |

## What 2.1 is

This repo used to hold **Loop Shifter 2.0**, a JUCE build with a full file browser. 2.1 merges the two Loop Shifters into one plugin built with the MPC Plugin SDK:

- **From 1.0 (SDK):** the remix engine, 12 pad variations, Evolve, Remix, Swing, per-track shuffle / reverse / density / pitch / dynamics / ratchets, filter, crush, delay and reverb, 16 built-in loops, and ready-to-install builds for every MPC.
- **From 2.0 (JUCE):** the file browser: the MPC's drives, folder navigation, natural sorting, Favourites, Recent and loaded files saved with the project (`src/BrowserModel.*` is 2.0's browser code), plus the MPC browser tile.
- The 2.0 JUCE source, its previews and its notes are kept on the [`juce-2.0`](../../tree/juce-2.0) branch.
- Not carried over from 2.0 (an MPC plugin screen can't show them): the on-screen step grid, text search, drag and drop, and AIFF / FLAC / OGG / MP3 files (2.1 loads WAV only).

## Quick start

1. Load **Loop Shifter** on a plugin track and press Play on the MPC. The loops play in sync.
2. Play pads, or send MIDI notes from the track, to switch variations:
   - **C** = Orig
   - **C#** … **B** = Var 1 … Var 11 (any octave)
3. Turn **Shuffle / Reverse / Repeat** on each track page to push the remix further.
4. Flip **Remix** for a whole new set of 12 variations.

While the MPC is stopped, holding a pad plays the loops from the top, so you can audition.

## Pages (Q-Link groups are rows of four)

**MAIN**

| Control | Does |
|---|---|
| Variation | Orig or Var 1–11. MIDI notes change it too. |
| Evolve | Re-rolls a few steps every bar so the remix keeps drifting |
| Swing | Delays every odd 16th |
| Output | Master level |
| Remix | Any flip re-rolls every variation. The new set is saved with the project. |
| Play Mode | *Transport*: plays with the MPC. *MIDI Hold*: plays only while a note is held, always from the top. |
| Loop Sync | *Slice*: slices play at their original speed. *Repitch*: slices are sped up or slowed down to fit the tempo. |
| Delay Time / Delay Fdbk | Tempo-synced ping-pong delay (1/16 to 1/2, dotted options) |
| Verb Size | Reverb size |

**TRACK 1–4**

| Control | Does |
|---|---|
| Loop | Slot 1–4 |
| Bars | Length of the loop (1/2/4/8 bars). It sets how many slices there are. |
| Tune | ±12 semitones |
| Level | Track level |
| Shuffle | Chance that a step plays a different slice |
| Reverse | Chance that a slice plays backwards |
| Density | 100% = every step plays; lower = gaps |
| Pitch | Chance of a jump of +12, −12, +7, −5 or +24 semitones |
| Dynamics | Random step volume |
| Repeat | Chance of ratchets (2–4 retriggers inside a step) |
| Filter | Left = low-pass, right = high-pass, centre = off |
| Crush | Bit and sample-rate reduction |
| Delay / Reverb | Send amounts |
| Pan / Mute | Pan and mute |

The amounts are chances applied to a fixed random table, so a variation always plays the same remix. Turning a knob *morphs* it rather than randomising it.

## BROWSE page (new in 2.1)

Load loops from the MPC's internal storage, SD card or USB drives straight into a track.

| Control | Does |
|---|---|
| Place | Favourites, Recent, Plugin Loops, then every drive the MPC has mounted (Internal, SD, USB sticks). Drives you plug in appear within a couple of seconds. |
| Folder | Picks a folder in the current place. The first entry, `< Name`, is the folder you're in: open it to go up one level. |
| Open | Tap to open the folder Folder points at. |
| Favourite | Tap to add or remove the folder you're in from **Favourites**. |
| File | Picks a WAV in the folder (other files are hidden). |
| Prev / Next | Tap to step one file back or forward. |
| Audition | On: plays the highlighted file, looping at its own speed, and follows File as you scroll. |
| Load To / Slot | Which track and which of its 4 loop slots the file goes into. |
| Load | Tap to load the highlighted file. The track switches to that slot so you hear it straight away. |
| Auto Bars | On: sets the track's **Bars** from the file's length and the current tempo (1, 2, 4 or 8). |

The two-position switches (Open, Favourite, Prev, Next, Load) are buttons: every tap acts, whichever way the switch ends up.

- The files you load are saved with the project and with plugin presets, and load again when you reopen them. If a file has moved, that slot falls back to its built-in loop.
- Favourites and Recent are kept in `Loop Shifter Places.txt` in the plugin folder.
- Loops are mixed to mono and capped at 16 s; auditioning plays up to 30 s. WAV only (any bit depth and sample rate). Files over 80 MB are skipped.
- All file work happens on a background thread, so browsing and loading never interrupt the audio. When a slot changes, that track restarts its current step with the new loop.

## Your own loops (built in to the plugin folder)

The BROWSE page is the easy way. You can also replace the built-in loops for good: put WAVs at `Content/Loops/Track1/1.wav` … `Track4/4.wav` inside the plugin folder, then restart the MPC. They show up in **Plugin Loops** on the BROWSE page too. See `Content/Loops/HOW TO ADD LOOPS.txt`.

## Built-in programs

Fresh Remix · Glitch Hop · Ambient Drift · Lo-Fi Chop · Straight Loops

## Building from source

This repo is an [MPC Plugin SDK](https://github.com/Echoscape/mpc-plugin-builder-sdk) project.

1. Copy this repo's `plugin.json`, `ui.json`, `src/`, `Content/` and `assets/` into `plugins/Loop Shifter/` of the SDK.
2. In the SDK folder: `python tools/build.py "plugins/Loop Shifter"`. The first build downloads the compiler.
3. The MPC folder appears in `plugins/Loop Shifter/build/`.

Desktop versions: `ports/vst3.cpp` and `ports/clap.cpp` include the plugin source and the shared wrappers in `ports/common/`; build them with any C++17 compiler against the VST3 or CLAP headers, adding `src/BrowserModel.cpp`.

Browser test: see the top of [`tests/browse_test.cpp`](tests/browse_test.cpp).

## Status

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
