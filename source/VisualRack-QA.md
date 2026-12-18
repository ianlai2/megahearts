# VisualRack QA (Divide id 5, Relay id 9)

Owner: mh-vqa-rack. File under test: `outputs/Source/VisualRack.h`. DSP reference: `outputs/Source/Rack.h` (re-read at 12:09 Dec 18, with `viewRate`).

## Method

- Harness: private copy of the shared `work/visrender/main.cpp` in `work/b-vqa-rack-vis/`. It adds a `crop=DIR` key that also saves the 740x202 plot rectangle at 2x. Source snapshot `work/b-vqa-rack-src/` forwards `VisualRack.h`, `Rack.h` and `Engine.h` to `outputs/Source` and copies the other files. Build: `work\build-vqa-rack.cmd` into `work/b-vqa-rack`. Final build: 0 errors, 0 warnings.
- Cases: `work/b-vqa-rack-vis/divide.cases` has 47 cases and `relay.cases` has 99. Run them with `crop=plot` appended (the `*.run` files).
  - Divide: 0 to 5 bands, outer-only bands, splits all at 60 Hz, all at 12 kHz, 60/61/11999/12000 Hz, 1 Hz apart, and crossed. Also mute, solo, solo+mute, Pre/Post off, gain -90/+10, Post and pan values, Input/Output/Mix extremes, slots loaded with reversed order, 44.1/48/96 kHz, and pages 0 to 18.
  - Relay: all 64 link layouts, pan and gain extremes, In/Out/Mix extremes with Add sum, Off/Mute/Solo combinations (series and parallel), a whole parallel group Off, solo exclusion and slot effects (series, all-parallel, pairs, two groups). Also the longest effect names in every slot (series, all-parallel, mixed) and pages 0 to 18.
- Output: full editor shots in `outputs/screenshots/Divide/` and `outputs/screenshots/Relay/`, and 2x plot crops in `.../plot/`. All 146 renders were inspected (`rack-default.png` is the default case, named so it does not overwrite mh-build-lead's `default.png`).
- Editor resize is not applicable. `Editor.h` calls `setSize(1016,690)` and never `setResizable`, so the plot is always 740x202.

## Verified

- **LR4 math.** Band n is the Butterworth-squared low-pass `1/(1+a^4)` multiplied by the magnitudes of all earlier high-passes. `a = tan(pi f/fs)/tan(pi fc/fs)`, and fc uses the same `min(fc/fs, .46)` clamp as `Rack::coeff`. This is identical to `Rack::Split` and `Rack::multiband` (the all-pass alignment has unity magnitude). Adjacent bands cross at -6.02 dB (the middle grid line) directly under each split marker.
- **Split ordering.** The split ordering clamp and active-band list repeat `Rack::update`. Crossed knobs show the effective, clamped splits, for example 5000/5001/8000/8001 Hz.
- **Relay layouts.** All 64 layouts are topologically correct. The stage count equals 7 minus the number of parallel links, and boxes are grouped by runs of parallel links (as in `Rack::series`).
- **Page highlight.** Lane/Band pages 1 to 7 and Mixer 1 to 4 (lane pairs) highlight the correct items on both devices.
- **Paint thread.** It reads only `Engine::p()` atomics, constructor-time control indices, immutable option StringArrays and `Rack::viewRate` (atomic, relaxed). It does not read audio buffers, filter state, smoothed values or the audio thread's active list.
- **Allocation.** Each paint creates bounded juce::Path objects (at most 5 curves and 5 fill copies), a stack array `mag[5][329]`, and the Strings and fonts used for text. All of this runs on the message thread at 25 Hz. Nothing grows without a bound.
- **No NaN or flat-line artefacts.** None appear in any case. With 0 bands the plot is empty and shows "ALL BANDS OFF"; with 1 band it shows a flat line and "FULL RANGE". A rate guard falls back to 48 kHz if `viewRate` is not plausible, and the frequency axis is clamped below Nyquist.


## Update 13:20 Dec 18: re-check against the parameter-identity Rack.h (12:30)

Rack.h changed under this QA: lane Mode became hidden Enabled plus host Mute/Solo; gain/pan/mix/post are normalised host values with reference text; Relay lanes that are off, muted or excluded by solo pass their input on dry; a soloed Pre FX without a band solo outputs Pre FX alone; a muted Pre FX silences the bands; splits are limited by their neighbours (`Rack::splitFrequency`). VisualRack.h now follows all of this:
- Split curves and labels use `Rack::splitFrequency()` (the DSP's own function) and the knob text via `controlText()` (Engine.h, same function as the knobs), so readouts equal the knobs and the audio.
- Lane state comes from Enabled/Mute/Solo exactly as `Rack::update()`. States: OFF, MUTE, EXCL (silenced by a solo elsewhere, by Pre FX solo, or by a muted Pre FX), SOLO, ON.
- Relay wires are always live (every lane passes signal, dry or processed); dim boxes mark dry lanes.
- Key shows gain and pan as host text (for example "-0.00 dB  100 % L"); Post as "Post 38 %".
- Selection follows the editor page by group name (the page order changed: Divide Band 1-5 = pages 1-5, Pre FX 6, Post FX 7; Relay Lane 1-4 = 1-4, Lane 5-7 = 12-14).
- Harness: the private snapshot adds `pwEngine()` (snapshot Suite.cpp only) so cases can set hidden controls by engine name, plus `--groups` and `dump=GROUP`. Case files were rewritten for the new names (40 Divide, 90 Relay). All renders re-inspected on 8-up sheets; 0 warnings.

Observation for mh-dsp-synth-rack (not a visual bug): `effectiveSplit` limits a split by its neighbours' raw knob values, so crossed knobs can give out-of-order effective splits (x_crossed: 186 Hz, 5.38 kHz, 215 Hz, 8.62 kHz). The visual shows exactly that. If Multipass orders them, Rack.h should too.

## Fixes in VisualRack.h (first pass)

1. **Readouts equal the knob text.** A local `text(k)` copies `Panel::display()` from Editor.h exactly. It is used for:
   - split frequencies (the default shows "250 Hz" and "3000 Hz", not 249/2999);
   - lane gain (for example "10.0 dB" and "-90.0 dB", matching the knob);
   - pan, Post, Relay In/Out/Mix ("100.0 %") and the sum mode.
   This removes the earlier "+" sign and "-inf dB" text, which differed from the knobs.
2. **Sample rate.** Divide curves use `Rack::viewRate` (atomic, written in `prepare`), and the header shows the rate ("LR4 / 96.0 kHz"). Before this fix the 44.1/48/96 kHz renders were pixel-identical, with up to 9.7 px (of 88) error at 96 kHz for a 12 kHz split. They now differ as the DSP does.
3. **Divide y axis.** Added a 0 dB / -6 dB / -inf scale. The plot starts at x=52, and the curve uses 2 px per column over 328 columns.
4. **Divide band names.** Each name is placed at the middle of its band, under its own curve or just above a low peak. It is drawn only where no other curve, split marker or name crosses the box. Narrow bands now get names (for example B2 between 169 and 250 Hz), and names no longer sit on curves (B4 and B5 at 96 kHz, B5 at the 12 kHz split).
5. **Divide selected band.** It is stroked last, so other bands no longer cover it.
6. **Relay pan.** Pan is now shown next to gain in the key when it is off centre, as the knob prints it.
7. **Relay bypass.** When no lane in a stage is enabled (Off or excluded), `Rack::series` passes the stage input through, so those wires are now drawn live. Before this fix they were drawn grey, as if broken.
8. **Relay lane state.** Single-lane boxes now show the state when it is not ON ("L2 EXCL", "L1 OFF", "DRY"). A muted lane with a solo elsewhere shows EXCL (DSP: excluded), not MUTE.
9. **Relay header.** "PARALLEL / AVERAGE" is now "PARALLEL SUM: AVERAGE" (or ": ADD"), so an all-series rack no longer reads as parallel.
10. **Cosmetic.** Removed the doubled dots where the first or last group junction met the rack I/O dot. Seven parallel rows are now 13 px with 11 pt text, and wide rows use a left-aligned 76 px title column.

## Open

- A few very narrow Divide bands still have no name in the graph because no clear box exists. Examples: B4 at 3000 to 4040 Hz in the default 5-band layout, B2 and B4 when splits are 1 Hz apart, and B5 against a 12 kHz split at 48 kHz. The key row below the graph always names every band.
- When a Divide band's Post is below 100 %, the key shows "Post x %" in place of gain and pan. Gain and pan are on the Mixer pages.
- The curves show the crossover magnitude only. They do not include band gain, pan or slot effects.
- `text(k)` copies `Panel::display()`. If mh-build-lead adds the shared `controlText` (requested by mh-vqa-ember), switch to it. If the coordinator's parameter-identity work changes the display strings or hides Rack controls from the host, re-check this visual: it reads controls by index through `Engine::controls`, not through host parameters.
