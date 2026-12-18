# Vertex · 32-band parametric equalizer

Select a band, choose a shape and set Frequency. The Peak and shelf shapes use Gain. Low cut, High cut and Notch remove frequencies and ignore Gain. Higher Q narrows the affected region or increases the resonance near a cutoff. Use Offset to move all bands by the same number of semitones. A value of +12 doubles their frequencies.

Linked mode processes both channels together. Select Left / Right or Mid / Side to use Channel A for left or mid, and B for right or side. Choose Both to process the two components. Auto oversampling selects 2× for active filtering at sample rates up to 50 kHz. Choose Off for the native sample rate.

The [Slice EQ manual](https://kilohearts.com/docs/slice_eq) documents six active filter shapes and stereo editing. The installed VST3 exposed 32 sets of parameters, the 20–20,500 Hz frequency range, ±30 dB band gains and eight slope selections. Vertex uses independent cascaded filter sections. The slope choices describe the cut filters most directly. Several settings can yield the same stage count on the other shapes. The two products use different Q scales, parameter IDs and preset formats.

## Verification

Windows VST3 measurements used a quarter-scale impulse and 512-sample blocks. At 48 kHz, a 1 kHz peak set to +6 dB measured +6.00 dB in both linked channels. A/B routing isolated the correct left, right, mid and side components within 0.001 dB. Band 32 produced +6.00 dB at 2 kHz when Offset was +12 semitones and the band frequency was 1 kHz. Each active shape changed the measured spectrum as expected.

| High cut at 1 kHz | Gain at 2 kHz |
| --- | ---: |
| 6 dB/oct | −7.00 dB |
| 12 dB/oct | −12.32 dB |
| 18 dB/oct | −18.16 dB |
| 24 dB/oct | −24.14 dB |
| 36 dB/oct | −36.18 dB |
| 48 dB/oct | −48.24 dB |
| 72 dB/oct | −72.36 dB |
| 96 dB/oct | −96.49 dB |

At 1 kHz, both Vertex and the installed Slice EQ measured +9.00 dB with +9 dB master gain. At neutral settings, Slice EQ's largest absolute sample error was below 0.00000001 at 44.1, 48 and 96 kHz. With host latency compensation, Vertex returned the neutral impulse exactly at all three rates. A 1 kHz notch at 48 kHz reduced the 1 kHz bin by more than 150 dB. All eight high-cut slopes measured −3.01 dB at cutoff. The measurements establish the tested responses only. Arbitrary vendor patches and automated sweeps may differ.

