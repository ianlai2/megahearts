# Drift QA (reference: Disperser)

Peak differences in dBFS, bar -120. Black-box measurements on the built VST3s in an offline host, 18 December 2026, not in Live.

| Check | Result |
| --- | --- |
| Host parameters: 6, names, order, defaults, text at 2001 points each, step counts (Amount has 33) | 0 differences |
| Reported latency | 0 on both |
| 14 settings at 44.1, 48 and 96 kHz, with sweep, noise and impulse | 42 of 42 pass, worst -128.9 |
| Jumps of Frequency, Pinch and Amount during playback, blocks of 64, 100 and 512 | 36 of 36 pass, worst -135.0 |
| Jumps of Frequency to 0.6 and to maximum, and of Pinch to maximum, during playback and before the first block, 48 and 96 kHz | all pass, worst -144.5; before the first block nearly all are bit-identical |
| A control and Bypass changing in the same block, on and then off, 48 and 96 kHz, blocks of 100 and 512 | 9 of 9 pass |
| Loading a state with another Frequency during playback | bit-identical |

The earlier Frequency misses (-114 to -119) came from the rounding of the glide. Each 64-sample segment adds `(target - v) * float(n) / float(samples left)`, and the last one sets the target itself.

The setting mh-ableton-qa reported at -119.4 (its "rand0") came from the Pinch curve, which the reference evaluates with a single-precision power function. It is fixed, and the same three values are in this test set.

A control changed before the first block moves from its default over that block, as on the reference.

Not tested: automation that moves in every block.

## How it works

Amount is the number of equal all-pass stages. Each is a trapezoidal state-variable filter in double precision, with single precision between stages. Frequency and Pinch move in a straight line over one host block, and each 64-sample segment uses the value at its end. A new Amount applies at once, with empty states for added stages and a fade over one segment.

Repeat: `work/b-tables-eq/probe/null_drift2.py`. Parameter list: `work/param_compare.py Drift Disperser`.
