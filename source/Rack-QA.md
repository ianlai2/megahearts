# Divide and Relay: QA against Multipass and Snap Heap

Measured on 18 December 2026, built in `work/b-synth-rack`. After the full three-rate run, one text-only fix went into `HostText.h` (ENV Depth rounding). The parameter checks, the moving-control tests and the 48 kHz null tests were then repeated on the final build with the same pass counts; the routing tests and the 44.1 and 96 kHz fixed-setting tests were not. Everything here is black-box: host parameter lists, audio in and out, and saved state. The host is pedalboard, not Live.

The pass mark is a peak difference of −120 dBFS or lower between our output and the reference's, at 44.1, 48 and 96 kHz.

## Summary

| Check | Divide / Multipass | Relay / Snap Heap |
| --- | --- | --- |
| Parameter count, order, names, defaults, units | 180 of 180 match | 175 of 175 match |
| Display text, 2001 points per parameter | 0 mismatches | 0 mismatches |
| Step count, two-state and automatable flags | 0 mismatches | 0 mismatches |
| Typed values (45 probes shared by both) | 45 of 45 match | same code |
| Reported latency | 0 = 0 | 0 = 0 |
| Null at fixed settings | 35 of 35 pass | 37 of 37 pass |
| Null while controls move | 60 of 60 pass | 30 of 30 pass |
| Disabled Pre/Post lanes with mute and solo | 16 of 16 pass | not applicable |
| 64 routing layouts plus 10 mute/solo cases, gains about −5 dB | not applicable | 74 of 74 pass |
| The same 74 cases, gains near 0 dB | not applicable | **48 of 74 pass**, worst −112.5 dBFS |
| Save and restore all parameters | output identical | output identical |

## Known gaps

1. **Relay, parallel groups near or above full scale.** 26 of 74 routing cases miss the mark, at −112.5 to −118.5 dBFS. In the cases sampled, the output peaks at 2.7 to 4.0 (+9 to +12 dBFS), where one step of a 32-bit float is already about −132 dBFS and rounding adds up over seven lanes. The remaining cause is the last-bit rounding of the reference's own sine and exponential functions. We match its formula; 247 of 600 measured lane gains are bit-identical and the worst relative error is 3.6e-7. The Windows runtime functions do not reproduce it either. With the same layouts at lower gains, all 74 pass.
2. **Effects in a muted lane are not compared.** We could not build a reference state that contains a Snapin, so we do not know whether Multipass and Snap Heap keep a muted lane's effects running. Ours do, so no stale echo plays when you unmute.
3. **Slot effects are our own algorithms** and are not comparable with Snapins.
4. **Parameters without a function in ours:** the MIDI wheels, pitch tracking, unused MIDI entries and the sidechain input. LFO and envelope output was not compared, because the reference has nothing to modulate without an assignment.
5. **Tail length.** Divide goes silent one sub-block later than Multipass in three of six impulse tests (44.1 kHz at both block sizes, 48 kHz at 100 samples). What remains there is below −123 dBFS.
6. **VST3 parameter IDs** (the hidden numbers a host stores) differ from the reference, so automation written for one plugin does not carry over to the other.
7. **Bypass fade.** Snap Heap switches to bypass 64 samples after the change. Bypass belongs to the shared suite code and was not compared here.

## Rules measured on the references

**Gain and pan.** Gain is `0.05 × (exp(v × ln(1 + 20√10)) − 1)`. Pan is `√2 × sin(π/4 × (1 ∓ p))` with `p = 2v − 1`. Both are computed in single precision.

**Splits.** The frequency is `exp(v × (ln 12000 − ln 60) + ln 60)` in single precision. Using the exact value instead left −117 to −119.6 dBFS at high splits. With this form, noise tests at five split positions and all three rates give −135 to −138.5 dBFS. This also closes the earlier −115 dBFS finding on drums and pink noise at 96 kHz.

**Split clamp.** Active neighbouring splits stay at least 0.014 apart in normalised units. The split being moved stops; its neighbour stays. The stored value moves too, so the host reads back the stopped position and a saved project restores to it. 30 crossing sequences (three band sets, ten orders) match in stored value, shown text and audio (`work/srqa_cross.py`, `work/srqa_stored.py`, worst −120.8 dBFS).

**Aux outputs.** Aux k carries band k after its gain, pan, mute and solo, before Post and the main controls. Aux Only removes the wet part from the main output and keeps the dry part of Main Mix. Pre solo replaces the wet part in every Output Mode. 30 of 30 cases pass at three rates (`work/srqa_aux2.py`, which needs the small host in `work/srqa-host`). Audio on the sidechain input changes nothing in Multipass at default, and nothing in ours.

**Moving controls.** The normalised value moves in a straight line across one whole host block, whatever its length. The block is cut into `ceil(N / 64)` nearly equal segments. Coefficients are calculated at the segment ends and interpolated in between. This also applies to the splits. Mute and solo fade over one segment. Output Mode and Pre solo switch at once. After a project load, the controls start at the loaded values. The first segment after a reset starts at its end value.

**Tail sleep.** After two segments in a row with input and output below 2^-20, the output is exactly zero until the input is non-zero again.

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

1. From the project folder, run `sh work/build-synth-rack.sh`.
2. Copy `Divide_artefacts` and `Relay_artefacts` from `work/b-synth-rack` to `work/srqa-plugins`.
3. From `work`, run `sh srqa_all.sh`. It takes about nine minutes. Results are in `work/srqa_*_full.log`.
