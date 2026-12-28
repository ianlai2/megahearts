# Ember QA (reference: Faturator)

Status 2026-12-19: host surface, latency, settled sound, control moves, silence, Bypass and state loading match. Known misses are listed below. Everything was found from audio in and out of the reference; nothing was decompiled.

## Host surface

- Parameters: 7 of 7, 0 differences (count, order, names, curves, text, defaults).
- Latency: 38 samples, as the reference.

## Sound against the reference

The numbers in the table come from a private build of this exact `Ember.h` (2026-12-19 00:11), in an offline host, not in Live. The bar is a difference of -120 dBFS peak or lower.

**Repeated on the shared build** (`work/b`, built 00:24 on 2026-12-19 with the same `Ember.h`, tested from a copy): parameters 0 differences; settings table 28 of 28, worst -130.5; fresh start 21 of 21, worst -134.9; controls changed during playback 11 of 11 at blocks of 64 and 512; held-out audio -128.9 or lower; gaps and near-silence -141.0 or lower; a control and Bypass in the same block: all five controls, worst -144.5 around the switch and -139.0 later (Color); state loading -147.0; mono -147.0 or lower; NaN stays finite. Random everything: 134 of 135 pass, the miss is -115 at 192 kHz with blocks of 100. CPU 0.44 % against the reference's 0.65 %; while limiting 0.69 % against 0.62 %.

The table below is the fuller run on the private build.

**mh-ableton-qa's settings table** (impulse, sweep, pink noise and drums at 44.1, 48 and 96 kHz): 28 of 28 settings pass, worst -130.5. Mix 0 is identical.

| Test | Result |
| --- | --- |
| Fresh start, one control set before the first block; blocks of 64, 100 and 512 | 21 of 21, worst -134.9 |
| One control changed during playback; blocks of 64 and 512 | 11 of 11 each |
| Gaps of silence at random places and lengths, 10 block sizes, three rates | 360 of 360 with Color at 400 Hz (600 of 600 at other settings on the build before) |
| Near-silent input and controls changed during a gap | all -141.0 or lower |
| A control and Bypass changed in the same host block; blocks of 100 and 512, on and off | all five controls, worst -144.5 |
| Own saved state loaded during playback; blocks of 64, 100 and 512 | -147.0 (was -13.6) |
| Mono in and out, three rates, two settings | -147.0 or lower |
| NaN input | output stays finite |

**Random everything:** random settings, level, gap, block size (32 to 2048) and sample rate (44.1 to 192 kHz), with all five controls jumping at once. 327 of 330 pass. The three misses are below. This ran on the version just before the last two edits (Bypass in the same block, state loading), which do not touch normal playback.

CPU at 48 kHz, 512-sample blocks: 0.85 % of real time (reference 1.22 %); while limiting 1.36 % (reference 1.37 %).

## Where it misses

- **One of 135 random jumps on the shared build:** -115 dBFS at 192 kHz with blocks of 100 (SEED=901), the same kind as the three below.
- **Three of 330 random jumps of all controls:** -114, -114 and -118 dBFS, 2 to 7 samples each, at 44.1 kHz (blocks of 333) and 192 kHz (blocks of 100 and 1000). They stay with the exact curve points, so the formula for the Drive curve is not the cause. Each control alone stays at -151 or lower in comparable moves, except Color.
- **Color while it moves far with Fuzz at 100 %:** up to -121 in isolated cases. One segment in eight sometimes uses a frequency one float step lower than ours; the rule was not found.
- **Drive curve:** no closed form was found. The formula has 12 fitted coefficients and stays within 1.5 float steps of the measured points. It is measured up to 9.1 on the curve's input axis, the highest value that could be reached; above that it is an extrapolation.
- **Not tested:** Live itself, real-time playback with the editor open.

## Signal path

Everything except the Color filter runs in single precision. With the exact curve points instead of the formula, a model with this order of operations is bit-identical to the reference at Fuzz 0 and, below the limiter, with Fuzz and Color on as well. The order of the float operations is therefore part of the design; see the comments in `Ember.h`.

1. Upsample 2x with a halfband filter: sinc(n/2)/2 with a 17-point Hamming window. All its values follow from that design; none are fitted.
2. Envelope per channel: instant attack, 10 ms release toward the input level. The signal is divided by it, u = v / env.
3. Color: a peaking filter on u, Q 0.66. With depth = min(1, 10 * knob) its peak gain is (1 + depth)^2 and its level trim 1 / (1 + depth). 50 Hz is a bypass.
4. Drive: gain 0.1 + 5 * Drive into a curve that rises like tanh and folds back. Positive values also pass through a tanh.
5. Fuzz: subtracts Fuzz while the shaped signal is between 0.1 and 0.5, with both edges softened by the step between neighbouring samples. Then the envelope is multiplied back in.
6. Limiter, stereo linked: ceiling 1, 31 samples of lookahead with a smoothstep attack, 10 ms half-life release.
7. Downsample with the same filter. Mix with the dry signal, then Width delays one whole side by 0.1 ms per %.
8. Silence: the plugin sleeps once whole quiet segments (input and output below 2^-20) add up to more than 10 ms plus 102 samples. While asleep the input passes untouched and undelayed, the envelopes fall one step per sample instead of two, and everything else stands still.

Controls glide from their old to their new knob position across one whole host block, also when Bypass switches on in that block. The position is a running float sum, advanced once per segment of `Motion.h`: v += (target - v) * n / samples left, and exactly the target at the last segment. Drive gain, Color coefficients and Mix are computed at the segment borders and glide linearly between them. The level trim for low Drive is 1 / min(1, gain), and the minimum glides.

- Color moves at most 10 Hz per sample. This limit works on frequency / 2x rate in double precision.
- Width glides in seconds and is multiplied by the sample rate at each sample, then rounded to a whole sample.
- The first segment after a reset starts at its end values. A new instance glides from the defaults. Loading a state clears the audio state and starts at the loaded values.
- The envelope division has a floor of 2^-23.

## Re-running

To test the shared build, copy its `PW Ember.vst3` into `work/vqa-ember/fatb/emb/` (never load it from `work/b`) and run `bash allb.sh` there, then `rnd.py`, `ms.py`, `nan.py` and `cpu.py` in the same folder.

Check first that the reference processes audio at all: `python work/vqa-ember/probe3.py` from the project root must not report "output = input delayed by 0, max diff 0". On 2026-12-28, after a restart, Faturator passed its input through untouched, and every null test failed.

In `work/vqa-ember/fat`, after `bash bld.sh` (private build): `qa.py "emb/PW Ember.vst3"` (mh-ableton-qa's table, 10 s), `ab.py` (held-out audio), `strt.py start 512` and `strt.py ramp 512` or `ramp 64` (fresh start and moving controls), `gapx.py`, `quiet.py` and `s2.py` (silence; SEED, W, C and M from the environment), `rnd.py` (random everything; SEED, NC for the number of cases, WG=1 to move Width too), `ms.py` (mono and state loading), `nan.py`, `cpu.py`. `all.sh` runs the main ones and prints only misses, in about 30 s. `../bypass_same_m.py Ember Faturator Drive .2 .8` tests Bypass and a control in one block. `lab.cpp` and `lab.py` are the model with a precision switch per stage.
