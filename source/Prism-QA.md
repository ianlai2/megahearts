# PW Prism verification

Pedalboard 0.9.26 loaded the Windows x64 release VST3. The test covered 44.1, 48, 96 and 192 kHz. Each stereo buffer contained 32,768 frames. The impulse at frame 8,192 measured 0.5 left and 0.1 right. A separate test used deterministic uniform noise between −0.25 and +0.25 after 8,192 silent frames.

| Measurement across all four rates | Result |
| --- | ---: |
| Reported latency in samples | 384 |
| Max absolute dry error after host compensation | 0 |
| Max error at 50% mix against half dry plus half wet | 1.87 × 10⁻⁹ |
| Max wet difference for 127 vs 2,048 sample blocks | 0 |

At 48 kHz the compensated impulse peak occurred 11 samples after the input in Minimum, at the input in Linear, 28 samples before it in Original and 30 samples before it in Raw. The filters select different phase responses. The host still receives a fixed 384-sample latency in each mode. Source inspection confirms a 128-sample processing hop and 256-sample reference delay. Linear centers the filter around that reference. Raw samples the waveform directly and ignores Resonance.

Switching between Vowels, Comb and Hollow changed the test noise response. The File / Vowels slot fell back to Vowels in the absence of a loaded file.

## Stress test

All 64 randomized parameter combinations returned finite samples. The test varied normalized controls between endpoints and random intermediate settings, rotated sample rates and used blocks of 31, 64, 257, 1,024 and 2,048 frames. The largest absolute sample reached approximately 3.23. Leave headroom before trying extreme values. These offline tests did not exercise file selection, live DAW automation or real-time CPU limits.
