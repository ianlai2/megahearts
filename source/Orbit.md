# PW Orbit

Orbit is a stereo MIDI instrument. Put it on an instrument track, enable MIDI input and play a key. The initial sound comes from Generator 1. To hear an imported file instead, load a WAV and change Generator 1's **Source** to **Sample**, **Granular** or **Wavetable**.

## Signal path

Each note has three generators. Use **Output** to send each one to a lane, directly to the master or only to the other generators as a modulation source. Lane 1 can feed Lane 2 or 3, and Lane 2 can feed Lane 3. Sending all three to the master gives independent parallel paths.

Each lane has a state-variable filter and a distortion stage. **Order** swaps them. **Mix** blends the processed path with that lane's original input. **Key track** at 1 doubles the cutoff per octave relative to MIDI note 60. Filters and drive run independently per voice. The amplitude envelope acts on the sum of each voice's outputs. The instrument applies master gain and soft saturation after mixing voices.

## Generators

| Source | Shape control |
| --- | --- |
| Sine, Triangle, Saw | Shifts the cycle midpoint. The original shape is at 0.5. |
| Pulse | Controls pulse width. |
| Morph | Moves through sine, triangle, saw and pulse. |
| Wavetable | Scans and blends neighboring frames. |
| Noise | Darkens the noise as the control increases. |
| Steps | Smooths transitions in key-tracked random values. |
| Sample | Uses Start and Length from the Sample page instead. |
| Granular | Moves the grain cursor across the selected region. |

**Harmonic** multiplies the oscillator frequency. **Shift** then adds a fixed frequency in Hz. Set Harmonic to zero to tune with Shift alone. Oscillators, wavetables and sample playback support up to seven detuned copies per generator. **Spread** pans those copies. Random starting phase affects periodic oscillators and stepped noise. Sample playback uses the selected file offset.

### Loading audio

All generators share one file. The instrument reads up to 12 million samples per channel, about 250 seconds at 48 kHz. File-based generators are silent until a file is loaded. Keep the source file accessible when reopening a project.

* **Sample** plays the selected stereo region. Set **Root** to the recording's MIDI note number. **Start** and **Length** are fractions of the whole file. One shot plays the region once while the amplitude envelope permits. Sustain loops while the note is held and finishes the current pass during release. Loop, Ping pong and Reverse keep cycling until the envelope ends. Choose loop points carefully because there is no automatic crossfade.
* **Granular** overlaps up to eight Hann-windowed grains. **Density** sets the target overlap. **Spray** scatters starts by a fraction of the file length. The random pitch, pan and reversal controls apply independently to new grains. Grains crossing the file boundary run into silence.
* **Wavetable** reads the left channel as consecutive cycles of the selected frame size. Incomplete trailing frames are ignored. Files shorter than one frame become a single cycle. A 524,288-sample file at 2,048 samples per frame produces 256 frames.

## Modulation

**Cross mod** uses the previous sample of a generator as its source, so feedback is possible. The number at the start of each control identifies the destination generator. Select a source, choose a mode, then raise Amount. Phase works on periodic oscillators and wavetables. Linear FM and Exp FM change frequency, Ring multiplies amplitude and Shape follows the mapping above. For an isolated modulator, choose **Mod only** on its generator page and keep its level above zero.

The three **Matrix** pages hold twelve routes. Each uses a source, a destination and a signed depth. The eight macros are unassigned until connected here. For a filter sweep, enable a low-pass filter in Lane 1, choose **Mod env** and **1 Cutoff** in a matrix slot, and raise Depth. Edit the second ADSR under Envelopes to adjust the sweep.

Unnumbered destinations affect the entire voice. Numbers identify the generator for pitch, level, pan, shape and cross-modulation, or the lane for cutoff, Q and drive. Depth 1 moves pitch by up to 24 semitones, cutoff by seven octaves, Q by ten and drive by 36 dB. LFO rates can run freely or follow host tempo. They restart with each new voice.

**Voice** starts at eight voices and supports 1–64 notes. At one voice, Mono selects retrigger or legato. Turn on Glide to apply the selected time either always or only across overlapping key presses. MIDI controls include velocity, pitch bend, the mod wheel, channel pressure and the sustain pedal. Automating Pitch wheel or Mod wheel adds to the corresponding incoming MIDI value, limited to the wheel's normal range.

**Mixer** has separate mute and solo switches for all three lanes. Solo isolates generators assigned directly to the selected lanes. Their sends to later lanes still pass through those stages. Mute blocks a lane's output, including sends.

**Automation** provides 64 percentage controls on eight pages. To use one, select the same slot number as a matrix source, select the destination and set a nonzero depth. The host can then automate that slot. A slot or macro can drive several destinations by occupying multiple routes. Twelve routes are available in total. Most individual parameters can also be automated directly.

## Reference and scope

The [Phase Plant manual](https://kilohearts.com/docs/phase_plant) documents five generator families, audio-rate modulation, three effects lanes and unison. A local Pedalboard scan of Phase Plant exposed 95 parameters including eight macros, 64 automation slots, three lane mute/solo pairs, ±60 semitone master pitch and 0–5 second glide. These informed Orbit's controls. Orbit also exposes individual synth settings and uses its own parameter IDs and gain curves.

Pedalboard found 234 Orbit parameters including bypass. A test note with velocity 100 peaked at 0.19047 and decayed to silence after release. Routing either Macro 1 or Slot 64 at 100% to Gain with depth −1 silenced the same test as expected.

At 48 kHz with 256-sample blocks, one 120 ms MIDI test note produced silence in the reference's initial state. Orbit starts with a playable saw and leaves 12 dB of internal headroom. This test establishes a startup difference and cannot establish oscillator or preset parity. Orbit uses fixed generator slots, independent DSP and voice allocation. It has no free-form module graph, proprietary Snapin or preset support, wavetable editor, factory library or global unison. Extreme FM, drive and high-frequency wavetables can alias. Large voice and unison counts increase CPU use.
