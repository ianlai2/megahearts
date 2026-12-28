# VisualTables.h QA (Imprint id 1, Prism id 4, Fold id 7)

> **2026-12-19:** `Tables.h` and `VisualTables.h` were rewritten after this report. The current results are in `Tables-QA.md`; what follows describes the older version.

Owner: mh-vqa-tables. Scope: `outputs/Source/VisualTables.h` only. `Tables.h`, `Editor.h` and `Engine.h` were read-only.

## Method

- Renderer: shared `work/visrender` harness, built in `work/b-vqa-tables` (`work\visrender\build.cmd work/b-vqa-tables`). Each case builds a fresh processor at 48 kHz, applies the parameters, loads the WAV, feeds 0.1 s of a 220 Hz sine, creates the editor, runs 60 timer ticks and saves a full 1016x690 editor PNG.
- Case lists: `work/vqa-tables/{imprint,prism,fold}.cases` (105 cases in total: Imprint 34, Prism 34, Fold 37). Test WAVs come from `work/vqa-tables/makewavs.py`:
  - `morph256.wav`: 256 frames of 2048 samples, sine to saw to square.
  - `short1000.wav`: one 1000-sample triangle, shorter than one frame.
  - `silent.wav`: 4096 zero samples, so two silent frames.
  - `ir_stereo.wav`: a 1.5 s stereo decaying-noise IR.
  - `work/tabimp.wav`: an existing one-frame table.
- Output folders:
  - Baseline: `outputs/screenshots/<Plugin>/before/`
  - Fixed: `outputs/screenshots/<Plugin>/after/`
  - Side-by-side plot crops: `outputs/screenshots/<Plugin>/compare/`
  - 8-up review sheets: `work/vqa-tables/sheets/`
- I looked at every crop myself. `work/vqa-tables/diff.py` pixel-diffs the before and after plot crops to confirm that only the intended areas changed.
- Math check: I compared each drawn curve against `Tables.h` (snapshot `work/vqa-tables/Tables.h.at-review`, unchanged at sign-off). I used these spot checks:
  - Fold default lies on the diagonal.
  - Fold Bias +100% in Hold is flat at +1 for input >= 0.
  - Fold Drive +20 dB clips at |x| = 0.1.
  - Fold Phase 90 deg wraps at x = 0.5.
  - Fold Mirror and Repeat at +12 dB give 4 segments.
  - Prism white dot sits on the curve at the cutoff line, and harmonic 24 maps to the cutoff.
  - Prism -44.4 dB floor equals the DSP's 0.006 clamp.
  - Prism raw taps match `design()` tap positions at 48 kHz.
  - Imprint envelope matches the `construct()` fade law over the window.

## Cases

| Plugin | Cases |
| --- | --- |
| Imprint | Page 0 (Space): default; Mix 0, 50, 100; Feedback -100, +100; Tone -100, +100; Delay 2000 ms; Tempo sync 64 x 1/16t and 0 steps; Output -36, +12 dB; Source 1-4; WAV loaded; WAV then Clear. Page 1 (Impulse): default (unity); Chamber; WAV; WAV then Clear; window 20-60%; Start 99.99; End 0.01; both fades 100; fades 30/50; Reverse; Reverse plus fades; Stretch 25, 400; all at max. Scale 0.5 and 2. |
| Prism | Default; Table 1-3; Frame 128, 256; Cutoff 20, 2000, 20500; Resonance 25, 400; Phase Linear, Original, Raw; Raw at Cutoff 20 and 20500; Mix 0, 50; Output -36, +18; Comb with Resonance 400 and Cutoff 20500 at Frame 256; WAV morph Frame 1 and 256; WAV Raw; short WAV; silent WAV, also in Raw; one-frame WAV; WAV loaded but Table 2; WAV then Clear (empty bank); widest header (WAV, Original, 20500 Hz, Mix 50) and (Hollow, 12345.6 Hz, Mix 33.33). Scale 0.5 and 2. |
| Fold | Default; Table 1-3; Frame 128, 256 per table; Drive -6.02, +20; Bias -100, +100; Smooth 20 on Steps; Phase -180, 90, 180; Mirror and Repeat at +12 dB; DC off; Mix 0, 50; Output -36, +12; all at max; WAV morph Frame 1, 128, 256; short WAV; silent WAV; one-frame WAV; WAV loaded but Table 1; WAV then Clear (empty bank); Mix 50 with Output +12 and -36; widest header (WAV, Mirror, -6.02 dB, Mix 50, Output -12.5). Scale 0.5 and 2. |

**Resize.** The editor is fixed at 1016x690: `Editor.h` calls `setSize` and never `setResizable`. The plot is fixed at 740x202, so there is no smallest or largest editor size to test. Instead, the snapshots at scale 0.5 and 2 show the HiDPI and downscaled rendering. In both, nothing is clipped, and text and curves stay crisp. Making the visual respond to its bounds would need the dispatcher (`Visuals.h`) to pass its bounds, because `tables()` receives no bounds.

## Findings and fixes (all in VisualTables.h)

| # | Finding (before) | Fix (after) | Compare |
| --- | --- | --- | --- |
| 1 | Readouts differed from the knobs. The visual showed "0.0 dB", "0.0%" and "100.0%" for Start 99.99. The knobs showed "0.000 dB", "0.000 %" and "99.99 %" (coordinator rule 00:55). | All value text now comes from `valueText()`. It mirrors `Panel::display()` and uses `Control::toText` when that is set. The Imprint stages, the Feedback label, the Wet and Dry labels, the window rows, the Fold Drive and Loop mode text, the Prism Cutoff and Phase text and the Frame counter all match the knob. | `Imprint/compare/default.png`, `p1_start_max.png` |
| 2 | The Imprint IMPULSE stage and window header read "File / Unity" whether or not a WAV was loaded. | Reads `Convolver::user` under `Convolver::gate`. `SpinLock::enter` is const; the audio thread only try-locks this gate. Source 0 now shows "Custom WAV" or "Unity". | `Imprint/compare/file_ir.png` |
| 3 | Imprint page 1 drew an active source window for Unity with no WAV. `construct()` ignores the window in that case. | The window is dimmed, with the note "No WAV loaded: unity impulse, window unused". | `Imprint/compare/p1_default.png` |
| 4 | The "0.0% DRY" label used alpha 0.2 at Mix 100, so it was nearly invisible. | The label alpha is now at least 0.5. Only the dry line keeps its dimming. | `Imprint/compare/wet0.png` |
| 5 | Fold ignored Mix and Output, so Mix 0, Mix 50 and Output +-dB all looked like the default. | The accent curve is now the device's static output `(1-mix)*x + mix*outGain*z`. Output scales only the wet path (`processSlice` writes `v*z`), and JUCE `DryWetMixer` defaults to `MixingRule::linear` (checked in the JUCE 9.0.4 source). When this differs from the table curve, the table curve stays as a thin white line. The header adds "Mix <knob text>" below 100%. A note reads "Includes Output <knob text>", plus "levels beyond 1.0 cut off" when the output leaves the +-1 view. | `Fold/compare/mix50.png`, `Fold/compare/trim_max.png` |
| 6 | Prism showed no sign of Mix. | The header adds "Mix <knob text>" when Mix < 100%. The curve stays the wet target, because dry plus wet magnitude depends on phase and no single blended curve would be correct. | `Prism/compare/mix50.png` |
| 7 | A one-frame bank (short or one-frame WAV) was drawn as 13 identical stacked copies. | Banks with fewer than 13 frames draw each real frame once. A one-frame bank draws a single curve. | `Prism/compare/file_short.png`, `Fold/compare/file_short.png` |
| 8 | The Prism frame thumbnail was stair-stepped: `bins[1+i/3]` used integer division. | Magnitude is now interpolated between harmonics. | `Prism/compare/frame128.png` |
| 9 | Silent tables showed a bare flat line (Prism at -44 dB, Fold and Raw at 0) with no explanation. The line itself is correct DSP behaviour. | The note "Silent table frame" is shown when both active frames are all zero. | `Prism/compare/file_silent.png`, `Fold/compare/file_silent.png` |
| 10 | The Prism y axis had no unit. | The heading now reads "TARGET MAGNITUDE (dB)". | `Prism/compare/default.png` |
| 11 | `trace()` copied the `juce::Path` by value on every paint. | It now takes the path by reference and closes it in place. | n/a |
| 12 | The frame counter hard-coded "/ 256". | It is derived from the Frame control's `hi`. | n/a |

The empty-bank case (WAV then Clear) and the loaded-but-not-pulled case both render correctly. The visual falls back to the built-in "Silk" or "Vowels" bank, which is what the audio uses after `pull()`. `importedBank()` returns `pending` while a swap is queued, so the visual is never older than the audio. Because the harness always processes audio before it opens the editor, I checked the not-yet-pulled path by reading the code.

## Thread safety and allocation

- The paint path reads only the following:
  - `Engine::p()` relaxed atomics.
  - The immutable `built[]` banks.
  - One `shared_ptr` snapshot from `importedBank()`, held for the whole paint so a concurrent file load cannot free it.
  - `Convolver::user != nullptr` under `gate`. The IR worker holds this lock only briefly, and the audio thread uses `ScopedTryLockType` on it, so painting never blocks audio.
- No audio buffers or DSP scratch arrays (`fir`, `freq`, `spectrum`, `history` and so on) are touched.
- Each paint still builds a few `juce::Path` and `juce::String` objects at the editor's 25 Hz repaint. This is normal for JUCE paint code. There are no per-sample heap allocations and no FFT objects. Raw taps use a 513-float stack array.

## Open issues (not fixed here)

1. **Prism sample rate.** Raw taps are drawn "AT 48 kHz", because `drawVisual` does not receive the host rate. The magnitude view does not depend on the rate. A rate argument to `drawVisual` was already requested by mh-vqa-orbit and mh-vqa-ember.
2. **Prism target versus realised response.** The curve is the target magnitude law from `design()`, sampled finely. The FIR is designed from only 512 FFT bins (about 47 Hz apart at 48 kHz) and then windowed to 257 or 513 taps. Dense tables such as Comb at low cutoffs therefore realise a smoother, partly aliased response than the drawn target, and the comb region renders as a dense band. The heading says TARGET to make this clear. Showing the realised response would mean duplicating `design()` in the visual; that would be better served by a const, allocation-free response helper in `Tables.h`.
3. **Raw mode wrap (DSP, mh-dsp-tables-eq).** In `design()` (Tables.h lines 290-294), negative tap positions wrap to `pos+N` and are then clamped to `N-1` with no interpolation across the wrap. At low cutoff this gives a flat run and a step at tap 0. The visual mirrors this faithfully. Posted to mh-dsp-tables-eq in the swarm log as a request.
4. **Fold DC filter.** The Fold curve is the static output, including Mix and Output, before the 12 Hz DC filter. With large Bias, the filtered output loses the drawn DC offset over time. The view is limited to +-1, and levels beyond that are cut off with a note.
5. **Shared knob text.** `valueText()` mirrors `Panel::display()`. If `Editor.h` changes its formatter, or a shared `controlText()` lands (requested by mh-vqa-ember), switch to it. `valueText()` already prefers `Control::toText`, but `Panel::display()` does not use it yet. If a control sets `toText` before `Editor.h` adopts it, the knob and the visual will disagree until `Editor.h` catches up.
6. **Prism "File / Vowels".** This is the Table control's option text (Tables.h). The visual names the bank it actually draws: "Vowels" with no WAV, "Custom WAV" with one. Whether the option text and the no-file default should match Filter Table is a parameter-identity question for mh-dsp-tables-eq under the coordinator's 00:40 policy. That policy will change the Table control anyway.
7. **Parameter identity changes coming.** Under ENGINE CONTROL EXT, Tables.h control indices and option lists may change. The visual uses the named member indices (`c.wet`, `sh.drive`, `ft.mode` and so on) and the knob text, so the usual changes carry through. If Tables.h removes or renames a member, or `Convolver::user` and `gate`, the visual fails to compile instead of drawing wrong data.
