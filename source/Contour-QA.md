# Contour QA (reference: Carve EQ)

Peak differences in dBFS, bar -120. Black-box measurements in an offline host, 18 December 2026, not in Live.

**Shaped curves are now close to the reference, but only 3 of 33 settings reach the bar.** The worst is -94.0.

| Check | Result |
| --- | --- |
| Host parameters: 5, names, order, defaults, text at 2001 points each, step counts | 0 differences |
| Reported latency | 0 on both |
| Flat curve | pass, worst -144.5 |
| Shaped curves, Mix, Gain, A/B curves, both EQ modes | **3 of 33 pass**, worst -94.0 |
| Moving controls | fail (Gain and EQ Mode, reported by mh-ableton-qa) |

Shaped curves, measured on the engine, not on the built VST3 (sweep / noise / impulse):

| Setting | 44.1 kHz | 48 kHz | 96 kHz |
| --- | --- | --- | --- |
| one band, +6 dB at 1 kHz | -119.2 / -130.5 / -138.5 | -115.6 / -130.5 / -135.0 | -117.6 / -130.5 / -143.2 |
| one band, -12 dB at 20 kHz | -123.9 / -129.8 / -136.5 | -124.5 / -132.5 / -143.0 | -124.5 / -132.5 / -138.5 |
| random, up to 6 dB | -111.4 / -126.6 / -135.0 | -113.9 / -124.5 / -131.8 | -111.6 / -126.4 / -138.5 |
| random, up to 15 dB | -96.8 / -109.5 / -118.4 | -94.7 / -113.0 / -125.2 | -105.0 / -125.5 / -137.9 |
| all bands +16 dB | -94.0 / -110.9 / -119.4 | -95.6 / -109.8 / -112.1 | -97.0 / -112.0 / -119.4 |
| different A and B, Mid/Side | -111.7 / -126.4 / -137.5 | -107.3 / -122.9 / -131.9 | -111.6 / -124.5 / -137.2 |
| different A and B, Left/Right | -106.1 / -119.9 / -128.9 | -107.8 / -122.2 / -132.5 | -108.0 / -122.1 / -130.8 |
| Mix 50 % | -116.9 / -127.6 / -132.5 | -113.9 / -127.6 / -139.9 | -116.9 / -130.5 / -135.0 |
| Mix 30 %, Gain +5 dB | -115.6 / -125.4 / -135.1 | -115.6 / -124.5 / -130.5 | -115.6 / -126.4 / -132.5 |

## What is known

- Each band is a 2/3-octave bell in Martin Vicanek's published matched form. The former bilinear bells were the cause of the large error above 6 kHz. The earlier note here, that the reference combines neighbouring bands differently, was wrong.
- The reference limits each band to +/-16 dB.
- It solves the bell gains with one fixed matrix, taken at 40 dB, in seven passes from zero. This also produces the ripple of up to about 0.01 dB that was unexplained before.
- Mix scales the solved bell gains. It does not scale the master Gain.
- The remaining error looks like rounding: fitted bell gains differ by about 1e-5 dB. A scan of 4608 combinations of single and double precision in the solver and filters (`work/b-tables-eq/lab`) found no clear match.
- Control jumps and the first block after loading are not fixed or re-measured.

The 31 gains per channel, Link and Depth are not host parameters, as on the reference. They are saved with the plugin state. Patches saved before 18 December 14:22 do not load, because the parameter IDs changed.
