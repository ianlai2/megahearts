# PW Ember

Ember applies distortion relative to a decaying input peak. **Drive** raises saturation and folds loud parts back. **Fuzz** cuts a notch into the positive half of the curve. **Color** shifts the frequency emphasized before distortion. **Width** delays one side of the output by up to 10 ms. **Mix** blends the original with the processed signal. Start at a low monitoring level, particularly with extreme Fuzz or Width settings.

## Comparison with Faturator

The plugin was compared with the reference as a built VST3 in an offline host, at 44.1 to 192 kHz. All 28 resting test settings differ by -130 dBFS peak or less. Single control moves, silence, Bypass, mono and state loading also stay below -120 dBFS. When all five controls jump at once, 3 of 330 random cases reach -114 to -118 dBFS for a few samples. Parameters, defaults and the 38-sample latency are the same. `Ember-QA.md` has the tables, the signal path and the known gaps.
