# VisualOrbit QA (id 6, Orbit)

Owner: mh-vqa-orbit. File: `outputs/Source/VisualOrbit.h`. Status: done against the `Orbit.h` on disk on 2026-12-18 (24 editor pages, 234 controls).

## Harness
- Private harness: `work/b-vqa-orbit/src/render.cpp`, built by `work/b-vqa-orbit/build.cmd` into `work/b-vqa-orbit/build`. It includes the live headers and paints `::drawVisual` at 740x202, the `Editor.h` plot rectangle.
- Run: `work/b-vqa-orbit/build/orbitrender_artefacts/Release/orbitrender.exe <outdir> [name filter]`.
- Each case creates a fresh `Orbit`, calls `prepare(rate)`, sets `viewRate` as `Processor::prepareToPlay` does, then sets controls.
- Each case also checks:
  - Unclipped pass: any pixel drawn outside the plot rectangle is reported as `OVERFLOW`.
  - Heap allocations per paint (a global `operator new` counter) and paint time (second of two paints).
  - Page map: the harness exits with code 4 if the control groups no longer match the 24 pages that `VisualOrbit.h` assumes. This guards against a reorder in `Orbit.h`.
  - Filter cases also write `<case>_check.png`. It overlays cyan dots at the steady-state RMS magnitude of the real `Orbit::Filter::run` (two stages for LP 24/HP 24) at that case's sample rate, at 15 frequencies from 20 Hz to 20 kHz. Dots are clamped to the ±36 dB frame.
- Contact sheets: `work/b-vqa-orbit/sheet.py <dir> <outdir>`.

## Cases (186; 239 PNGs with the `_check` overlays)
- Defaults on all 24 pages (`00_gen1_default` … `23_auto8_default`).
- Generator 1, every source (Off, Sine, Triangle, Saw, Pulse, Morph, Wavetable, Noise, Steps, Sample, Granular) at Shape 0, 0.5 and 1.
- Unison 7 with detune 100 ct; unison 2 with detune 0.
- Pitch extremes: ±48 st, ±100 ct, harmonic 0/16, shift ±500 Hz, master pitch ±60, wheel 100 with bend 48.
- Wavetable at frame size 4096; granular extremes; a 0.1 % sample region with Ping pong; three generators with mixed levels and outputs.
- Cross mod: all three slots with different sources and modes, depths -1, 1 and 0.37.
- Envelopes: all minimum, all maximum, mixed.
- Voice: polyphony 1 with velocity 0; polyphony 64 with velocity 1.
- Sample page: density 1 with grain 5 ms; density 8 with grain 500 ms.
- Filters: 8 types × cutoff 20/2500/20000 Hz × Q 0.707/15, plus LP Q 0.5. Drive: 5 types × 0/36 dB × bias -1/0/1. Lane 3: HP 24, filter first, send Mute.
- Sample rate: LP 15 kHz Q 15 at 44.1, 48 and 96 kHz; generator page at 44.1 and 96 kHz.
- LFOs: every wave, sync 1/8 beat, speed 100 Hz, phase 0.25/0.999/1, speed 0.01 Hz.
- Macros at 0, 50 and 100 with all 12 routes assigned; mixed macros.
- Matrix: longest source and destination names, depth ±1/0.005/-0.333; Slots 61–64 on Matrix 3.
- Mixer: -96/+10/-9.1 dB, solo, mute, Send = Mute/Lane 3; all solo.
- Automation: all 64 slots set to 0–100 %, 12 routes on each page's slots (one with depth 0), all 8 pages.
- Host scale 1.5x and 2x on a generator page, a matrix page and the envelope page.

## Screenshots
- `outputs/screenshots/Orbit/before/`: before fixes, with `render-report.txt`.
- `outputs/screenshots/Orbit/after/`: after fixes, with `render-report.txt`.
- `outputs/screenshots/Orbit/editor/`: the full 1016x690 editor, rendered by the shared `work/visrender` (built in `work/b-vqa-orbit-vr`; cases in `work/b-vqa-orbit/editor-cases.txt`).
  - Covers all 24 pages, lane 1 LP 15 kHz Q 15 at 44.1 and 96 kHz, mixer at -96 dB, and a Wavetable generator.
  - This confirms four things through the real `Processor`: `VisualOrbit.h` compiles inside Core; the `dev.page` to visual-page mapping holds; `prepareToPlay` feeds `viewRate` (the 44.1 and 96 kHz curves differ); and the visual readouts equal the knob text beside them.

## Fixes made in VisualOrbit.h
1. **Sample rate.** The filter response now uses `Engine::viewRate` (an atomic, stored by `Processor::prepareToPlay`) instead of a fixed 48 kHz. It also applies the DSP's cutoff limit (`clip(cutoff/sr, .0001, .46)`) and Q limit (`0.5..15`). The 44.1, 48 and 96 kHz renders now differ as the DSP does; for example, LP 15 kHz Q 15 at 20 kHz reads -22.2, -14.4 and -0.5 dB. The DSP dots sit on the curve at all three rates.
2. **Curves at the frame limits.** The filter curve is clipped to the graph rectangle and may leave the frame (clamp ±1.2), so it no longer runs flat along the ±36 dB edge. This affects the +47 dB peak of LP 24/HP 24 at Q 15 and the deep stop bands.
3. **Filter axes.** Vertical lines are at 20, 50, 100, 200, 500 Hz and so on up to 20 kHz; the decades are brighter and labelled "100", "1k", "10k", "20k" and "Hz". Horizontal lines are at 0, ±12, ±24 and ±36 dB, with "+24 dB" and "-24 dB" labels. The 31 px rows that did not match round dB values are gone.
4. **Lane pages** have the title "LANE n / FILTER TYPE". The drive footer also shows the bias.
5. **Generator frequency.** The readout is limited to ±0.48·sr as in the DSP (`gen_pitch_max` showed "36331372.00 Hz"; it now shows "23.04 kHz"). It is formatted in kHz above 1 kHz. The wheel term is clamped to ±1 as in the DSP.
6. **Wavetable, Sample and Granular** generator pages keep the "GEN n / SOURCE" title. The wavetable footer reads "First frame / Last frame"; the sample and grain footers show Start and Length.
7. **Noise preview.** The one-pole filter is settled for 1024 steps before drawing, so the preview no longer starts at 0 for high Shape values.
8. **Steps preview.** A new target is drawn whenever `int(t*13)` changes. Before, the trigger relied on `frac(t*13)` landing exactly at the wrap.
9. **Readouts.** Every value readout now uses `controlText()` (the knob's own display text) per the coordinator rule. Choice and stepped controls are rounded with `lround`, as the DSP does, instead of truncated with `int()`.
10. **Envelope at 100 % sustain.** The decay segment has zero length, matching the DSP, which enters sustain immediately.
11. **All pass.** The magnitude is drawn as a flat muted line, and the phase response (0 to -360°) is drawn as the accent trace with a "Phase 0 to -360 deg" label.
12. **Voice page.** The velocity line has a "Velocity sensitivity" readout, and the axis reads "Note velocity 0 … 127".
13. **Macros and automation.** A route counts only when its depth is nonzero (a zero-depth route does nothing in the DSP). Slots and macros with routes are highlighted. The header reads "Routes with nonzero depth".
14. **Mixer.** At -96 dB the bar is empty and the readout is the knob text ("-96.0 dB").
15. **Stroke joins and clipping.** Traces use beveled joins, and the filter trace is clipped to its graph. The before run's single overflow (a 1/255-level stroke spike, LP 24 at 2500 Hz) no longer occurs; which of the two changes removed it was not isolated.
16. **Region readouts** (Root note, Spray, Frame) sit on a dark backing plate, so they stay legible where a region edge crosses them.
17. **All-pass labels.** The "+24 dB" and "-24 dB" labels are hidden on the all-pass page, which shows phase.
18. **Paths.** `Path::preallocateSpace` is used for the long traces.

## Results after fixes
- Overflow outside the plot: 0 of 186 cases (before: 1).
- Which PNGs I viewed myself:
  - Before: all 266 PNGs, as contact sheets.
  - After: about 65 of the 186 cases, chosen to cover every page and every changed element. This includes the LFO, drive at bias -1/+1, extreme envelopes, notch and HP at 20 kHz, matrix 3, the sample density cases, a 1.5x and 2x scale render, and region labels.
  - Editor: all 28 full-editor renders.
  - Unviewed after-fix cases differ from viewed ones only in parameter values on the same code paths. The overflow check passed for all of them.
- DSP agreement: in every `_check` image I viewed (LP, HP, BP, notch, LP 24, HP 24, at 20 Hz, 2500 Hz and 20 kHz, and at 44.1, 48 and 96 kHz), the dots sit on the curve inside the ±36 dB frame.
- These also match the `Orbit.h` maths, checked by reading the source and the renders: drive (`Orbit::drive`), oscillator shapes (`Orbit::shapeWave`), LFO shapes (`lfoTick`), the ADSR stage maths, grain overlap (start interval = size/density), unison detune ratios and the velocity gain law.
- Paint cost: at most 5.3 ms per paint and at most 780 heap allocations per paint. The allocations are JUCE `String`, `Font` and `Path` temporaries in the `label()` helper and the traces; there are no data-sized buffers.
- Thread safety: paint reads only `Engine::p()` atomics, the constant control metadata and the atomic `Engine::viewRate`. It does not read voices, `Orbit::sr`, the sample buffer or any audio data.
- No NaN: non-finite trace values are replaced by 0. I saw no flat-line artefacts in the viewed renders.

## Not applicable
- Editor resize: `Editor.h` fixes the window at 1016x690 (no `setResizable`). Host scale 1.5x and 2x renders were clean.
- Long slot names: slot labels are the fixed strings "Slot 1" to "Slot 64", and only 12 matrix routes exist. The longest route names (Pressure → 3 Cutoff, Slot 64 → 3 Drive) fit.

## Open issues and notes
- **Label crossings.** On the filter graph, a curve can cross the small "+24 dB" or "-24 dB" labels (for example LP 24 at 20 Hz, Q 15). The text stays readable.
- **Host surface change (done after this QA).** `Orbit.h` now lists Phase Plant's 95 host parameters first and hides the rest. `VisualOrbit.h` maps an editor page to its layout by group name, so page order no longer matters. After the change: 186 cases, 0 overflow on the final `Orbit.h`. 12 of 24 full-editor pages were viewed and are correct. Images are in `outputs/screenshots/Orbit/surface/` and `outputs/screenshots/Orbit/editor-surface/`. Page numbers elsewhere in this file refer to the old order.
- **Default sound.** Generator 1 Source now defaults to Off, so its page shows "Select a source to enable this generator". That is intended.
- **Sample-based previews.** The Sample, Granular and Wavetable previews draw positions only, not the loaded waveform. The visual cannot read sample data without touching audio-thread state.
- **Examples, not live signals.** Noise, Steps and LFO Hold previews are fixed example sequences, labelled as such. The oscillator preview shows all unison copies starting in phase; the DSP randomises start phase per voice.
- **Allocations.** About 300–780 small allocations remain per paint, from `pwvis::label` (a `Font` per call, in `Visuals.h`) and `juce::String` building. Removing them would need cached strings and fonts, including in `Visuals.h` (owned by mh-vqa-ember); not requested.
