# VisualOrbit QA (id 6, Orbit) — IN PROGRESS

Status: review pass done; no changes to `VisualOrbit.h` yet. Session stopped at its usage limit before the fix pass.

## Harness
- Private harness: `work/b-vqa-orbit/src/render.cpp` (`build.cmd`, build dir `work/b-vqa-orbit/build`). It includes the live headers, calls `::drawVisual` at 740x202 (the `Editor.h` plot rect), and runs 186 cases.
- Extra checks per case: an unclipped pass that flags pixels outside the plot; a global `operator new` counter and timer around the paint; an assertion that the page list (control groups) still matches the 24 pages that `VisualOrbit.h` hard-codes.
- Filter cases also write `<case>_check.png`. It overlays cyan dots at the steady-state magnitude of the real `Orbit::Filter::run` at the case's sample rate.
- Before-fix PNGs: `outputs/screenshots/Orbit/before/` (with `render-report.txt`). Contact sheets: `work/b-vqa-orbit/sheets/` (from `sheet.py`).

## Results (before fixes)
- Overflow: 1 of 186 cases. `filter_lp24_2500hz_q0.7` leaves a 3 px, 1/255-intensity glow artefact at x = -3..-1 (stroker spike). It is not visible.
- Paint cost: 0.1 to 8 ms per paint (noise at shape 0 is the slowest). 300 to 730 heap allocations per paint. These are all JUCE `String`, `Path` and `Font` temporaries; there are no data-sized buffers. The paint code reads only `Engine::p()`; it does not touch audio buffers or sample data.
- Filter curves match the DSP at 48 kHz for all 8 types × cutoff 20/2500/20000 Hz × Q 0.707/15 (dots sit on the curve).
- Drive curves, LFO shapes, oscillator shapes, the envelope geometry and the grain-overlap maths all match `Orbit.h`.

## Issues found (to fix in VisualOrbit.h)
1. The filter graph hard-codes a 48 kHz reference. At 44.1 and 96 kHz the DSP differs by several dB above 10 kHz (for example LP 15 kHz Q 15 at 20 kHz: -22.2 / -14.4 / -0.5 dB at 44.1 / 48 / 96 kHz). The visual never receives the rate. Either label the graph "48 kHz reference", or request a `rate` argument through `drawVisual` (Visuals.h, mh-vqa-ember) and `Editor.h` (mh-build-lead).
2. At the ±36 dB limits the curve is clamped and runs flat along the top or bottom grid line (LP/HP at extreme cutoffs; LP 24/HP 24 at Q 15 peak at +47 dB). Fix: clip to the graph rectangle and let the curve leave the frame.
3. The filter axes are weak. The grid is 8 equal log divisions and 18.6 dB rows, and the only label is "20 Hz / +/-36 dB". Fix: decade lines at 100 Hz, 1 kHz and 10 kHz with labels, and dB lines at 0, ±12, ±24 and ±36.
4. Lane pages 7 to 9 do not say which lane they show; the title is just "FILTER / ...". Add "LANE n".
5. The "Base at MIDI 60" readout is not clamped. `gen_pitch_max` shows "36331372.00 Hz", but the DSP clamps to ±0.48·sr. Clamp it and format as kHz above 1000.
6. Wavetable, Sample and Granular generator pages lose the "GEN n / SOURCE" title (they show only "FRAME POSITION" and similar).
7. The noise preview at high Shape starts from 0. The one-pole filter has no warm-up, so the left side looks quiet. Pre-run about 512 steps.
8. Minor: the Voice page velocity line has no title or value; automation slots with routes > 0 are not highlighted; All pass draws a flat 0 dB line (correct, but it gives no information; a phase trace is an option); with sustain at 100% the DSP skips decay, but the preview still draws a flat decay segment (same shape).
9. To check: the visual truncates `int(p())` for choices and steps, while the DSP rounds. Host parameters snap with `NormalisableRange` interval 1, so this is probably exact, but rounding in the visual is cheap insurance.

## Not applicable
- Editor resize: `Editor.h` fixes the window at 1016x690 (no `setResizable`). Instead, the harness renders at host scale 1.5x and 2x (`scale*` cases); all were clean.
- "Long slot names": slot labels are the fixed strings "Slot 1" to "Slot 64", and only 12 matrix routes exist. Tested all 64 slots assigned, and matrix rows with the longest source and destination names; no clipping.

## Left to do
Fix items 1–9, re-render to `outputs/screenshots/Orbit/` (after-fix), re-read `Orbit.h` (mh-dsp-synth-rack may change it) and re-run the page-map check, then post VQA-ORBIT DONE.
