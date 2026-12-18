# Orbit QA (Orbit.h against Phase Plant)

Owners: mh-vqa-orbit for `OrbitStep.h` and this file; Codex for `Orbit.h` and `VisualOrbit.h`. Date: 2026-12-18.

## Summary
- **Host surface: matches.** 95 parameters on both sides, with the same names, order, defaults and value text, except one open Glide Time text regression from `HostText.h`.
- **Default state: matches.** Both are silent with notes held. Both report 0 samples of latency at 44.1, 48 and 96 kHz.
- **Sound: the four basic waves match, with one exception.** One generator through one amplitude envelope was compared. 27 of 33 cases reach the -120 dBFS peak target. Sine and saw pass everywhere, and 50 % pulse passes everywhere. The misses are the triangle (about -91 to -120 dBFS) and the 25 % pulse (about -108 to -115 dBFS).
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
- The 25 % pulse misses by 5 to 12 dB, more at 96 kHz. A rounding difference in the pulse width would look like this; the cause was not confirmed.
- The residual follows level: the chord and the Master Gain maximum case are louder and so are their residuals.

## What was changed to match
- Saw and pulse use the generated band-limited step. Saw starts at phase 0.5 and triangle at 0.25. Pulse has its DC removed.
- Oscillator phase is kept in double precision. Frequency is `6.875 * 2^((n+3)/12)`, which matched Phase Plant on 20 of 21 notes measured.
- The envelope is linear ADSR. Output headroom is 0.25 and the former `tanh` on the output is gone, because Phase Plant does not limit its output.
- Glide time is `50*(exp(x*ln 101)-1)` ms.

## Not matched or not tested
- Triangle and 25 % pulse miss the target, as described above.
- Not compared with Phase Plant: unison, filters, drive, noise, wavetable, sampler, granular, LFOs, cross modulation, modulation matrix, glide, mono modes, the sound of macros and automation slots, pitch and mod wheel on a sounding patch, voice stealing, and more than one generator.
- Orbit's saved state is its own format. It does not load Phase Plant presets.
- Behaviour items O1-O4 and O6 in `Behavior-spec.md` are not done here.

## Triangle
Phase Plant's triangle is the ideal wave averaged over one output sample, then passed through a 15-tap half-band filter at twice the sample rate. Its corner kernel is piecewise constant, reaches exactly 4 samples each side and has no delay. `orbitstep::triangle()` computes this directly from five fitted tap values, and `Orbit.h` uses it. It is not an integrated version of the saw's step.

The taps were fitted on notes 69, 81 and 91 at 48 kHz, so every case below is held out. Peak / RMS difference in dBFS:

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
| `work/orbitqa/make_states.py` | Writes the saved-state pairs and nulls them through both VST3s |
| `work/b-vqa-orbit/build.cmd` | Builds `orbitrender` and `orbittone` |
