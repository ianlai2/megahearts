# Imprint, Prism and Fold

These three effects use independently written signal paths in [Tables.h](Tables.h). The product manuals establish the target controls and workflows. They do not establish the exact algorithms, gain laws or phase curves. No vendor impulse responses, wavetables, artwork or preset formats are included.

## Imprint

Choose **Impulse → Source** to use Room, Chamber, Hall or Plate. These are synthetic stereo impulse responses. The default **File / Unity** leaves audio unchanged until you load a WAV or adjust the Space controls. To apply a built-in room or edit its impulse, select one of the four room types. Use **Space → Mix** at 100% for a send effect. Lower it on an insert. A tempo delay of three steps with division 16 gives three sixteenth notes.

The [Convolver manual](https://kilohearts.com/docs/convolver) describes trimming, fading, stretching, reversing and pre-delay. Host interrogation of the locally installed kHs Convolver also exposed mix, signed feedback, tone, time/tempo selection, a 0–64 step range and a default denominator of 16. Those observations are about its parameter surface. The processing below is an independent design.

- WAV input uses one or two channels. Both the source and the stretched result are limited to 12 seconds. A mono impulse applies to both channels. A stereo impulse filters left and right independently.
- Start and End are percentages of the file. Keep End above Start. Fades are percentages of the cropped duration. Stretch changes duration and pitch together. Reverse flips the processed impulse including its fades.
- The louder impulse channel is energy-normalized. A background worker rebuilds edited responses, then JUCE's partitioned convolver transitions to them. Allow the change to settle before exporting. Rapid automation of the Impulse controls may skip intermediate settings.
- Tempo delay tops out at 16 seconds. Feedback includes 256 samples of return delay and a soft saturator. High settings can sustain long tails or raise levels significantly. Reduce the wet Output when working with resonant impulses.

## Prism

Use **File / Vowels** to hear an imported table, or try **Comb** and sweep Frame. The [Filter Table manual](https://kilohearts.com/docs/filter_table) defines Cutoff at the 24th harmonic and lists four phase modes. Prism maps wavetable spectra to that frequency, shapes the magnitude contrast with Resonance, then filters with an overlap-save FFT. It crossfades changes over 128 samples.

| Phase | Processing in Prism |
| --- | --- |
| Minimum | Real cepstrum reconstruction with a causal window |
| Linear | Symmetric finite impulse response with a centered peak |
| Original | Uses the phase of the interpolated complex spectrum |
| Raw | Resamples a centered waveform segment directly as the impulse. Resonance has no effect here. |

Prism uses **384 samples of fixed latency** in every mode so both paths stay aligned during phase switching. This differs from the reference's zero-latency minimum-phase behavior. Window length limits low-frequency resolution.

## Fold

**File / Silk** selects the loaded curve or a smooth saturation table. Raise Frame from 1 toward 256 to increase saturation. Try Folds for multiple bends and Steps for quantization. Start with Hold. Raise Drive and change Loop mode to Repeat or Mirror for more abrupt distortion. Phase rotates the curve. Bias shifts the input before the lookup. Smooth averages a wider neighborhood of the curve as the control rises. Keep the DC filter enabled for asymmetric shapes.

The [Shaper Table manual](https://kilohearts.com/docs/shaper_table) describes these control functions. Fold uses 4× FIR oversampling, a 12 Hz DC servo and a compensated dry path. Output sets the wet gain. Hard overflow transitions can still alias.

## WAV preparation for Prism and Fold

Export up to 256 consecutive frames of 2,048 samples each. The first two channels are averaged. A shorter file expands into one frame. An incomplete frame at the end of a longer file is ignored. For Fold, draw the desired output amplitude from left to right across the frame, with silence at the midpoint for zero output at zero input. The file path is stored with the project. Keep the WAV in place when reopening. The original products' graphical wavetable editors and proprietary table formats are outside this implementation.

## Engine checks

An MSVC test ran the three engines at 48 kHz using 127-sample blocks, including a run with a 63-sample preparation hint. A left-channel impulse passed exactly through the 0% mix path at 0 samples for Imprint, 384 for Prism and 61 for Fold. The default wet paths and a custom 2,048-sample ramp WAV produced finite, nonzero left-channel output. These tests cover signal flow and dry alignment. They do not establish perceptual equivalence to the reference products.

## Reference comparisons

At 48 kHz with 512-sample blocks, a quarter-scale impulse passed through the installed Convolver, Filter Table and Shaper Table without a magnitude change. The host returned the Shaper Table impulse three samples early. Changing delay, drive, frequency or frame in the corresponding references also left the impulse unchanged. This could reflect inactive processing in the test host. The test could not establish the sound of the active reference engines.

- **Imprint** now starts with a unit impulse. The installed Convolver exposed straight and triplet divisions. At 120 BPM, one step of 4, 4t, 8, 8t, 16, 16t or 32 delayed a pulse by 24,000, 16,000, 12,000, 8,000, 6,000, 4,000 or 3,000 samples respectively in Imprint at 48 kHz.
- **Prism** uses the observed starting frequency of 440 Hz and 100% resonance. Its built-in Vowels table has a strong low-frequency emphasis there. Try 3,600 Hz to move that response higher. The installed Filter Table exposed 20–20,500 Hz and 25–400% resonance. Prism uses those ranges.
- **Fold** uses the observed drive range of −6.02 to +20 dB, smoothing range of 0.05–20%, and initial settings of 0 dB drive and Hold. A 500 Hz test tone of amplitude 0.25 peaked at 0.2498 in Fold and 0.2500 in the installed Shaper Table. This single result indicates similar initial level only.

Both table effects expose the observed 1–256 frame control. This spans the available frames by interpolation even for shorter tables. Strong resonances, custom waveforms and feedback can push levels above full scale. Start with low monitoring gain and use Output for headroom.
