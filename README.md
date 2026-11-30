# AbleChord

**English** | [한국어](README.ko.md)

A VST3 plugin for Ableton Live that keeps sending MIDI notes with the pitches and velocities you choose, at a set rate.
Pick the output notes on a keyboard: any combination of all 128 keys from C-2 to G8, each with its own velocity.
There are three trigger modes (Hold, Release, Always), and the rate is either free (Hz) or synced to Live's tempo.

## Install (Windows, 64-bit)

1. Download `AbleChord-<version>-win64-vst3.zip` from [Releases](../../releases) and unzip it.
2. Copy the `AbleChord.vst3` folder into `C:\Program Files\Common Files\VST3\` (needs admin rights).

If you built it yourself, open an admin PowerShell in the repository folder and run:

```powershell
Copy-Item -Recurse -Force ".\build\AbleChord_artefacts\Release\VST3\AbleChord.vst3" "C:\Program Files\Common Files\VST3\"
```

In Live, go to Options → Preferences → Plug-ins, turn on the VST3 System Folder and click Rescan.

## Routing in Ableton Live

Live has no slot for third-party MIDI-effect plugins, so AbleChord **loads as an instrument** (its audio output is silent)
and another track picks up the MIDI it generates.

1. **Track A** (MIDI track): insert AbleChord. Send your keyboard or clips to this track.
2. **Track B** (MIDI track): insert the instrument that should make the sound.
3. On track B set *MIDI From* to `A-MIDI`, then `AbleChord` in the second chooser, and set Monitor to **In**.
4. In Always mode track A needs no input at all.

## Parameters

### Trigger
| Control | What it does |
|---|---|
| **Mode: Hold** | Repeats while any input key is held; stops when all keys are released. |
| **Mode: Release** | Behaviour depends on the two toggles below. |
| ↳ Fire on Release | On: output starts when the key is **released**. Off: it starts when the key is pressed. |
| ↳ Latch until next | On: keep running until the next input arrives. Off: don't hold on. |
| **Mode: Always** | Always outputs, regardless of input. |
| Pitch Mode: Absolute | Input pitch is ignored. Any input triggers the selected keys exactly as chosen. |
| Pitch Mode: Relative | The reference input is **C2**. Each selected key's distance from C2 (+/−) is applied to the input note. Select C2, E2, G2 (0, +4, +7) and play D3 to get D3, F#3, A3. Before any input arrives, C2 is used as the input. |
| Poly input | On (default): every held key is an input. In Relative mode each held key plays the selected keys shifted from it (two pads = two chords; a key pressed while running joins at once, a released key drops out). In Multi Hold every key runs its own pattern voice. Off: only the last key counts. |
| Short tap = 1 hit | Off by default. A key released before its first hit (Retrigger off with Tempo Sync, or Multi waiting for the grid) still plays one hit at the release. |
| In-Vel Wt | How much input velocity counts. 0%: each key's own velocity, fixed. 100%: `key vel × input vel / 127`, so the balance between keys is kept while following how hard you play. |

Release mode combinations:

| Fire on Release | Latch | Behaviour |
|---|---|---|
| Off | On | Starts on press and keeps going after release until the next input (latch). |
| On | Off | Fires once on release (one-shot). |
| On | On | Starts on release and runs until the next key press. |
| Off | Off | Same as Hold. |

### Keys
Choose the view at the top left of the KEYS panel: **Keyboard** or **Launchpad**. Both edit the same selection.

| Action | Result |
|---|---|
| Click an unselected key / pad | Selects it (with *New vel*) and focuses it. Drag to select more. |
| Click a selected key / pad | Focuses it (the focused key has a white outline). |
| Right-click (drag) | Deselects. |
| Drag the bars above the keys | Sets velocity (keyboard view). Drag sideways to draw across several keys. |
| Mouse wheel on a pad | Velocity +-1, Shift +-10 (Launchpad view). |
| Type `0`-`9`, then Enter | Sets the focused key's velocity. The **vel** box at the top right can also be edited directly. |
| Up / Down | Velocity +-1 (Shift: +-10). Page Up / Page Down: +-10. |
| Left / Right, Tab | Moves focus to the previous / next selected key. |
| Delete / Backspace | Deselects the focused key. |
| New vel | Velocity given to newly selected keys. |
| Clear | Deselects everything. |

**Keyboard view**: C-2 (0) to G8 (127), scrolls horizontally. Hovering shows the note name, number, interval and velocity.
In Relative mode the blue bar marks the C2 reference and the green dot marks the last input note.

**Launchpad view**: pick the model and layout at the top of the KEYS panel. Pads show their note number and,
when selected, their velocity, drawn in the colour that velocity lights on the device.
Mode/channel details come from Novation's programmer's reference for each model.

| Model | Layout | Notes |
|---|---|---|
| MK2 | Session / Programmer (11-89) | `note = 10 x row + column`, row 1 at the bottom; right column 19-89. Ch1 static, ch2 flash, ch3 pulse. Top row is CC 104-111 (not shown). |
| MK2 | User 1 drum (36-107) | Left half 36-67, right half 68-99, four per row upward; right column 100 (top) to 107 (bottom). Channel 6/7/8 (set in the bootloader). |
| MK2 | User 2 (11-89) | Same numbers as Session; channel 14/15/16. |
| X / Mini MK3 | Programmer mode (11-99) | Grid 11-88, right column 19-89, top row 91-98, logo 99. Every LED accepts notes. Ch1 static, ch2 flash, ch3 pulse. |
| X / Mini MK3 | Custom Mode 3 drum (36-99) | Factory Custom Mode 3: drum numbering 36-67 / 68-99. |
| Pro MK3 | Programmer mode (1-108) | Grid 11-88, left 10-80, right 19-89, top 90-98, logo 99, bottom rows 101-108 and 1-8. All buttons accept notes. Ch1 static, ch2 flash, ch3 pulse. |
| Pro (2015) | Programmer layout (1-98) | Grid 11-88 plus the 10x10 ring of round buttons. The round buttons are CC on this model and may not light from notes; flash/pulse need SysEx. |
| S / Mini MK1-2 / original | X-Y layout (0-120) | `note = 16 x row + column`, row 0 at the **top**; scene buttons x8. Colours use `velocity = 16 x green + red + 12` (red/green 0-3). Top row is CC 104-111. |
| S / Mini MK1-2 / original | Drum rack layout (36-107) | Same numbering as MK2 User 1, red/green colours. |

**Colour picker / brush** (Launchpad view): a hue ring with a saturation/brightness triangle and the device palette.
A picked colour is mapped to the nearest colour the device can show; that velocity is the **brush**.

| Action | Result |
|---|---|
| Click / drag starting on an empty pad, or on a pad in another colour | Paint stroke: every pad touched gets the brush colour |
| Click / drag starting on a pad already in the brush colour | Erase stroke: every pad touched is removed |
| Right-click (drag) | Erase stroke |
| Alt+click a lit pad | Pick its colour as the brush |
| *Apply to all selected pads* | Every selected pad gets the brush colour |

The first pad decides the stroke; pads met while dragging don't change it.
The 128-colour palette RGB values come from QLC+'s APC mini mk2 table (Apache-2.0), which the MK2 shares; they approximate the LEDs.

**Custom layouts** (Launchpad view): *Edit* next to the layout menu opens the layout editor (editing a built-in layout first
makes a custom copy). Click a cell, then type its note (empty = no button), tick *Round button*, or use the mouse wheel.
Set columns/rows (up to 12 x 12) and the colour scheme, number the whole grid at once (`start + column x step + row x step`,
from the bottom-left), or start from any built-in layout. Custom layouts are listed under *Custom* in the layout menu and saved with the plugin.

Use **Absolute** pitch mode with the Launchpad view, because Relative mode shifts every note.

The key selection and the chosen view are saved with presets and Live Sets, but the selection is not a host parameter, so it can't be automated.

### Multi (pattern)
Tick **Multi** in the KEYS toolbar to play a pattern instead of the plain trigger modes. A pattern panel (same height as Keys) opens below.

- **Layers**: up to 16. Each layer has its own key map: select a layer and the Keys panel (keyboard or Launchpad) edits that layer.
  The top layer has the highest priority: when layers sound the same pitch at the same time, the higher layer's note (velocity) wins.
  Double-click a name to rename it; hold a name and drag to reorder; *+ Layer* / *Delete layer*.
- **Timeline**: 1 step = the plugin's clock interval (e.g. 1/64 at 120 BPM, or the free Rate). Drag on empty cells to draw a block,
  drag a block to move it, drag its right edge to resize, right-click to delete. A long block holds the notes; several short blocks
  blink (every block start re-triggers); blocks on different layers at the same time play together.
- **Steps**: pattern length (1-256).
- **Play modes**: *Hold* plays while a key is held and stops when it is released; *Trigger Mono* plays to the end once even if the key
  is released (a new press restarts it); *Trigger Poly* starts an independent run for every press. *Loop while held* starts over at the
  end while the key is still held; without it the pattern stops after one pass.
- **Start sync** (pattern toolbar, needs Tempo Sync with Live playing; otherwise patterns start on the press):
  *Start on press* (default) starts at once; *Start on next step* waits for the next step of Live's grid;
  *Lock to song* makes the pattern position follow the song position, so pressing mid-bar enters the pattern at that
  step and every run stays in phase with the bar.
- **Trigger panel in Multi**: the play mode above applies when Mode is *Hold*. *Always* loops the pattern without any input
  (Absolute: always the same keys; Relative: shifted from the last input, C2 before any). *Release + Latch*: a press (re)starts
  it and it keeps looping after release until the next press. *Fire on Release*: releasing plays it once; with Latch it loops from
  release until the next press. The bottom line of the pattern panel says which rule is active.
- Switching between the plain engine and Multi (or between presets with different trigger rules, e.g. by a macro) hands
  over the keys already held, and a tap from the last 100 ms, so the pattern starts without a second press.
- **Range tools**: drag on the ruler (or *All*) to select steps, then on the selected layer or all layers: *Fill*, *Clear*,
  *Insert* (empty steps; with all layers the pattern grows), *Delete* (removes steps), *Copy*, *Paste* (at the range start),
  *Duplicate* (right after the range). Keys: Ctrl+A, Ctrl+C, Ctrl+V, Ctrl+D, Delete, Insert, Esc.
- Relative pitch mode, input velocity weight, channel and LED hold apply to pattern notes too. The Trigger mode, Gate and Retrigger don't.
- Macro presets store the Multi switch and the whole pattern, and Multi output goes to global tracks like any other output.
- **Animation layers / GIF import**: *+ Frames* adds a layer whose every step is a frame; click a step in its row and paint that
  frame in the Keys panel (Launchpad view + brush). *Import GIF* (or drop a `.gif` on the window) converts an animated GIF:
  each frame is scaled onto the current Launchpad layout (area average per button, round buttons included), every colour is mapped
  to the nearest colour the device can show (near-black / transparent = off), and frame delays become steps at the current step
  length (longer GIFs are squeezed into 256 steps). The GIF becomes the top layer, Multi turns on and the Launchpad view opens.
  A pad is re-sent only when its colour changes between frames.

### Clock
| Control | What it does |
|---|---|
| Tempo Sync | On: fires every Division at Live's tempo, aligned to Live's grid while playing. Off: uses Rate (Hz). |
| Division | 1/1 to 1/64, including dotted (.) and triplet (T) values. |
| Rate | 0.1–50 Hz (only when Sync is off). |
| Gate | Note length as a percentage of one step. |
| Channel | Output MIDI channel. |
| Retrigger | Fires immediately when output starts instead of waiting for the grid. A grid hit within the next half step is skipped to avoid a double hit. |
| Run when stopped | With Sync on, keeps running at the current tempo while the transport is stopped (not grid-aligned). |
| MIDI Thru | Passes the input MIDI through to the output as well. |
| LED hold | When on, a repeat of an unchanged note (same pitch, velocity, channel) keeps sounding instead of sending note-off + note-on. With Gate 100% Launchpad pads stay lit without flicker; a note still ends about 1.5 steps after the last hit. Off by default; it is a plugin parameter, so it can be automated or mapped. |

All parameters except the key selection can be automated and mapped with Configure.
The LED at the top left lights while output is running.

### Macros and presets
Four macro knobs (Macro 1-4, 0-127 each) are host parameters, so they can be automated or mapped to a Live Rack macro.
Together the four values form a **preset address**:

- **Store** saves every local setting (mode, clock, channel, keys, Multi pattern ...) under the current macro values, e.g. `12/0/0/0`.
- When the macros land on a stored combination, that preset is used immediately and the controls jump to it.
- While a preset is active, edits are saved back into it automatically.
- A combination with nothing stored keeps the previous settings. **Delete** removes the preset at the current combination.
- *Stored presets* lists every combination; picking one moves the macros there.

Presets are saved with the Live Set / preset of that AbleChord.

The macros are the first four parameters, so they appear first in Live's device panel. To show only them there,
click **Configure** on the device, select each other parameter in the panel and press Delete.

### Global tracks
AbleChord has 128 **global tracks** shared by every AbleChord in the Live Set (they are internal buses, not Live tracks).

| Control | What it does |
|---|---|
| Name | This plugin's name, shown in track listings. |
| Register | Publishes this plugin's notes to a global track (Off = not registered). |
| Layer | Priority on that track (higher wins). Set it in the **Layers** list; it is also a host parameter (1-64). |
| Output: Local | Outputs this plugin's own notes (default). |
| Output: Global + Track | Outputs the merged notes of the chosen global track instead of its own. |
| Output: Off | Outputs nothing. Use it for a plugin that only feeds its registered track. |

The **sidebar on the right** holds these controls and, below them, the **Layers** list: one card per plugin on this plugin's registered track
(or, if it isn't registered, the track it outputs), top card = highest layer, this plugin outlined.
Press and hold a card for about a quarter second until it lifts, then drag it to a new position; every plugin on the
track gets its new layer. A plugin that registers to a track from its own UI goes to the top.

Merging rules:
- When several plugins hold the **same pitch at the same time**, only the highest layer's note is output (its velocity and channel).
  With equal layers the most recent note wins. When the top note ends, a lower layer still holding that pitch shows through.
- Pitches that don't overlap pass through unchanged, so plugins can overlap partially.
- Live processes plugins in parallel, so the merged output is **one audio block late** (2-12 ms depending on buffer size).
- A plugin that is removed, turned off or registered elsewhere releases its notes on the track.

Example: three AbleChords. A (layer 1) and B (layer 2) both register to track 1 with Output = Off, C outputs Global / track 1.
One receiving Live track takes *MIDI From* C and sends it to the Launchpad, so pads lit by both A and B show B's colour.

### Tempo sync details
- AbleChord follows Live's transport: tempo, play/stop state and song position, read every audio block.
- The grid is counted in quarter notes from the song start. Time signatures are not taken into account, so 1/1
  lines up with bars only in 4/4. Divisions of 1/4 and shorter line up in any meter.
- It does not read MIDI Clock or Ableton Link directly; if Live itself is synced to them, AbleChord follows Live.

## Build

```powershell
cmd /c build.bat
```

Requires Visual Studio 2022 Build Tools, CMake and Ninja.
JUCE is taken from `../LoopbackMixer/JUCE` if it exists, otherwise JUCE 8.0.4 is downloaded at configure time.
Pass `-DJUCE_DIR=<path>` to use another JUCE checkout.

- `build/AbleChordTest_artefacts/Release/AbleChordTest.exe`: offline tests of the timing engine (100 tests)
- `build/AbleChordShot_artefacts/Release/AbleChordShot.exe out.png [rel] [lp] [drum]`: renders the editor to a PNG;
  `AbleChordShot.exe x bus` runs three instances against one global track as an integration check;
  `AbleChordShot.exe x drag` checks hold-and-drag reordering in the layer list;
  `AbleChordShot.exe x multirt` runs Multi mode in a real processor and checks for audio-thread allocations;
  `AbleChordShot.exe x gifdump in.gif outDir` writes every decoded GIF frame as PNG;
  `AbleChordShot.exe x macroswitch` checks that a key pressed just before a macro preset switch starts the pattern;
  `AbleChordShot.exe x bench` measures processBlock time for a few heavy setups;
  `AbleChordShot.exe x fuzz` / `x fuzzbus` drive real processors with random input storms and random settings and check
  the output for duplicate note-ons, note-offs without a note-on, time order, notes left on after release,
  audio-thread allocations and block time

> The plugin used to be called MidiPulse. Its plugin ID is unchanged, so Live Sets saved with MidiPulse still open.
