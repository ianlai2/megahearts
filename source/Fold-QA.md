# PW Fold verification

Pedalboard 0.9.26 loaded the Windows x64 release VST3. The test covered 44.1, 48, 96 and 192 kHz. Each stereo buffer contained 32,768 frames. The impulse at frame 8,192 measured 0.5 left and 0.1 right. A separate test used deterministic uniform noise between −0.25 and +0.25 after 8,192 silent frames.

| Measurement across all four rates | Result |
| --- | ---: |
| Reported latency in samples | 61 |
| Max absolute dry error after host compensation | 0 |
| Max error at 50% mix against half dry plus half wet | 0 |
| Max wet difference for 127 vs 2,048 sample blocks | 0 |

At all four rates, the host-compensated default impulse peak coincided with the test input. Source inspection confirms fourfold FIR oversampling, including matched delay on the dry path.

At 48 kHz and +20 dB drive the three loop modes produced distinct responses. The left-channel sum-of-squares square roots were 125.70 for Hold, 63.69 for Mirror and 45.13 for Repeat on the same noise buffer. Selecting Silk, Folds and Steps also changed the output. The File / Silk slot fell back to Silk in the absence of a loaded file.

## Stress test

All 64 randomized parameter combinations returned finite samples. The test varied normalized controls between endpoints and random intermediate settings, rotated sample rates and used blocks of 31, 64, 257, 1,024 and 2,048 frames. The largest absolute sample reached approximately 9.13. Leave headroom before trying extreme values. These offline tests did not exercise file selection, live DAW automation or real-time CPU limits.
