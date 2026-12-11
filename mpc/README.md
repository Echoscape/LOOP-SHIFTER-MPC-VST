# MPC package extras

These files go into the plugin's folder on the MPC, next to the plugin itself
(`<drive>/VST2 Plugins/ECHOSCAPE - VST - Loop Shifter/` on MPC OS 3.10.1+).

| File | What it does |
|---|---|
| `Plugin Skins/browser_images/soundsmode.png` | 270×110 tile. MPC OS shows it for Loop Shifter in **Sounds > INSTRUMENTS** and when you search the browser. |
| `Presets/0000-Default.xpl` | **Still needed:** without at least one preset, tapping the tile does nothing. |

## Making the Default preset

An `.xpl` holds the plugin's saved state as a JUCE fxb chunk (base64). It has to come
from the real plugin binary, so it's generated at release time, not stored here:

- If you package with Open MPC, put `"tile": "previews/mpc-browser-tile.png"` in the
  port's `vst.json`. `gen_vst.py` copies the tile to the path above and writes
  `Presets/0000-Default.xpl` with `tools/xpl.py` (an empty chunk = the plugin's defaults).
- Or load Loop Shifter on the MPC, leave everything at its defaults, and save a
  plugin preset called `Default`.

MPC indexes presets when it starts, so the tile appears after the restart that installs it.

To redraw the tile, run `python3 tools/make_art.py`.
