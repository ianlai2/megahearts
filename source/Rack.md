# PW Divide and PW Relay

Both processors start with empty slots. For an immediate check in Divide, select **Band 3**, set **A Effect** to **Low pass**, then sweep **A Amount**. In Relay try **Lane 1** with **A Effect** set to **Chorus**. Use the slot Mix to bring the effect in gradually.

## Routing

**Divide** runs Pre FX, up to five independent frequency bands, and Post FX. The default uses bands 2, 3 and 4 with crossover points at 250 Hz and 3 kHz. Enable bands 1 and 5 from the mixer pages for the extra 169 Hz and 4.04 kHz splits. Each active band uses the split with the same number for its upper edge, except the highest active band, which reaches Nyquist. Crossed frequencies are constrained internally to remain in ascending order. A disabled band drops its upper split. Muting keeps the split and discards the band. Solo isolates selected bands. The Post control blends between routing each band directly to the output and sending it through Post FX.

The fourth-order Linkwitz–Riley filters preserve the summed magnitude while rotating phase. Earlier bands and the global dry leg receive matching all-pass filters to avoid cancellation when mixed. Use host bypass to audition the original phase.

**Relay** runs seven lanes in series. On Routing, switch any adjacent pair to Parallel to feed both the same signal. Consecutive parallel links form a larger group. Average maintains unity for identical paths. Add sums them at full gain, so reduce the output first. Off removes a branch. Mute passes its dry input. Solo excludes other lanes.

Each lane chains three independently mixed slots. Its mixer can reverse their order, set gain, adjust stereo balance, and mix the complete chain with its input. The gain fader runs from silence at the bottom to +10 dB. Panning hard to one side boosts that channel by 3.01 dB. Changing effect types clears that slot's history. Discrete changes to routing, type or mode can click. Soft limit applies a smooth saturation curve at the output.

## Movement

On **Matrix 1** set Source to LFO 1, select the lane, choose A Amount and turn Depth to 25%. Use Motion to select the waveform, rate and clock division. Free runs in Hz. The note divisions use the host tempo with four quarter notes per bar. T selects triplet timing and D selects dotted timing. Reset restarts the oscillator on the corresponding detector threshold crossing.

The four Matrix pages support 12 independent assignments. Sources include eight unipolar macros, two bipolar LFOs, two threshold-triggered ADSR envelopes, and two continuous input followers. Each detector takes the higher absolute stereo input level. Follow trims the detector's continuous output. Envelope and follower share attack and release. Multiple assignments add before limiting to the control range. Full positive depth moves slot controls by 100 percentage points, pan by one side and gain by 24 dB. Controls update at least every 16 samples.

## Slot controls

| Effect | Amount | Color |
| --- | --- | --- |
| Saturate | Drive | Asymmetry |
| Fold | Drive | Folding intensity |
| Crush | Bit reduction | Sample hold duration |
| Low pass, High pass, Band pass, Notch | Cutoff or center | Resonance |
| Bell, Tilt | Center | Cut or boost, neutral at 50% |
| Compress | Lower threshold | Ratio and release |
| Gate | Raise threshold | Release |
| Transient | Soften or accent attacks | Detector release |
| Stereo | Width, neutral at 50% | Balance |
| Auto pan, Tremolo | Speed | Depth |
| Chorus, Flanger, Phaser | Speed | Sweep range |
| Delay, Ping pong | Delay time, 12–1212 ms | Feedback |
| Haas | Delay time | Delayed side and strength, centered at 50% |
| Comb | Tuning | Signed feedback |
| Limiter | Lower ceiling | Release |
| Disperse | All-pass center | Resonance |
| Ring mod | Carrier frequency | Modulation depth |
| Tape stop | Braking time | Above 50% brakes, below 50% resumes |

## Evidence and limits

The [Multipass manual](https://kilohearts.com/docs/multipass) describes filtered bands, pre/post processing and lane sends. The [Snap Heap manual](https://kilohearts.com/docs/snap_heap) describes seven lanes and adjacent parallel groups. Both describe eight macros. The local Multipass VST3 exposed four split frequencies spanning 60 Hz to 12 kHz, seven sets of lane controls, eight macros, and two LFO and envelope parameter sets. Snap Heap exposed four sets of named lane automation controls in Pedalboard. Relay includes all seven documented lanes.

Pedalboard drove both the installed Multipass and the PW Divide release VST3 with 512-sample blocks. A 48,000-frame stereo buffer at 48 kHz contained a unit impulse at frame 1,024 on each channel. The table reports peak absolute sample differences for the empty three-way configuration.

| State | Maximum difference |
| --- | ---: |
| Initial sum | 5.96 × 10⁻⁸ |
| Band 2 solo | 1.73 × 10⁻⁷ |
| Band 3 solo | 1.31 × 10⁻⁷ |
| Band 4 solo | 5.96 × 10⁻⁸ |

At 48 kHz the PW Relay and Snap Heap VST3s produced identical samples for an empty chain at the default settings and at both lane gain endpoints. The largest absolute difference across nine pan settings on each of four lanes was 2.39 × 10⁻⁷ or less. The stereo test impulse was 0.8 left and 0.3 right at frame 8,192. In a separate Relay routing check, hard-right and hard-left lanes in series nulled the signal. Switching the same lanes to averaged parallel returned 0.565685 and 0.212132.

Both native engines preserved impulse energy to within 0.000001 at 44.1, 48 and 96 kHz with their default settings. Each returned finite output in individual tests of all 26 slot algorithms and under 500 randomized parameter combinations at 48 kHz. These tests cover selected behavior. They do not establish equivalence across settings, effects or hosts.

The slot algorithms, parameter mappings, matrix and interface are independent designs. Both processors use stereo I/O and internal modules only. They lack proprietary Snapin support, arbitrary chain length, nested hosts, external sidechains, auxiliary output buses and Kilohearts preset compatibility.
