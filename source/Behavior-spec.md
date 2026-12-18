# Behaviour spec: Prism Works vs Kilohearts references

Owner: mh-vqa-rack. Status: second pass, 18 Dec 13:10 (re-test of the Editor.h work logged 12:47 to 13:05). Visual design stays our own. This file covers interaction and behaviour only.

## How to read this

- **Sources.** Official public Kilohearts docs, read on 18 Dec, in our own words: basic_usage, host_plugins, modulation, presets, snap_heap, multipass, phase_plant, carve_eq, slice_eq, disperser, faturator, filter_table, shaper_table, convolver (all at `https://kilohearts.com/docs/<page>`). Black-box facts come from host parameter dumps of the installed references (`work/<Reference>.txt`, pedalboard).
- **No decompiling.** Where the docs say nothing, the item is marked **UNDOC**. Those need black-box probing in a host (mh-ableton-qa, Live GUI) before anyone implements them.
- **Status.** PASS, FAIL, PART (partial), UNDOC, N/A, or DECIDE (needs a coordinator call, usually a modular feature our fixed design does not have).
- **Owner tags.** `EDITOR:` means Editor.h (mh-build-lead). `SUITE:` means Suite.cpp (mh-build-lead). `DSP:x` means that engine's owner.
- **Our evidence.** visrender `act=` cases run against the build in `work/b-vqa-behav` (built from live `outputs/Source` at 13:06; rebuilt at 13:09 after a `Rack.h` change, with the Divide, Relay, Match and statetest runs repeated and unchanged), plus code review of `Editor.h` and `Suite.cpp`.
- **Reference map.** Contour = Carve EQ, Imprint = Convolver, Drift = Disperser, Ember = Faturator, Prism = Filter Table, Divide = Multipass, Orbit = Phase Plant, Fold = Shaper Table, Vertex = Slice EQ, Relay = Snap Heap.

## C. Common to all ten (basic_usage, presets, host_plugins)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| C1 | Click and drag vertically to change a knob or slider. | 45 px up on Ember Drive: 52 % to 77 %. | PASS | |
| C2 | Shift while dragging gives fine adjustment. | Ember Drive with Shift: 52 % to 54 %. Also on EQ handles. Drift's frequency line ignores Shift (see F1). | PASS | |
| C3 | Double-click resets to the default. | Ember Drive back to 52 %. | PASS | |
| C4 | Right-click opens the parameter context menu: type a value, MIDI CC binding, automation, list of modulations on the control. | Right-click opens a menu with Enter value and Reset to default on the first cell of all ten. A right-drag no longer changes the value. MIDI CC, automation and the modulation list are missing. | PART | Codex: C19, C20. Modulation list: M2 |
| C5 | Value text entry from that menu, parsed by the parameter's own text-to-value. | Enter value opens a field. Ember "80" gives 80 %, "abc" changes nothing. Relay Gain "-6" and "-6 dB" give -6.00 dB, Pan "50 % L" gives 50 % L. | PASS | |
| C6 | Scroll wheel on a knob. | Undocumented. Ours: +1 wheel moves Ember Drive 52 % to 67 %. | UNDOC | Probe in host. If the reference ignores the wheel, remove it (EDITOR:). |
| C7 | Undo and Redo buttons in the top bar undo every plugin action. | Undo tested on all ten, Redo on six (Contour, Vertex, Prism, Fold, Orbit, Ember). The Undo and Redo buttons were clicked on Ember. | PASS | |
| C8 | Ctrl+Z undo. Redo is written as "Ctrl+X" in the docs, probably a typo for Ctrl+Y or Ctrl+Shift+Z. | Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z work. | PASS (redo key itself UNDOC) | |
| C9 | DAW and plugin keep separate undo queues. | Ours keeps its own queue of 50 snapshots. | PASS (by design) | |
| C10 | Preset browser: the Browse button toggles a panel; click loads, double-click loads and closes; arrow keys and top-bar arrows step through the folder; Escape closes. | Load and Save open a file chooser for `.pwp` files. There is no browser, no stepping and no Escape. | FAIL | Codex |
| C11 | Folders Favorites, Factory (read-only) and User (default save location); Add Location; heart icon; free-text search with quotes, `by:` and `#tag`; back and forward. | None. | FAIL | Codex |
| C12 | Save dialog with Create Subfolder; Factory and Favorites are not valid targets. | Plain file chooser. | PART | Codex |
| C13 | New clears the patch to the init state. | A Reset button restores the defaults. | PART | Codex |
| C14 | Right-click a preset to set it as the plugin's default. | None. | FAIL | Codex |
| C15 | Click the name, author or description in the top bar to edit it. Stored in the preset. | None. Our patches carry no name, author or description. | FAIL | Codex |
| C16 | A/B compare. Documented only for Carve EQ and Slice EQ (top bar). | Ember: copy at 77 %, change to 91 %, A/B gives 77 %, again gives 91 %. For the other eight devices it is UNDOC whether the reference has A/B. | PASS | |
| C17 | Bypass is a host boolean parameter named "Bypass" (Off/On) on every reference (parameter dumps). | "Bypass", default Off, is in the parameter list of all ten and of all ten reference dumps. Processing in bypass was not tested here. | PASS | |
| C18 | No user oversampling or quality menu; the software oversamples where needed. Exception: Slice EQ has one (V9). | No menu. | PASS (except Vertex) | |
| C19 | Automation: right-click a control and choose "assign to automation slot", or "clear automation slot". 64 slots; macros automate directly. Applies to the modular hosts (Snap Heap, Multipass, Phase Plant). | Divide, Relay and Orbit now expose 64 "Automation slot n > Value" host parameters (DSP), but the editor has no assign or clear UI. | FAIL | Codex (menu); mh-build-lead (slot mapping) |
| C20 | MIDI CC binding from the context menu. | None. | FAIL | Codex (menu); mh-build-lead (MIDI routing) |
| C21 | Host state recall restores every parameter, including hidden state. | statetest: 26 of 26 pass, 0 failures (rebuilt 13:09). | PASS | |
| C22 | Load a patch file. | Dropping a valid Relay patch loads it, and undo restores. A rejected patch changes nothing and keeps Redo. The Load file chooser was not exercised. | PASS | |
| C23 | Window resizing or scaling. The status bar is listed as handling UI resize/scale in the Carve EQ overview. | Window resizes. Rendered at 610x414 and 1524x1035 without layout faults, and clicks land correctly when scaled. UNDOC for references other than Carve EQ. | PASS | |
| C24 | Snapin mode (the plugin hosted inside another Kilohearts host). | We have no Snapin host. | N/A | |
| C25 | Hovering a control shows its value. | Undocumented. Ours shows group, label and value in the footer. | UNDOC | |

**S1: fixed by mh-build-lead.** `Processor::apply()` compared saved state with the parameters by position, so every snapshot was rejected. C7, C16, C21 and C22 now pass.

## Modular hosts: Divide (Multipass), Relay (Snap Heap), Orbit (Phase Plant)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| M1 | Eight macro knobs. Click a macro's label to rename it; the name is saved in the preset and sent to the DAW. | Macros exist as a page. No rename. | FAIL | EDITOR: + SUITE: (name in the state; host name update) |
| M2 | Assign modulation: hover a source, click its plus to enter target mode, drag a modulation knob on the target to set the amount; double-click the knob to disconnect; the right-click menu lists modulations (enable toggle, amount, curve, bounds, delete). | EditorModulation.h: drag a source chip onto a control, or click it and drag controls to set depth; double-click disconnects; the right-click menu has enable, amount, curve, bounds and delete. Tested offscreen against a stub engine only. | PART | Engine: mh-dsp-synth-rack (Rack.h) |
| M3 | Modulators: drag the output display to scale depth; unipolar, bipolar or inverted range; right-click the trigger for sensitivity and mode (Auto, Never, Always, Legato). | EditorModulation.h: LFO and ENV pages show the output; drag for depth, UNI/BI/INV range, trigger menu with mode and sensitivity. Tested offscreen against a stub engine only. | PART | Engine: mh-dsp-synth-rack (Rack.h) |
| M4 | Add a snapin by clicking the empty lane area; Alt or Cmd enlarges the insert area; drag the title bar to reorder or move; Ctrl or Alt while dropping copies; X removes; groups can be renamed, minimised and copied. | EditorSlots.h: click to add, Alt-click between slots to insert, drag to reorder or onto a lane header, Ctrl or Alt to copy, X removes, per-slot bypass, copy and paste. Our own effect set. Slot groups (rename, minimise) are not built. Tested offscreen against a stub engine only. | PART | Engine: mh-dsp-synth-rack (Rack.h) |
| M5 | Lane header: Enable (turns the lane off), Mute, Solo. Footer: Gain, Pan, Mix (and Post in Multipass). | EditorSlots.h: Enable, Mute and Solo buttons on every lane header; clicking the rest of a header opens its page. Needs no engine change. Hooks are live in Editor.h; re-tested offscreen on the shared source with both devices. | PASS | |
| D1 | Multipass: drag the vertical split bars in the band splitter; splits cannot pass each other. | Dragging a split line moves it (Split 2: 250 to 546 Hz). Splits stop at a neighbour, both by line and by knob (Split 2 at 2.79 kHz, Split 3 at 269 Hz). Split 1 moves only while Band 1 is on, as intended. | PASS | |
| D2 | Enabling or disabling a band lane adds or removes its split automatically. | Same (the visual and DSP follow Enabled). | PASS | |
| D3 | Mute: the band still feeds its lane, but the output is discarded. Solo mutes the other lanes. | Matches Rack.h. | PASS | |
| D4 | Output selector: MAIN, MAIN + AUX, AUX ONLY; AUX needs multi-output routing. | The parameter exists, but there is one stereo output. Measured: the reference has five stereo aux outputs and one aux input. | FAIL | SUITE: (buses, mh-build-lead), DSP:synth-rack |
| D5 | Band mixer blends dry (from the splitter) and wet. | Main Mix. | PASS (DSP-verified by its owner) | |
| R1 | Snap Heap: a routing button between adjacent lanes toggles parallel; consecutive links form one group. | Chips between lanes toggle series and parallel. Links 1 and 2 group L1 to L3, link 6 groups L6 and L7, and undo works. | PASS | |
| R2 | Enable turns a lane off completely; Mute bypasses its effects; Solo mutes the others. | Matches Rack.h (dry pass). | PASS | |
| O1 | Phase Plant generators: add from a popup at the bottom; up to 32; drag to move; Ctrl or Cmd copies; groups; a red arrow marks a missing input; load a sample by browsing or drag-and-drop; drag the play cursor, offset and loop points; Shift for fine loop length; wavetable name opens a browser, with arrows to step. | Fixed Orbit generator layout. Coordinator decision: implement. | FAIL | No session named: coordinator to assign |
| O2 | Audio-rate modulation by the green plus. | None. Coordinator decision: implement. | FAIL | No session named: coordinator to assign |
| O3 | Three effect lanes with Poly, Mute, Solo, Gain, Mix and Send to; Poly lanes must be enabled left to right. | Check with mh-vqa-orbit / mh-dsp-synth-rack. | UNDOC here | DSP:synth-rack |
| O4 | Voice: Glide enable, time and mode (always or legato); polyphony (1 = mono, oldest quiet voice stolen); mono retrigger or legato; Master Pitch with cents; Bend Range not saved in presets. | Not reviewed here. | TODO | DSP:synth-rack |
| O5 | On-screen keyboard from a status-bar icon. | None. | FAIL | EDITOR: |
| O6 | MIDI CC modulator: move a controller to bind it; click the bottom field to rebind. | None. Coordinator decision: implement. | FAIL | No session named: coordinator to assign |
| O7 | Envelope graph: drag the points and curve handles. | Knobs only. | FAIL | EDITOR: |

## Contour (Carve EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| K1 | 31 fixed third-octave bands. | 31 bands. | PASS | |
| K2 | Select tool: drag band markers up and down; Shift for fine; right-click a handle to type its gain. | Dragging a handle sets one band (10.1 dB), and Shift gives 1.0 dB. Right-clicking a handle opens the analyzer menu, not a gain field. | PART | EDITOR: typed gain on handle right-click |
| K3 | Rectangle select, drag the group, Delete resets it to 0 dB. With one channel edited, the first Delete copies the other channel and the second resets to 0 dB. | Rectangle select, group drag, Delete and Escape work. With L/R on and A = 8, B = 5 dB, the first Delete gives A = 5 and the second gives A = 0. | PASS | |
| K4 | Sculpt tool with a brush size from a slider or the scroll wheel. | Sculpt paints neighbouring bands; the scroll wheel changes the brush size. | PASS | |
| K5 | Pencil (draw freehand), Pan (drag, or drag the axis labels), Zoom (drag the gain axis, or scroll over the right axis labels). | Pencil, axis drag, scroll zoom, middle-drag pan and double-click reset work on Contour. | PASS | |
| K6 | Reference sources: Off, Sidechain (live), Factory profile, User profile, profile from a WAV, Record main or sidechain. | Capture and Clear ref only. Measured: the reference has a stereo aux input, ours has none. | PART | SUITE: aux bus, then EDITOR: sources (mh-build-lead) |
| K7 | Match: record input, pick a target, Detail and Amount, Invert option; the result replaces the curve and stays editable. | Amount (25 to 100 %), Detail and Invert work from a flat curve. **Bug:** the level it compares already includes the current curve, but Match replaces the curve. With noise against a flat reference and +10.1 dB at 1 kHz, Match gives -9.5 dB instead of about 0. Repeating it gives +9.3, then -9.1. | FAIL | EDITOR: add the current curve to the result, or measure before the EQ |
| K8 | Stereo: L/R or M/S dropdown; edit-target selector (both, L, R, M, S); Tab toggles the edit target. | Mode, Edit A/B, and Tab (moves the edit to B when not Linked, does nothing when Linked). | PASS | |
| K9 | Gain knob; Mix scales all bands toward 0 dB. | Exists. Check the DSP law with mh-dsp-tables-eq. | PASS? | DSP:tables-eq |
| K10 | Spectrum: mode (octave bars, 1/3 octave, exact) and Falloff in the status bar. | Right-click the graph: Exact, 1/3 octave, Octave; falloff Slow, Medium, Fast. Bar modes checked by eye. Falloff timing was read in code only. The choice isn't saved. | PASS | |
| K11 | UI resize and scale in the status bar. | See C23. | PASS | |

## Vertex (Slice EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| V1 | Six types: Peak, Low Shelf, High Shelf, Notch, Low Cut, High Cut, each with Cutoff, Gain (not Notch or Cut), Q and Roll-off. | Shape, Frequency, Gain, Q, Slope and Channel per band. | PASS? (DSP owner to confirm the type list) | DSP:tables-eq |
| V2 | Add: pick a type from the palette, then click and drag on the 0 dB line. A magic-wand option chooses the type from the click position. | The Add button picks the type; click, or click and drag, on the 0 dB line adds it. "By position" gave High cut at 15 kHz. Its thresholds are our own. | PASS | |
| V3 | Drag a handle: horizontal moves cutoff; vertical moves gain (peak and shelf) or Q (cut and notch). | Peak: 400 to 650 Hz and +10 dB. Notch: vertical drag moves Q. | PASS | |
| V4 | Alt while dragging adjusts Q; the wheel over a handle adjusts Q. | Alt drag: Q 0.707 to 1.414. Wheel over the handle also changes Q. | PASS | |
| V5 | Ctrl while dragging adjusts roll-off. | Ctrl drag: 12 to 24 dB/oct. | PASS | |
| V6 | Shift while dragging gives fine adjustment. | Shift drag: 1.0 dB instead of 10.0 dB. | PASS | |
| V7 | Cut filters snap Q to 0.707 while dragging; at 6 dB/oct Q is locked to 0.707. | A Low cut with Q 1.2 snaps to 0.707 while dragged. At 6 dB/oct Q stays 0.707, with Alt too. Typing a Q on the knob at 6 dB/oct was not tested. | PASS (graph) | |
| V8 | Rectangle select and group drag; Delete removes the selected filters. | Rectangle select moves two filters together. Delete removes both, undo restores them, and Escape clears the selection. | PASS | |
| V9 | Oversampling dropdown in the status bar: Auto (default), On, Off. It is a host parameter, "Oversample", 3 values, default Auto (parameter dump). | "Master / Oversample" exists with three values, default Auto, as a menu on the Master page. The host name differs from the reference ("Oversample"), and our options read Off, 2x, Auto. Its audio effect was not tested here. | PART | DSP:tables-eq (host name and option text) |
| V10 | Right-click a handle opens the filter list (a knob per parameter, a bypass toggle per filter, X to remove). | Right-clicking a handle still deletes the filter. | FAIL | EDITOR: |
| V11 | Pan and zoom tools; axis-label drag and scroll zoom both axes. | Scroll zoom on both axes tested here. Axis drag and reset share Contour's code (K5). | PASS | |
| V12 | Offset knob shifts every frequency; Mix scales gains toward 0 dB, but not Low Cut, High Cut or Notch. | Offset exists. Check the Mix law. | PASS? | DSP:tables-eq |
| V13 | Stereo modes and Tab, as K8. | As K8. After Tab a new filter gets channel B. | PASS | |
| V14 | Reference and spectrum options, as K6 and K10. | Spectrum options as K10 (PASS). Reference sources as K6. | PART | As K6 |

## Drift (Disperser)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| F1 | Amount, Frequency and Pinch; drag the vertical line in the frequency window to set Frequency. | Dragging in the plot sets Frequency (130 to 897 Hz), and undo works. Shift gives no fine movement; whether the reference does is UNDOC. | PASS | |
| F2 | The group-delay curve is display only. | Display only. | PASS | |
| F3 | Host parameter list. | Same six parameters as the reference. "Please Ignore :(" is in the Disperser dump. | PASS | |

## Ember (Faturator)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| E1 | Drive, Fuzz, Color and Mix sliders, Stereo Turbo knob, input and output VU meters (display only). | Knobs, and the shared IN and OUT meters. | PASS (our own design) | |
| E2 | Right-click "most controls" to type a value. | See C4 and C5. | PASS | |
| E3 | Host list. | Correction: my first pass was wrong. The Faturator dump does end with an empty "MIDI" parameter, as do the others, so ours is right. | PASS | |

## Prism (Filter Table), Fold (Shaper Table), Imprint (Convolver)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| T1 | Filter Table: Cutoff (harmonic 24 of the table), Resonance, Mix, phase modes Minimum, Linear, Original and Raw (latency differs by mode). | Controls exist. The DSP owner verifies latency per mode. | PASS? | DSP:tables-eq |
| T2 | Shaper Table: Frame, Drive, Bias, Smooth, Phase, Overflow (repeat, hold, mirror), DC Filter, Mix. | Controls exist. | PASS? | DSP:tables-eq |
| T3 | Convolver: Select Sample opens the IR library, and your own samples can be imported; Start and End trim, Fade In and Out, Stretch (precomputed), Reverse, Delay (ms or tempo), Tone, Feedback, Mix. | Open WAV, drag-and-drop WAV, Clear. No library. | PART | EDITOR: browser (C10) |
| T4 | Table and IR loading: browser and library. Drag-and-drop is UNDOC on these pages, but the Phase Plant docs allow it for samples. | WAV drop and Open WAV. | PART | |
| T5 | Factory tables at default (see the tables-eq log question). | Coordinator decision: a browser for tables from the user's own install, plus the user's WAVs. Not built. | FAIL | No session named: coordinator to assign |

## Still open

1. mh-build-lead: K7 (Match bug), V10, K2 typed gain, M1, O5, O7, D4 and K6/V14 (aux buses first).
2. Codex: C10 to C15, C19, C20 (these also complete C4). mh-build-lead wires the hooks.
3. DSP owners: V9 naming, D4 routing, O3 and O4 review, and the rows marked "PASS?".
4. Assigned by the coordinator at 13:16: M2 to M5 UI (mh-vqa-rack, written), M2 to M4 engine (mh-dsp-synth-rack), O1, O2 and O6 (Codex), T3 to T5 (the Tables.h session).
5. mh-ableton-qa: host probes for the UNDOC rows (C6 wheel, C8 redo key, C16 and C23 on the other references, C25 hover).

BEHAVIOR-QA DONE is not claimed until these rows are PASS, N/A or documented.

Test cases: `work/b-vqa-rack-vis/behav_graph.py`, `behav_more.py`, `behav_last.py` and `behav_match2.py`.
