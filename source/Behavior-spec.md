# Behaviour spec: Prism Works vs Kilohearts references

Owner: mh-vqa-rack. Status: fourth pass, 18 Dec 23:55. It re-tested V10, K2, O2, O3, O4 and the visual faults on the 22:46 build's editor, and closed K9, V1, V12 and T2 from the DSP owners' QA files. A PASS here is about behaviour, not about sound accuracy. On 19 Dec, M2, M3, M4 and C4 were re-tested on the real rack engine (Rack.h, 18 Dec 23:52). Visual design stays our own. This file covers interaction and behaviour only. Fifth pass, 28 Dec: every row that was not PASS, and the visual faults, re-tested offscreen on snap-1228-1921-1 (source 24a258d) with a private build in work/b-vqa-w3 (app data, profiles and the installed library redirected to test folders; scripts k6.py, t3.py, run.py there).

## How to read this

- **Sources.** Official public Kilohearts docs, read on 18 Dec, in our own words: basic_usage, host_plugins, modulation, presets, snap_heap, multipass, phase_plant, carve_eq, slice_eq, disperser, faturator, filter_table, shaper_table, convolver (all at `https://kilohearts.com/docs/<page>`). Black-box facts come from host parameter dumps of the installed references (`work/<Reference>.txt`, pedalboard).
- **No decompiling.** Where the docs say nothing, the item is marked **UNDOC**. Those need black-box probing in a host (mh-ableton-qa, Live GUI) before anyone implements them.
- **Status.** PASS, FAIL, PART (partial), UNDOC, N/A, or DECIDE (needs a coordinator call, usually a modular feature our fixed design does not have).
- **Owner tags.** `EDITOR:` means Editor.h (mh-build-lead). `SUITE:` means Suite.cpp (mh-build-lead). `DSP:x` means that engine's owner.
- **Our evidence.** visrender `act=` cases run against the build in `work/b-vqa-behav` (built from live `outputs/Source` at 13:06; rebuilt at 13:09 after a `Rack.h` change, with the Divide, Relay, Match and statetest runs repeated and unchanged), plus code review of `Editor.h` and `Suite.cpp`.
- **Third pass.** Offscreen, with a private build of the 22:17 sources (`work/b-vqa-w2`). It differs from them in two places: the preset folder points to a test folder, so no user presets are touched, and `Rack.h` has an extra copy constructor. Scripts: `t1.py` to `t6.py` there. The Orbit rows were tested before Codex's 22:32 change to `Orbit.h` and `VisualOrbit.h`. No real host was used.
- **Reference map.** Contour = Carve EQ, Imprint = Convolver, Drift = Disperser, Ember = Faturator, Prism = Filter Table, Divide = Multipass, Orbit = Phase Plant, Fold = Shaper Table, Vertex = Slice EQ, Relay = Snap Heap.

## C. Common to all ten (basic_usage, presets, host_plugins)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| C1 | Click and drag vertically to change a knob or slider. | 45 px up on Ember Drive: 52 % to 77 %. | PASS | |
| C2 | Shift while dragging gives fine adjustment. | Ember Drive with Shift: 52 % to 54 %. Also on EQ handles. Drift's frequency line ignores Shift (see F1). | PASS | |
| C3 | Double-click resets to the default. | Ember Drive back to 52 %. | PASS | |
| C4 | Right-click opens the parameter context menu: type a value, MIDI CC binding, automation, list of modulations on the control. | Enter value, Reset to default, automation slot, MIDI CC, and the list of modulations on the control with a menu to add one (Divide and Relay). | PASS | |
| C5 | Value text entry from that menu, parsed by the parameter's own text-to-value. | Enter value opens a field. Ember "80" gives 80 %, "abc" changes nothing. Relay Gain "-6" and "-6 dB" give -6.00 dB, Pan "50 % L" gives 50 % L. | PASS | |
| C6 | Scroll wheel on a knob. | Undocumented. Ours: +1 wheel moves Ember Drive 52 % to 67 % (unchanged on snap-1228-1921-1). | UNDOC | Needs reference (host probe). If the reference ignores the wheel, remove it (EDITOR:). |
| C7 | Undo and Redo buttons in the top bar undo every plugin action. | Undo tested on all ten, Redo on six (Contour, Vertex, Prism, Fold, Orbit, Ember). The Undo and Redo buttons were clicked on Ember. | PASS | |
| C8 | Ctrl+Z undo. Redo is written as "Ctrl+X" in the docs, probably a typo for Ctrl+Y or Ctrl+Shift+Z. | Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z work. | PASS (redo key itself UNDOC) | |
| C9 | DAW and plugin keep separate undo queues. | Ours keeps its own queue of 50 snapshots. | PASS (by design) | |
| C10 | Preset browser: the Browse button toggles a panel; click loads, double-click loads and closes; arrow keys and top-bar arrows step through the folder; Escape closes. | Browse toggles a panel. Click loads, double-click loads and closes, Up and Down step (and wrap round), the top-bar arrows step with the panel closed, Escape closes. Undo after a load restores the old patch. | PASS | |
| C11 | Folders Favorites, Factory (read-only) and User (default save location); Add Location; heart icon; free-text search with quotes, `by:` and `#tag`; back and forward. | Favorites, Factory and User; heart icon; quoted phrases, `by:` and `#tag`, also combined; Back and Forward. The Factory folder is empty because we ship no presets. The folder dialog of + Location was not tested. | PASS | |
| C12 | Save dialog with Create Subfolder; Factory and Favorites are not valid targets. | Save dialog with Create subfolder. It refuses Factory, Favorites and invalid names, and asks before replacing a file. | PASS | |
| C13 | New clears the patch to the init state. | New restores the initial settings and can be undone. | PASS | |
| C14 | Right-click a preset to set it as the plugin's default. | Right-click: Set as default, Restore factory default. A new instance then opened with the chosen preset. | PASS | |
| C15 | Click the name, author or description in the top bar to edit it. Stored in the preset. | Click the name in the top bar to edit name, author, description and tags. Saved in the preset; undo works. | PASS | |
| C16 | A/B compare. Documented only for Carve EQ and Slice EQ (top bar). | Ember: copy at 77 %, change to 91 %, A/B gives 77 %, again gives 91 %. For the other eight devices it is UNDOC whether the reference has A/B. | PASS | |
| C17 | Bypass is a host boolean parameter named "Bypass" (Off/On) on every reference (parameter dumps). | "Bypass", default Off, is in the parameter list of all ten and of all ten reference dumps. Processing in bypass was not tested here. | PASS | |
| C18 | No user oversampling or quality menu; the software oversamples where needed. Exception: Slice EQ has one (V9). | No menu. | PASS (except Vertex) | |
| C19 | Automation: right-click a control and choose "assign to automation slot", or "clear automation slot". 64 slots; macros automate directly. Applies to the modular hosts (Snap Heap, Multipass, Phase Plant). | Right-click a control that is not a host parameter: assign to one of 64 slots, or clear. Slot and control move each other, used slots are refused, and the mapping survives save and restore (statetest). Menu checked on Divide, Relay and Orbit. | PASS | |
| C20 | MIDI CC binding from the context menu. | Learn, cancel and clear MIDI CC from the right-click menu. The bound CC moves the control, others do not. Saved with the state (statetest). | PASS | |
| C21 | Host state recall restores every parameter, including hidden state. | statetest: 26 of 26 pass, 0 failures (rebuilt 13:09). | PASS | |
| C22 | Load a patch file. | Dropping a valid Relay patch loads it, and undo restores. A rejected patch changes nothing and keeps Redo. The Load file chooser was not exercised. | PASS | |
| C23 | Window resizing or scaling. The status bar is listed as handling UI resize/scale in the Carve EQ overview. | Window resizes. Rendered at 610x414 and 1524x1035 without layout faults, and clicks land correctly when scaled. UNDOC for references other than Carve EQ. | PASS | |
| C24 | Snapin mode (the plugin hosted inside another Kilohearts host). | We have no Snapin host. | N/A | |
| C25 | Hovering a control shows its value. | Undocumented. Ours shows group, label and value in the footer. | UNDOC | Needs reference (host probe) |

**S1: fixed by mh-build-lead.** `Processor::apply()` compared saved state with the parameters by position, so every snapshot was rejected. C7, C16, C21 and C22 now pass.

## Modular hosts: Divide (Multipass), Relay (Snap Heap), Orbit (Phase Plant)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| M1 | Eight macro knobs. Click a macro's label to rename it; the name is saved in the preset and sent to the DAW. | Click a macro's label, or right-click and choose Rename. The host parameter name changes and undo restores it. Right-click route tested here. | PASS | |
| M2 | Assign modulation: hover a source, click its plus to enter target mode, drag a modulation knob on the target to set the amount; double-click the knob to disconnect; the right-click menu lists modulations (enable toggle, amount, curve, bounds, delete). | Drag a source chip onto a control, or click it and drag controls to set depth (Shift fine); double-click disconnects; Escape leaves target mode. The right-click menu has enable, amount, curve, bounds and delete. Tested on the real engine: amount, enable, curve and bounds change the sound as set, routes follow a moved slot, and undo, presets and saved state keep them. Lane controls as targets were not measured on the reference; bounds have no counterpart in its saved data. | PASS | |
| M3 | Modulators: drag the output display to scale depth; unipolar, bipolar or inverted range; right-click the trigger for sensitivity and mode (Auto, Never, Always, Legato). | LFO and ENV pages show the output; drag for depth, UNI/BI/INV range, trigger menu with mode and sensitivity. Range and depth checked on the real engine. Missing: what the four trigger modes do is our own reading, never compared with the reference (Rack.md). | PART | Needs reference. Rack.h (mh-dsp-synth-rack) |
| M4 | Add a snapin by clicking the empty lane area; Alt or Cmd enlarges the insert area; drag the title bar to reorder or move; Ctrl or Alt while dropping copies; X removes; groups can be renamed, minimised and copied. | Click to add, Alt-click between slots to insert, drag to reorder or onto a lane header, Ctrl or Alt to copy, X removes, per-slot bypass, copy and paste, up to 8 slots. Tested on the real engine, including sound, undo, A/B, New, presets and saved state. Our own effect set. Slot groups: Shift-click marks a run, right-click groups it; the header renames (double-click), folds, drags to move, Ctrl-drags to copy, and removes; the menu also moves or copies to another lane, adds the next effect and ungroups. Names survive presets, saved state and undo. | PASS | |
| M5 | Lane header: Enable (turns the lane off), Mute, Solo. Footer: Gain, Pan, Mix (and Post in Multipass). | Enable, Mute and Solo buttons on every lane header; clicking the rest of a header opens its page. Mute and Solo re-tested at their new position (2 px lower, clear of Relay's link chips). | PASS | |
| D1 | Multipass: drag the vertical split bars in the band splitter; splits cannot pass each other. | Dragging a split line moves it (Split 2: 250 to 546 Hz). Splits stop at a neighbour, both by line and by knob (Split 2 at 2.79 kHz, Split 3 at 269 Hz). Split 1 moves only while Band 1 is on, as intended. | PASS | |
| D2 | Enabling or disabling a band lane adds or removes its split automatically. | Same (the visual and DSP follow Enabled). | PASS | |
| D3 | Mute: the band still feeds its lane, but the output is discarded. Solo mutes the other lanes. | Matches Rack.h. | PASS | |
| D4 | Output selector: MAIN, MAIN + AUX, AUX ONLY; AUX needs multi-output routing. | Main, Main + Aux and Aux Only send the right signals: Main is silent in Aux Only, each band has its own stereo pair, and Mute and Solo act on them. The comparison with Multipass is mh-dsp-synth-rack's (30 of 30 cases, Rack-QA.md). | PASS | |
| D5 | Band mixer blends dry (from the splitter) and wet. | Main Mix. | PASS (DSP-verified by its owner) | |
| R1 | Snap Heap: a routing button between adjacent lanes toggles parallel; consecutive links form one group. | Chips between lanes toggle series and parallel. Links 1 and 2 group L1 to L3, link 6 groups L6 and L7, and undo works. | PASS | |
| R2 | Enable turns a lane off completely; Mute bypasses its effects; Solo mutes the others. | Matches Rack.h (dry pass). | PASS | |
| O1 | Phase Plant generators: add from a popup at the bottom; up to 32; drag to move; Ctrl or Cmd copies; groups; a red arrow marks a missing input; load a sample by browsing or drag-and-drop; drag the play cursor, offset and loop points; Shift for fine loop length; wavetable name opens a browser, with arrows to step. | Add from a popup, up to 32, drag to move, Ctrl-drag to copy, X removes. On snap-1228-1921-1 the Sample page's start handle and both loop handles drag (start 32.0 %, loop 14.2 to 70.4 %, loop start keeps the loop end), with undo. Missing: generator groups, the red missing-input arrow, and a browser for samples and wavetables (name with step arrows). Shift for fine loop length not tested. | PART | Codex (VisualOrbit.h, Orbit.h; reserved for O7 then O1) |
| O2 | Audio-rate modulation by the green plus. | "+ Audio mod" connects one generator to another, with a choice of mode and a signed depth bar. Connecting changed the output level. Not compared with Phase Plant by ear or by null. | PASS | |
| O3 | Three effect lanes with Poly, Mute, Solo, Gain, Mix and Send to; Poly lanes must be enabled left to right. | Lane Mixer with Poly or Shared per lane, set from left to right only, plus Mute, Solo, Gain, Mix and Send. Editor tested; the sound of poly lanes was not compared. | PASS | |
| O4 | Voice: Glide enable, time and mode (always or legato); polyphony (1 = mono, oldest quiet voice stolen); mono retrigger or legato; Master Pitch with cents; Bend Range not saved in presets. | Glide, glide mode, polyphony, Legato or Retrig and Master Pitch exist. Bend Range is no longer taken from presets: loading a preset saved with 24 st keeps the instance's 2 st (Orbit::patchBend, snap-1228-1921-1); host state keeps it. Voice stealing and glide were not compared with Phase Plant (needs reference). | PASS | |
| O5 | On-screen keyboard from a status-bar icon. | Keyboard icon in the status bar; clicking a key plays a note (measured). | PASS | |
| O6 | MIDI CC modulator: move a controller to bind it; click the bottom field to rebind. | Four MIDI CC modulators. Learn binds the next controller and its value follows. | PASS | |
| O7 | Envelope graph: drag the points and curve handles. | Envelope points drag (attack 10 to 52.6 ms). On snap-1228-1921-1 the envelopes have A, D and R curves (Env curves page, OrbitDsp.h) and the graph draws them. Missing: curve handles on the graph; curves are set only by knobs. | PART | Codex (VisualOrbit.h, reserved) |

## Contour (Carve EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| K1 | 31 fixed third-octave bands. | 31 bands. | PASS | |
| K2 | Select tool: drag band markers up and down; Shift for fine; right-click a handle to type its gain. | Dragging a handle sets one band, Shift is fine, and right-clicking a handle opens a gain field. 6.5 and -4 dB were set; 40 stops at +16; undo works. With Pencil or Sculpt, right-click opens the analyzer menu. | PASS | |
| K3 | Rectangle select, drag the group, Delete resets it to 0 dB. With one channel edited, the first Delete copies the other channel and the second resets to 0 dB. | Rectangle select, group drag, Delete and Escape work. With L/R on and A = 8, B = 5 dB, the first Delete gives A = 5 and the second gives A = 0. | PASS | |
| K4 | Sculpt tool with a brush size from a slider or the scroll wheel. | Sculpt paints neighbouring bands; the scroll wheel changes the brush size. | PASS | |
| K5 | Pencil (draw freehand), Pan (drag, or drag the axis labels), Zoom (drag the gain axis, or scroll over the right axis labels). | Pencil, axis drag, scroll zoom, middle-drag pan and double-click reset work on Contour. | PASS | |
| K6 | Reference sources: Off, Sidechain (live), Factory profile, User profile, profile from a WAV, Record main or sidechain. | Menu: Capture input, Capture sidechain, Live sidechain, From WAV file, Factory profile (White, Pink, Tilt -4.5, Brown), User profile (saved list, Save current reference, Show profiles folder), Off. Tested on snap-1228-1921-1: each factory profile, silent and with noise; save writes Profile 1.pwref (240 points); it and a hand-written profile load; a broken file is refused with a message; Off clears. The factory profiles are our own slopes, not the reference's list. | PASS | |
| K7 | Match: record input, pick a target, Detail and Amount, Invert option; the result replaces the curve and stays editable. | Amount, Detail and Invert. The old bug is fixed: a +10 dB band on matching noise returns to flat, a captured 10 dB bump gives about +9.5 dB, and repeating Match changes nothing. | PASS | |
| K8 | Stereo: L/R or M/S dropdown; edit-target selector (both, L, R, M, S); Tab toggles the edit target. | Mode, Edit A/B, and Tab (moves the edit to B when not Linked, does nothing when Linked). | PASS | |
| K9 | Gain knob; Mix scales all bands toward 0 dB. | Gain knob, and Mix scales the band gains without touching Gain (Contour-QA.md; sound accuracy: see the owner's QA file). | PASS | |
| K10 | Spectrum: mode (octave bars, 1/3 octave, exact) and Falloff in the status bar. | Right-click the graph: Exact, 1/3 octave, Octave; falloff Slow, Medium, Fast. Bar modes checked by eye. Falloff timing was read in code only. The choice isn't saved. | PASS | |
| K11 | UI resize and scale in the status bar. | See C23. | PASS | |

## Vertex (Slice EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| V1 | Six types: Peak, Low Shelf, High Shelf, Notch, Low Cut, High Cut, each with Cutoff, Gain (not Notch or Cut), Q and Roll-off. | All six types, in the list and on the band pages (checked by the DSP owner in Vertex-QA.md; sound accuracy: see the owner's QA file). | PASS | |
| V2 | Add: pick a type from the palette, then click and drag on the 0 dB line. A magic-wand option chooses the type from the click position. | The Add button picks the type; click, or click and drag, on the 0 dB line adds it. "By position" gave High cut at 15 kHz. Its thresholds are our own. | PASS | |
| V3 | Drag a handle: horizontal moves cutoff; vertical moves gain (peak and shelf) or Q (cut and notch). | Peak: 400 to 650 Hz and +10 dB. Notch: vertical drag moves Q. | PASS | |
| V4 | Alt while dragging adjusts Q; the wheel over a handle adjusts Q. | Alt drag: Q 0.707 to 1.414. Wheel over the handle also changes Q. | PASS | |
| V5 | Ctrl while dragging adjusts roll-off. | Ctrl drag: 12 to 24 dB/oct. | PASS | |
| V6 | Shift while dragging gives fine adjustment. | Shift drag: 1.0 dB instead of 10.0 dB. | PASS | |
| V7 | Cut filters snap Q to 0.707 while dragging; at 6 dB/oct Q is locked to 0.707. | A Low cut with Q 1.2 snaps to 0.707 while dragged. At 6 dB/oct Q stays 0.707, with Alt too. Typing a Q on the knob at 6 dB/oct was not tested. | PASS (graph) | |
| V8 | Rectangle select and group drag; Delete removes the selected filters. | Rectangle select moves two filters together. Delete removes both, undo restores them, and Escape clears the selection. | PASS | |
| V9 | Oversampling dropdown in the status bar: Auto (default), On, Off. It is a host parameter, "Oversample", 3 values, default Auto (parameter dump). | Host parameter "Oversample" with Off, x2 and Auto (default), as a menu on the Master page. Name and texts equal the reference in mh-ableton-qa's round 6. The sound is checked by the DSP owner. | PASS | |
| V10 | Right-click a handle opens the filter list (a knob per parameter, a bypass toggle per filter, X to remove). | Right-clicking a handle opens a filter list: on/off, shape, frequency, gain and Q knobs (Shift fine, double-click reset, typed value), slope, channel, and an x to remove. Undo works; Escape, Close or another page closes it; ten filters scroll. | PASS | |
| V11 | Pan and zoom tools; axis-label drag and scroll zoom both axes. | Scroll zoom on both axes tested here. Axis drag and reset share Contour's code (K5). | PASS | |
| V12 | Offset knob shifts every frequency; Mix scales gains toward 0 dB, but not Low Cut, High Cut or Notch. | Offset and Mix follow the reference to within rounding (Vertex-QA.md): four settings that combine Mix, Gain and Offset miss the -120 dBFS bar. | PASS | |
| V13 | Stereo modes and Tab, as K8. | As K8. After Tab a new filter gets channel B. | PASS | |
| V14 | Reference and spectrum options, as K6 and K10. | Spectrum options as K10 (PASS). Reference sources as K6, same menu and folder, tested on Vertex the same way. | PASS | |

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
| T1 | Filter Table: Cutoff (harmonic 24 of the table), Resonance, Mix, phase modes Minimum, Linear, Original and Raw (latency differs by mode). | Cutoff, Resonance, Mix and the four phase modes; latency equals the reference per mode. A latency change while playing is reported to the host and Bypass follows it (statetest on snap-1228-1921-1: Prism 0 to 2048, Vertex 15 to 0). Not tried in a real host. | PASS | |
| T2 | Shaper Table: Frame, Drive, Bias, Smooth, Phase, Overflow (repeat, hold, mirror), DC Filter, Mix. | All controls, including Hold, Repeat and Mirror (sound accuracy: see the owner's QA file). | PASS | |
| T3 | Convolver: Select Sample opens the IR library, and your own samples can be imported; Start and End trim, Fade In and Out, Stretch (precomputed), Reverse, Delay (ms or tempo), Tone, Feedback, Mix. | Open WAV, drag-and-drop, Clear, and an Impulses browser: the user's installed impulse library read in place, My files with Import, and added folders. Click loads, double-click loads and closes, Up and Down step and wrap, search, Escape closes, one undo step per visit. Trim, fades, Stretch and Reverse are on the Impulse page. The Import and + Folder file dialogs were not tested. | PASS | |
| T4 | Table and IR loading: browser and library. Drag-and-drop is UNDOC on these pages, but the Phase Plant docs allow it for samples. | WAV or FLAC drop, Open WAV, and the Tables or Impulses browser on Imprint, Prism and Fold (as T3). | PASS | |
| T5 | Factory tables at default (see the tables-eq log question). | Prism and Fold load the default table from the user's own installation at run time (nothing bundled); without it they fall back to a plain table. Prism's default shows 256 frames. Sound accuracy is in Ableton-QA.md, not here. | PASS | |

## Still open (28 Dec, snap-1228-1921-1)

PASS 74, PART 3, UNDOC 2, N/A 1, FAIL 0, of 80 rows.

1. M3: the four trigger modes. Needs reference. Rack.h, mh-dsp-synth-rack.
2. O1: generator groups, the red missing-input arrow, a sample and wavetable browser. VisualOrbit.h and Orbit.h, Codex.
3. O7: curve handles on the envelope graph. VisualOrbit.h, Codex.
4. C6 and C25: wheel on a knob, hover readout. Needs reference (host probe).

## Visual faults still open

None. Both earlier faults are fixed on snap-1228-1921-1: Imprint's Source window draws the loaded impulse's waveform, and Contour's gain labels end at +16 and -16 like its bands (the graph keeps a margin beyond them; a band dragged to the top stops on the +16 line).

Fixed and re-tested before: Drift's readout, the 20 kHz handle, the MIDI pages, the scroll bar colour, Orbit's generator order, the preset browser's fields and Relay's link chips.

BEHAVIOR-QA DONE is not claimed until these rows are PASS, N/A or documented.

Test cases: `work/b-vqa-rack-vis/behav_graph.py`, `behav_more.py`, `behav_last.py` and `behav_match2.py`.
