# PW Ember

Ember applies distortion relative to a decaying input peak. **Drive** raises saturation and folds loud parts back. **Fuzz** cuts a notch into the positive half of the curve. **Color** shifts the frequency emphasized before distortion. **Width** delays one side of the output by up to 10 ms. **Mix** blends the original with the processed signal. Start at a low monitoring level, particularly with extreme Fuzz or Width settings.

## Comparison with Faturator

The plugin was compared with the reference as a built VST3 at 44.1, 48 and 96 kHz on audio that was not used for fitting. The difference is -128 dBFS RMS or lower at every setting tested, including hot input and silence. Isolated samples reach about -94 dBFS. Parameters, defaults and the 38-sample latency are the same. `Ember-QA.md` has the tables, the signal path and the known gaps.
