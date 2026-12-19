# Fold, Prism and Imprint against kHs Shaper Table, Filter Table and Convolver

Scope: `Tables.h` and `VisualTables.h`. Measured on 2026-12-18 with black-box audio only: signals in, signals out, host parameter text. No reference code was read or decompiled.

## Result

| | Host parameters | Reported latency | Settings at or below -120 dBFS peak, all signals and rates |
| --- | --- | --- | --- |
| Imprint / Convolver | 0 differences | 64 / 64 | 14 of 14 |
| Fold / Shaper Table | 0 differences | 3 / 3 | 4 of 17 |
| Prism / Filter Table | 0 differences | 0 / 0 (Linear, Original: 1882, 2048, 3764, 4096, 7527, 8192 samples at 44.1, 48, 88.2, 96, 176.4, 192 kHz) | 2 of 20 |

"0 differences" is `work/param_compare.py`: same names, order, defaults, and the same display text at 2001 points per parameter.

**Imprint** matches with no impulse loaded. **Fold** misses the peak bar in most settings, but its rms residual is about -108 dB or lower relative to the reference on sweep, pink noise and drums. **Prism does not null**: its law matches, but the reference's filter kernels carry rounding noise of their own (see below), so the residual stays at about -40 to -85 dB.

## Default tables

Fold and Prism read their default table from the user's own installation at runtime, under `%ProgramData%`. Nothing is embedded or copied. If the file is missing, Fold acts as y = x and Prism as a flat response. Clearing a user file returns to the default table. All of this is tested (`filetest`, 11 of 11 checks pass).

## Method

Both plugins ran in the same offline host at the same block size (512). Every run starts with 12,288 samples of silence. Signals: two impulses, a 20 Hz to 20 kHz sweep, pink noise and synthetic drum hits, all with different left and right channels. The second run of each signal is compared, after the reference has loaded its table.

Cells show the peak residual in dBFS for impulse / sweep / pink / drums, and in brackets the rms residual relative to the reference output, averaged over sweep, pink and drums. "0" inside a cell means bit-identical for that signal.

### Imprint

| Setting | 44.1 kHz | 48 kHz | 96 kHz | Pass |
| --- | --- | --- | --- | --- |
| default | identical | identical | identical | yes |
| mix 0% | identical | identical | identical | yes |
| mix 50% | identical | identical | identical | yes |
| feedback +50% | -146 / 0 / 0 / -144 (-163) | -146 / 0 / 0 / -144 (-164) | -146 / 0 / 0 / -144 (-162) | yes |
| feedback -95% | -122 / 0 / 0 / 0 (-300) | -122 / 0 / 0 / 0 (-300) | -122 / 0 / 0 / 0 (-300) | yes |
| tone +50% | -143 / -138 / -144 / -132 (-145) | -138 / -138 / -144 / -138 (-145) | -132 / -138 / -144 / -130 (-141) | yes |
| tone -100% | -130 / -126 / -138 / -132 (-152) | -131 / -126 / -138 / -138 (-153) | -125 / -126 / -132 / -125 (-146) | yes |
| tone +100% | -152 / -126 / -138 / -126 (-146) | -132 / -126 / -138 / -126 (-146) | -136 / -126 / -138 / -126 (-144) | yes |
| delay 20 ms | identical | identical | identical | yes |
| delay 300 ms feedback 60% | identical | identical | identical | yes |
| all | -131 / -135 / -144 / -138 (-140) | -131 / -134 / -144 / -138 (-140) | -130 / -134 / -141 / -135 (-140) | yes |
| sync 1/16 x3 | identical | identical | identical | yes |
| sync 1/8t x2 | identical | identical | identical | yes |
| bypass | identical | identical | identical | yes |

### Fold

| Setting | 44.1 kHz | 48 kHz | 96 kHz | Pass |
| --- | --- | --- | --- | --- |
| default | -109 / -128 / -135 / -109 (-125) | -109 / -129 / -135 / -109 (-126) | -109 / -120 / -135 / -108 (-128) | no |
| mid frame drive+12 | -113 / -127 / -128 / -112 (-126) | -112 / -127 / -127 / -112 (-126) | -112 / -116 / -128 / -112 (-128) | no |
| max drive frame 256 | -118 / -94 / -121 / -118 (-133) | -118 / -118 / -123 / -118 (-133) | -118 / -81 / -123 / -118 (-131) | no |
| min drive | -110 / -135 / -141 / -109 (-120) | -110 / -135 / -141 / -109 (-121) | -110 / -128 / -140 / -108 (-124) | no |
| mirror | -97 / -120 / -129 / -94 (-116) | -96 / -121 / -128 / -94 (-116) | -96 / -106 / -124 / -95 (-119) | no |
| repeat | -111 / -100 / -107 / -94 (-124) | -111 / -101 / -101 / -102 (-126) | -111 / -95 / -96 / -88 (-121) | no |
| bias +50% | -115 / -115 / -115 / -115 (-116) | -115 / -115 / -115 / -115 (-116) | -114 / -115 / -115 / -115 (-116) | no |
| bias -100% | -106 / -131 / -136 / -132 (-133) | -107 / -131 / -136 / -132 (-133) | -138 / -128 / -136 / -132 (-134) | no |
| bias, DC off | -108 / -110 / -110 / -110 (-122) | -108 / -110 / -110 / -110 (-122) | -110 / -110 / -110 / -110 (-122) | no |
| smooth 1% | -132 / -128 / -130 / -127 (-132) | -132 / -128 / -129 / -125 (-132) | -132 / -128 / -129 / -127 (-133) | yes |
| smooth max | -138 / -130 / -138 / -130 (-136) | -141 / -129 / -136 / -132 (-136) | -138 / -132 / -135 / -132 (-136) | yes |
| phase +90 | -108 / -96 / -112 / -111 (-112) | -108 / -98 / -112 / -108 (-112) | -112 / -98 / -112 / -101 (-112) | no |
| phase -60 repeat | -110 / -78 / -88 / -83 (-113) | -110 / -74 / -98 / -79 (-112) | -109 / -74 / -86 / -73 (-111) | no |
| mix 50% | -119 / -132 / -138 / -119 (-131) | -119 / -132 / -141 / -118 (-132) | -119 / -132 / -141 / -118 (-133) | no |
| mix 0% | -150 / -135 / -144 / -135 (-140) | -147 / -134 / -144 / -135 (-140) | -144 / -136 / -144 / -135 (-140) | yes |
| all | -114 / -107 / -118 / -106 (-126) | -115 / -105 / -119 / -108 (-126) | -98 / -104 / -113 / -106 (-126) | no |
| bypass | identical | identical | identical | yes |

### Prism

| Setting | 44.1 kHz | 48 kHz | 96 kHz | Pass |
| --- | --- | --- | --- | --- |
| default | -78 / -52 / -68 / -59 (-54) | -76 / -50 / -66 / -59 (-54) | -82 / -52 / -64 / -61 (-52) | no |
| cutoff 100 Hz | -100 / -70 / -84 / -79 (-67) | -102 / -68 / -83 / -82 (-67) | -106 / -68 / -85 / -83 (-68) | no |
| cutoff 2 kHz | -90 / -63 / -81 / -73 (-68) | -88 / -63 / -78 / -71 (-67) | -83 / -62 / -68 / -61 (-58) | no |
| cutoff max | -87 / -82 / -97 / -83 (-84) | -87 / -84 / -97 / -84 (-84) | -88 / -81 / -93 / -84 (-82) | no |
| frame 64 | -70 / -46 / -66 / -59 (-48) | -69 / -44 / -66 / -58 (-48) | -75 / -44 / -66 / -61 (-48) | no |
| frame 128 | -68 / -40 / -58 / -51 (-44) | -68 / -39 / -58 / -51 (-44) | -74 / -39 / -58 / -51 (-43) | no |
| frame 256 | -48 / -36 / -52 / -39 (-41) | -48 / -36 / -52 / -41 (-40) | -54 / -35 / -51 / -43 (-41) | no |
| resonance 25% | -95 / -72 / -82 / -79 (-71) | -92 / -71 / -84 / -78 (-71) | -99 / -74 / -83 / -80 (-70) | no |
| resonance 200% | -76 / -52 / -66 / -60 (-53) | -77 / -50 / -66 / -58 (-54) | -81 / -52 / -64 / -60 (-52) | no |
| resonance 400% | -77 / -46 / -60 / -48 (-47) | -77 / -47 / -59 / -47 (-47) | -82 / -46 / -60 / -47 (-46) | no |
| resonance 130% | -77 / -51 / -66 / -59 (-53) | -76 / -51 / -66 / -58 (-54) | -82 / -52 / -65 / -60 (-51) | no |
| linear | -92 / -66 / -82 / -75 (-68) | -91 / -63 / -81 / -74 (-68) | -97 / -67 / -77 / -77 (-65) | no |
| linear frame 128 res 200% | -89 / -61 / -78 / -71 (-63) | -89 / -60 / -78 / -72 (-64) | -94 / -60 / -76 / -72 (-63) | no |
| original | -93 / -64 / -80 / -72 (-66) | -92 / -64 / -80 / -72 (-66) | -96 / -68 / -78 / -72 (-64) | no |
| raw | -90 / -64 / -74 / -69 (-59) | -89 / -63 / -74 / -70 (-59) | -94 / -65 / -71 / -69 (-57) | no |
| raw frame 128 res 25% | -90 / -61 / -70 / -73 (-56) | -88 / -61 / -70 / -70 (-56) | -93 / -62 / -68 / -72 (-54) | no |
| mix 50% | -84 / -58 / -74 / -65 (-64) | -82 / -56 / -72 / -65 (-64) | -88 / -58 / -71 / -67 (-62) | no |
| linear mix 50% | -98 / -72 / -88 / -81 (-78) | -97 / -69 / -87 / -80 (-78) | -103 / -73 / -83 / -83 (-75) | no |
| mix 0% | identical | identical | identical | yes |
| bypass | identical | identical | identical | yes |

Block sizes 33, 64, 100, 441, 1000 and 2048 at 48 kHz give the same residuals: Imprint -138 dBFS, Fold -126 dBFS, Prism -62 dBFS (one combined setting each, drums).

## Controls that move during playback

One control jumps while pink noise plays (`work/tdsp/ramp2.py`). Both plugins are compared before the jump, during it and after it. Each reference repeats its own transition exactly.

| Pair | Jumps at or below -120 dBFS | Block sizes and rates tested |
| --- | --- | --- |
| Imprint / Convolver | 15 of 15 | 64 at 44.1, 1000 at 48, 100 at 96 kHz |
| Fold / Shaper Table | 15 of 19 | 512 at 44.1, 1000 at 48, 100 at 96 kHz |
| Prism / Filter Table | 0 of 14 | 64 and 512 at 44.1, 512 and 1000 at 48, 441 at 88.2, 512 at 96 kHz |

The four Fold misses are settings that miss without any movement too (three with Phase, one with Bias and the DC filter off). In every Prism case the residual around the jump is about the same as that of the two settings at rest, so Prism's kernel error limits it, not the timing.

Measured rules:

- **Prism** reads Frame, Cutoff, Resonance and Phase on a fixed clock: every 256 samples at 44.1 and 48 kHz, 512 at 88.2 and 96, 1024 at 192. Each new kernel fades in linearly over one clock step, two steps after the reading.
- **Fold** follows `Motion.h` for Drive, Smooth, Bias, Phase and Mix. DC Filter switches at once. Frame crossfades in 30 ms (smoothstep) and picks up the next frame only when the last fade has ended.
- **Imprint** ramps Feedback and Mix across the host block, steps Tone once per segment, and crossfades Delay in 50 ms (smoothstep).

Leaving Bypass also matches: the sound starts from silence, with the controls already settled.

## Why the rest does not null

- **Fold, quiet passages:** where the input is almost zero, the reference's output has random errors of about 1e-6 to 4e-6 (-109 dBFS). They disappear when Smooth is raised, so they come from rounding in its antialiasing. A steady offset of about 2e-6 also appears with a bias.
- **Fold, jumps:** where the table position crosses the wrap point (Phase, Repeat, Mirror at high drive), a position difference of 1e-4 table cells is enough for a short error of -75 to -100 dBFS.
- **Prism, all modes:** the reference's kernels differ from the law by random noise of about 1e-5 per tap. Attempts to reproduce it with single-precision arithmetic failed.
- **Prism, Minimum phase:** the phase depends on the logarithm of the spectrum where that spectrum is only rounding noise. A fixed floor of 10^-8.3 fits best over all frames. Frames with deep notches or little bass are the most sensitive, hence -35 dBFS at frame 256.

## Not matched or not measured

- **Prism in live playback.** A live host does not wait for the design thread. If a kernel is late, its fade starts at a later clock step. All numbers here come from offline renders, which do wait.
- **User impulse responses in Imprint.** Length, level and resampling of a loaded file follow our own rules (energy-normalised). Only the case without a file was compared with the reference.
- **Prism latency while running.** The engine reports the right value for each phase mode, but the suite passes it to the host only when playback is prepared.
- All results come from an offline host, not from a DAW session.

## Extra controls

Table, Output, and Imprint's Source and impulse window are ours. They are in the editor and in saved states, but hidden from the host. At their defaults they do not change the sound.

## Visuals

`VisualTables.h` uses the processor's own functions for the Fold curve and the Prism response. 69 editor renders finished without errors and the plot areas were checked by eye. `statetest` passes with 0 failures.
