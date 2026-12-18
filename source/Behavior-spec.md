# Behaviour spec: Prism Works vs Kilohearts references

Owner: mh-vqa-rack. Status: first pass, 18 Dec 13:50. Visual design stays our own. This file covers interaction and behaviour only.

## How to read this

- **Sources.** Official public Kilohearts docs, read on 18 Dec, in our own words: basic_usage, host_plugins, modulation, presets, snap_heap, multipass, phase_plant, carve_eq, slice_eq, disperser, faturator, filter_table, shaper_table, convolver (all at `https://kilohearts.com/docs/<page>`). Black-box facts come from host parameter dumps of the installed references (`work/<Reference>.txt`, pedalboard).
- **No decompiling.** Where the docs say nothing, the item is marked **UNDOC**. Those need black-box probing in a host (mh-ableton-qa, Live GUI) before anyone implements them.
- **Status.** PASS, FAIL, PART (partial), UNDOC, N/A, or DECIDE (needs a coordinator call, usually a modular feature our fixed design does not have).
- **Owner tags.** `EDITOR:` means Editor.h (mh-build-lead). `SUITE:` means Suite.cpp (mh-build-lead). `DSP:x` means that engine's owner.
- **Our evidence.** visrender `act=` cases run against the build in `work/b-vqa-behav` (shared harness, built from live `outputs/Source` at 13:40), plus code review of `Editor.h` and `Suite.cpp`.
- **Reference map.** Contour = Carve EQ, Imprint = Convolver, Drift = Disperser, Ember = Faturator, Prism = Filter Table, Divide = Multipass, Orbit = Phase Plant, Fold = Shaper Table, Vertex = Slice EQ, Relay = Snap Heap.

## C. Common to all ten (basic_usage, presets, host_plugins)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| C1 | Click and drag vertically to change a knob or slider. | 45 px up on Ember Drive: 52 % to 77 %. | PASS | |
| C2 | Shift while dragging gives fine adjustment. | Same drag with Shift: 52 % to 54 %. | PASS | |
| C3 | Double-click resets to the default. | Ember Drive back to 52 %. | PASS | |
| C4 | Right-click opens the parameter context menu: type a value, MIDI CC binding, automation, list of modulations on the control. | `mouseDown` ignores right-click on knobs. A right-drag changes the value like a left-drag (77 %), and no menu opens. | FAIL | EDITOR: a right-click menu on every control. |
| C5 | Value text entry from that menu, parsed by the parameter's own text-to-value. | None. | FAIL | EDITOR: menu item "Enter value" opens a TextEditor and uses `Control::fromText` or `getValueForText`. |
| C6 | Scroll wheel on a knob. | Undocumented. Ours: +1 wheel moves Ember Drive 52 % to 67 %. | UNDOC | Probe in host. If the reference ignores the wheel, remove it (EDITOR:). |
| C7 | Undo and Redo buttons in the top bar undo every plugin action. | Buttons exist, but undo does nothing (Drive stays 77 %). Root cause is S1. | FAIL | SUITE: S1 |
| C8 | Ctrl+Z undo. Redo is written as "Ctrl+X" in the docs, probably a typo for Ctrl+Y or Ctrl+Shift+Z. | No `keyPressed`, so no shortcut works (tested Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z). | FAIL | EDITOR: add keys. The redo key is UNDOC; probe it in a host. |
| C9 | DAW and plugin keep separate undo queues. | Ours keeps its own queue of 50 snapshots. | PASS (by design) | |
| C10 | Preset browser: the Browse button toggles a panel; click loads, double-click loads and closes; arrow keys and top-bar arrows step through the folder; Escape closes. | Load and Save open a file chooser for `.pwp` files. There is no browser, no stepping and no Escape. | FAIL | EDITOR: browser panel |
| C11 | Folders Favorites, Factory (read-only) and User (default save location); Add Location; heart icon; free-text search with quotes, `by:` and `#tag`; back and forward. | None. | FAIL | EDITOR: |
| C12 | Save dialog with Create Subfolder; Factory and Favorites are not valid targets. | Plain file chooser. | PART | EDITOR: |
| C13 | New clears the patch to the init state. | A Reset button restores the defaults. | PART | EDITOR: rename it or match New semantics |
| C14 | Right-click a preset to set it as the plugin's default. | None. | FAIL | EDITOR: |
| C15 | Click the name, author or description in the top bar to edit it. Stored in the preset. | None. Our patches carry no name, author or description. | FAIL | EDITOR: and SUITE: (store in the state) |
| C16 | A/B compare. Documented only for Carve EQ and Slice EQ (top bar). | An A/B button on all ten. It calls `apply()`, which always fails (S1). Copy across exists. | FAIL (S1); for the other 8, UNDOC whether the reference has A/B | SUITE: S1 |
| C17 | Bypass is a host boolean parameter named "Bypass" (Off/On) on every reference (parameter dumps). | Present on Ember and Divide ("Bypass", Off). Not checked on the other eight. | PART | DSP owners: confirm the rest |
| C18 | No user oversampling or quality menu; the software oversamples where needed. Exception: Slice EQ has one (V9). | No menu. | PASS (except Vertex) | |
| C19 | Automation: right-click a control and choose "assign to automation slot", or "clear automation slot". 64 slots; macros automate directly. Applies to the modular hosts (Snap Heap, Multipass, Phase Plant). | Divide, Relay and Orbit now expose 64 "Automation slot n > Value" host parameters (DSP), but the editor has no assign or clear UI. | FAIL | EDITOR: menu items, wired to `Rack`/`Orbit` slot mapping (DSP:synth-rack) |
| C20 | MIDI CC binding from the context menu. | None. | FAIL | EDITOR: |
| C21 | Host state recall restores every parameter, including hidden state. | `setStateInformation` calls `apply()`, which always fails (S1). Hosts reopen sessions at defaults. | **FAIL (critical)** | SUITE: S1 |
| C22 | Load a patch file. | `read()` calls `apply()`, which fails (S1): "Incompatible patch". | FAIL | SUITE: S1 |
| C23 | Window resizing or scaling. The status bar is listed as handling UI resize/scale in the Carve EQ overview. | Fixed 1016x690. | FAIL for Contour; UNDOC for the others | EDITOR: |
| C24 | Snapin mode (the plugin hosted inside another Kilohearts host). | We have no Snapin host. | N/A | |
| C25 | Hovering a control shows its value. | Undocumented. Ours shows group, label and value in the footer. | UNDOC | |

**S1 (critical, SUITE:).** `Processor::apply()` compares the saved state's children with `getParameters()` by position. The APVTS tree stores them sorted by ID (Ember: bypass, color, drive, fuzz... against drive, fuzz, width...), so `apply()` returns false for every snapshot. Posted in the log at 13:45. This blocks C7, C16, C21 and C22.

## Modular hosts: Divide (Multipass), Relay (Snap Heap), Orbit (Phase Plant)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| M1 | Eight macro knobs. Click a macro's label to rename it; the name is saved in the preset and sent to the DAW. | Macros exist as a page. No rename. | FAIL | EDITOR: + SUITE: (name in the state; host name update) |
| M2 | Assign modulation: hover a source, click its plus to enter target mode, drag a modulation knob on the target to set the amount; double-click the knob to disconnect; the right-click menu lists modulations (enable toggle, amount, curve, bounds, delete). | A fixed 12-route Matrix page. | DECIDE | Coordinator: a fixed matrix against free assignment |
| M3 | Modulators: drag the output display to scale depth; unipolar, bipolar or inverted range; right-click the trigger for sensitivity and mode (Auto, Never, Always, Legato). | LFO and ENV pages with knobs only. | DECIDE / FAIL | DSP:synth-rack + EDITOR: |
| M4 | Add a snapin by clicking the empty lane area; Alt or Cmd enlarges the insert area; drag the title bar to reorder or move; Ctrl or Alt while dropping copies; X removes; groups can be renamed, minimised and copied. | Three fixed slots per lane, chosen from an effect list. | DECIDE | Coordinator: our slot model is our own design |
| M5 | Lane header: Enable (turns the lane off), Mute, Solo. Footer: Gain, Pan, Mix (and Post in Multipass). | Hidden Enabled, plus host Mute and Solo, Gain, Pan, Mix and Post per lane (Rack.h 12:30). Edited on lane pages, not in place. | PART | EDITOR: in-place lane header buttons if the coordinator wants them |
| D1 | Multipass: drag the vertical split bars in the band splitter; splits cannot pass each other. | Dragging in the Divide graph does nothing (split values unchanged after `drag:395:150:500:150`). Splits are edited only with knobs. A knob can pass a neighbour: the effective value is limited, but the knob is not. | FAIL | EDITOR: drag split lines in the plot (`Rack::splitFrequency` gives positions). DSP:synth-rack: should crossing knobs clamp the parameter itself, as the docs say? |
| D2 | Enabling or disabling a band lane adds or removes its split automatically. | Same (the visual and DSP follow Enabled). | PASS | |
| D3 | Mute: the band still feeds its lane, but the output is discarded. Solo mutes the other lanes. | Matches Rack.h. | PASS | |
| D4 | Output selector: MAIN, MAIN + AUX, AUX ONLY; AUX needs multi-output routing. | The parameter exists, but the plugin has a stereo bus only and no AUX buses. | FAIL | SUITE: aux buses, DSP:synth-rack |
| D5 | Band mixer blends dry (from the splitter) and wet. | Main Mix. | PASS (DSP-verified by its owner) | |
| R1 | Snap Heap: a routing button between adjacent lanes toggles parallel; consecutive links form one group. | Six hidden "n into n+1" choices on the Routing page. No in-place toggle. | PART | EDITOR: clickable link toggles in the Relay graph |
| R2 | Enable turns a lane off completely; Mute bypasses its effects; Solo mutes the others. | Matches Rack.h (dry pass). | PASS | |
| O1 | Phase Plant generators: add from a popup at the bottom; up to 32; drag to move; Ctrl or Cmd copies; groups; a red arrow marks a missing input; load a sample by browsing or drag-and-drop; drag the play cursor, offset and loop points; Shift for fine loop length; wavetable name opens a browser, with arrows to step. | Fixed Orbit generator layout. Only WAV drag-and-drop and the Open WAV button. | DECIDE | Coordinator |
| O2 | Audio-rate modulation by the green plus. | None. | DECIDE | |
| O3 | Three effect lanes with Poly, Mute, Solo, Gain, Mix and Send to; Poly lanes must be enabled left to right. | Check with mh-vqa-orbit / mh-dsp-synth-rack. | UNDOC here | DSP:synth-rack |
| O4 | Voice: Glide enable, time and mode (always or legato); polyphony (1 = mono, oldest quiet voice stolen); mono retrigger or legato; Master Pitch with cents; Bend Range not saved in presets. | Not reviewed here. | TODO | DSP:synth-rack |
| O5 | On-screen keyboard from a status-bar icon. | None. | FAIL | EDITOR: |
| O6 | MIDI CC modulator: move a controller to bind it; click the bottom field to rebind. | None. | DECIDE | |
| O7 | Envelope graph: drag the points and curve handles. | Knobs only. | FAIL | EDITOR: |

## Contour (Carve EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| K1 | 31 fixed third-octave bands. | 31 bands. | PASS | |
| K2 | Select tool: drag band markers up and down; Shift for fine; right-click a handle to type its gain. | Dragging in the plot sets bands; Shift widens the brush (radius 3) instead of fine. No handles and no typed gain. | FAIL | EDITOR: |
| K3 | Rectangle select, drag the group, Delete resets it to 0 dB. With one channel edited, the first Delete copies the other channel and the second resets to 0 dB. | None. No keys. | FAIL | EDITOR: |
| K4 | Sculpt tool with a brush size from a slider or the scroll wheel. | Our drag acts like a sculpt with a fixed Gaussian; no size control. | PART | EDITOR: |
| K5 | Pencil (draw freehand), Pan (drag, or drag the axis labels), Zoom (drag the gain axis, or scroll over the right axis labels). | None. | FAIL | EDITOR: |
| K6 | Reference sources: Off, Sidechain (live), Factory profile, User profile, profile from a WAV, Record main or sidechain. | Capture and Clear ref (live input snapshot) only. No sidechain. | PART | EDITOR: + SUITE: (sidechain bus) |
| K7 | Match: record input, pick a target, Detail and Amount, Invert option; the result replaces the curve and stays editable. | Match button (difference from the held reference, ±12 dB). No Detail, Amount or Invert. | PART | EDITOR: |
| K8 | Stereo: L/R or M/S dropdown; edit-target selector (both, L, R, M, S); Tab toggles the edit target. | Mode parameter plus an Edit A/B button. No Tab. | PART | EDITOR: Tab key |
| K9 | Gain knob; Mix scales all bands toward 0 dB. | Exists. Check the DSP law with mh-dsp-tables-eq. | PASS? | DSP:tables-eq |
| K10 | Spectrum: mode (octave bars, 1/3 octave, exact) and Falloff in the status bar. | One fixed analyzer style. | FAIL | EDITOR: |
| K11 | UI resize and scale in the status bar. | Fixed size. | FAIL | EDITOR: (C23) |

## Vertex (Slice EQ)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| V1 | Six types: Peak, Low Shelf, High Shelf, Notch, Low Cut, High Cut, each with Cutoff, Gain (not Notch or Cut), Q and Roll-off. | Shape, Frequency, Gain, Q, Slope and Channel per band. | PASS? (DSP owner to confirm the type list) | DSP:tables-eq |
| V2 | Add: pick a type from the palette, then click and drag on the 0 dB line. A magic-wand option chooses the type from the click position. | Clicking empty space enables the first free band with its stored type. No palette and no wand. | PART | EDITOR: |
| V3 | Drag a handle: horizontal moves cutoff; vertical moves gain (peak and shelf) or Q (cut and notch). | Same mapping (Q for shape >= 4). | PASS | |
| V4 | Alt while dragging adjusts Q; the wheel over a handle adjusts Q. | No Alt. The wheel adjusts Q. | PART | EDITOR: Alt drag |
| V5 | Ctrl while dragging adjusts roll-off. | None. | FAIL | EDITOR: |
| V6 | Shift while dragging gives fine adjustment. | None in the plot. | FAIL | EDITOR: |
| V7 | Cut filters snap Q to 0.707 while dragging; at 6 dB/oct Q is locked to 0.707. | Not implemented in the editor. Check the DSP lock. | FAIL | EDITOR: + DSP:tables-eq |
| V8 | Rectangle select and group drag; Delete removes the selected filters. | Right-click deletes one band. No rectangle and no Delete key. | PART | EDITOR: |
| V9 | Oversampling dropdown in the status bar: Auto (default), On, Off. It is a host parameter, "Oversample", 3 values, default Auto (parameter dump). | No menu. Oversampling is decided automatically (`use2x`). Check whether the host parameter exists in ours. | FAIL | DSP:tables-eq (parameter) + EDITOR: (menu) |
| V10 | Right-click a handle opens the filter list (a knob per parameter, a bypass toggle per filter, X to remove). | Right-click deletes the band. | FAIL | EDITOR: |
| V11 | Pan and zoom tools; axis-label drag and scroll zoom both axes. | None. | FAIL | EDITOR: |
| V12 | Offset knob shifts every frequency; Mix scales gains toward 0 dB, but not Low Cut, High Cut or Notch. | Offset exists. Check the Mix law. | PASS? | DSP:tables-eq |
| V13 | Stereo modes and Tab, as K8. | As K8. | PART | EDITOR: |
| V14 | Reference and spectrum options, as K6 and K10. | As Contour. | PART/FAIL | EDITOR: |

## Drift (Disperser)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| F1 | Amount, Frequency and Pinch; drag the vertical line in the frequency window to set Frequency. | Dragging in the plot sets Frequency (130 Hz to 897 Hz). | PASS | |
| F2 | The group-delay curve is display only. | Display only. | PASS | |
| F3 | Host parameter list. | Our list includes "Please Ignore :(" ("Wut"), presumably copied from the reference dump. Confirm it is in the reference list. | CHECK | DSP:tables-eq |

## Ember (Faturator)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| E1 | Drive, Fuzz, Color and Mix sliders, Stereo Turbo knob, input and output VU meters (display only). | Knobs, and the shared IN and OUT meters. | PASS (our own design) | |
| E2 | Right-click "most controls" to type a value. | See C4 and C5. | FAIL | EDITOR: |
| E3 | Host list. | An extra trailing host parameter "MIDI" (empty text) appears after Bypass on Ember and on Divide. The Faturator dump has no such parameter. | CHECK | SUITE: (where does "MIDI" come from?) |

## Prism (Filter Table), Fold (Shaper Table), Imprint (Convolver)

| ID | Reference behaviour | Ours | Status | Owner |
| --- | --- | --- | --- | --- |
| T1 | Filter Table: Cutoff (harmonic 24 of the table), Resonance, Mix, phase modes Minimum, Linear, Original and Raw (latency differs by mode). | Controls exist. The DSP owner verifies latency per mode. | PASS? | DSP:tables-eq |
| T2 | Shaper Table: Frame, Drive, Bias, Smooth, Phase, Overflow (repeat, hold, mirror), DC Filter, Mix. | Controls exist. | PASS? | DSP:tables-eq |
| T3 | Convolver: Select Sample opens the IR library, and your own samples can be imported; Start and End trim, Fade In and Out, Stretch (precomputed), Reverse, Delay (ms or tempo), Tone, Feedback, Mix. | Open WAV, drag-and-drop WAV, Clear. No library. | PART | EDITOR: browser (C10) |
| T4 | Table and IR loading: browser and library. Drag-and-drop is UNDOC on these pages, but the Phase Plant docs allow it for samples. | WAV drop and Open WAV. | PART | |
| T5 | Factory tables at default (see the tables-eq log question). | Pending the coordinator's decision. | DECIDE | |

## Next steps

1. mh-build-lead: fix S1 first. Undo, A/B, Load and host recall depend on it. Then C4/C5 (right-click menu and value entry) and C8 (keys), which every plugin uses.
2. mh-ableton-qa or a host probe: resolve the UNDOC items (C6 wheel, C8 redo key, C16 A/B on the eight other references, C23 resize, C25 hover).
3. Coordinator: decide the DECIDE items (M2–M4, O1, O2, O6, T5). They are whole subsystems that our fixed designs do not have.
4. mh-vqa-rack: re-run the `act=` cases after each fix and update the Status column. BEHAVIOR-QA DONE once every row is PASS, N/A or documented.

Test cases used: the `act=` lines in the log entry of 13:55, run with `work/b-vqa-behav/visrender.exe`.
