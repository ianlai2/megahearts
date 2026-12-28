# PW Divide and PW Relay

Divide is a multiband rack: it splits the signal into up to five frequency bands, runs a lane of effects on each band, and then mixes the bands back together. Relay is a lane rack: it runs up to seven lanes of effects one after another, or side by side in parallel groups. Both use the same lane controls, modulators and slot effects.

Both start neutral. At their default settings, with no effects loaded, Relay passes audio through unchanged, and Divide only adds the crossover's phase rotation (see Crossover below). To hear an effect right away, open Divide, choose **Band 3**, set **A Effect** to **Low pass**, and sweep **A Amount**. In Relay, try **Lane 1** with **A Effect** set to **Chorus**.

## Host parameters

The parameters your host can automate are the same as those of the installed reference racks: Divide matches Multipass (180 parameters) and Relay matches Snap Heap (175). This covers names, order, default values, value curves and the text shown for each value. The measured evidence is in `Rack-QA.md`.

* **Lane N > Gain, Pan, Mix, Post, Mute, Solo** for seven lanes. In Divide, lanes 1–5 are the five bands, lane 6 is **Pre FX** and lane 7 is **Post FX**.
* **Split 1–4 Frequency** (Divide only), from 60 Hz to 12 kHz.
* **Macro 1–8**, two LFOs, two envelopes, 64 automation slots, the wheel and pitch-tracking parameters, **Main Gain**, **Main Mix**, **Bypass** and, in Divide, **Output Mode**.

Everything else is part of the plugin's own design, so it is internal state: it is saved with your project and you can edit it in the editor, but the host does not see it as automation. This includes the slot effects and their order, the Relay routing links, the Divide band switches, the modulation routes, the input trim and the output ceiling. To automate one of the controls that accept modulation, route a macro or an automation slot to it.

## Crossover (Divide)

Divide splits the signal with fourth-order Linkwitz–Riley filters. When the bands are added back together, the result has a flat level but a rotated phase. The dry signal gets the same phase rotation, so Main Mix never causes cancellation.

By default, bands 2, 3 and 4 are active, split at 250 Hz and 3 kHz. The **Enabled** switches for bands 1 and 5 add the 169 Hz and 4.04 kHz splits. When a band is switched off, the split at its upper edge is dropped as well, so its frequencies go to the next band up.

Neighbouring splits can never cross. They always stay at least 1.4 % of the full 60 Hz–12 kHz range apart. If you drag a split into its neighbour, the split you are moving stops and the neighbour stays where it is. For example, with split 3 at 3 kHz, split 2 stops at 2.79 kHz.

## Lanes

Each lane holds up to eight effect slots in series. You can add, remove, move and copy slots, also between lanes. A moved slot keeps its sound and its modulation routes; a copy starts clean and has no routes. A slot that is switched off passes its input. Neighbouring slots can form a group with a name; a group can be folded, moved, copied and removed as one, and does not change the sound. **Mix** blends the slot effects with the lane's input. Gain and Pan come after the effects and always act on the whole lane signal.

* **Gain** runs from silence to +10 dB, with 0 dB at about 73 % of the travel.
* **Pan** uses an equal-power law. The centre is exactly unity, and each hard side is 3.01 dB louder than the centre.
* **Mute** in Divide removes the band. Muting Pre FX silences the whole output. Muting Post FX silences only what the bands send to it. In Relay, a muted lane passes its input through.
* **Solo** in Divide plays only the soloed bands. Soloing Pre FX lets you hear its output before the split. In Relay, lanes that are not soloed pass their input through.
* **Post** in Divide sets how much of a band goes through Post FX; the rest goes straight to the output. In Relay it has no effect on the sound, as in the reference.

* **Enabled** (editor only): a switched-off lane passes its input through and ignores its own gain, pan, mute and effects. In Divide, switching off a band removes its split instead (see above).

A muted lane keeps running its effects in the background, so you don't hear old echoes when you unmute it.

When you move a gain, pan, mix or split control, or automate it, the change is spread over one host audio block, as in the reference. Mute and solo fade over about 64 samples.

You can also type values: `-6 dB`, `50%` (as amplitude) or `-inf` for gains, `30 L`, `25 R` or `C` for pan, `1.5 kHz` for splits, `250 ms` or `1.5 s` for times, and the name of a choice, such as `Square`.

Main Gain and Main Mix act on the finished result. Main Gain changes only the processed signal, not the dry part of Main Mix.

## Routing (Relay)

Lanes run in series. The **1 into 2** … **6 into 7** switches link neighbouring lanes in parallel, and a run of linked lanes forms one parallel group. Every lane in a group gets the same input, and the group's outputs are added at full gain, as in the reference, so lower the lane gains when you build a group. **Parallel sum: Average** divides by the number of active lanes instead.

Excluded lanes (muted, or not soloed while another lane is soloed) drop out of their group. If every lane in a group is excluded, the group passes its input through. One exception copies the reference's own behaviour. If the first lane of a parallel group is excluded while another lane in that group still plays, then any later parallel group whose lanes are all excluded becomes silent. `Rack-QA.md` lists the measured cases.

## Modulation

There are up to 64 modulation routes. Each one connects a source to a control with an amount from −100 to 100 %, and several routes to the same control add together. The sources are the macros, the two LFOs, the two envelopes, the two input followers and the 64 automation slots. The targets are lane Gain, Pan, Mix and band Post, every slot's Amount, Color and Mix, Main Gain, Main Mix, Input, the splits, and the continuous LFO and ENV controls.

* **Amount** moves the control by that share of its range when the source is at full value.
* **Curve** bends the source: `s` becomes `|s|^(2^(−3 × curve))` with its sign kept. At 0 % it is a straight line.
* **Low** and **High** limit the part of the source's range that is used. They are our own addition and do nothing at 0 and 100 %.

Each LFO and ENV has a **Range** (Unipolar, Bipolar, Inverted) and a **Trigger** mode. Auto follows the host's Retrigger setting on the LFOs and runs the normal cycle on the envelopes. Never ignores the input on the LFOs, and lets the envelopes start once and then hold. Always restarts from zero at each trigger. Legato restarts an LFO only after at least 0.1 s of quiet, and sends an envelope that is still sounding straight to its sustain level.

Projects saved with the earlier version, which had three slots per lane and a twelve-row matrix, are converted when they load.

* **LFO**: free-running from 0.1 to 50 Hz, or synced to the host tempo as a fraction of a note. Shapes are sine, triangle, square, saw, smooth noise and stepped noise. **Retrigger** restarts the cycle when the input rises above **Threshold**.
* **ENV**: follows the input in **Peak** or **RMS** mode. The envelope source runs an attack/decay/sustain/release cycle each time the input rises above **Threshold**. **Depth** goes up to 300 %.

## Slot effects

| Effect | Amount | Color |
| --- | --- | --- |
| Saturate | Drive | Asymmetry |
| Fold | Drive | Folding intensity |
| Crush | Bit reduction | Sample hold time |
| Low pass, High pass, Band pass, Notch | Cutoff or centre | Resonance |
| Bell, Tilt | Centre | Cut or boost, neutral at 50 % |
| Compress | Lower threshold | Ratio and release |
| Gate | Raise threshold | Release |
| Transient | Soften or accent attacks | Detector release |
| Stereo | Width, neutral at 50 % | Balance |
| Auto pan, Tremolo | Speed | Depth |
| Chorus, Flanger, Phaser | Speed | Sweep range |
| Delay, Ping pong | Delay time, 12–1212 ms | Feedback |
| Haas | Delay time | Which side is delayed and how strongly, centred at 50 % |
| Comb | Tuning | Feedback, positive or negative |
| Limiter | Lower ceiling | Release |
| Disperse | All-pass centre | Resonance |
| Ring mod | Carrier frequency | Modulation depth |
| Tape stop | Braking time | Above 50 % brakes, below 50 % resumes |

## Limits

* The slot effects are our own algorithms. They are not the reference's Snapins and do not sound the same.
* In Divide, **Main + Aux** also sends each band to its own aux output, after the band's gain, pan, mute and solo. **Aux Only** leaves just the dry part of Main Mix on the main output. The sidechain input has no effect.
* The MIDI wheel, pitch-tracking and unused MIDI parameters exist for host compatibility, but nothing in the plugin responds to them.
* No slot effect uses the sidechain input.
