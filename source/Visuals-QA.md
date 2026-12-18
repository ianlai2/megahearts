# Visuals.h QA (Ember visual, id 3, and the drawVisual dispatcher)

Owner: mh-vqa-ember. Checked against `Ember.h` as of 2026-12-17 23:51 (static `Ember::shape`, fitted Color pre-emphasis `Ember::color`, no DC blocker, `Engine::viewRate`, `controlText`).

## Re-check after the DSP was replaced (2026-12-18)

This section replaces any statement below that disagrees with it. `Ember.h` now has the measured signal path, and the sections below describe the checks made on the earlier DSP.

- **Changed in Visuals.h:** the y limit scans the whole curve, because high Drive folds back and Fuzz cuts a notch. The Color panel evaluates the filter at twice the sample rate, where the processor runs it. "WET DELAY" is now "WIDTH DELAY", because Width delays the signal after Mix.
- **Curve against `process()`:** 72 cases at Color 50 Hz (Drive 0/10/26/52/75/100, Fuzz 0/27/60/100, Mix 100/50/20), 96 kHz. 65 pass the 2.5 px limit. Every DSP point lies within 2.1 px of the stroke in all 72. The other 7 (Drive 75 and 100) have stroke pixels up to 5 px from the nearest DSP point. Six of them sit beside the narrow Fuzz notch, where the test skips samples because the resampler rings; the seventh, Drive 100 / Fuzz 0, misses at 2.57 px.
- **Overflow:** 0 pixels over the 1440-case grid. Cached and direct paint are still identical.
- **Color panel:** it shows the filter applied to the signal after division by its envelope. A plain level measurement with sines no longer equals it exactly, because the envelope is multiplied back in. The old "equals the DSP to 0.0000 dB" result no longer applies.
- Screenshots: `vqa-ember-v4-*.png`. The `v3` and `panel` shots show the earlier DSP.

## How it was checked

- Private harness `work/vqa-ember/` (`main.cpp`, `build.cmd`), build dir `work/b-vqa-ember`. It compiles snapshot copies of the DSP and sibling visual headers plus the live `Visuals.h`, and calls `drawVisual` into offscreen images. Modes:
  - `render <tag>`: the PNG cases below, overflow check (visual drawn into 1100x500, counts pixels outside 740x202), editor placement leak check, ids with no visual, out-of-range ids, zero-size and offset bounds.
  - `grid`: 1440 combinations (Drive 0/1/26/52/75/100, Fuzz 0/27/50/100, Color 50/150/500/2000 Hz, Width -100/-50/0/50/100, Mix 0/50/100).
  - `curve`: samples the real `Ember::process()` and measures the drawn curve (below).
  - `colour`: measures DSP gain against the Color panel.
  - `cache`: cached blit against a direct paint.
- Real editor shots through the shared `work/visrender` (build dir `work/b-vqa-ember-vis`): `Panel` snapshots at 44.1, 48 and 96 kHz and at scale 2.

## Numeric checks

**Transfer curve against the DSP.** 216 cases (Drive 0/10/26/52/75/100 x Fuzz 0/27/60/100 x Color 50/500/2000 Hz x Mix 100/50/20) at 96 kHz.

- Method: a 40 Hz sine at 0.5 goes through `process()`. The harness undoes the mix, replicates the peak envelope and the Color stage, and plots the per-sample shaper output / envelope against input / envelope.
- It then finds the accent stroke pixels in the PNG and takes the two-way distance between the stroke and the DSP points.
- Result: all 216 pass. Worst distance from a stroke pixel to the DSP is 1.03 px, and worst distance from a DSP point to the stroke is 2.11 px. The stroke is 2.4 px wide, on a 64 px half-height axis.
- The DSP points themselves match the analytic static curve to 2e-4 (RMS 9e-5).
- With Color on, the 40 Hz probe only reaches |u| <= 0.55. The shaper does not depend on Color, so the full range is covered by the 50 Hz (bypass) runs.

**Color panel against the DSP.** Drive 0 / Fuzz 0 (linear shaper), Color 120/500/2000 Hz, sines from 20 Hz to 16 kHz, at 44.1/48/96 kHz.

- The panel equals the DSP to 0.0000 dB once the DSP's .12/.88 half-sample interpolation term |0.94 + 0.06 z^-1| is added.
- The panel deliberately omits that interpolation droop. It is at most 0.90 dB (16 kHz at 44.1 kHz), 0.81 dB at 48 kHz and 0.25 dB at 96 kHz.

**Sample rate.** The Color panel uses `Engine::viewRate`, the processor's own rate. The 44.1 / 48 / 96 kHz renders of Color 2000 Hz differ, as they should. At Color 50 Hz the stage is bypassed, so the image does not depend on the rate.

## Visual checks (every PNG viewed)

- Grid of 1440: overflow outside 740x202 is 0 pixels in every case. NaN or inf cannot occur: the shaper uses only tanh, Color is clamped to 50..2000 Hz, and the plotted dB is clamped to +-13.
- Editor placement on a 1016x690 panel at {194,109,740,202}: 0 pixels leak outside the plot. Offset bounds leak 0 pixels. Zero-size bounds draw nothing.
- ids 0, 2 and 8, plus -1, 10 and 99: `drawVisual` fills only the plain background.
  - `Editor::graph()` never calls `drawVisual` for 0, 2 and 8; they use the editor's own EQ and group-delay graphs (see `vqa-ember-panel-default.png` under Contour, Drift and Vertex).
- Readouts equal the knob text (`controlText`). Shown in `vqa-ember-panel-mixed-44k.png`: Mix 63 %, Color 1.20 kHz, Width 37 %L.
- Resize: the editor is fixed at 1016x690 (no `setResizable`), so there is no smallest or largest size. The visual is laid out for the one 740x202 plot.
  - `bounds-500x150` shows that smaller bounds just clip. `bounds-1100x500` shows nothing drawn outside 740x202.
  - The scale=2 panel snapshot is crisp (`vqa-ember-panel-default-2x.png`).
- Thread safety: paint reads only `Engine::p()` (atomics), `Engine::viewRate` (atomic), control metadata and the static `pw::Ember::shape` / `pw::Ember::color`. It never touches the audio buffers, the delay line, filter state, `sr` or the envelope.

## Fixes made in Visuals.h

1. **Curve tracked an old DSP.** The fuzz offset was 0.7; `Ember.h` uses 0.15. The curve now calls `pw::Ember::shape()` directly, so it cannot drift from `process()`.
2. **Color panel used the wrong design.** It showed a "+12 x Drive dB" boost at Q 0.8. The DSP now uses the fitted pre-emphasis `trim * peaking(hz*ratio, q, db)`, which does not depend on Drive and is bypassed at 50 Hz.
   - The panel now draws `pw::Ember::color()`'s net gain on a +-12 dB axis with 0 dB in the middle and dB labels.
   - The readout is "<Color knob text>  +x.x dB peak", or "bypass" at 50 Hz.
3. **Color panel ran at a fixed 48 kHz.** It now uses `Engine::viewRate`.
4. **Readouts disagreed with the knobs.** Mix, Color and Width readouts now use `controlText`. Width reads, for example, "37 %L   (R +3.70 ms)". The ms figure is the delayed side, at 0.1 ms per %.
5. **Axis titles and units.** Added "Input / peak" and a rotated "Output / peak" title. Added dB labels on the Color panel and "0" / "10 ms" on the delay lanes.
   - The y limit now uses the larger of |T(-1)| and |T(+1)| (the mix law is monotonic). Labels read +1.1 / -1.1 when the curve exceeds 1.
6. **Per-frame allocation.** `drawVisual` id 3 now blits a cached image, one per editor (4 slots), keyed on the five controls, `viewRate`, accent, bounds, physical scale and renderer type. An unchanged frame builds no Paths, Strings or glyph layout. The 25 Hz repaint drops from 0.96 ms to 0.08 ms.
   - The cache renders with the same renderer as the target (software or native). It is pixel-identical to a direct paint at 1x and 2x for both renderers.
   - At fractional display scales (125 %, 150 %) the image could not land on whole physical pixels, so those paint directly every frame (same output, with allocation).

## Open issues

- **Domain.** The curve is the static shaper for input / envelope in [-1, 1]. The envelope follows the dry input, while the Color stage can push the shaper input above the envelope at the Color frequency (net peak gain up to about +5.7 dB, so about 1.9x). That part of the curve, |u| > 1, is not drawn. The Color readout's "+x.x dB peak" states the gain.
- **Mix law.** With Color on, the dry signal (pre-emphasis) and the shaper input differ, so the Dry/Wet blend is shown in the unity-Color frame. It is exact at Color 50 Hz.
- **Not drawn.** The interpolation droop (above) and the Width smoothing (180/s) are not drawn; the delay lanes show the target.
- **Tracking.** If `Ember.h` changes `color()` or `shape()` signatures, Visuals.h must follow. Re-run `work\vqa-ember\build.cmd snap` and `vqaember curve` / `colour`.

## Screenshots

- `outputs/screenshots/Ember/vqa-ember-v3-*.png`: harness, 740x202 plot only. Cases: default, drive0-fuzz0, drive100, fuzz100, drive100-color50, drive100-fuzz100-color2000, color500, color2000 (also at 44.1/48/96 kHz), mix0, mix50, width-100, width+50, width+100, allmax, allmin, mixed-a, mixed-b, tiny, editor-context, bounds-500x150, bounds-1100x500.
- `outputs/screenshots/Ember/vqa-ember-panel-*.png`: real `Panel` via visrender. Cases: default, default-2x, max-96k, mixed-44k, mix0.
- `outputs/screenshots/{Contour,Drift,Vertex}/vqa-ember-v3-drawVisual-id{0,2,8}.png` (plain background) and `vqa-ember-panel-default.png` (editor's own graph).
