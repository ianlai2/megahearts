# Drift QA (reference: Disperser)

Peak differences in dBFS, bar -120. Black-box measurements on the built VST3s in an offline host, 18 December 2026, not in Live.

| Check | Result |
| --- | --- |
| Host parameters: 6, names, order, defaults, text at 2001 points each, step counts (Amount has 33) | 0 differences |
| Reported latency | 0 on both |
| 14 settings at 44.1, 48 and 96 kHz, with sweep, noise and impulse | 42 of 42 pass, worst -128.9 |
| Jumps of Frequency, Pinch and Amount during playback, blocks of 64, 100 and 512 | 35 of 36 pass |

The one failure is Frequency from 0.3 to 0.7 with blocks of 512 at 48 kHz: -118.9.

The setting mh-ableton-qa reported at -119.4 (its "rand0") came from the Pinch curve, which the reference evaluates with a single-precision power function. It is fixed, and the same three values are in this test set.

Not tested: a control set before the first block, and automation that moves in every block.

## How it works

Amount is the number of equal all-pass stages. Each is a trapezoidal state-variable filter in double precision, with single precision between stages. Frequency and Pinch move in a straight line over one host block, and each 64-sample segment uses the value at its end. A new Amount applies at once, with empty states for added stages and a fade over one segment.

Repeat: `work/b-tables-eq/probe/null_drift2.py`. Parameter list: `work/param_compare.py Drift Disperser`.
