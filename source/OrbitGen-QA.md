# OrbitGen QA (OrbitGen.h against Phase Plant)

Owner: mh-orbit-gen. Dates: 2026-12-18 to 2026-12-28. Work in progress; scripts are in `work/orbitgen/`.

## Method
Black box only: saved state in, audio out. Test samples and wavetables are synthetic and are embedded in Phase Plant's own saved state (`pp.py`). No factory content is copied.

## Sampler: resampling solved
The model is in `work/orbitgen/smp2.py`. It differs from Phase Plant by at most 2e-7 of full scale (peak, before the 0.25 output gain), for noise and impulses at 12 pitches.

1. The sample is stored as a pyramid of levels, four per octave. Level k holds frequencies up to 0.5 * 2^(-k/4) of the file rate and is sampled at 1.25 * 2^(-k/4) times the file rate.
2. Levels 0 to 3: upsample 2x with a Hann-windowed sinc (cutoff 2^(-k/4), half-width 64, 16, 18 and 22 source samples, no normalising), then read with the 24-tap kernel of step 4.
3. Level k+4 is level k through a Hann-windowed sinc (cutoff 0.4, half-width 48), every second sample kept.
4. The reader is a 24-tap Hann-windowed sinc. Its phase is cut down to 1/512 and each row is scaled to a sum of 1.
5. Playback blends levels floor(p/3) and floor(p/3)+1 linearly by the fraction of p/3. p is the speed above the original pitch in semitones. Below the original pitch only level 0 is used.
6. Note frequency: see "Note frequency" below. The sampler's phase increment is float(f * float(1/rate)) (`samplerStep`); the wavetable divides (`phaseStep`).

7. Playback position is a double sum of the phase increment, in cycles of the base pitch. Start position and phase offset only add to it.
8. Loop modes are off, infinite, sustain, ping-pong and reverse. Start, length and crossfade are shares of the sample (crossfade: of the loop). A loop is never shorter than one cycle of the base pitch. Crossfades follow 3t^2 - 2t^3 and are limited so that they stay inside the sample. Sustain plays one more full pass after the note ends and then leaves the loop.

### Sampler misses
- First and last few samples of a sample that starts or ends abruptly (white noise cut off hard): up to -62 dBFS at the start and -32 dBFS at the end, for about 7 and 12 output samples. The reference treats the two or three level samples nearest to each edge differently; the rule was not found. Nothing after that is affected.
- Phase Plant's saved state changes some loop lengths by one single-precision step (0.4 is read as 0.39999998). Over many loop passes that shows as about -60 dBFS on noise. It is a property of its state reading, not of the playback, and is not copied. The checks use lengths that it reads exactly.

### Sampler result (held out, `t23.py <rate> smooth`)
6 patches (stereo, three file rates, all loop modes, start offsets) x 5 notes, smooth-edged noise, peak residual after the 0.25 output gain:
44.1 kHz 29 of 30, 48 kHz 30 of 30, 96 kHz 28 of 30 at or below -120 dBFS (87 of 90). Misses: -112.5 (44.1 kHz, loop off, note 91), -88.1 (96 kHz, reverse, note 60, one burst near sample 44474) and -119.2 dBFS. RMS is -137 dBFS or lower in every case.
With hard-edged noise the edge miss above dominates (worst about -70 dBFS peak).

## Note frequency (measured for notes 12 to 108 at three rates)
The increment was measured to a fraction of one float step for every note, using the drift of a long wavetable tone.
The best rule found: x = float(float(n * float(1/12)) - 5.75), 2^x by rounding x to the nearest whole number i, then a degree-7 Taylor polynomial of the rest in float (Horner, no fused multiply-add), times 2^i, times 440 in float.
It matches 91 of 97 notes exactly. Notes 23, 26, 35, 38, 47 and 100 are one or two float steps off. That is a pitch error of about 1e-7 relative, which makes a slow phase drift: about -95 dBFS after one second on bright tones.
Increment: wavetable float(f / rate); sampler float(f * float(1/rate)). Each choice was checked: the other one breaks the held-out null.
The analog oscillator also divides (2026-12-28, from saved recordings, `work/orbitgen/fq11.py`): triangle note 91 at 48 and 96 kHz, where the two roundings differ, sits exactly on the division (1.00 of the way from the product to the quotient), and the saw chord's note 55 at 48 kHz was flat by the 2.24e-5 Hz the product loses. In all 34 other triangle and kernel recordings the two give the same float. The recordings hold none of the six inexact notes, so those stay open.

## Wavetable: model found, C++ not yet proven on held-out cases (model `work/orbitgen/wt.py`, code `WavetableBank`, `WavetableVoice`)
1. Frames are 2048 samples. A file with fewer than 256 frames was silent in the reference (1, 2, 4 and 16 tried), so all tests use 256.
2. Each frame is stored at 82 levels, eight per octave. Level k keeps the harmonics below floor(1024 * 2^(-k/8)) (brick wall, through an FFT). Its table holds 4096 samples for levels 0 and 1, and 2048 >> ((k-2)/8) samples after that.
3. The level is chosen per 64-sample block. position = 8 * log2a(1024 * f / limit), where f is cycles per second, limit = min(max(Bandlimit, 2000), rate/2), and log2a is the fast log2 e + (-m^2/3 + 2m - 5/3) with m the mantissa in [1, 2). Levels floor(position) and the next one are blended linearly by its fraction. Below 0 only level 0 is used.
4. The reader is the sampler's 24-tap Hann-windowed sinc, with 4096 phases (floored) and rows scaled to a sum of 1.
5. Phase: once per 64 samples counted from note on, the double phase is taken as a fraction. Inside the block the position is float(fraction + offset + k * increment), with no wrap of that sum. Its fraction is then read. This rounding was matched sample for sample (0 mismatches in 24 000 samples at 4 pitches).
6. Phase offset is clamped to -0.5..0.5 and rounded as the host value: float(float(offset + 0.5) - 0.5). Not confirmed: this rounding fits the offset found for six values, but a scan of small offset changes (`w30b.py`) left 0.06 to 0.3 % of samples off for positive offsets and 1 % (-0.08) and 6.5 % (-0.333) for negative ones. Negative offsets probably take another path.
7. Frame: each 64-sample block ramps linearly from the last value to a goal. The goal is the control itself while it moves, and the nearest whole frame once it stands still. So a fixed 10.5 plays frame 11 after the first block, while an envelope sweep plays between frames.
8. A FLAC application block "MsHk", version 1, carries a gain (for example 0.8607 on Alfheim samples, 1.2099 on some tables). Phase Plant multiplies the audio by it in both the wavetable and the sampler. `fileGain()` reads it.
9. Bandlimit below 2000 Hz acts as 2000 Hz.

10. Not measured: a tone above the band limit. Level 81 keeps no harmonics, so such a tone fades to silence in `OrbitGen.h`.

Model against reference (Python, synthetic 256-frame table, before the output gain): -136 to -168 dBFS at notes 0 to 127, frames 0, 10, 255, Bandlimit 2000 to 22050, 44.1, 48 and 96 kHz. Phase offsets 0.25 and 0.3 null at -142 to -150; the rounding of step 6 was found afterwards from six offsets.
C++ against the Python model (`w32.py`, 12 random cases over the three rates): at most 1.2e-7 of full scale before the output gain, so about -150 dBFS after it.
C++ against saved reference recordings (`w33.py`; 48 kHz, offset 0, frame 0 only, 256 equal frames; these recordings were also used to find the model, so they are not held out): 26 of 27 at or below -120 dBFS after the output gain. The miss is note 38 (-71.0 dBFS), one of the off-pitch notes.
Held-out C++ against the reference (`w27.py`, 6 patches x 7 notes per rate), last run before the step 6 fix: 4 of 42 at each rate. The misses came from step 6 (about -86 to -95 dBFS) and from the six notes with an off pitch (-59 to -73 dBFS after one second). The run after the fix could not be made: see below.

## Compile check (2026-12-28)
- Inside the shared sources: `cl /Zs /W4` of `Suite.cpp` (which includes `Orbit.h`, which includes `OrbitGen.h`) with the project's own flags from `work/b/build.ninja` (C++17): no error and no warning in `OrbitGen.h`. The 18 warnings at /W4 are all in other files.
- Alone: `work/orbitgen/gen.cpp` with cl /std:c++20 /W4 /WX.

## Reference not working (2026-12-28)
Since the PC restarted, Phase Plant renders silence for every patch, also the default patch and a plain analog oscillator (`work/orbitgen/x4.py`). Other sessions see the same on other Kilohearts plugins. I did not try to repair it: it is the user's installation and licence. No null test can run until a probe makes sound again.

## Open steps
- First check that Phase Plant makes sound: `python work/orbitgen/x4.py` must print peaks above -60.
- Wavetable: run `python work/orbitgen/w27.py <rate>` for 44100, 48000 and 96000, one at a time (C++ voice, 6 patches x 7 random notes; phase offsets drawn in -0.5..0.5). Record the result here. Expected misses: notes 23, 26, 35, 38, 47 and 100 (pitch), until their rounding is found.
- Wavetable, not yet measured: a fractional frame under modulation that stops (step 7 is from one envelope sweep and fixed values), unison, a table that is not 256 x 2048 (silent in the reference for 1 to 16 frames; other sizes not tried), Phase Plant's wavetable editor ("edited": true).
- Sampler: check after the reference works again that `SampleBank::read` (changed 2026-12-28 to index from `data()`, as Codex asked) still gives the numbers above. Offline regression `c1.py` against the saved recordings is unchanged.
- Noise, then granular: not started.
- Test positive and negative phase offsets and fractional frames apart from each other; `w27.py` mixes them.
