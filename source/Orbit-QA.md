# Orbit QA (Orbit.h against Phase Plant)

Owners: mh-vqa-orbit for `OrbitStep.h`, `OrbitDsp.h` and this file; Codex for `Orbit.h` and `VisualOrbit.h`. Date: 2026-12-18.

## Summary
- **Host surface: matches.** 95 parameters on both sides, with the same names, order, defaults and value text, except one open Glide Time text regression from `HostText.h`.
- **Default state: matches.** Both are silent with notes held. Both report 0 samples of latency at 44.1, 48 and 96 kHz.
- **Sound: the four basic waves match, with one exception.** One generator through one amplitude envelope was compared. 27 of 33 cases reach the -120 dBFS peak target. Sine and saw pass everywhere, and 50 % pulse passes everywhere. The misses are the triangle (about -91 to -120 dBFS; rechecked Dec 28, still a miss, see Triangle) and the 25 % pulse (about -108 to -115 dBFS).
- **Most of the synth has not been compared with Phase Plant.** See "Not matched or not tested".

## Method
Black-box only: host parameter lists, MIDI in and audio out, and Phase Plant's own saved state. No Kilohearts binary was decompiled, disassembled or read.

Phase Plant is silent by default and its host parameters cannot add a generator. The sound comparisons therefore edit its saved state (`kstate.py`) to insert one `analog_generator` and one `env_output` module. A plugin needs its window messages pumped after loading and after each state change, or the change does not take effect (`pump.py`).

### The band-limited step (OrbitStep.h)
Saw and pulse use a band-limited step that `OrbitStep.h` generates in code when the library loads (about 3 ms). It is a standard minimum-phase design and **has no fitted numbers**:

- a sinc at the Nyquist frequency with 32 zero crossings each side and a Hann window, 256 points per sample;
- made minimum phase through a cepstrum padded to twice its length, with the spectrum floored at 1e-5;
- integrated with the trapezoid rule, scaled to end at 1, and read with linear interpolation.

The settings were identified by comparing candidate designs with Phase Plant's audio output. The clues were a first sidelobe at -43.5 dB (Hann) and a flat spectrum floor at -100 dB. The result differs from the measured step by 2e-7 RMS and 5e-7 at most, for a step of height 1. No recorded data is in the source. Earlier versions were a recorded table (20 of 33 cases passed) and a fitted Kaiser design (6 of 33). The recorded table stays in `work/orbitqa/OrbitStepMeasured.h` as a local test target.

## Host surface
- `work/param_compare.py Orbit "Phase Plant" work/b-orbit`: 95 against 95, `RESULT 0 parameters differ`. At 14:15 a later change in `HostText.h` made Glide Time differ at 2 of 2001 points ("10.0 ms" against "10.00 ms"); its owner, mh-dsp-synth-rack, has the report. It compares names, order, defaults, and text at 2001 points per parameter.
- `work/orbitqa/meta_compare.py`: `META DIFF 0` (boolean flag, label, step count).
- Order: Bypass, Lane Gain/Mix, Macros 1-8, Pitch Wheel, Mod Wheel, Master Pitch, Polyphony, Monophonic Mode, Glide, Master Gain, Lane Mute/Solo, 64 automation slots, MIDI. `Suite` adds MIDI.
- Every other Orbit control is host-hidden. It stays in the editor and in saved state.
- Bus layout was not checked here. mh-build-lead reports it fixed to match on all ten plugins (log, 13:23).

## Default state
Generator 1 Source is Off, so a new instance is silent. The amplitude envelope defaults to 10 ms / 100 ms / 1 / 100 ms. Velocity sensitivity defaults to 0, because velocity has no effect on the measured Phase Plant patch.

## Host-parameter comparison
`work/orbitqa/null_host.py` plays a MIDI phrase with 8 groups of host-parameter settings at three sample rates. All 24 runs are exactly silent on both sides. They predate the change of step source; the silent default and latency were re-checked on the final build.
This shows only that no host parameter makes Orbit produce sound from its default state. It says nothing about the synth sound.

## Sound comparison
`work/orbitqa/preset_null.py`. Notes are held for 1 s of a 1.5 s render at velocity 100. Values are peak / RMS of the difference, in dBFS. The target is a peak of -120 or lower.

| Case | 44.1 kHz | 48 kHz | 96 kHz |
| --- | --- | --- | --- |
| Sine, note 57 | -134.7 / -151.9 | -134.3 / -151.9 | -134.3 / -152.4 |
| Sine, note 62 | -134.3 / -151.4 | -134.6 / -151.6 | -134.3 / -152.2 |
| Triangle, note 57 | -109.9 / -129.8 | -111.4 / -124.3 | -104.2 / -120.9 |
| Saw, note 57 | -131.4 / -147.8 | -131.0 / -147.8 | -130.5 / -149.3 |
| Saw, note 62 | -130.5 / -146.9 | -130.5 / -146.9 | -131.0 / -148.6 |
| Saw, note 91 | -131.0 / -146.4 | -131.4 / -148.1 | -132.5 / -150.6 |
| Saw, notes 48/55/64/71 | -125.4 / -141.3 | -125.4 / -141.5 | -125.4 / -142.7 |
| Pulse 50 %, note 57 | -130.5 / -143.3 | -130.1 / -143.5 | -130.1 / -145.9 |
| Pulse 25 %, note 50 | -115.1 / -139.0 | -114.4 / -138.8 | -108.4 / -136.2 |
| Saw, ADSR 50 ms / 200 ms / 0.5 / 300 ms | not run | -133.6 / -152.5 | not run |
| Saw, note 45, harmonic 3 | not run | -132.5 / -146.8 | not run |
| Saw, Master Gain raw 0.5 | not run | -139.0 / -155.1 | not run |
| Saw, Master Gain maximum | not run | -121.0 / -137.7 | not run |
| Saw, Lane 1 Gain raw 0.5 | not run | -139.0 / -155.1 | not run |
| Saw, Master Pitch raw 0.55 | not run | -130.5 / -146.5 | not run |

- Orbit's side is rendered by `orbittone`, an offline program that includes the live `Orbit.h`. It is not the VST3.
- The step was identified from saw notes 45, 50, 57 and 69 at 48 and 96 kHz. 36 further held-out cases (saw and pulse, notes 33, 40, 53, 74, 86 and 98, all three rates) were run: 36 pass, with peaks from -132.5 to -127.3 dBFS.
- The 25 % pulse misses because Orbit's Shape control cannot store that width exactly: it lands 1.5e-8 of a cycle off. A 75 % pulse is stored exactly and passes 9 of 9 cases (-129 to -131 dBFS peak). This is not an oscillator error.
- The residual follows level: the chord and the Master Gain maximum case are louder and so are their residuals.

## What was changed to match
- Saw and pulse use the generated band-limited step. Saw starts at phase 0.5 and triangle at 0.25. Pulse has its DC removed.
- Oscillator phase is kept in double precision. Frequency is `6.875 * 2^((n+3)/12)`, which matched Phase Plant on 20 of 21 notes measured.
- The envelope is linear ADSR. Output headroom is 0.25 and the former `tanh` on the output is gone, because Phase Plant does not limit its output.
- Glide time is `50*(exp(x*ln 101)-1)` ms.

## Not matched or not tested
- The triangle misses the target. The 25 % pulse misses through control rounding.
- Not compared with Phase Plant in the plugin itself: unison, filters (see the next section for the header), drive, noise, wavetable, sampler, granular, LFOs, cross modulation, modulation matrix, glide, mono modes, the sound of macros and automation slots, pitch and mod wheel on a sounding patch, voice stealing, and more than one generator.
- Orbit's saved state is its own format. It does not load Phase Plant presets.
- Behaviour items O1-O4 and O6 in `Behavior-spec.md` are not done here.

## Triangle
Phase Plant's triangle is the ideal wave averaged over one output sample, then passed through a 15-tap half-band filter at twice the sample rate. Its corner kernel is piecewise constant, reaches exactly 4 samples each side and has no delay. `orbitstep::triangle()` computes this directly, and `Orbit.h` uses it. Since Dec 28 the taps are not fitted: they are a Hann-windowed sinc, h(k) = sinc(k/2)/2 x (1 + cos(pi k/9))/2 at the odd k up to 7, with h(0) = 1/2. These differ from the earlier fitted taps by less than 1e-5. The table below was measured with the fitted taps, on notes that were not used for the fit.

Rechecked Dec 28 against the Dec 18 recordings (`work/orbitqa/tri8.py` to `tri18.py`):
- **Hann taps against fitted taps.** On the 18 cases not used for the fit, 2 pass with the Hann taps and 1 with the fitted ones. The worst case stays at -97 dBFS (note 45, 96 kHz), and the median at -110. On the offline Orbit build (`work/b-vqa-orbit`, tone renderer), the replay case `tri_low` nulls at -104.8 dBFS; the 18:55 build gave -104.5. Still a miss.
- **A triangle from the saw's step integrated twice** (the minimum-phase corner, with its delay removed) nulls at -54 to -68 dBFS on notes 45, 69 and 81, so it is ruled out. The reference corner is symmetric and has no delay.
- **The remaining error is rounding noise in the reference.** Few samples match bit for bit (about 1 % with every variant), and the noise does not grow over time. It is largest at mid-slope and near the top of the wave. Float32 versions of several integral forms (zero at both corners, centred on the top, wrapped to +-0.5 around the bottom) correlate with the reference noise at 0.1 to 0.5 at most, so the arithmetic order was not found. Recorded as a miss.

Peak / RMS difference in dBFS:

| Note | 44.1 kHz | 48 kHz | 96 kHz |
| --- | --- | --- | --- |
| 45 | -103.7 / -124.3 | -104.5 / -120.8 | -97.1 / -117.4 |
| 57 | -109.9 / -129.8 | -111.4 / -124.3 | -104.2 / -120.9 |
| 62 | -110.8 / -129.6 | -110.3 / -130.1 | -107.3 / -122.0 |
| 74 | -119.3 / -135.7 | -120.1 / -138.2 | -110.3 / -130.1 |
| 86 | -119.3 / -135.4 | -119.3 / -139.4 | -119.9 / -138.1 |
| 98 | -117.7 / -129.7 | -120.4 / -132.0 | -119.3 / -139.4 |

The residual grows for low notes and high sample rates and looks like rounding noise. That suggests single-precision arithmetic inside Phase Plant; this was not proven.

## Saved states for QA
`work/orbitqa/make_states.py` writes matching Phase Plant and Orbit states with one generator on to `work/qa-states/` (sine, triangle, saw, pulse). It then loads them into fresh instances of both VST3s and plays a 7-note phrase with a chord. Peak / RMS difference in dBFS:

| Wave | 44.1 kHz | 48 kHz | 96 kHz |
| --- | --- | --- | --- |
| sine | -123.5 / -145.2 | -124.1 / -145.6 | -127.0 / -147.9 |
| triangle | -97.7 / -121.3 | -97.1 / -119.0 | -91.2 / -114.5 |
| saw | -124.5 / -144.5 | -126.4 / -144.9 | -127.6 / -145.9 |
| pulse | -123.7 / -140.2 | -124.5 / -140.9 | -124.5 / -141.8 |

## OrbitDsp.h: filter, envelope, unison, glide (not yet called by Orbit.h)
Until `Orbit.h` calls these functions, the plugin still uses its older filter, envelope, unison and glide. The results here are for the header alone, tested by `work/orbitqa/dsp_test.cpp` and `dsp_null.py` against recordings of Phase Plant. No recorded data is in the header.

| Part | Result at -120 dBFS peak |
| --- | --- |
| Filter, 7 types x 6 slopes at 1 kHz, used to find the design | 120 of 120 pass |
| Filter, 51 held-out cases (random type, slope, cutoff, Q, gain; 3 rates) | 48 pass; misses -112, -112, -119 |
| Envelope, 26 held-out cases (24 random in every setting, 3 rates) | 18 pass (17 before Dec 28); worst miss -83, median of all -150 |
| Unison layouts | Pitch within 0.002 cents, gain within 0.003, start phase within 0.001 cycle, on all 37 that could be compared. Not tested as an audio null. |
| Glide | Law only. A Python model of the law is at about -60 dBFS RMS, so it misses the target. `Glide` itself was not run. |

- **Filter:** trapezoidal state-variable sections without oversampling. Passes and shelves are Butterworth designs of order 2 x slope with the sharpest pair scaled by Q. Peak and notch are Butterworth designs turned into band filters. No fitted numbers.
- **Envelope:** attack is `t^(e^-c)`. A falling curve is `(1-t)^(e^c)` for negative curves and an exponential for positive ones. After a note-off the level follows the faster of the decay towards sustain and the release. The release is computed from the current level each sample and runs from max(sustain, 0.01) down to 0.
- **Envelope recheck, Dec 28** (`work/orbitqa/env18.py` to `env25.py`):
  - **Recording gain.** The curve output in these recordings has a gain of float32(0.24999997), not 0.25. With that gain, linear ramps match bit for bit, and the header matches the reference on a median of 94 % of the samples where the reference changes. This gain only affects the comparison, not the plugin.
  - **Release floor.** With a sustain of 0.0064 (job 0), the release has the slope of a 0.01 normaliser, so the header now uses max(sustain, 0.01). Job 0 moved from -66.6 dBFS to a pass. This was chosen on the even jobs, and none of the odd jobs regressed. But no other recording has a sustain below 0.01, so job 0 is the only evidence for the floor. A sustain of 0 with a note released mid-decay now releases from the current level instead of stopping at once; this case is not recorded.
  - **Tested and rejected:** a release with its own stored position, decay and release applied one after the other, other float32 orders for the curves, and other ways to round the 0.99 factor.
  - **Misses that remain** (peak dBFS):
    - Jobs 7 and 16 (-83, -99): the release starts above sustain and is 1 ulp off from 2 samples after note-off.
    - Jobs 10, 18 and 22 (-94, -94, -118): from the previous reference sample, the decay predicts the next one exactly only 47 to 93 % of the time; the other jobs score 99.9 to 100 %.
    - Jobs 2, 3 and 1 (-106, -99, -120): rounding at the end of a curve.
  - The cause of these misses was not found.
- **Unison:** nothing is random. Up to 8 voices, panned alternately left and right. Eight small detune offsets were measured and are stored as constants. Modes covered: balanced, even, linear, exponential. The "shepard" mode is not covered. The two layouts that could not be compared had voices missing from the recording's spectrum.
- **Glide:** linear in semitones over a fixed time. Phase Plant updates it every 64 samples and ramps the frequency in between.
- **Retriggered mono notes:** the old voice fades out over roughly 10 ms instead of stopping. The exact shape was not identified.
- **Not measured: LFOs.** They can only be heard through a modulation route, whose saved form is unknown here. Guessed states have opened error windows on the user's screen, so none were tried.

## Robustness
- Measured before the step was generated in code (same lookup): stress cases gave finite output: shape 0, phase and FM cross modulation, negative frequency, very high pitch.
- CPU, also before that change: 8 voices x 3 saws x unison 7 renders 10 s in 1.7 s.

## Editor
After the surface change, `orbitrender` was rebuilt against the final `Orbit.h`: 186 cases, 0 overflow. `VisualOrbit.h` finds pages by group name, so a page reorder does not break it. 12 of the 24 full-editor pages were viewed after the change, before the last edits to value text and the step source.

## Tools
| Tool | Purpose |
| --- | --- |
| `work/orbitqa/build.cmd` | Builds the Orbit VST3 into `work/b-orbit` |
| `work/orbitqa/meta_compare.py`, `latency.py`, `null_host.py` | Host-level checks on the VST3 |
| `work/orbitqa/preset_null.py` | Sound comparison (run from `work/orbitqa`) |
| `work/orbitqa/mktab.py` | Writes the local test target `OrbitStepMeasured.h` (run from `work/orbitqa`) |
| `work/orbitqa/f32.py`, `head.py` | Identify the design of `OrbitStep.h` |
| `work/orbitqa/pp.py` | Phase Plant harness: edits state, renders, quits if a window opens |
| `work/orbitqa/dsp_test.cpp`, `dsp_null.py` | Test `OrbitDsp.h` against the recordings |
| `work/orbitqa/make_states.py` | Writes the saved-state pairs and nulls them through both VST3s |
| `work/b-vqa-orbit/build.cmd` | Builds `orbitrender` and `orbittone` |
