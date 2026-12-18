# PW Imprint verification

Pedalboard 0.9.26 loaded the Windows x64 release VST3. The test covered 44.1, 48, 96 and 192 kHz. Each stereo buffer contained 32,768 frames. The impulse at frame 8,192 measured 0.5 left and 0.1 right. A separate test used deterministic uniform noise between −0.25 and +0.25 after 8,192 silent frames.

| Measurement across all four rates | Result |
| --- | ---: |
| Reported latency in samples | 0 |
| Max absolute dry error after host compensation | 0 |
| Max error at 50% mix against half dry plus half wet | 0 |
| Max wet difference for 127 vs 2,048 sample blocks | 1.05 × 10⁻⁷ |

At 48 kHz the initial File / Unity response preserved the test impulse. Selecting Chamber, Hall, Plate and Room gave distinct decays. A 100 ms pre-delay moved the impulse by 4,800 samples. The processor reported zero algorithmic latency. The pre-delay remains audible.

At 120 BPM with a one-step delay, all measured offsets matched the expected values.

| Division | Delay in frames |
| --- | ---: |
| 4 | 24,000 |
| 4t | 16,000 |
| 8 | 12,000 |
| 8t | 8,000 |
| 16 | 6,000 |
| 16t | 4,000 |
| 32 | 3,000 |

Source inspection confirms a background worker rebuilds changed impulse settings. These tests used static settings per render and do not establish the transition timing for live changes.

## Stress test

All 64 randomized parameter combinations returned finite samples. The test varied normalized controls between endpoints and random intermediate settings, rotated sample rates and used blocks of 31, 64, 257, 1,024 and 2,048 frames. The largest absolute sample reached approximately 8.52. Leave headroom before trying extreme values. These offline tests did not exercise file selection, live DAW automation or real-time CPU limits.
