# PW Drift

Drift is a stereo cascade of second-order all-pass filters. **Amount** selects how many stages run, from 0 to 32. At zero, audio passes through unchanged. **Frequency** sets the center of the phase shift. **Pinch** narrows its frequency range as you turn it up. The processor smooths changes to frequency and pinch. Abrupt changes in stage count can create audible steps.

## Comparison with Disperser

Pedalboard loaded both Windows VST3 modules locally. Each received a stereo impulse of amplitude 0.5 after 250 ms of silence. Each one-second render used 256-sample blocks. We matched physical settings through the raw parameter interface to avoid rounding displayed text. The reference control readings were consistent with frequency = 20 × 1000ˣ Hz and pinch = 0.5 + 15.5 × x⁴, with x between 0 and 1.

Relative error is the RMS of the difference divided by the reference RMS across both channels. Zero indicates identical samples in the measured interval.

| Amount | Frequency | Pinch | 44.1 kHz | 48 kHz | 96 kHz |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 130 Hz | 0.5 | 0 | 0 | 0 |
| 1 | 130 Hz | 0.5 | 0.0000005 | 0.0000008 | 0.0000042 |
| 16 | 130 Hz | 0.5 | 0.0000033 | 0.0000043 | 0.0000119 |
| 1 | 1 kHz | 1 | 0.0000004 | 0.0000003 | 0.0000002 |
| 16 | 1 kHz | 1 | 0.0000057 | 0.0000055 | 0.0000039 |
| 32 | 5 kHz | 5 | 0.0000247 | 0.0000235 | 0.0000162 |
| 4 | 12 kHz | 10 | 0.0000001 | 0.0000001 | 0.0000001 |

Peak timing matched in all 21 comparisons. These are fixed-parameter impulse tests. Phase is especially sensitive to small center-frequency differences, so matching rounded readouts can produce more error. Automation, parameter transitions and settings near Nyquist remain unverified.
