# Ableton QA (mh-ableton-qa): INTERIM, NOT DONE

Status 2026-12-19 00:25. **A first check inside Ableton Live 12.4.17 is done, for nine of the ten pairs.** It used the 13:27 build. Rounds 5 to 8 below come from an offline VST3 host (pedalboard 0.9.26); round 8 is the current one and uses the 00:00 build. Relay and Ember pass every offline check I run on them; no pair is confirmed in Live on a current build.

## Recorded references (Dec 28 01:29 build, no live reference)

Today's build (Dec 28 01:29) nulled against reference output recorded on Dec 18 and 19, while the references still processed audio. No Kilohearts plugin is loaded. Each replay copies its writer's input, settings, block size and call order. This is not a live comparison and not a Live test. Bar: -120 dBFS peak. Builds: Imprint f54fba7c2d26, Prism a6ff101088c4, Fold ddc5e731f371, Orbit adb47c75daa5, Contour 8da9eda1c68f. Scripts are in work/replay/; the recordings stay in work/.

"Then" means our Dec 19 output stored in the same recording, nulled against the same reference output, where the recording holds one. Where then and now are equal, our plugin has not changed and the replay is exact.

| Pair | Recording (input, channels) | Usable cases | Pass | Worst now | Then | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| Imprint | delay jumps xi1, xi2 (noise, mono into stereo, 44.1/96 kHz, blocks 64/512) | 15 | 15 | -136.5 | - | |
| Imprint | tone jump xi3 (DC) | 3 | 3 | -144.5 | - | |
| Imprint | tone settings tn (noise) | 6 | 6 | -168.6 | - | stored tone values equal ours exactly |
| Imprint | impulse, four tones, three rates (cv_tone) | 12 | 12 | -124.8 | - | |
| Imprint | start of playback s2, control set before the first block (noise, stereo, blocks 100/512) | 8 | 8 | below -120 | same | |
| Prism | start of playback s2 | 21 | 0 | -1.3 | same | Prism's known static error, -48 to -70 |
| Prism | fades xp2: steady before, steady after, jump (noise, 48 kHz) | 15 | 1 | -44.0 | - | same error; only Mix 0 (dry) passes |
| Fold | start of playback s2 | 30 | 26 | -111.7 | same | Bias 0.7 misses (-111.7 to -114.9) |
| Fold | vqa-ember frec, frecc, frecd (sweep, drums, pink, impulse; 44.1/48/96 kHz) | 11 | 8 | -77.1 | equal on all but one | drums at Drive 1 (-77.1), Drive 0.8 (-110.9, was -90.3), mirror on impulse (-96.0) |
| Fold | vqa-ember fstat, fstat2: static steps near the table ends | 42 | 6 | -40.4 | - | mirror -86 to -110; repeat mode -40 to -45 |
| Fold | vqa-ember fstep, flr, flr2 (steps, noise, drums) | 20 | 16 | -77.1 | - | |
| Orbit | envs: one generator into the default envelope output, 48 kHz | 4 | 2 | -47.6 | - | 50 % pulse and 25 % pulse pass (Shape now stores 0.25 exactly); triangle -104.5 (known); saw chord -47.6, harness not proven |
| Contour | flat Gain jump on the fourth block (ramp.npy, blocks 100/512/1000) | 15 | 7 | -108.4 | - | the known Gain-jump miss towards maximum |

**Not usable or not replayed**

| Recording | Why |
| --- | --- |
| Imprint s2 "state" cases (6) | the recorded reference equals its input exactly: its saved state did not load then |
| Prism s2, bs100, state, Cutoff 0.7 | same reason |
| Orbit envs dc_default, dc_vel10, dc_adsr | pulse width 1 and harmonic 0 have no Orbit setting |
| Orbit envs sine_adsr | envelope times are stored normalised; the mapping would be inferred, not known |
| orbitqa kern, tri, waves, tri_r | Phase Plant "curve output" (no envelope): no Orbit setting known |
| orbitqa filters, envelopes, glide, unison, clean, full, step | recorded through modules that Orbit's VST3 cannot be set to exactly, or compared with a standalone program |
| orbitgen (all) | sampler and wavetable generators; no Orbit-side settings in the writers. Two files from Dec 28 are excluded by date |
| Contour carve3, carve17, carve_mix | no writer script found |
| Carve and Filter Table spectra, fits, curves and tables (carve_data, carve_dense, cg_*, ft*, zd*, q_*, th*, knots*, kernels, nodes) | derived data, not reference audio |
| tdsp Fold files fs*, xf*, fb0, r2 (done by the coordinator, 17/19), gate_*, dc_*, gd, st1, fc2, shaper_dc | not replayed yet |

**Remaining tdsp files (Dec 28, 18:30).** The writers' code was run with our plugin loaded in place of the reference, and nothing was written to disk (script work/replay/exec_replay.py). Each file was replayed on today's build and on the Dec 19 00:24 build (Fold b0fbb46e9ca8).

| Recordings | Cases | Pass, today | Pass, Dec 19 build | Notes |
| --- | --- | --- | --- | --- |
| Fold fs0, fs13, fs20, fs24, fs27, fs36, fs37, fs45 (stored input and settings) | 79 | 60 | 56 | |
| Fold xf1, xf2 (control jumps on DC input) | 24 | 24 | 24 | |
| Fold fb0 (Mix 0), dc_* (DC filter), st1 (static curves), gd (Bias 0.7 on impulses) | 13 | 12 | 13 | |
| Prism fc2 (impulse taps) | 5 | 0 | 0 | -46 to -81, Prism's known error |

**Fold regression in today's build.** Ten Bias cases that reached about -113 on Dec 19 now miss by far:
- fs13 bias: -30.3
- fs27 q0-q2 and q7-q9: -40 to -44
- fs36 c4: -62.7
- fs45 b: -26.5
- gd: -29.4

Other cases improved, for example fs13 drive (-110.5 to -144.5) and fs27 q5 (-122.7 to -135.0). The repeat-mode misses in the vqa-ember fstat files (-40 to -45) are probably the same fault.

Not usable: gate_* and shaper_dc. Their writers select the Kink table through the reference's own state format, which has no exact counterpart in our state.

**Orbit saw chord: not a replay fault.**
- Our chord equals the sum of our three single notes (-144.5 dBFS). Best gain 1.000003.
- The residual grows steadily with time, from -73 dBFS at 0.1 s to -47 dBFS at 2 s.
- Notes 48 and 64 have the recorded frequency exactly. Note 55 is 2.25e-5 Hz flat in ours, 0.11 ppm (-0.0002 cents).
- No recording of one saw note with the default envelope exists. The only single-note file (pp_saw_a4) uses Phase Plant's curve output, so I could not do the one-note step.


**Rerun on the Dec 28 18:55 build (Fold silence fix, Orbit pitch fix), all recorded replays.** Peak residual in dBFS.

| Case | Dec 19 00:24 | Dec 28 01:29 | Dec 28 18:55 |
| --- | --- | --- | --- |
| Fold fs13 bias | -114.8 | -30.3 | -135.0 PASS |
| Fold fs27 q0 | -112.5 | -40.4 | -118.5 |
| Fold fs27 q1 | -112.7 | -41.6 | -117.6 |
| Fold fs27 q2 | -112.9 | -44.1 | -119.9 |
| Fold fs27 q7 | -112.2 | -40.4 | -119.4 |
| Fold fs27 q8 | -112.5 | -41.6 | -120.4 PASS |
| Fold fs27 q9 | -113.4 | -44.1 | -119.9 |
| Fold fs36 c4 | -115.0 | -62.7 | -128.9 PASS |
| Fold fs45 b | -115.0 | -26.5 | -132.5 PASS |
| Fold gd (Bias 0.7, impulses) | -114.4 | -29.4 | -114.2 |
| Orbit saw chord 48/55/64 | - | -47.6 | -126.4 PASS |

All ten Bias regressions are gone: four pass, and the other six are within 0.5 to 6 dB of the bar, as on Dec 19 or better. Orbit's note 55 now has the recorded frequency (difference 4e-10 Hz).

Totals, 01:29 to 18:55: Fold start of playback 26/30 to 29/30, vqa-ember Fold files 30/73 to 38/73 (repeat mode now passes: worst -127.1), other tdsp files 97/121 to 106/121, Orbit 2/4 to 3/4 (triangle -104.5 still misses), coordinator's Fold r2 18/19. Imprint 44/44, Prism and Contour unchanged.

Worse than 01:29, four cases: Fold fs13 smooth -122.9 to -119.6 (now a miss), fs0 smooth -137.5 to -132.5, s2 Frame 0.5 at blocks of 100 -138.5 to -135.0, s2 Smooth 0.8 at blocks of 512 -135.0 to -133.6. Only the first crosses the bar.

## Recorded references for Ember, Drift, Vertex, Divide and Relay (Dec 28 19:21 build, no live reference)

This section holds an offline replay on snapshot snap-1228-1921-1. Recorded reference output from Dec 18 was nulled against our plugin. No Kilohearts plugin was loaded, and Ableton Live was not used. Bar: -120 dBFS peak. "Round 8 build" is our Dec 19 00:00 build: round 8 ran on it, and the copies match the md5 values in round 8. Scripts are in work/replay/: live_replay.py, ember_fat_replay.py, srqa_replay.py and vs8.py.

**Live exports from Dec 18.** These are files exported from Live, with the dry input exported beside them. On Dec 18, the Live render of each reference was sample-identical to an offline render with the same settings. So the offline procedure reproduces the recording exactly. Setting A and setting B are the raw values listed under "Check in Ableton Live". Worst residual over impulse, sweep, pink noise and drums:

| Pair | Setting, rate | Reference minus input | Round 8 build | 19:21 build |
| --- | --- | --- | --- | --- |
| Divide | default, 44.1 kHz | +3.6 | -129.8 | -132.4 PASS |
| Divide | setting A, 44.1 kHz | +4.5 | -138.5 | -138.5 PASS |
| Divide | setting B, 96 kHz | +5.5 | -132.7 | -135.6 PASS |
| Drift | default, 44.1 kHz | +3.8 | -134.9 | -134.9 PASS |
| Drift | setting A, 44.1 kHz | +3.7 | -144.5 | -144.5 PASS |
| Drift | setting B, 96 kHz | +7.5 | -150.5 | -150.5 PASS |
| Ember | default, 44.1 kHz | -2.3 | -134.9 | -134.9 PASS |
| Ember | setting A, 44.1 kHz | -0.3 | -132.4 | -132.4 PASS |
| Ember | setting B, 96 kHz | -3.4 | -132.4 | -132.4 PASS |
| Vertex | default, 44.1 kHz | -134.9 | exact | exact |
| Vertex | default, 96 kHz | -144.5 | exact | exact |

The Vertex rows are weak evidence: at its default, Slice EQ changes its input by only -135 to -145 dBFS.

**Other recordings**

| Pair | Recording | Cases | Pass, 19:21 build | Worst | Round 8 build |
| --- | --- | --- | --- | --- | --- |
| Ember | vqa-ember/fat collect2 (rich test signal; Drive 0 to 100 by Fuzz 0 to 100; 48 kHz) | 20 | 20 | -138.1 | same |
| Ember | vqa-ember/fat collect3 (the same signal plus steady sines; five Drive values) | 5 | 5 | -140.6 | same |
| Ember | vqa-ember/fat curves (mixed signal; 16 Drive and Fuzz settings) | 16 | 16 | -141.0 | same |
| Relay | srqa_pairs (DC input, settled output at 300 random Gain and Pan pairs of lane 1) | 3 arrays, 1500 values | 3 | -126.4 | same |
| Relay | srqa_gainbits (DC input, 60 Gain values and 60 Pan values) | 2 arrays, 180 values | 2 | -138.5 | same |

For the three Ember files, the input rebuilt from the writer's code equals the stored input sample for sample. The settings rebuilt for the Relay files equal the stored settings. Each writer script was last saved just before its data file was written. The Relay files hold settled DC levels, not audio streams.

**Not usable**

| Recording | Why |
| --- | --- |
| Relay Live exports (default, 44.1 and 96 kHz) | the reference equals its input exactly |
| Vertex b-tables-eq/probe/osflat_v (2x oversampling, noise) | its recording helper (nullv.py) was edited after the file was written, so the call order is not exactly known |
| emberref*.npy (ten files, Dec 17) | no writer script found, so the input is unknown |
| vqa-ember/fat collect1, nodes, th*, knots*, q_*, ud*.pkl, wd*.pkl, urows.pkl | derived data (kernels, fits, rounding steps, lags), not reference audio |
| vqa-ember/fat qa.*.json, s3.*.json | results and checksums only |
| vqa-ember/fatb | the same data files as vqa-ember/fat |

Drift and Divide have no recordings other than the Live exports.

**Second check, not against the reference: today's build against the round 8 build.** These are the round 8 sweep settings: the default, three points on each audible control and 12 seeded random sets. Each runs at 44.1, 48 and 96 kHz, with four inputs and blocks of 512. This shows whether our sound changed since the last valid comparison. It does not show a match with the reference. The moving-control, start-of-playback and Aux tests of round 8 were not repeated.

| Pair | Renders | Identical | Worst difference (new minus old) |
| --- | --- | --- | --- |
| Relay | 732 | 732 | none |
| Ember | 336 | 336 | none |
| Vertex | 732 | 732 | none |
| Drift | 264 | 252 | -138.5 (rand8, 44.1 kHz, drums) |
| Divide | 732 | 592 | -122.6 (rand1, 44.1 kHz, sweep); 54 of 61 settings differ, most by about -123 |

Relay, Ember and Vertex sound exactly as they did in round 8. Drift changed slightly, at -138.5 or below. Divide changed in most settings by up to -122.6 dBFS. On the Live exports, that change moves Divide 2.6 to 2.9 dB closer to the reference.

## Check in Ableton Live (13:27 build)

All ten plugins appear in Live's browser under Prism Works and nine were loaded next to their reference (Orbit was not). Audio was exported from Live as 32-bit float, without normalising or dither. The dry track came back sample-identical to the input file.

Residual = loudest sample of (ours minus reference), in dBFS, worst of impulse, sweep, pink noise and drums. Pass is -120 or lower. "exact" means every sample is identical.

| Pair | Default, 44.1 kHz | Setting A, 44.1 kHz | 96 kHz (setting B, or default) | Result in Live |
| --- | --- | --- | --- | --- |
| Contour / Carve EQ | -144.5 | not set | -144.5 (default) | passes at default only; both leave the sound almost unchanged |
| Divide / Multipass | -129.8 | -138.5 | -132.7 (B) | PASS at all three |
| Drift / Disperser | -128.9 | -123.7 | -132.4 (B) | PASS at all three |
| Ember / Faturator (old Ember) | -2.3 | -0.5 | -4.9 (B) | FAIL; superseded, Ember was rewritten after this build |
| Fold / kHs Shaper Table | +6.0 | not set | +2.2 (default) | FAIL |
| Imprint / kHs Convolver | -130.5 | not set | -130.5 (default) | passes at default only; both leave the sound almost unchanged |
| Prism / kHs Filter Table | -12.1 | not set | -14.5 (default) | FAIL |
| Relay / Snap Heap | exact | not set | exact (default) | passes at default only; both leave the sound unchanged |
| Vertex / Slice EQ | -134.9 | not set | -144.5 (default) | passes at default only; both leave the sound almost unchanged |
| Orbit / Phase Plant | not tested | not tested | not tested | silent at default; needs a saved state with a generator on |

Setting A: Divide Split 2 = 0.45, Main Gain = 0.6, Main Mix = 0.7; Drift Amount = 0.9, Frequency = 0.6, Pinch = 1; Ember Drive = 0.8. Setting B: 0.3 / 0.8 / 0.25; 0.3 / 0.6 / 0.5; 0.3 (raw values 0 to 1).

**Live and the offline host agree.** The same input and settings were run in both. For every pair the ours-against-reference residual in Live is the same as offline (within 0.1 dB, except Imprint, 2 to 11 dB apart but always below -130). Divide, Drift, Contour, Relay and Vertex give sample-identical files in both hosts, on both sides, at 44.1 and 96 kHz. So the offline tables are a fair stand-in for Live on effect pairs. Small host differences: our Fold (-108 dBFS or lower) and Imprint (-127 or lower), kHs Shaper Table (-104.5 at 96 kHz), and kHs Filter Table (-52 at 96 kHz, cause unknown; at 44.1 kHz it is identical).


## Round 8 (Dec 19, 00:00 build, offline host, not Live)

| Pair | Build | Params ours/ref | Name/default/text mismatches | Latency ours/ref | Audible settings passing | Worst residual dBFS per rate (44.1 / 48 / 96) | Worst input | Audio | Overall |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Contour / Carve EQ | 12-19 00:04 98d0a1a49cdd | 5/5 | 0/0/0 | 0/0 | 9/9 | -144.5 / -150.5 / -144.5 | drums (default) | flat only | FAIL (shaped curves) |
| Divide / Multipass | 12-19 00:04 89a4bbc36381 | 180/180 | 0/0/0 | 0/0 | 31/32 | -119.3 / -119.9 / -120.4 | drums (rand9) | FAIL | FAIL |
| Drift / Disperser | 12-19 00:04 bb86780d0957 | 6/6 | 0/0/0 | 0/0 | 20/20 | -132.4 / -131.4 / -131.4 | pink (amount=1.0) | PASS | PASS |
| Ember / Faturator | 12-19 00:04 cd5b64be6433 | 7/7 | 0/0/0 | 38/38 | 25/25 | -132.4 / -130.5 / -130.5 | drums (color=0.5) | PASS | PASS |
| Fold / kHs Shaper Table | 12-19 00:04 fd2faf62d116 | 10/10 | 0/0/0 | 3/3 | 6/23 | -94.0 / -80.9 / -80.9 | sweep (drive=1.0) | FAIL | FAIL |
| Imprint / kHs Convolver | 12-19 00:04 b7ad573bc1e0 | 9/9 | 0/0/0 | 64/64 | 18/20 | -81.9 / -82.1 / -81.0 | pink (rand6) | FAIL | FAIL |
| Orbit / Phase Plant | 12-19 00:04 bf7dd4f85b58 | 95/95 | 0/0/0 | 0/0 | 1/1 | exact / exact / exact | midi (default) | silent at default; see sound test | NOT PROVEN |
| Prism / kHs Filter Table | 12-19 00:04 7d2a39e23ee8 | 7/7 | 0/0/0 | 0/0 | 2/23 | -29.1 / -28.4 / -18.4 | drums (rand4) | FAIL | FAIL |
| Relay / Snap Heap | 12-19 00:04 82153aa1cf8c | 175/175 | 0/0/0 | 0/0 | 19/19 | -138.5 / -138.5 / -138.5 | drums (rand0) | PASS | PASS |
| Vertex / Slice EQ | 12-19 00:04 0cc9cfd59768 | 199/199 | 0/0/0 | 15/15 | 15/15 | -126.4 / -126.4 / -126.4 | pink (rand11) | PASS | PASS |

The table covers settled sound at block size 512; "PASS" there says nothing about moving controls.

**Start of playback and moving controls** (start: worst residual in dBFS at blocks of 64 / 100 / 512, one control set before the first block, Bypass left out; jumps: audible changes passing)

| Pair | Start 64 / 100 / 512 | Start | Jumps at 64 | Jumps at 512 | What still fails |
| --- | --- | --- | --- | --- | --- |
| Divide | -132.4 / -132.4 / -130.5 | PASS | 46/46 | 46/46 | nothing |
| Relay | -144.5 / -138.5 / -136.5 | PASS | 30/30 | 30/30 | nothing |
| Ember | -134.9 / -134.9 / -134.9 | PASS | 11/11 | 11/11 | nothing |
| Imprint | -126.4 / -126.4 / -126.4 | PASS | 7/7 | 7/7 | nothing |
| Drift | -138.5 / -138.5 / -136.5 | PASS | 7/7 | 6/7 | Frequency jump to maximum at 512 (-114.0) |
| Fold | -115.2 / -113.4 / -117.7 | FAIL | 16/16 | 16/16 | start: Bias only |
| Contour (flat) | -120.4 / -120.4 / -112.5 | FAIL | 2/3 | 2/3 | start: Gain at 512; Gain jump to +30 dB (-108.4) |
| Vertex (no filters on) | -120.4 / -120.4 / -112.5 | FAIL | 4/5 | 4/5 | same as Contour |
| Prism | -42.1 / -42.1 / -42.1 | FAIL | 0/11 | 0/11 | its settled sound is already off; moving a control adds nothing visible |
| Orbit | not tested | - | not tested | not tested | silent at default |

**The start-of-playback fault is gone on all seven pairs.** What is left there is 2 to 8 dB over the bar, or Prism's known sound error.

**Extra tests**

| Test | Round 7 | Round 8 |
| --- | --- | --- |
| Divide main and five aux outputs | 45/45 | 45/45, worst -147.0 |
| Vertex with filters on, 27 random cases | 25/27 | 25/27, same two misses, worst -107.8 |
| Contour shaped curves, 36 cases (6 are flat) | 9/36, worst -101.8 | 19/36, worst -107.3 |
| Orbit sine, saw, 50 % pulse | PASS | PASS, worst -122.9 |
| Orbit triangle | FAIL | FAIL, -100.7 to -105.7 (same) |
| Orbit 25 % and 75 % pulse, width as asked | not run | FAIL, -16.5 to -23.8 |
| The same, Phase Plant set to the width Orbit can store | not run | PASS, worst -122.9 |

**Orbit's Shape is rounded to steps of 0.001 in the VST3.** A 25 % pulse becomes 25.04 % and a 75 % pulse 74.96 %. The oscillator itself is right. Orbit-QA.md measured -108 to -115 with a standalone program, which does not go through this rounding. Other controls that are not host parameters may be rounded too; not checked.

Settled sound against round 7: Ember 25/25 (was 24/25), Fold 6/23 (was 4/23). Divide (rand9, -119.3), Imprint (18/20) and Prism (2/23) are unchanged.

## Ember and Orbit again (22:46 build, offline host, not Live)

Only Ember and Orbit were re-run; round 7 stands for the other eight.

| Pair | Test | Round 7 | Now |
| --- | --- | --- | --- |
| Ember / Faturator | Host list, latency | match, 38/38 | match, 38/38 |
| | Settled settings, 44.1/48/96 kHz | 24/25 | 25/25, worst -128.9 |
| | Start of playback, blocks 64/100/512 | FAIL | PASS, worst -131.9 |
| | Control jumps, blocks 64 and 512 | 9/11, 9/11 | 11/11, 11/11 |
| Orbit / Phase Plant, with sound | Sine, saw, pulse | PASS, worst -122.9 | same |
| | Triangle | FAIL, -100.7 to -105.7 | same |

**Ember is the second pair, after Relay, to pass every offline check I run on it.** Near-silent input and controls changed during silence are not among them; the owner lists those as open.

## Round 7 (22:31 build, offline host, not Live)

| Pair | Build | Params ours/ref | Name/default/text mismatches | Latency ours/ref | Audible settings passing | Worst residual dBFS per rate (44.1 / 48 / 96) | Worst input | Audio | Overall |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Contour / Carve EQ | 12-18 22:32 713dc5786de7 | 5/5 | 0/0/0 | 0/0 | 9/9 | -144.5 / -150.5 / -144.5 | drums (default) | flat only | FAIL (shaped curves) |
| Divide / Multipass | 12-18 22:32 ac290d66f359 | 180/180 | 0/0/0 | 0/0 | 31/32 | -119.3 / -119.9 / -120.4 | drums (rand9) | FAIL | FAIL |
| Drift / Disperser | 12-18 22:32 4550caf750ca | 6/6 | 0/0/0 | 0/0 | 20/20 | -132.4 / -131.4 / -131.4 | pink (amount=1.0) | PASS | PASS |
| Ember / Faturator | 12-18 22:32 1decdf89f5e9 | 7/7 | 0/0/0 | 38/38 | 24/25 | -104.2 / -102.5 / -95.3 | pink (rand0) | FAIL | FAIL |
| Fold / kHs Shaper Table | 12-18 22:32 b4ff5b5e529f | 10/10 | 0/0/0 | 3/3 | 4/23 | -77.6 / -80.9 / -75.5 | drums (rand4) | FAIL | FAIL |
| Imprint / kHs Convolver | 12-18 22:32 ffda7bc18506 | 9/9 | 0/0/0 | 64/64 | 18/20 | -81.9 / -82.1 / -81.0 | pink (rand6) | FAIL | FAIL |
| Orbit / Phase Plant | 12-18 22:32 33346993e0cb | 95/95 | 0/0/0 | 0/0 | 1/1 | exact / exact / exact | midi (default) | silent at default; see sound test | NOT PROVEN |
| Prism / kHs Filter Table | 12-18 22:32 ea784ce49182 | 7/7 | 0/0/0 | 0/0 | 2/23 | -29.1 / -28.4 / -18.4 | drums (rand4) | FAIL | FAIL |
| Relay / Snap Heap | 12-18 22:32 ef8183b5b2c7 | 175/175 | 0/0/0 | 0/0 | 19/19 | -138.5 / -138.5 / -138.5 | drums (rand0) | PASS | PASS |
| Vertex / Slice EQ | 12-18 22:32 8dbd7f7c9d4c | 199/199 | 0/0/0 | 15/15 | 15/15 | -126.4 / -126.4 / -126.4 | pink (rand11) | PASS | PASS |

The table covers settled sound only ("PASS" there says nothing about moving controls). Block size 512.

**Start of playback and moving controls.** Start: one control set before the first block; worst residual in dBFS at blocks of 64 / 100 / 512, Bypass left out. Jumps: audible changes passing.

| Pair | Start 64 / 100 / 512 | Start | Jumps at 64 | Jumps at 512 | What still fails |
| --- | --- | --- | --- | --- | --- |
| Divide | -132.4 / -132.4 / -130.5 | PASS | 46/46 | 46/46 | nothing |
| Relay | -144.5 / -138.5 / -136.5 | PASS | 30/30 | 30/30 | nothing |
| Drift | -138.5 / -4.1 / 0.0 | FAIL | 7/7 | 6/7 | start: Frequency, Pinch; Frequency jump to maximum (-114.0) |
| Imprint | -126.4 / -6.0 / -2.1 | FAIL | 7/7 | 7/7 | start: Feedback, Tone, Delay Time |
| Ember | -134.9 / -21.3 / -107.3 | FAIL | 9/11 | 9/11 | start: Color at 100, Drive at 512; jumps: Color to maximum at 64 (-1.1), Drive (-100 to -105) |
| Fold | -111.8 / -4.7 / +0.5 | FAIL | 14/16 | 14/16 | start: Drive, Frame, Mix, Bias, Smooth; Phase jumps (-93.9) |
| Contour (flat) | -120.4 / +10.5 / +14.3 | FAIL | 1/3 | 1/3 | start: Gain; EQ Mode jump (-82.6), Gain jump to +30 dB (-108.4) |
| Vertex (no filters on) | -120.4 / +8.1 / +14.1 | FAIL | 2/5 | 2/5 | start: Gain; EQ Mode and Gain jumps |
| Prism | -42.1 / -13.7 / -11.2 | FAIL | 0/11 | 0/11 | every jump, but they now settle at the static error (about -45 to -52) instead of -7 |
| Orbit | not tested | - | not tested | not tested | silent at default |

**Extra tests**

| Test | Result |
| --- | --- |
| Divide main and five aux outputs, 15 settings at 44.1/48/96 kHz | PASS 45/45, worst -147.0 |
| Vertex with filters on, 27 random cases (same as round 6) | 25/27, worst -107.8; same two misses |
| Contour shaped curves, 36 cases through saved states | 9/36 pass, 6 of those are the flat curve; worst -101.8 (random, up to 12 dB) |
| Orbit with sound: sine, saw, pulse | PASS, worst -122.9 |
| Orbit with sound: triangle | FAIL, -100.7 to -105.7 |

Changes since the last round: Drift's settled sound passes completely (20/20). Ember went from 1/25 to 24/25 (rand0 misses, -95.3 at 96 kHz). Divide's rand9 (-119.3), Fold (4/23), Prism (2/23) and Imprint (18/20) are unchanged. Contour's shaped curves, untested before, are close but miss the bar.

## Round 6 (14:22 build, offline host, not Live)

Only Contour, Vertex and Drift changed, so only those three were re-run. Round 5 stands for the other seven.

| Pair | Build | Params ours/ref | Name/default/text mismatches | Latency ours/ref | Audible settings passing | Worst residual dBFS per rate (44.1 / 48 / 96) | Worst input | Audio | Overall |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Contour / Carve EQ | 12-18 14:21 9acca6a5bafc | 5/5 | 0/0/0 | 0/0 | 9/9 | -144.5 / -150.5 / -144.5 | drums (default) | PASS | PASS |
| Drift / Disperser | 12-18 14:21 809fa99e3b00 | 6/6 | 0/0/0 | 0/0 | 19/20 | -119.6 / -119.4 / -120.0 | sweep (rand0) | FAIL | FAIL |
| Vertex / Slice EQ | 12-18 14:21 e13dfa1dafb5 | 199/199 | 0/0/0 | 15/15 | 15/15 | -126.4 / -126.4 / -126.4 | pink (rand11) | PASS | PASS |

- **Vertex and Contour pass the settled host-list, latency and sound checks.** Flags and step counts match too.
- Vertex with filters switched on (27 random cases through saved states, 1 to 5 filters, three rates): latency equal in all 27, 25 pass at -120 dBFS. The misses: -110.0 (5 filters, Mix 0.58, 48 kHz) and -107.8 (4 filters with Mix, Gain and Offset, 96 kHz).
- Contour was tested only with its flat curve. Its 31 band gains are not host controls, and the owner lists the shaped curve as unfinished.
- Drift: Amount now has 33 steps. Sound 19 of 20 as before (rand0, -119.4 dBFS).
- **Start of playback:** Gain at 0.8 set before the first block gives, at 64 / 100 / 512 samples, Contour -120.4 / +10.5 / +14.3 dBFS and Vertex -120.4 / +8.1 / +14.1. Drift is unchanged. So seven pairs have this fault; Divide and Relay do not, and Orbit was not tested.
- **Control jump during playback** (same count at 64 and 512): Vertex 2 of 5 (Gain and EQ Mode fail), Contour 0 of 3 (Gain, EQ Mode), Drift 1 of 7.

## Round 5 (14:09 build, offline host, not Live)

| Pair | Build | Params ours/ref | Name/default/text mismatches | Latency ours/ref | Audible settings passing | Worst residual dBFS per rate (44.1 / 48 / 96) | Worst input | Audio | Overall |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Contour / Carve EQ | 12-18 14:09 e3681f3ed89f | 68/5 | 68/4/5 | 0/0 | 1/1 | -144.5 / -138.5 / -138.5 | drums (default) | default only | FAIL |
| Divide / Multipass | 12-18 14:09 c5e29bebd47d | 180/180 | 0/0/0 | 0/0 | 31/32 | -119.3 / -119.9 / -120.4 | drums (rand9) | FAIL | FAIL |
| Drift / Disperser | 12-18 14:09 9d095edaefc1 | 6/6 | 0/0/0 | 0/0 | 19/20 | -119.6 / -119.4 / -120.0 | sweep (rand0) | FAIL | FAIL |
| Ember / Faturator | 12-18 14:09 c9efff92a8d2 | 7/7 | 0/0/0 | 38/38 | 1/25 | -71.1 / -81.8 / -74.9 | drums (rand7) | FAIL | FAIL |
| Fold / kHs Shaper Table | 12-18 14:09 4de3a68c6e10 | 10/10 | 0/0/0 | 3/3 | 4/23 | -77.6 / -80.9 / -75.5 | drums (rand4) | FAIL | FAIL |
| Imprint / kHs Convolver | 12-18 14:09 aed824e1bd03 | 9/9 | 0/0/0 | 64/64 | 18/20 | -81.9 / -82.1 / -81.0 | pink (rand6) | FAIL | FAIL |
| Orbit / Phase Plant | 12-18 14:09 9776cd2fc61b | 95/95 | 0/0/0 | 0/0 | 1/1 | exact / exact / exact | midi (default) | silent at default; see Orbit below | NOT PROVEN |
| Prism / kHs Filter Table | 12-18 14:09 ab113716804d | 7/7 | 0/0/0 | 0/0 | 2/23 | -29.1 / -28.4 / -18.4 | drums (rand4) | FAIL | FAIL |
| Relay / Snap Heap | 12-18 14:09 977d2784afe9 | 175/175 | 0/0/0 | 0/0 | 19/19 | -138.5 / -138.5 / -138.5 | drums (rand0) | PASS | PASS |
| Vertex / Slice EQ | 12-18 14:09 6608a999f7a5 | 199/199 | 198/165/196 | 49/15 FAIL | 1/1 | -134.9 / -134.9 / -138.5 | pink (default) | default only | FAIL |

How to read it: offline host (pedalboard), NOT Live. Build = work/b from the 14:13 REBUILD post (binaries 14:09). Four inputs (impulse, sweep, pink noise, drums) at 44.1/48/96 kHz, after 1.5 s of silence so parameter ramps finish. Orbit gets a MIDI phrase. Settings = default, up to 16 audible controls at 0 / 0.5 / 1 raw, and 12 seeded random combinations of all the continuous audible controls. "Audible settings passing" counts only settings that really change the reference's output. "Default only" means the host lists differ, so no other setting could be tested.

- **Relay passes this round's host-list, latency and sound checks**, the first pair to do so. Not a full pass: the build lead's finer test (2001 points instead of 5) finds LFO Rate text wrong just below a power of ten, and the rack owner reports a -112.5 dBFS worst case in routings I do not test.
- Divide: 31 of 32. "Aux Only", the ENV text and the split limits now match. The one fail is rand9 at -119.3 dBFS. The same text problem affects 5 of its parameters.
- Drift: unchanged, 19 of 20 (rand0, -119.4). Amount still lacks its 33 steps; a fix is written but not in this build.
- Ember, Fold, Prism and Imprint: no change in the settings sweep since round 4. Ember 1 of 25, Fold 4 of 23, Prism 2 of 23, Imprint 18 of 20.
- Vertex and Contour: host lists still differ in this build. The owner reports matching lists, waiting for the next build.

Orbit with sound (one generator on, saved states from mh-vqa-orbit, my own five-note phrase; Phase Plant repeats itself exactly). Residual at 44.1 / 48 / 96 kHz:

| Wave | Residual dBFS | Result |
| --- | --- | --- |
| Sine | -128.6 / -130.1 / -130.1 | PASS |
| Saw | -127.6 / -127.6 / -129.7 | PASS |
| Pulse | -122.9 / -124.5 / -123.7 | PASS |
| Triangle | -105.7 / -103.5 / -100.7 | FAIL |

Filters, LFOs, unison, effects and the other generators are not tested.

## Changing a control during playback (14:09 build, offline host, not Live)

One control jumps during playback (pink noise, 44.1 kHz, 512-sample blocks). Residual before the jump, in the first 100 ms after it and over the next 1.4 s. Each reference repeats its own transition exactly, so the differences are real.

| Pair | Round 4 | Round 5 | Still failing |
| --- | --- | --- | --- |
| Divide / Multipass | 45/46 | 46/46 | nothing |
| Relay / Snap Heap | 30/30 | 30/30 | nothing |
| Fold / kHs Shaper Table | 6/16 | 7/16 | Frame, Drive, DC Filter |
| Drift / Disperser | 0/7 | 1/7 | Amount, Frequency, Pinch |
| Imprint / kHs Convolver | 0/7 | 1/7 | Delay Time, Tone, Feedback |
| Ember / Faturator | 0/11 | 0/11 | Drive to 0 is worst (-25.2 dBFS); pink noise is already at -119.6 before the change |
| Prism / kHs Filter Table | 0/11 | 0/11 | all |

Going into Bypass now matches wherever the plugin itself does. Orbit, Vertex and Contour were not part of this test.

## Block sizes 64, 100 and 512 (14:09 build, offline host, not Live)

The settled settings sweep and the Orbit test give the same numbers at 64 and 512 samples for every pair. Block size only matters while a control is moving, or at the very start.

**Start of playback.** New plugin, one control set before the first block, no settling time, drums at 48 kHz. Only the first second is compared. Worst residual in dBFS over up to eight controls (Bypass left out):

| Pair | Block 64 | Block 100 | Block 512 | Result |
| --- | --- | --- | --- | --- |
| Divide / Multipass | -134.9 | -134.9 | -130.5 | PASS |
| Relay / Snap Heap | -144.5 | -138.5 | -136.5 | PASS |
| Drift / Disperser | -131.4 | -4.1 (Frequency) | 0.0 (Frequency) | FAIL above 64 |
| Ember / Faturator | -83.8 | -22.4 (Color) | -2.0 (Color) | FAIL; much worse above 64 |
| Fold / kHs Shaper Table | -111.8 (Loop mode) | -4.7 (Frame) | +0.5 (Frame) | FAIL; much worse above 64 |
| Imprint / kHs Convolver | -126.4 | -6.0 (Delay Time) | -2.1 (Delay Time) | FAIL above 64 |
| Prism / kHs Filter Table | -42.1 (Frame) | -13.7 (Frame) | -11.2 (Mix) | FAIL; much worse above 64 |

So the fault found on Ember is on five pairs. With every control at its default, block size makes no difference. The pattern fits the rule measured on Multipass and Snap Heap: the reference moves from the default to the new value across the first block, and these five of ours do not. That cause is likely but not proven. The controls were set one by one here; loading a saved state may behave differently and was not tested.

**Control jump during playback**, changes passing:

| Pair | Block 64 | Block 512 |
| --- | --- | --- |
| Divide | 46/46 | 46/46 |
| Relay | 30/30 | 30/30 |
| Fold | 11/16 | 7/16 |
| Drift | 1/7 | 1/7 |
| Imprint | 1/7 | 1/7 |
| Ember | 0/11 | 0/11 |
| Prism | 0/11 | 0/11 |

## Bus layout

Every reference effect has a MIDI (event) input. Carve EQ, Slice EQ, Snap Heap and Multipass also have a stereo "Aux #1" input, and Multipass has five stereo aux outputs. The full table, taken before the 13:23 bus change, is in the swarm log.

## Still to do

1. Round 9 when there is new sound code.
2. Start-of-playback and jump tests for Orbit with sound, and for Vertex and Contour with filters or shaped curves.
3. Seen in Live: Multipass shows an "MPE" badge and Divide did not. Compare that badge on all ten pairs, and re-check the buses.
4. In Live: automation that pushes Split 2 past Split 3 on Divide and Multipass; does Live mark the control as overridden?
5. A final check in Live on the final build, with several settings per pair, Orbit, and 48 kHz. ABLETON-QA DONE stays unposted until then.
