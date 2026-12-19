# PW Ember

Ember applies distortion relative to a decaying input peak. **Drive** raises saturation and folds loud parts back. **Fuzz** cuts a notch into the positive half of the curve. **Color** shifts the frequency emphasized before distortion. **Width** delays one side of the output by up to 10 ms. **Mix** blends the original with the processed signal. Start at a low monitoring level, particularly with extreme Fuzz or Width settings.

## Comparison with Faturator

The plugin was compared with the reference as a built VST3 at 44.1, 48 and 96 kHz. With resting controls, 27 of 28 test settings differ by -120 dBFS peak or less, most of them by less than -130 dBFS; the remaining one reaches -95 dBFS on pink noise at 96 kHz. Some control moves during playback still differ more, above all a large Color jump at very small block sizes. Parameters, defaults and the 38-sample latency are the same. `Ember-QA.md` has the tables, the signal path and the known gaps.
