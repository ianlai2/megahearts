# Divide and Relay: QA against Multipass and Snap Heap

Measured on 18 and 19 December 2026. The pass counts in the summary are from the build of 19 December that added slot groups and the exact sleep rule; the detailed tables further down are from the afternoon build of 18 December. Everything here is black-box: host parameter lists, audio in and out, and saved state. The host is pedalboard, or our own small host where noted, not Live.

The pass mark is a peak difference of −120 dBFS or lower between our output and the reference's, at 44.1, 48 and 96 kHz.

## Summary

| Check | Divide / Multipass | Relay / Snap Heap |
| --- | --- | --- |
| Parameter count, order, names, defaults, units | 180 of 180 match | 175 of 175 match |
| Display text, 301 points per parameter (2001 on the afternoon build) | 0 mismatches | 0 mismatches |
| Bypass on and off with controls that change before, during or with it | 15 of 15 pass | 12 of 12 pass |
| Step count, two-state and automatable flags | 0 mismatches | 0 mismatches |
| Typed values (45 probes shared by both) | 45 of 45 match | same code |
| Reported latency | 0 = 0 | 0 = 0 |
| Null at fixed settings | 35 of 35 pass | 37 of 37 pass |
| Null while controls move | 60 of 60 pass | 30 of 30 pass |
| Disabled Pre/Post lanes with mute and solo | 16 of 16 pass | not applicable |
| 64 routing layouts plus 10 mute/solo cases, gains about −5 dB | not applicable | 74 of 74 pass |
| The same 74 cases, gains near 0 dB | not applicable | **48 of 74 pass**, worst −112.5 dBFS |
| Save and restore all parameters | output identical | output identical |
| Old patches (three slots and matrix) in the new engine, against the old engine | 6 of 6, worst −132.5 dBFS | 6 of 6, worst −124.5 dBFS |

## Known gaps

1. **Relay, parallel groups near or above full scale.** 26 of 74 routing cases miss the mark, at −112.5 to −118.5 dBFS. In the cases sampled, the output peaks at 2.7 to 4.0 (+9 to +12 dBFS), where one step of a 32-bit float is already about −132 dBFS and rounding adds up over seven lanes. The remaining cause is the last-bit rounding of the reference's own sine and exponential functions. We match its formula; 247 of 600 measured lane gains are bit-identical and the worst relative error is 3.6e-7. The Windows runtime functions do not reproduce it either. With the same layouts at lower gains, all 74 pass.
2. **Effects in a muted lane are not compared.** We could not build a reference state that contains a Snapin, so we do not know whether Multipass and Snap Heap keep a muted lane's effects running. Ours do, so no stale echo plays when you unmute.
3. **Slot effects are our own algorithms** and are not comparable with Snapins.
4. **Modulation is only partly compared.** Amount, curve and range were measured on Snap Heap with a macro that drives one Snapin control. Not measured: lane controls as targets, LFO and envelope output over time, trigger modes, lane Mix across a bypass, and whether the reference clamps a modulated control to its range as ours does. The MIDI wheels, pitch tracking, unused MIDI entries and the sidechain input have no function in ours.
5. **The very first request for crossed splits** on an instance, with several splits set in the same host block, left −114.7 dBFS in one case (two splits stopped 0.014 apart, drum loop). The same request repeated gives −138.5 dBFS.
6. **VST3 parameter IDs** (the hidden numbers a host stores) differ from the reference, so automation written for one plugin does not carry over to the other.
7. **Undo and project load restore controls, not audio.** They do not restore which running effect belongs to which slot, so a slot brought back by Undo can briefly play another slot's filter or delay contents.

## Open steps

1. **Route measurements are blocked.** Routes written into a Snap Heap state worked on a hidden desktop on 19 December. On 28 December the same scripts gave no effect at all, also the one that had worked; the cause is unknown and outside our code. Until routes act again, LFO and envelope output over time, the four trigger modes and lane Mix across a bypass stay unmeasured.
2. **Macro motion fix, not verified.** In the reference a moving macro changes its targets across the host block; ours jumps. A fix is in `work/rack-model/Rack.h.macro-motion-unverified`. It is not published, because it could not be compared with the reference. Compare it first, then publish.
3. **Relay routing runs** (148 cases) were not repeated on the 19 December `Rack.h`; the last run is from the 18 December 23:52 file.

## Rules measured on the references

**Gain and pan.** Gain is `0.05 × (exp(v × ln(1 + 20√10)) − 1)`. Pan is `√2 × sin(π/4 × (1 ∓ p))` with `p = 2v − 1`. Both are computed in single precision.

**Splits.** The frequency is `exp(v × (ln 12000 − ln 60) + ln 60)` in single precision. Using the exact value instead left −117 to −119.6 dBFS at high splits. With this form, noise tests at five split positions and all three rates give −135 to −138.5 dBFS. This also closes the earlier −115 dBFS finding on drums and pink noise at 96 kHz.

**Split clamp.** Active neighbouring splits stay at least 0.014 apart in normalised units. The split being moved stops; its neighbour stays. The stored value moves too, so the host reads back the stopped position and a saved project restores to it. The reference keeps splits in Hz and converts both ways in single precision, so a stopped value carries that rounding; ours does the same, and 240 of 240 stopped values match to the bit (`work/srqa_gapbits.py`). Asking again for a stopped position stops at the neighbours of that moment. 30 crossing sequences and 80 random requests of one to four splits match in stored value and audio (`work/srqa_cross.py`, `work/srqa_stored.py`, `work/srqa_batch2.py`).

**Aux outputs.** Aux k carries band k after its gain, pan, mute and solo, before Post and the main controls. Aux Only removes the wet part from the main output and keeps the dry part of Main Mix. Pre solo replaces the wet part in every Output Mode. 30 of 30 cases pass at three rates (`work/srqa_aux2.py`, which needs the small host in `work/srqa-host`). Audio on the sidechain input changes nothing in Multipass at default, and nothing in ours.

**Moving controls.** The normalised value moves in a straight line across one whole host block, whatever its length. The block is cut into `ceil(N / 64)` nearly equal segments. Coefficients are calculated at the segment ends and interpolated in between. This also applies to the splits. Mute and solo fade over one segment. Output Mode and Pre solo switch at once. After a project load, the controls start at the loaded values. The first segment after a reset starts at its end value.

**Tail sleep.** Every second segment of silent input, counted from the first silent one, looks at the output. After a reset into silence, the first look comes one segment later. If its peak is below 2^-20 there, the output is exactly zero until the input is non-zero again. 48 of 48 decays and 21 cases with other block sizes end on the same segment (`work/srqa_sleepfit.py`, `work/srqa_sleepfit2.py`). While the rack sleeps, band Post and the phase filter of the dry leg wait at their last value and catch up in one segment after waking; all other controls go on.

**Reset and project load.** After a reset, Main Mix and Post go on from the last processed value, and everything else starts at its new value. A project loaded while audio plays clears the audio and starts at the loaded values. A new instance that loads a saved state starts at −150 dBFS or lower against the reference (`work/srqa_wake.py`, `work/srqa_load.py`, `work/srqa_fresh3.py`; the last one uses our own host, because pedalboard plays noise into a plugin while loading it).

Our own delay-type slots may be silent between two echoes, so a rack that contains one stays awake for 1.25 s more.

**Bypass.** Switching Bypass on still processes the first segment; after that the dry input plays. Controls keep moving while bypassed, and a change in the same block as Bypass on still moves across the whole block. Switching it off starts from silence: gain, pan, mute, solo and the splits begin at their new value, but Main Mix and band Post begin at the last processed value and ramp over one segment (`work/srqa_bypass.py`, `work/srqa_bypass3.py`).

**Modulation routes.** The target moves by `amount × s` on its normalised value. The curve `c` (−1 to 1) turns the source into `|s|^(2^(−3c))` with its sign kept; this fits all 36 measured points. Range Unipolar is `v`, Bipolar `2v − 1`, Inverted `1 − v`.

**Routes onto the rack's own controls** (measured on 19 December on a hidden desktop, Snap Heap). A route target names the rack itself with `"module": "local"`, for example the path `lanes / 0 / gain`. Lane gain and pan move by `amount × s` on the normalised value, as for Snapin controls. Several routes to one control add up first; the result is then clamped to 0 and 1. A macro that moves changes its targets across the host block, not at once: ours jumps, which is a known miss (a fix is ready in `work/rack-model/Rack.h.macro-motion-unverified`, not published because it could not be compared). The paths `lfo_modulation_sources / 0 / modulation_source` and `envelope_modulation_sources / 0 / modulation_source` load without an error, but their routes did nothing in our offline host, so LFO and envelope output over time and the trigger modes stay unmeasured. On 28 December the same scripts no longer gave any route effect, also the one that had worked; the cause is outside our code and unknown.

**Whole-number text.** The normalised value times the number of steps is calculated in single precision and rounded half up. LFO Rate Numerator matches at all 315 values tested around the rounding points (`work/srqa_num.py`).

**Disabled lanes.** A disabled Pre or Post lane passes its input through and ignores its gain, pan and mute. Pre solo still works when Pre is disabled. Ours used to keep applying the last gain; that is fixed.

**Relay groups.** Lanes joined by parallel links get the same input and are added at full gain. An excluded lane (muted, or not soloed while another lane is) drops out of its group, and a fully excluded group passes its input. One quirk is copied: once a parallel group whose first lane is excluded has played through another lane, every later fully excluded parallel group is silent. 27 probe cases fit this rule (`work/srqa_route_ms*.py`).

**Mute and solo in Divide.** Band mute removes the band. Pre mute silences everything. Post mute silences only the Post sends. Pre solo plays the Pre signal before the split.

## Null results at fixed settings

Each value is the highest peak difference in dBFS over impulse, pink noise and drums. The first two tables also cover block sizes 512 and 127. Settings are allowed to settle before measuring.

### Divide against Multipass

| Case | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| default | -144.5 | -141.0 | -138.5 |
| lane 2 solo | -142.0 | -138.3 | -128.5 |
| lane 3 solo | -143.1 | -140.7 | -122.0 |
| lane 4 solo | -150.5 | -144.5 | -144.5 |
| lane 3 mute | -142.0 | -138.3 | -128.5 |
| lane 2 gain .2, lane 4 gain .95 | -138.5 | -132.5 | -122.9 |
| lane 3 pan .1, lane 4 pan .8 | -143.9 | -138.5 | -120.4 |
| lane 2 gain 0 (-inf) | -143.1 | -140.7 | -122.0 |
| pre (lane 6) gain .6 pan .3 | -140.5 | -129.9 | -141.0 |
| post (lane 7) pan .9, lane 2 post .3 | -136.5 | -132.5 | -131.1 |
| post (lane 7) gain .5, lane 3 post 0 | -144.5 | -150.5 | -127.6 |
| lane 6 mute | bit-exact | bit-exact | bit-exact |
| lane 7 mute, lane 2 post 0 | -142.0 | -138.3 | -128.5 |
| lane 6 solo | bit-exact | bit-exact | bit-exact |
| lane 7 solo | -144.5 | -141.0 | -138.5 |
| lane 2 mix 0 + pan .2 | -138.5 | -138.5 | -129.6 |
| main gain .4 | -145.0 | -134.4 | -138.9 |
| main gain 1 | -132.5 | -132.5 | -132.5 |
| main mix .5 | -144.5 | -144.5 | -138.5 |
| main mix 0 | -144.5 | -144.5 | -144.5 |
| main mix .3 + main gain .6 | -144.5 | -122.2 | -144.5 |
| split 2 .1 | -144.5 | -127.1 | -141.0 |
| split 3 .95 | -144.5 | -138.5 | -138.5 |
| split 2 1.0 (clamped) | -144.5 | -138.5 | -144.5 |
| split 3 0.0 (clamped) | -144.5 | -144.5 | -134.1 |
| split 2 .0, split 3 1.0 | -129.1 | -135.7 | -136.5 |
| output mode aux only | bit-exact | bit-exact | bit-exact |
| output mode main+aux | -144.5 | -141.0 | -138.5 |
| bands: all five | -121.0 | -120.4 | -123.7 |
| bands: bands 1+5 | -126.2 | -125.2 | -126.2 |
| bands: bands 1+2 | -126.2 | -125.2 | -126.2 |
| bands: band 3 only | bit-exact | bit-exact | bit-exact |
| bands: bands 2+4 | -144.5 | -138.5 | -144.5 |
| bands: bands 1,3,5 | -126.1 | -125.1 | -126.1 |
| all five + solo 1 + split1 .3 | -133.3 | -141.0 | -137.0 |

35 of 35 cases at or below −120 dBFS.

### Relay against Snap Heap

| Case | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| default | bit-exact | bit-exact | bit-exact |
| lane 1 pan 0 | bit-exact | bit-exact | bit-exact |
| lane 1 pan 0.25 | -138.5 | -138.5 | -138.5 |
| lane 1 pan 0.6 | bit-exact | bit-exact | bit-exact |
| lane 1 pan 1 | -322.2 | -322.2 | -322.2 |
| lane 1 gain 0 | bit-exact | bit-exact | bit-exact |
| lane 1 gain 0.1 | -168.6 | -168.6 | -168.6 |
| lane 1 gain 0.5 | bit-exact | bit-exact | bit-exact |
| lane 1 gain 0.9 | -132.5 | -132.5 | -132.5 |
| lane 1 gain 1 | bit-exact | bit-exact | bit-exact |
| lane 4 pan 0 | bit-exact | bit-exact | bit-exact |
| lane 4 pan 0.25 | -138.5 | -138.5 | -138.5 |
| lane 4 pan 0.6 | bit-exact | bit-exact | bit-exact |
| lane 4 pan 1 | -322.2 | -322.2 | -322.2 |
| lane 4 gain 0 | bit-exact | bit-exact | bit-exact |
| lane 4 gain 0.1 | -168.6 | -168.6 | -168.6 |
| lane 4 gain 0.5 | bit-exact | bit-exact | bit-exact |
| lane 4 gain 0.9 | -132.5 | -132.5 | -132.5 |
| lane 4 gain 1 | bit-exact | bit-exact | bit-exact |
| lane 7 pan 0 | bit-exact | bit-exact | bit-exact |
| lane 7 pan 0.25 | -138.5 | -138.5 | -138.5 |
| lane 7 pan 0.6 | bit-exact | bit-exact | bit-exact |
| lane 7 pan 1 | -322.2 | -322.2 | -322.2 |
| lane 7 gain 0 | bit-exact | bit-exact | bit-exact |
| lane 7 gain 0.1 | -168.6 | -168.6 | -168.6 |
| lane 7 gain 0.5 | bit-exact | bit-exact | bit-exact |
| lane 7 gain 0.9 | -132.5 | -132.5 | -132.5 |
| lane 7 gain 1 | bit-exact | bit-exact | bit-exact |
| lane 1 pan 1 + mute | bit-exact | bit-exact | bit-exact |
| lane 1 pan 1, lane 2 solo | bit-exact | bit-exact | bit-exact |
| lane 1 pan .2, lane 3 gain .4, lanes 1+3 solo | -162.6 | -162.6 | -162.6 |
| lane 2 mix 0 + pan .2 | -150.5 | -150.5 | -150.5 |
| lane 2 post 0 + pan .7 | -144.5 | -144.5 | -144.5 |
| main gain .3 | -162.6 | -162.6 | -162.6 |
| main mix .5, lane 1 pan 1 | bit-exact | bit-exact | bit-exact |
| main mix .25, main gain .9, lane 2 pan 0 | -138.5 | -138.5 | -132.5 |
| lane 3 disabled (state) + pan .9 | bit-exact | bit-exact | bit-exact |

37 of 37 cases at or below −120 dBFS.

### Relay routing, lane gains about -5 dB

| Case | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| routing SSSSSS | -178.7 | -177.1 | -178.7 |
| routing PSSSSS | -161.5 | -161.5 | -161.5 |
| routing SPSSSS | -166.6 | -165.1 | -166.6 |
| routing PPSSSS | -153.0 | -151.7 | -151.7 |
| routing SSPSSS | -168.6 | -168.6 | -168.6 |
| routing PSPSSS | -153.0 | -150.5 | -151.7 |
| routing SPPSSS | -156.5 | -155.5 | -155.5 |
| routing PPPSSS | -147.0 | -144.5 | -145.7 |
| routing SSSPSS | -170.4 | -169.7 | -169.7 |
| routing PSSPSS | -150.5 | -150.5 | -150.5 |
| routing SPSPSS | -155.5 | -154.6 | -154.6 |
| routing PPSPSS | -144.5 | -142.6 | -144.5 |
| routing SSPPSS | -160.6 | -160.6 | -160.6 |
| routing PSPPSS | -144.5 | -144.5 | -144.5 |
| routing SPPPSS | -150.5 | -148.6 | -150.5 |
| routing PPPPSS | -141.0 | -141.0 | -138.5 |
| routing SSSSPS | -156.5 | -156.5 | -156.5 |
| routing PSSSPS | -142.6 | -142.6 | -142.6 |
| routing SPSSPS | -142.6 | -140.3 | -141.0 |
| routing PPSSPS | -136.5 | -136.5 | -136.5 |
| routing SSPSPS | -147.0 | -145.7 | -145.1 |
| routing PSPSPS | -130.5 | -130.5 | -130.5 |
| routing SPPSPS | -133.6 | -130.5 | -132.5 |
| routing PPPSPS | -128.9 | -125.4 | -128.9 |
| routing SSSPPS | -146.3 | -146.3 | -145.7 |
| routing PSSPPS | -131.4 | -130.5 | -130.5 |
| routing SPSPPS | -132.5 | -131.4 | -130.5 |
| routing PPSPPS | -127.6 | -124.5 | -126.4 |
| routing SSPPPS | -141.0 | -139.6 | -139.6 |
| routing PSPPPS | -126.4 | -126.4 | -125.4 |
| routing SPPPPS | -128.9 | -126.4 | -127.6 |
| routing PPPPPS | -126.4 | -126.4 | -126.4 |
| routing SSSSSP | -157.1 | -156.5 | -157.1 |
| routing PSSSSP | -142.6 | -141.7 | -142.6 |
| routing SPSSSP | -142.6 | -140.3 | -141.7 |
| routing PPSSSP | -137.5 | -136.5 | -136.5 |
| routing SSPSSP | -146.3 | -146.3 | -145.7 |
| routing PSPSSP | -131.4 | -131.4 | -131.4 |
| routing SPPSSP | -133.6 | -131.4 | -132.5 |
| routing PPPSSP | -128.9 | -126.4 | -128.9 |
| routing SSSPSP | -145.7 | -145.7 | -145.7 |
| routing PSSPSP | -130.5 | -130.5 | -130.5 |
| routing SPSPSP | -131.4 | -130.5 | -130.5 |
| routing PPSPSP | -126.4 | -124.5 | -125.4 |
| routing SSPPSP | -141.0 | -139.6 | -139.6 |
| routing PSPPSP | -126.4 | -126.4 | -126.4 |
| routing SPPPSP | -128.9 | -126.4 | -127.6 |
| routing PPPPSP | -126.4 | -124.5 | -122.9 |
| routing SSSSPP | -149.5 | -148.6 | -149.5 |
| routing PSSSPP | -135.0 | -135.0 | -135.0 |
| routing SPSSPP | -136.5 | -132.5 | -135.0 |
| routing PPSSPP | -130.5 | -130.5 | -128.9 |
| routing SSPSPP | -138.5 | -138.5 | -137.5 |
| routing PSPSPP | -124.5 | -124.5 | -124.5 |
| routing SPPSPP | -127.6 | -124.5 | -126.4 |
| routing PPPSPP | -122.9 | -120.4 | -122.9 |
| routing SSSPPP | -139.6 | -139.6 | -139.6 |
| routing PSSPPP | -127.6 | -125.4 | -125.4 |
| routing SPSPPP | -127.6 | -126.4 | -125.4 |
| routing PPSPPP | -122.9 | -122.9 | -120.4 |
| routing SSPPPP | -136.5 | -136.5 | -136.5 |
| routing PSPPPP | -122.9 | -124.5 | -122.9 |
| routing SPPPPP | -126.4 | -124.5 | -124.5 |
| routing PPPPPP | -126.4 | -124.5 | -122.9 |
| routing PPSPSS + lane_2_mute | -148.6 | -145.7 | -148.6 |
| routing PPSPSS + lane_3_solo | bit-exact | bit-exact | bit-exact |
| routing PPSPSS + lane_1_solo | -138.5 | -138.5 | -138.5 |
| routing PPSPSS + lane_3_solo,lane_5_solo | -138.5 | -138.5 | -138.5 |
| routing PPSPSS + lane_1_mute,lane_4_mute,lane_5_mute | bit-exact | bit-exact | bit-exact |
| routing PPSPSS + lane_1_mute,lane_2_mute,lane_3_mute | -148.6 | -147.0 | -147.0 |
| routing PSPSSS + lane_2_solo | bit-exact | bit-exact | bit-exact |
| routing PSPSSS + lane_4_solo | -150.5 | -150.5 | -150.5 |
| routing SSSPSS + lane_5_solo | -138.5 | -138.5 | -138.5 |
| routing PSSSPS + lane_2_solo | bit-exact | bit-exact | bit-exact |

74 of 74 cases at or below −120 dBFS.

### Relay routing, lane gains near 0 dB

| Case | 44.1 kHz | 48 kHz | 96 kHz |
| --- | ---: | ---: | ---: |
| routing SSSSSS | -150.5 | -150.5 | -150.5 |
| routing PSSSSS | -142.6 | -142.6 | -142.6 |
| routing SPSSSS | -141.7 | -142.6 | -142.6 |
| routing PPSSSS | -135.0 | -138.5 | -138.5 |
| routing SSPSSS | -144.5 | -144.5 | -144.5 |
| routing PSPSSS | -135.0 | -132.5 | -135.0 |
| routing SPPSSS | -133.6 | -133.6 | -133.6 |
| routing PPPSSS | -132.5 | -132.5 | -132.5 |
| routing SSSPSS | -144.5 | -144.5 | -144.5 |
| routing PSSPSS | -135.0 | -135.0 | -135.0 |
| routing SPSPSS | -135.0 | -135.0 | -136.5 |
| routing PPSPSS | -132.5 | -128.9 | -132.5 |
| routing SSPPSS | -141.0 | -141.0 | -141.0 |
| routing PSPPSS | -132.5 | -132.5 | -132.5 |
| routing SPPPSS | -133.6 | -133.6 | -133.6 |
| routing PPPPSS | -132.5 | -132.5 | -132.5 |
| routing SSSSPS | -136.5 | -133.6 | -135.0 |
| routing PSSSPS | -124.5 | -125.4 | -122.9 |
| routing SPSSPS | -122.9 | -122.9 | -122.9 |
| routing PPSSPS | -122.9 | -122.9 | -122.9 |
| routing SSPSPS | -126.4 | -126.4 | -126.4 |
| routing PSPSPS | -116.9 | -116.9 | -116.9 |
| routing SPPSPS | -114.4 | -113.4 | -114.4 |
| routing PPPSPS | -118.5 | -114.4 | -116.9 |
| routing SSSPPS | -128.9 | -126.4 | -127.6 |
| routing PSSPPS | -116.9 | -116.9 | -116.9 |
| routing SPSPPS | -116.9 | -116.9 | -116.9 |
| routing PPSPPS | -116.9 | -112.5 | -115.6 |
| routing SSPPPS | -125.4 | -126.4 | -126.4 |
| routing PSPPPS | -116.9 | -114.4 | -116.9 |
| routing SPPPPS | -116.9 | -116.9 | -116.9 |
| routing PPPPPS | -122.9 | -118.5 | -120.4 |
| routing SSSSSP | -136.5 | -135.0 | -133.6 |
| routing PSSSSP | -126.4 | -124.5 | -124.5 |
| routing SPSSSP | -122.9 | -122.9 | -122.9 |
| routing PPSSSP | -122.9 | -122.9 | -122.9 |
| routing SSPSSP | -126.4 | -126.4 | -125.4 |
| routing PSPSSP | -116.9 | -115.6 | -115.6 |
| routing SPPSSP | -112.5 | -112.5 | -112.5 |
| routing PPPSSP | -116.9 | -116.9 | -115.6 |
| routing SSSPSP | -126.4 | -126.4 | -126.4 |
| routing PSSPSP | -116.9 | -116.9 | -116.9 |
| routing SPSPSP | -116.9 | -114.4 | -116.9 |
| routing PPSPSP | -114.4 | -114.4 | -114.4 |
| routing SSPPSP | -124.5 | -126.4 | -124.5 |
| routing PSPPSP | -116.9 | -114.4 | -114.4 |
| routing SPPPSP | -114.4 | -114.4 | -114.4 |
| routing PPPPSP | -120.4 | -120.4 | -116.9 |
| routing SSSSPP | -133.6 | -132.5 | -135.0 |
| routing PSSSPP | -126.4 | -124.5 | -122.9 |
| routing SPSSPP | -122.9 | -120.4 | -122.9 |
| routing PPSSPP | -120.4 | -120.4 | -120.4 |
| routing SSPSPP | -124.5 | -124.5 | -126.4 |
| routing PSPSPP | -114.4 | -114.4 | -114.4 |
| routing SPPSPP | -114.4 | -114.4 | -114.4 |
| routing PPPSPP | -116.9 | -116.9 | -116.9 |
| routing SSSPPP | -126.4 | -126.4 | -126.4 |
| routing PSSPPP | -120.4 | -118.5 | -114.4 |
| routing SPSPPP | -116.9 | -116.9 | -116.9 |
| routing PPSPPP | -116.9 | -114.4 | -116.9 |
| routing SSPPPP | -126.4 | -126.4 | -126.4 |
| routing PSPPPP | -118.5 | -114.4 | -116.9 |
| routing SPPPPP | -116.9 | -116.9 | -116.9 |
| routing PPPPPP | -126.4 | -120.4 | -126.4 |
| routing PPSPSS + lane_2_mute | -135.0 | -135.0 | -135.0 |
| routing PPSPSS + lane_3_solo | bit-exact | bit-exact | bit-exact |
| routing PPSPSS + lane_1_solo | -132.5 | -132.5 | -132.5 |
| routing PPSPSS + lane_3_solo,lane_5_solo | -135.0 | -132.5 | -135.0 |
| routing PPSPSS + lane_1_mute,lane_4_mute,lane_5_mute | bit-exact | bit-exact | bit-exact |
| routing PPSPSS + lane_1_mute,lane_2_mute,lane_3_mute | -138.5 | -138.5 | -138.5 |
| routing PSPSSS + lane_2_solo | bit-exact | bit-exact | bit-exact |
| routing PSPSSS + lane_4_solo | -138.5 | -138.5 | -138.5 |
| routing SSSPSS + lane_5_solo | -135.0 | -135.0 | -135.0 |
| routing PSSSPS + lane_2_solo | bit-exact | bit-exact | bit-exact |

48 of 74 cases at or below −120 dBFS.


## Null results while controls move

Noise input with no settling time. "Fresh" sets the value on a new instance before the first block. Other cases change values between host blocks. Columns give sample rate and block size; values are peak difference in dBFS.

| Device | Case | 48 kHz / 512 | 44.1 kHz / 130 | 96 kHz / 333 | 48 kHz / 64 | 96 kHz / 100 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Relay | gain fresh | -138.5 | -144.5 | -138.5 | bit-exact | -144.5 |
| Relay | lane 6 gain 0 fresh | -156.5 | -168.6 | -150.5 | bit-exact | -168.6 |
| Relay | gain/pan moves | -139.6 | -147.0 | -142.6 | -147.0 | -147.0 |
| Relay | mix+main | -144.5 | -150.5 | -150.5 | -150.5 | -150.5 |
| Relay | mute/unmute | -147.0 | -156.5 | -150.5 | -156.5 | -156.5 |
| Relay | solo/unsolo | -142.6 | -143.5 | -143.5 | -145.7 | -146.3 |
| Divide | band 2 gain fresh | -144.5 | -150.5 | -144.5 | -150.5 | -144.5 |
| Divide | band gains | -135.0 | -141.0 | -138.5 | -141.0 | -138.5 |
| Divide | band mute/solo | -144.5 | -144.5 | -144.5 | -144.5 | -144.5 |
| Divide | pre/post mute | -144.5 | -144.5 | -144.5 | -144.5 | -144.5 |
| Divide | pre/post gain | -136.5 | -144.5 | -144.5 | -141.0 | -138.5 |
| Divide | send+mix | -147.0 | -150.5 | -150.5 | -150.5 | -150.5 |
| Divide | pre solo | -144.5 | -144.5 | -144.5 | -144.5 | -144.5 |
| Divide | split 2 jump | -143.7 | -144.5 | -144.0 | -144.5 | -144.5 |
| Divide | split 3 jump | -122.2 | -144.5 | -132.3 | -150.5 | -144.5 |
| Divide | split small step | -144.5 | -144.5 | -144.5 | -147.0 | -144.5 |
| Divide | split fresh | -144.5 | -150.5 | -147.0 | -148.6 | -144.5 |
| Divide | split into neighbour | -136.5 | -138.5 | -144.5 | -144.5 | -144.5 |

## How to repeat

1. From the project folder, run `sh work/srqa_stage.sh`. It builds privately and copies Divide and Relay to `work/srqa-plugins`.
2. From `work`, run `sh srqa_par.sh work/srqa-plugins srqa-log`. Checks run two at a time; set `JOBS` for more. The near-full-scale routing test takes longest.
3. For the engine's own tests (slots, routes, trigger modes, old controls, edits while audio runs), see `work/rack-model/test/racktest.cpp` and `run.sh`. Old patches are compared by `work/srqa_legacy.py`, which needs a copy of the old build in `work/srqa-plugins-base`.
