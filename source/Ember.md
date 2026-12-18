# PW Ember

Ember applies distortion relative to a decaying input peak. **Drive** raises saturation. **Fuzz** adds an asymmetric transfer curve. **Color** shifts the frequency emphasized before distortion. **Width** delays one side of the processed signal by up to 10 ms. **Mix** blends the original with the processed signal. Start at a low monitoring level, particularly with extreme Fuzz or Width settings.

## Comparison with Faturator

Pedalboard loaded both Windows VST3 modules locally. A one-second stereo test used either a single impulse or a 500 Hz sine at amplitude 0.5, in 256-sample blocks. The impulse arrived after 250 ms of silence. Tone measurements used only the last half-second. Relative error is the RMS of the difference divided by the reference RMS. These are calibration measurements on synthetic inputs.

| Setting at 48 kHz | Impulse error | Tone error |
| --- | ---: | ---: |
| Default, 52% Drive, 27% Fuzz, 50 Hz Color | 0.286 | 0.151 |
| Both distortion controls at zero | 0.163 | 0.025 |
| Drive alone at 100% | 0.762 | 0.430 |
| Fuzz alone at 100% | 0.525 | 0.887 |
| Default with Color at 500 Hz | 0.481 | 0.335 |
| Mix at zero | 0 | 0 |

The default tone had 96.5% of the reference RMS level. At 44.1 kHz the default impulse and tone errors were 0.289 and 0.151. The delayed channel's peak matched the reference in tests at −100%, +50% and +100% Width at both sample rates. Peak delay reached 441 samples at 44.1 kHz and 480 samples at 48 kHz.

Subtracting the idle bias from the fuzz stage and adjusting drive, interpolation, output trim and DC removal reduced the default 48 kHz impulse error from 1.026 to 0.286. The zero-drive, zero-fuzz tone error increased from 0.017 to 0.025. The shape and level of extreme fuzz remain substantially different from Faturator. Transient recovery across varied sources, parameter automation and alias rejection remain unverified.
