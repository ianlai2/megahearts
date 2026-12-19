# Vertex QA (reference: Slice EQ)

All numbers are peak differences between our output and the reference's, in dBFS. The bar is -120. Everything was measured black-box: host parameters, saved states, and audio in and out. Tests ran in an offline host on 18 December 2026, not in Live.

## Result

| Check | Result |
| --- | --- |
| Host parameters: 199, names, order, defaults, text at 2001 points each, step counts | 0 differences |
| Reported latency | equal in every case: 15 samples with Oversample x2, or Auto below 72 kHz; otherwise 0 |
| DSP engine alone, 67 settings at 44.1, 48 and 96 kHz (every filter type at every slope, channel modes, random multi-filter cases) | 63 of 67 pass |
| Built VST3 through saved state, 12 random cases with 1 to 4 filters | 12 of 12 pass, worst -121.4 |
| Left/Right and Mid/Side routing with filters on A, B or both | covered by the cases above; a single check of each is bit-identical or below -160 |
| A control jumping during playback, 11 controls at 48 and 96 kHz | **1 of 22 passes** |

It has 32 filter slots and the eight slopes 6, 12, 18, 24, 36, 48, 72 and 96 dB/oct. The last two are prototype orders 10 and 12, as on the reference.

27 of the 67 engine cases are bit-identical for all three test signals. These four fail:

| Case | Sweep | Noise | Impulse |
| --- | --- | --- | --- |
| 2 filters, 44.1 kHz | -106.5 | -132.5 | -149.3 |
| 6 filters, 48 kHz | -108.7 | -127.6 | -144.5 |
| 3 filters, 96 kHz | -115.6 | -130.5 | -138.5 |
| 5 filters, 44.1 kHz | -116.4 | -132.5 | -144.5 |

## Known gaps

1. **Moving controls.** The settled sound is right, but the transition is not. Errors are -10 to -71 dBFS while a control moves, and one case passes (main Gain at 96 kHz). At 96 kHz, switching a filter off, changing its slope or channel, or changing EQ Mode still differs 0.1 s later. The cause is not traced.
2. **First block.** A control set before the first block is not handled as on the reference (reported by mh-ableton-qa for Gain).
3. **Gain and Offset rounding.** All four failures above use Mix, Gain and Offset together. Our main Gain is up to 2 float steps off the reference at about 44 % of 300 tested settings. The effective cutoff is up to 2 steps off at some Offset values. The exact formulas were not found.
4. **Old patches.** Patches and sessions saved before 18 December 14:22 do not load, because the parameter IDs changed.
5. The Auto oversampling limit lies between 70 and 72 kHz. The code uses 72 kHz.

## How it works

- Filters are trapezoidal state-variable sections in double precision, with single precision between sections. The sharpest Butterworth pair runs first and the real pole last.
- Cutoff and all Q ranges use `expf(t*(ln hi - ln lo) + ln lo)` in single precision.
- Oversampling uses one 63-tap half-band sinc with a Hann window. Mid/side encoding is inside the oversampled part.

## Repeat

With `PYTHONPATH=work/pylib;work/b-tables-eq/probe`, from the project root: `null_vertex.py` (engine), `null_vst3.py` (built VST3) and `vjump.py` (jumps), all in `work/b-tables-eq/probe`. Parameter lists: `work/param_compare.py Vertex "Slice EQ"`.
