# Orbit QA (Orbit.h against Phase Plant)

Owner until hand-over: mh-vqa-orbit. Files: `Orbit.h`, `OrbitStep.h`, `VisualOrbit.h`. Date: 2026-12-18.

## Summary
- **Host surface: matches.** 95 parameters on both sides, with the same names, order, defaults and value text.
- **Default state: matches.** Both are silent with notes held. Both report 0 samples of latency at 44.1, 48 and 96 kHz.
- **Sound: only the sine matches to the target.** Orbit was compared with Phase Plant for one generator through one amplitude envelope. The 6 sine cases reach the -120 dBFS peak target. The other 27 cases do not: saw and pulse differ by about -46 to -65 dBFS peak, and triangle by about -58 dBFS. Levels match to 0.1 dB.
- **Most of the synth has not been compared with Phase Plant.** See "Not matched or not tested".

## Method
Black-box only: host parameter lists, MIDI in and audio out, and Phase Plant's own saved state. No Kilohearts binary was decompiled, disassembled or read.

Phase Plant is silent by default and its host parameters cannot add a generator. The sound comparisons therefore edit its saved state (`kstate.py`) to insert one `analog_generator` and one `env_output` module. A plugin needs its window messages pumped after loading and after each state change, or the change does not take effect (`pump.py`).

### The band-limited step (OrbitStep.h)
Saw and pulse use a band-limited step that `OrbitStep.h` generates in code when the library loads: a Kaiser-windowed sinc, converted to minimum phase, faded over 64 samples and integrated. **Its four design parameters were chosen by fitting the design to measurements of Phase Plant's audio output.** No recorded data is in the source.

An earlier version used a table of the measured step itself. The coordinator ruled that recorded tables must not ship, so that table stays in `work/orbitqa/OrbitStepMeasured.h` as a test target. The cost is a larger residual. With the measured table, saw and pulse peaks were -108 to -131 dBFS (`preset_null_measured.json`), so the step is the main remaining difference for these waves. The generated step differs from the measurement by 0.0011 RMS and 0.0031 at most, for a step of height 1. Kaiser, Hann, Hamming, Blackman and Blackman-Harris windows were tried; none matched exactly.

## Host surface
- `work/param_compare.py Orbit "Phase Plant" work/b-orbit`: 95 against 95, `RESULT 0 parameters differ`. It compares names, order, defaults, and text at 2001 points per parameter.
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
| Triangle, note 57 | -57.9 / -84.0 | -57.9 / -84.7 | -64.4 / -89.5 |
| Saw, note 57 | -56.1 / -72.0 | -56.1 / -72.4 | -56.1 / -75.4 |
| Saw, note 62 | -56.1 / -70.8 | -56.1 / -71.1 | -56.1 / -74.1 |
| Saw, note 91 | -54.2 / -62.4 | -55.9 / -63.8 | -56.1 / -66.9 |
| Saw, notes 48/55/64/71 | -48.6 / -65.3 | -47.6 / -65.0 | -50.3 / -68.1 |
| Pulse 50 %, note 57 | -56.1 / -69.0 | -56.1 / -69.4 | -56.1 / -72.4 |
| Pulse 25 %, note 50 | -56.0 / -70.8 | -56.0 / -71.1 | -56.0 / -74.1 |
| Saw, ADSR 50 ms / 200 ms / 0.5 / 300 ms | not run | -56.4 / -77.1 | not run |
| Saw, note 45, harmonic 3 | not run | -56.1 / -70.6 | not run |
| Saw, Master Gain raw 0.5 | not run | -65.2 / -81.5 | not run |
| Saw, Master Gain maximum | not run | -46.1 / -62.4 | not run |
| Saw, Lane 1 Gain raw 0.5 | not run | -65.2 / -81.5 | not run |
| Saw, Master Pitch raw 0.55 | not run | -56.1 / -70.9 | not run |

- Orbit's side is rendered by `orbittone`, an offline program that includes the live `Orbit.h`. It is not the VST3.
- The step design was fitted on saw notes 45, 50, 57 and 69 at 48 and 96 kHz. The 44.1 kHz cases, saw notes 62 and 91, the chord and all pulse cases are held out. They show about the same residual as the fitted notes.
- The residual follows level: the chord and the Master Gain maximum case are louder and so are their residuals.

## What was changed to match
- Saw and pulse use the generated band-limited step. Saw starts at phase 0.5 and triangle at 0.25. Pulse has its DC removed.
- Oscillator phase is kept in double precision. Frequency is `6.875 * 2^((n+3)/12)`, which matched Phase Plant on 20 of 21 notes measured.
- The envelope is linear ADSR. Output headroom is 0.25 and the former `tanh` on the output is gone, because Phase Plant does not limit its output.
- Glide time is `50*(exp(x*ln 101)-1)` ms.

## Not matched or not tested
- **Triangle fails.** Phase Plant does not produce a plain sampled triangle. Orbit still does. Next step: measure it the same way as the saw.
- Not compared with Phase Plant: unison, filters, drive, noise, wavetable, sampler, granular, LFOs, cross modulation, modulation matrix, glide, mono modes, the sound of macros and automation slots, pitch and mod wheel on a sounding patch, voice stealing, and more than one generator.
- Orbit's saved state is its own format. It does not load Phase Plant presets.
- Behaviour items O1-O4 and O6 in `Behavior-spec.md` are not done here.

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
| `work/orbitqa/minblep_fit2.py` | Fits the design parameters of `OrbitStep.h` |
| `work/b-vqa-orbit/build.cmd` | Builds `orbitrender` and `orbittone` |
