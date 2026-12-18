# VisualRack QA (Divide id 5, Relay id 9) — PARTIAL

Status: review and rendering complete; only three small fixes applied. Session hit its usage limit before the remaining fixes. VQA-RACK is NOT done.

## Method
- Private harness: copy of `work/visrender/main.cpp` in `work/b-vqa-rack-vis/` (adds `crop=DIR`, 2x crop of plot rect 194,109,740,202). Source snapshot `work/b-vqa-rack-src/` forwards `VisualRack.h`, `Rack.h`, `Engine.h` to `outputs/Source`. Build: `work\build-vqa-rack.cmd` into `work/b-vqa-rack`.
- Cases: `work/b-vqa-rack-vis/divide.cases` (46: 0-5 bands, splits 60/12k/1 Hz apart/crossed, mute/solo, gain/post/global extremes, 44.1/48/96 kHz, pages 0-18) and `relay.cases` (99: all 64 link layouts, pan/gain/IO extremes, modes, solo, group off, long names, pages 0-18).
- Output: `outputs/screenshots/Divide/`, `outputs/screenshots/Relay/` (full editor) and `.../plot/` (2x plot crops). All 145 rendered, all inspected.

## Verified correct
- LR4 math: band n = Butterworth^2 low-pass `1/(1+a^4)` times preceding high-pass magnitudes, `a = tan(pi f/fs)/tan(pi fc/fs)`; equals `Rack::Split` exactly at 48 kHz. Adjacent bands cross at 0.5 (middle grid) under each split marker. Split ordering clamp and active-band list mirror `Rack::update`.
- Relay: all 64 layouts topologically correct; stage count = 7 - parallel links; boxes grouped by runs of parallel links. Long effect names fit at 7 series stages and 7 parallel rows.
- Page highlight mapping correct for both devices (Lane/Band pages and Mixer 1-4 pairs).
- Thread safety: paint reads only `Engine::p()` atomics, constructor-time indices and option StringArrays. No audio buffer or DSP state access. Allocation: per-paint juce::Path (5 curves + copies) and Strings/Fonts only, bounded, message thread.
- Editor resize: not applicable. `Editor.h` calls `setSize(1016,690)` and never `setResizable`; plot is always 740x202.

## Fixed (rebuilt, spot-rendered: `fixed_labels_gainmin`, `fixed_modes`)
1. Split labels truncated (250 -> "249 Hz", 3000 -> "2999 Hz"): now rounded.
2. Gain -90 dB showed "-90.0 dB" though Rack outputs silence: now "-inf dB".
3. Relay muted lane with solo elsewhere showed "MUTE" though excluded: now "EXCL".

## Open issues (still to fix in VisualRack.h)
1. Sample rate: visual hard-codes a 48 kHz model; 44.1/48/96 renders are pixel-identical. Error vs real DSP: 12 kHz split up to 2.6 px at 44.1 kHz and 9.7 px (of 88) at 96 kHz; 3 kHz split <= 0.6 px. Needs an atomic rate readable from paint (request posted to mh-dsp-synth-rack: `std::atomic<float> viewRate` in Rack set in `prepare`). Do not read plain `Rack::sr` from paint.
2. Divide y axis has no scale or unit: add 0 dB / -6 dB / -inf labels (needs left margin, e.g. left=52; curve x must then use width/338 not 2 px per step).
3. Divide narrow-band labels dropped (B2 at 169-250 Hz, B4 at 3-4.04 kHz in default 5-band) and edge labels overlap curves (B5 at 12 kHz split, B4 at 96 kHz case): place labels by curve peak and skip on overlap.
4. Divide selected band stroke is overdrawn by later bands: stroke selected band last.
5. Relay pan never shown (pan_extremes identical to default): add pan (e.g. "L100"/"R50") to bottom key info.
6. Relay bypassed stage (all lanes Off/excluded) draws grey wires, but `Rack::series` passes signal through: draw wires live when a stage has no enabled lane.
7. Relay single-lane boxes hide state (OFF/EXCL/DRY): add state to title.
8. Cosmetic: double dots where first/last group junction meets I/O dot; 6-7 parallel rows cramped (13 px box, 12 pt text): use 11 pt below 16 px.
