# Fold, Prism and Imprint against kHs Shaper Table, Filter Table and Convolver

Scope: `Tables.h` and `VisualTables.h`. Measured on 2026-12-18 and 19 with black-box audio only: signals in, signals out, host parameter text. No reference code was read or decompiled.

## Result

| | Host parameters | Reported latency | Settings at or below -120 dBFS peak, all signals and rates |
| --- | --- | --- | --- |
| Imprint / Convolver | 0 differences | 64 / 64 | 14 of 14 |
| Fold / Shaper Table | 0 differences | 3 / 3 | 4 of 17 |
| Prism / Filter Table | 0 differences | 0 / 0 (Linear, Original: 1882, 2048, 3764, 4096, 7527, 8192 samples at 44.1, 48, 88.2, 96, 176.4, 192 kHz) | 2 of 20 |

"0 differences" is `work/param_compare.py`: same names, order, defaults, and the same display text at 2001 points per parameter.

**Imprint** matches with no impulse loaded. **Fold** misses the peak bar in most settings, always in quiet passages. **Prism does not null**: its law matches, but the reference's filter kernels carry rounding noise of their own (see below), so the residual stays at about -40 to -85 dB.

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
| tone +50% | -143 / -185 / 0 / -135 (-151) | -138 / 0 / 0 / -136 (-151) | -132 / -153 / -156 / -130 (-142) | yes |
| tone -100% | -130 / -187 / -181 / -156 (-203) | -131 / -156 / 0 / 0 (-210) | -125 / -163 / -138 / -125 (-146) | yes |
| tone +100% | -152 / -181 / 0 / -126 (-156) | -132 / -147 / -154 / -126 (-156) | -126 / -146 / -150 / -126 (-149) | yes |
| delay 20 ms | identical | identical | identical | yes |
| delay 300 ms feedback 60% | identical | identical | identical | yes |
| all | -131 / -144 / -150 / -144 (-146) | -131 / -144 / -150 / -144 (-146) | -130 / -144 / -150 / -144 (-146) | yes |
| sync 1/16 x3 | identical | identical | identical | yes |
| sync 1/8t x2 | identical | identical | identical | yes |
| bypass | identical | identical | identical | yes |

### Fold

| Setting | 44.1 kHz | 48 kHz | 96 kHz | Pass |
| --- | --- | --- | --- | --- |
| default | -109 / -129 / -138 / -109 (-126) | -109 / -130 / -138 / -109 (-126) | -109 / -120 / -138 / -108 (-129) | no |
| mid frame drive+12 | -113 / -138 / -132 / -112 (-129) | -112 / -138 / -132 / -112 (-129) | -112 / -116 / -132 / -112 (-132) | no |
| max drive frame 256 | -118 / -94 / -129 / -118 (-137) | -118 / -118 / -129 / -118 (-139) | -118 / -81 / -129 / -118 (-133) | no |
| min drive | -110 / -136 / -147 / -109 (-120) | -110 / -136 / -144 / -109 (-121) | -110 / -128 / -144 / -108 (-124) | no |
| mirror | -97 / -130 / -132 / -94 (-116) | -96 / -130 / -132 / -94 (-116) | -96 / -106 / -132 / -95 (-119) | no |
| repeat | -111 / -131 / -132 / -110 (-130) | -111 / -132 / -132 / -110 (-131) | -111 / -130 / -132 / -111 (-133) | no |
| bias +50% | -115 / -115 / -115 / -114 (-116) | -115 / -115 / -115 / -115 (-116) | -115 / -114 / -115 / -115 (-116) | no |
| bias -100% | -106 / -132 / -141 / -135 (-139) | -107 / -131 / -141 / -135 (-139) | -147 / -129 / -141 / -135 (-140) | no |
| bias, DC off | -108 / -110 / -110 / -110 (-122) | -108 / -110 / -110 / -110 (-122) | -110 / -110 / -110 / -110 (-122) | no |
| smooth 1% | -139 / -138 / -135 / -135 (-143) | -139 / -138 / -135 / -135 (-143) | -139 / -135 / -135 / -135 (-143) | yes |
| smooth max | -150 / -135 / -141 / -138 (-142) | -150 / -132 / -141 / -138 (-142) | -150 / -132 / -143 / -138 (-143) | yes |
| phase +90 | -108 / -112 / -112 / -112 (-113) | -108 / -112 / -112 / -112 (-114) | -112 / -112 / -112 / -111 (-114) | no |
| phase -60 repeat | -110 / -110 / -110 / -110 (-126) | -110 / -110 / -110 / -110 (-126) | -110 / -110 / -110 / -110 (-126) | no |
| mix 50% | -119 / -135 / -144 / -119 (-132) | -119 / -135 / -144 / -118 (-132) | -119 / -136 / -144 / -118 (-135) | no |
| mix 0% | -169 / -141 / -147 / -138 (-148) | -163 / -141 / -144 / -138 (-147) | -181 / -141 / -144 / -138 (-148) | yes |
| all | -114 / -114 / -134 / -118 (-136) | -115 / -116 / -124 / -124 (-137) | -98 / -114 / -124 / -119 (-135) | no |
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
| frame 256 | -47 / -36 / -52 / -39 (-41) | -48 / -36 / -52 / -40 (-40) | -54 / -35 / -51 / -43 (-41) | no |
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
| Imprint / Convolver | 45 of 45 | 64 at 44.1, 512 and 1000 at 48 kHz |
| Fold / Shaper Table | 17 of 19, 18 of 19 | 512 at 48, 64 at 44.1 kHz |
| Prism / Filter Table | 0 of 14 | 64 and 512 at 44.1, 512 and 1000 at 48, 441 at 88.2, 512 at 96 kHz (version of 14:35) |

Fold misses with Bias and the DC filter off (before the jump, so without any movement) and, at blocks of 512, for one Phase jump with Smooth (-111.8). In every Prism case the residual around the jump is about the same as that of the two settings at rest, so Prism's kernel error limits it, not the timing.

Measured rules:

- **Prism** reads Frame, Cutoff, Resonance and Phase on a fixed clock: every 256 samples at 44.1 and 48 kHz, 512 at 88.2 and 96, 1024 at 192. Each new kernel fades in linearly over one clock step, two steps after the reading.
- **Fold** follows `Motion.h` for Drive, Smooth, Bias, Phase and Mix. DC Filter switches at once. Frame crossfades in 30 ms (smoothstep) and picks up the next frame only when the last fade has ended.
- **Imprint** ramps Feedback and Mix across the host block, steps Tone once per segment, and crossfades Delay in 50 ms (smoothstep).

Leaving Bypass also matches: the sound starts from silence, with the controls already settled.

## Bypass and a control in the same block

`work/tdsp/bsb.py`, blocks of 100 and 512: in the block that switches Bypass on, Fold (Drive, Bias, Smooth, Phase, Mix, Frame) and Imprint (Mix, Feedback, Tone, Delay Time) are at -131 dBFS or better. In the block that switches it off, all pass except Fold's Bias (-115) and Phase (-109). Prism stays at its own residual.

## Start of playback

A new instance moves from its default values to the values that were set, across the first host block. A loaded state applies at once. Measured with `work/tdsp/start2.py` at blocks of 100 and 512, 48 kHz, one control at a time:

- Imprint: 8 of 8, worst -128.9 dBFS before the Tone stage was made exact, -144.5 after it (blocks of 100).
- Fold: 14 of 16. Bias 0.7 reaches -112 to -114 in the first 2048 samples, for the reason below.
- Prism: at its residual at rest (-47 to -73).

## mh-ableton-qa's settings list

Each control at 0, 0.5 and 1 and twelve random settings, four signals, three rates (`work/tdsp/qaset.py`, private build):

- Imprint: 24 of 25. The miss is rand6, -108.4 dBFS at an output of +31 dBFS, which is one single-precision step at that level. This needs the exact host value (`work/tdsp/patch_host.py`); without it the same setting is at -75.
- Fold: 6 of 28. All misses have the cause below.

## Why the rest does not null

- **Fold:** when the table position moves by less than 1e-5 cells from one sample to the next, the reference widens the step to 1e-5 cells. Rounding in that step gives an error of about 3e-6 (-104 to -119 dBFS, Mirror -94). This happens in decays into silence, with a still input, and at wave crests far outside the table (one sample at -81 with Drive at maximum and 96 kHz). The order of operations in that step is not known. All louder material is at about -126 dBFS or lower. Everything else in Fold matches bit for bit in the lab: oversampler, table scale, Drive law, Bias, Phase.
- **Prism, all modes:** the reference's kernels lie exactly on a single-precision grid and differ from the law by the rounding noise of a single-precision inverse Fourier transform (standard deviation half a step). 372 transform variants were tried; none reproduces that noise. At the default this leaves about -50 dBFS.
- **Prism, Minimum phase:** the phase depends on the logarithm of the spectrum where that spectrum is only rounding noise. A fixed floor of 10^-8.3 fits best over all frames. Frames with deep notches or little bass are the most sensitive, hence -35 dBFS at frame 256.

## Not matched or not measured

- **Prism in live playback.** A live host does not wait for the design thread. If a kernel is late, its fade starts at a later clock step. All numbers here come from offline renders, which do wait.
- **User impulse responses in Imprint.** Length, level and resampling of a loaded file follow our own rules (energy-normalised). Only the case without a file was compared with the reference.
- All results come from an offline host, not from a DAW session.

## Extra controls

Table, Output, and Imprint's Source and impulse window are ours. They are in the editor and in saved states, but hidden from the host. At their defaults they do not change the sound.

## Table and impulse browser

`TableBrowser.h` lists the tables and impulses of the user's own installation, read in place, plus a folder for imported files and any folders the user adds. Nothing is bundled and nothing from the installed library is copied. Tested offscreen: opening a folder, loading by click, Up and Down, Escape, double-click, one undo step per visit, and dropping a FLAC file. Not tested: the three file dialogs, and any of it in a DAW.

## Visuals

`VisualTables.h` uses the processor's own functions for the Fold curve and the Prism response. 69 editor renders finished without errors and the plot areas were checked by eye. Imprint's Source window draws the selected impulse behind the window. `statetest` passes with 0 failures.
