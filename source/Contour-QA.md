# Contour QA (reference: Carve EQ)

Peak differences in dBFS, bar -120. Black-box measurements in an offline host, 18 December 2026, not in Live.

**Contour follows the reference's curve and its motion. Loud or complex curves still miss the bar, because of single-precision rounding.**

| Check | Result |
| --- | --- |
| Host parameters: 5, names, order, defaults, text at 2001 points each, step counts | 0 differences |
| Reported latency | 0 on both |
| Flat curve | pass, worst -144.5 |
| Shaped curves, Mix, Gain, A/B curves, both EQ modes (engine, 33 settings) | **10 of 33 pass**, worst -94.4 |
| Shaped curves, built VST3 | **3 of 12 pass**, worst -94.4 |
| Gain, Mix or EQ Mode jumping during playback, one curve, 48 kHz, blocks of 512 | 3 of 3 pass, worst below -130 |
| Gain jumping to +30 dB, or set to it before the first block, blocks of 64, 100 and 512 | **fails, -108.4**. The output is then at +29 dBFS, and our gain factor at +30 dB is one single-precision step off (see Vertex-QA.md, Gain and Offset rounding) |
| Gain or Mix changed before the first block, blocks of 64 and 512 | 4 of 4 pass, worst -132.5 |
| EQ Mode changed before the first block | 2 of 2 pass, -132.5 |
| Gain, Mix or EQ Mode and Bypass changing in the same block, on and then off, 48 and 96 kHz, blocks of 100 and 512 | 9 of 9 pass, worst -136.5 |
| Loading a state during playback: Gain or Mix different | 2 of 2 pass, -136.5 |

Built VST3, same gains on both channels (sweep / noise / impulse). "Own rounding" is how much the reference's left output changes when only its right input changes, in Mid/Side. It shows how far the reference repeats itself:

| Curve | Rate | Difference | Own rounding of the reference |
| --- | --- | --- | --- |
| one band, +6 dB | 44.1 kHz | -124.5 / -132.5 / -142.8 | -123.3 / -128.9 / -143.0 |
| random, up to 6 dB | 44.1 kHz | -119.4 / -130.5 / -144.5 | -121.6 / -130.5 / -112.9 |
| random, up to 15 dB | 44.1 kHz | -104.2 / -119.4 / -128.9 | -108.4 / -125.5 / -142.4 |
| all bands +16 dB | 44.1 kHz | -94.4 / -112.5 / -120.1 | -95.1 / -114.4 / -115.7 |
| one band, +6 dB | 48 kHz | -122.9 / -132.5 / -135.0 | -124.5 / -130.5 / -136.7 |
| random, up to 6 dB | 48 kHz | -116.9 / -130.5 / -138.5 | -121.6 / -132.5 / -113.6 |
| random, up to 15 dB | 48 kHz | -112.5 / -127.6 / -138.5 | -113.4 / -128.2 / -117.6 |
| all bands +16 dB | 48 kHz | -95.2 / -111.6 / -117.1 | -95.8 / -113.4 / -113.0 |
| one band, +6 dB | 96 kHz | -121.6 / -130.5 / -143.1 | -121.6 / -128.9 / -141.2 |
| random, up to 6 dB | 96 kHz | -118.5 / -126.4 / -140.8 | -118.9 / -127.6 / -116.7 |
| random, up to 15 dB | 96 kHz | -108.4 / -124.5 / -137.5 | -110.9 / -126.4 / -140.7 |
| all bands +16 dB | 96 kHz | -97.2 / -117.6 / -130.7 | -95.8 / -118.1 / -112.3 |

## What is known

- Each band is a 2/3-octave bell in Martin Vicanek's published matched form, in direct form 1. The reference limits each band to +/-16 dB.
- The bell gains come from one fixed matrix, taken at 40 dB, in seven passes from zero. This leaves a ripple of up to about 0.01 dB, as on the reference.
- Mix scales the solved bell gains. It does not scale the master Gain.
- EQ Mode turns the channel matrix over 0.1 s, as in Vertex.
- The centre frequencies are single-precision thirds of an octave around 1 kHz. Some are 2 to 5 units in the last place away from the nearest value. We found no formula for this, so the 31 offsets are written out in `Equalizer::thirdOctave`. They were worked out from audio measurements of the reference.
- The signal passes 31 sections and is rounded to single precision after each. To reach -120 at high level, every rounding must fall the same way, so every coefficient must be identical to the last bit. Our solved gains agree within about 1e-5 dB. A scan of 6552 variants of the solver's arithmetic did not find the exact one.
- Not compared: automation that moves in every block, and band gains that change during playback.

The 31 gains per channel, Link and Depth are not host parameters, as on the reference. They are saved with the plugin state. Patches saved before 18 December 14:22 do not load, because the parameter IDs changed.
