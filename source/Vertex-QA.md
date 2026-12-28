# Vertex QA (reference: Slice EQ)

All numbers are peak differences between our output and the reference's, in dBFS. The bar is -120. Everything was measured black-box: host parameters, saved states, and audio in and out. Tests ran in an offline host on 18 December 2026, not in Live.

## Result

| Check | Result |
| --- | --- |
| Host parameters: 199, names, order, defaults, text at 2001 points each, step counts | 0 differences |
| Reported latency | equal in every case: 15 samples with Oversample x2, or Auto below 72 kHz; otherwise 0 |
| DSP engine alone, 67 settings at 44.1, 48 and 96 kHz (every filter type at every slope, channel modes, random multi-filter cases) | 62 of 67 pass |
| Built VST3 through saved state, 12 random cases with 1 to 4 filters | 12 of 12 pass, worst -121.4 |
| Left/Right and Mid/Side routing with filters on A, B or both | covered by the cases above; a single check of each is bit-identical or below -160 |
| A control jumping during playback: Gain, Mix, Cutoff, Q, filter Gain, Enabled, Slope, Stereo, EQ Mode, Offset, at 48 and 96 kHz, blocks of 512 | 20 of 20 pass, worst below -130 |
| Gain jumping to +30 dB, or set to it before the first block, blocks of 64, 100 and 512 | **fails, -108.4**. The output is then at +29 dBFS, and our gain factor at +30 dB is one single-precision step off (see Gain rounding) |
| Gain or Cutoff changed before the first block, blocks of 64 and 512 | 4 of 4 pass, worst -130.5 |
| Enabled, Slope, Stereo or EQ Mode changed before the first block | 8 of 8 bit-identical |
| A control and Bypass changing in the same block, on and then off, 9 controls, 48 and 96 kHz, blocks of 100 and 512 | 27 of 27 pass, worst -133.2 |
| Loading a state during playback: Gain, Cutoff or Enabled different | 3 of 3 pass, worst -150.5 |

It has 32 filter slots and the eight slopes 6, 12, 18, 24, 36, 48, 72 and 96 dB/oct. The last two are prototype orders 10 and 12, as on the reference.

25 of the 67 engine cases are bit-identical for all three test signals. These five fail:

| Case | Sweep | Noise | Impulse |
| --- | --- | --- | --- |
| 12th-order notch at 2.87 kHz, 48 kHz | -114.4 | -141.7 | identical |
| 2 filters, 44.1 kHz | -106.5 | -132.5 | -149.3 |
| 6 filters, 48 kHz | -108.8 | -127.6 | -144.5 |
| 3 filters, 96 kHz | -115.6 | -130.5 | -138.5 |
| 5 filters, 44.1 kHz | -116.4 | -135.0 | -144.5 |

## Known gaps

1. **Motion not covered.** Not compared: automation that moves in every block, a change of Oversample, and changes made while the plugin sleeps. An EQ Mode switch reversed halfway and a second filter switch during a fade were worked out from the reference, but our build was not compared there.
2. **Notch.** The notch above passed with our earlier filter form. The present form is the one that matches moving controls. Arranging its coefficients in another way did not help.
3. **Gain and Offset rounding.** The four multi-filter failures above use Mix, Gain and Offset together. Our main Gain is up to 2 float steps off the reference at about 44 % of 300 tested settings. The effective cutoff is up to 2 steps off at some Offset values. The exact formulas were not found. The decibel value (`t*60-30`) and the exponent (`dB * float(log2(10)/20)`) are exact in single precision. The reference's own exp2 then differs from a correctly rounded one by one or two steps at 37 % of 1201 settings. About 3250 ways to compute it were tried, and none fits.
4. **Old patches.** Patches and sessions saved before 18 December 14:22 do not load, because the parameter IDs changed.
5. The Auto oversampling limit lies between 70 and 72 kHz. The code uses 72 kHz.

## How it works

- Filters are direct form 1 sections in double precision, with single precision between sections. The sharpest Butterworth pair runs first and the real pole last.
- A moving control changes in a straight line (normalised) over the host block. Each 64-sample segment uses the coefficients of its end, and the filters keep their last inputs and outputs.
- Enabled, Slope and Stereo build a second, silent filter chain and fade to it in a straight line over 0.1 s. A change during a fade waits for its end.
- EQ Mode turns the channel matrix from Mid/Side to Left/Right over 0.1 s with a smoothstep curve. It can turn back halfway.
- Switches and EQ Mode do not fade when they change before the first block or during Bypass. Loading a state clears the audio and applies its values at once.
- Cutoff and all Q ranges use `expf(t*(ln hi - ln lo) + ln lo)` in single precision.
- Oversampling uses one 63-tap half-band sinc with a Hann window. Mid/side encoding is inside the oversampled part.

## Repeat

With `PYTHONPATH=work/pylib;work/b-tables-eq/probe`, from the project root: `null_vertex.py` (engine), `null_vst3.py` (built VST3) and `mot1.py` and `mot2.py` (first block and jumps), all in `work/b-tables-eq/probe`. Parameter lists: `work/param_compare.py Vertex "Slice EQ"`.
