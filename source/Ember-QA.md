# Ember QA (reference: Faturator)

Status 2026-12-18: host surface, latency, default state and sound match. Everything below was found from audio in and out of the reference; nothing was decompiled.

## Host surface

- Parameters: 7 of 7, 0 differences (count, order, names, curves, text, defaults).
- Latency: 38 samples, as the reference.

## Sound against the reference

Built VST3 against the reference, stereo, 36,000 samples (filtered noise, chord, decaying noise bursts) that were not used for fitting. Residual in dBFS, RMS / peak.

| Setting | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| Drive 52, Fuzz 0 | -150 / -129 | -151 / -130 | -148 / -130 |
| Drive 52, Fuzz 27 | -150 / -129 | -151 / -130 | -148 / -124 |
| Drive 0, Fuzz 0 | -163 / -141 | -163 / -141 | -163 / -141 |
| Drive 100, Fuzz 0 | -148 / -128 | -149 / -129 | -146 / -129 |
| Drive 0, Fuzz 100 | -143 / -106 | -143 / -105 | -136 / -99 |
| Drive 100, Fuzz 100 | -148 / -126 | -149 / -126 | -146 / -120 |
| Drive 20, Fuzz 60, Color 120 Hz | -140 / -99 | -136 / -94 | -136 / -98 |
| Drive 52, Fuzz 27, Color 700 Hz, Width 35, Mix 60 | -148 / -107 | -150 / -110 | -146 / -105 |
| Drive 80, Fuzz 40, Color 2000 Hz, Width -70, Mix 85 | -147 / -109 | -148 / -113 | -146 / -113 |
| Drive 100, Fuzz 0, Color 300 Hz | -145 / -116 | -144 / -113 | -142 / -112 |
| Drive 52, Fuzz 27, Mix 0 | identical | identical | identical |

Same signals 12 dB hotter, driving the output limiter:

| Setting | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| Drive 52, Fuzz 27 | -133 / -113 | -132 / -116 | -128 / -107 |
| Drive 52, Fuzz 27, Color 700 Hz, Width 35, Mix 60 | -136 / -98 | -136 / -99 | -133 / -95 |
| Drive 80, Fuzz 40, Color 2000 Hz, Width -70, Mix 85 | -132 / -100 | -134 / -108 | -129 / -104 |

Same signals with 50 ms and 150 ms of digital silence cut in:

| Setting | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| Drive 52, Fuzz 27 | -152 / -130 | -153 / -131 | -153 / -124 |
| Drive 52, Fuzz 27, Color 700 Hz, Width 35, Mix 60 | -151 / -107 | -154 / -120 | -147 / -105 |
| Drive 80, Fuzz 40, Color 2000 Hz, Width -70, Mix 85 | -148 / -109 | -150 / -112 | -150 / -113 |

- Host blocks of 64, 128, 1000 and 4096 samples at 48 kHz, with silence: -147 dBFS RMS or lower.
- Controls changed during playback (Drive, Fuzz, Color, Mix; blocks of 64, 512 and 2048): -135 dBFS RMS or lower while the control moves.
- CPU at 48 kHz, 512-sample blocks: 1.2 % of real time (reference 1.3 %); 1.6 % while limiting.

## Where it misses

- **Single samples above -120 dBFS.** RMS passes everywhere, but peaks reach -94 dBFS with Fuzz or Color on and -95 dBFS while limiting. That misses the -120 dBFS bar. They are isolated samples. The likely cause is that Fuzz is a hard threshold, so the last bits of rounding decide where its edge lands; this was not proven.
- **Width while it moves.** The delay is a whole number of samples. When the gliding value falls exactly halfway between two, the reference sometimes picks the other one for that sample (for example, some tens of single samples, up to -27 dBFS, during a Width move of 0 to 60 % over one 2048-sample block). A resting Width matches.
- **Near-silent input (below about -120 dBFS).** The sleep rule was measured with digital silence. With uniform noise of 5e-8 to 8e-7 in the gap, most cases stay below -116 dBFS peak. Drive 52 with noise at 1.2e-7 reaches -60 dBFS at the next onset, because the plugin and the reference disagree on when to sleep. Noise of 2e-6 matches.
- **Controls changed during a silent gap.** Color 400 to 900 Hz gives -51 dBFS peak at the next onset, Drive 52 to 90 gives -96. Fuzz, Width and Mix stay below -115.
- **Color 60 Hz with a long gap:** -110 dBFS peak after 4000 silent samples.
- **Not tested:** 88.2 and 192 kHz, mono layouts, and bypass transitions.
- The shaper curve has no simple closed form that I could find. `Ember.h` uses a formula with 12 fitted coefficients, within 1e-7 of the measured curve. Above |u| * gain = 10.3 (high Drive with high Color only) the formula is an extrapolation.

## Signal path

1. Upsample 2x with a 15-tap halfband filter.
2. Envelope per channel: instant attack, 10 ms release toward the input level. The signal is divided by it, u = v / env.
3. Color: a peaking filter on u, Q 0.66. With depth = min(1, 10 * knob) its peak gain is (1 + depth)^2 and its level trim 1 / (1 + depth). 50 Hz is a bypass.
4. Drive: gain 0.1 + 5 * Drive into a curve that rises like tanh and folds back. Positive values also pass through a tanh.
5. Fuzz: subtracts Fuzz while the shaped signal is between 0.1 and 0.5, with both edges softened by the step between neighbouring samples. Then the envelope is multiplied back in.
6. Limiter, stereo linked: ceiling 1, 31 samples of lookahead with a smoothstep attack, 10 ms half-life release.
7. Downsample with the same filter. Mix with the dry signal, then Width delays one whole side by 0.1 ms per %.
8. Silence: once input and output have stayed below 2^-20 for 10 ms plus two 64-sample blocks, the envelope releases at half speed until sound returns.

Drive, Fuzz, Width, Mix and Color glide linearly over each host block. Color's coefficients glide over each 64-sample step.

## Re-running

`work/vqa-ember/vst.cmd` builds a private VST3. In `work/vqa-ember/fat`: `ab.py` (tables above), `smo3.py` (moving controls), `gapx.py` (silence), `cpu.py`.
