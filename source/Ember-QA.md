# Ember QA (reference: Faturator)

Status 2026-12-18: host surface, latency, default state and sound match. Everything below was found from audio in and out of the reference; nothing was decompiled.

## Host surface

- Parameters: 7 of 7, 0 differences (count, order, names, curves, text, defaults).
- Latency: 38 samples, as the reference.

## Sound against the reference

All numbers below come from a private build of this exact `Ember.h` (2026-12-18 14:41), in an offline host, not in Live. They have not been repeated on the shared `work/b` build yet. The bar is a difference of -120 dBFS peak or lower.

**mh-ableton-qa's settings table** (impulse, sweep, pink noise and drums at 44.1, 48 and 96 kHz; same settings and settling): 27 of 28 settings pass. Before this version it was 1.

| Group | Worst peak difference, dBFS |
| --- | ---: |
| Default, and every Drive, Fuzz, Color and Width setting | -130.5 |
| Mix 0 / Mix 50 | identical / -138.5 |
| Random settings 1, 2, 3, 5 to 11 | -128.9 |
| Random setting 4 (Drive 22, Fuzz 16, Color 54 Hz, Mix 4) | -121.3 |
| **Random setting 0 (Drive 63, Fuzz 90, Color 149 Hz, Width 55, Mix 30), 96 kHz pink noise** | **-95.3, FAIL** |

**Held-out audio** (filtered noise, chord and noise bursts, not used for fitting; three rates, 11 settings): -139 dBFS peak or lower everywhere. Drive 0 is bit-identical. The same audio 12 dB hotter, which drives the limiter: -129 or lower. With 50 ms and 150 ms of digital silence cut in: -141 or lower.

**Fresh start** (one control set before the first block; blocks of 64, 100 and 512): 19 of 21 at -134.9 or lower. Misses: Color 0.8 at blocks of 100 (-21), Drive 0.8 at blocks of 512 (-107).

**One control changed during playback** (44.1 kHz pink noise), 9 of 11 pass at each block size:

| Change | 512-sample blocks | 64-sample blocks |
| --- | ---: | ---: |
| Drive to 0 | **-100.3** (was -25.2) | **-103.5** (was -1.5) |
| Drive to 100 | **-105.4** | -124.9 |
| Color to 50 % | -132.5 | -132.5 |
| Color to 100 % | -134.9 | **-1.1** |
| Fuzz, Width, Mix, Bypass on | -134.9 or lower | -134.9 or lower |

CPU at 48 kHz, 512-sample blocks: 0.8 % of real time (reference 1.0 %); 1.5 % while limiting (reference 1.3 %). Measured on the build just before the last edit.

## Where it misses

- **Random setting 0 at 96 kHz:** -95.3 on pink noise, -99.8 on drums, -105.6 on the sweep. Cause not found.
- **Color from 50 Hz to 100 % at 64-sample blocks, and Color on a fresh start at blocks of 100.** Both happen inside one or two segments. Cause not found.
- **Drive while it moves:** -100 to -107, probably the rounding of the gliding gain; not proven.
- **Host blocks that are not a multiple of 64, with silence:** -87.7 at blocks of 1000. The sleep rule counts samples, and its step for uneven segments is not measured.
- **Width while it moves:** the delay is a whole number of samples. When the gliding value falls exactly halfway between two, the reference sometimes picks the other one, up to -27 dBFS for single samples in a 2048-sample block. A resting Width matches.
- **Near-silent input** (noise at 1.2e-7) in a gap: -60 at the next onset, measured on the 13:58 version and not repeated. **Controls changed during a silent gap:** Color 400 to 900 Hz -51, Drive 52 to 90 -96, Fuzz 27 to 90 -117.
- **Color 60 Hz with a gap of 4000 samples:** -110.
- **Not tested:** 88.2 and 192 kHz, mono layouts, loading a saved state into a running instance.
- The Drive curve has no closed form that I could find. The formula has 12 fitted coefficients and stays within 1.5 float steps of the measured points. Ten differently shaped formulas stopped at the same error, so the rest is probably rounding noise in the reference itself. It is measured up to 9.1 on the curve's input axis, the highest value I could reach; above that it is an extrapolation.

## Signal path

Everything except the Color filter runs in single precision. With the exact curve points instead of the formula, a model with this order of operations is bit-identical to the reference at Fuzz 0 and, below the limiter, with Fuzz and Color on as well. The order of the float operations is therefore part of the design; see the comments in `Ember.h`.

1. Upsample 2x with a halfband filter: sinc(n/2)/2 with a 17-point Hamming window. All its values follow from that design; none are fitted.
2. Envelope per channel: instant attack, 10 ms release toward the input level. The signal is divided by it, u = v / env.
3. Color: a peaking filter on u, Q 0.66. With depth = min(1, 10 * knob) its peak gain is (1 + depth)^2 and its level trim 1 / (1 + depth). 50 Hz is a bypass.
4. Drive: gain 0.1 + 5 * Drive into a curve that rises like tanh and folds back. Positive values also pass through a tanh.
5. Fuzz: subtracts Fuzz while the shaped signal is between 0.1 and 0.5, with both edges softened by the step between neighbouring samples. Then the envelope is multiplied back in.
6. Limiter, stereo linked: ceiling 1, 31 samples of lookahead with a smoothstep attack, 10 ms half-life release.
7. Downsample with the same filter. Mix with the dry signal, then Width delays one whole side by 0.1 ms per %.
8. Silence: once input and output have stayed below 2^-20 for 10 ms plus two 64-sample blocks, the envelope releases at half speed until sound returns.

Controls glide from their old to their new value across one whole host block. Drive gain, Color coefficients and Mix are computed at the borders of the segments in `Motion.h` and glide linearly between them. The level trim for low Drive is 1 / min(1, gain), and the minimum glides. The first segment after a reset starts at its end values. A new instance glides from the defaults.

## Re-running

In `work/vqa-ember/fat`, after `bash bld.sh` (private build): `qa.py "emb/PW Ember.vst3"` (mh-ableton-qa's table, 10 s), `ab.py` (held-out audio), `strt.py start 512` and `strt.py ramp 512` or `ramp 64` (fresh start and moving controls), `gapx.py` and `quiet.py` (silence), `cpu.py`. `lab.cpp` and `lab.py` are the model with a precision switch per stage.
