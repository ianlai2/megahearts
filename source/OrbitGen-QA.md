# OrbitGen QA (OrbitGen.h against Phase Plant)

Owner: mh-orbit-gen. Date: 2026-12-18. Work in progress; scripts are in `work/orbitgen/`.

## Method
Black box only: saved state in, audio out. Test samples and wavetables are synthetic and are embedded in Phase Plant's own saved state (`pp.py`). No factory content is copied.

## Sampler: resampling solved
The model is in `work/orbitgen/smp2.py`. It differs from Phase Plant by at most 2e-7 of full scale (peak, before the 0.25 output gain), for noise and impulses at 12 pitches.

1. The sample is stored as a pyramid of levels, four per octave. Level k holds frequencies up to 0.5 * 2^(-k/4) of the file rate and is sampled at 1.25 * 2^(-k/4) times the file rate.
2. Levels 0 to 3: upsample 2x with a Hann-windowed sinc (cutoff 2^(-k/4), half-width 64, 16, 18 and 22 source samples, no normalising), then read with the 24-tap kernel of step 4.
3. Level k+4 is level k through a Hann-windowed sinc (cutoff 0.4, half-width 48), every second sample kept.
4. The reader is a 24-tap Hann-windowed sinc. Its phase is cut down to 1/512 and each row is scaled to a sum of 1.
5. Playback blends levels floor(p/3) and floor(p/3)+1 linearly by the fraction of p/3. p is the speed above the original pitch in semitones. Below the original pitch only level 0 is used.
6. Note frequency is float(6.875 * float(2^float((n+3) * float(1/12)))). The phase increment is float(f * float(1/rate)). Both were confirmed to 1e-11.

## Open steps
Sampler start position, loops, crossfade and ending; then wavetable, noise, granular; then `OrbitGen.h`, its compile test and the call sites.
