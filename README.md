# megahearts

Ten original Windows VST3 audio plugins, written in C++ with JUCE. The suite ships as **Prism Works** (plugin names carry a `PW` prefix).

Each plugin is an independent implementation. Its controls and behaviour were modelled on publicly documented features and on measurements of the plugin's response in a test host. No third-party code, binaries, presets, impulse responses, wavetables, artwork or branding are included.


## The plugins

| Plugin | Type | What it does | Compared against |
| --- | --- | --- | --- |
| Contour | Effect | 31-band graphic equalizer with linked, left/right and mid/side banks, and a depth control | Carve EQ |
| Vertex | Effect | 32-band parametric equalizer with peak, shelf, cut and notch shapes, stereo modes and a global offset | Slice EQ |
| Drift | Effect | Stereo cascade of up to 32 all-pass stages with frequency and pinch controls | Disperser |
| Ember | Effect | Peak-relative saturation and fuzz with color, stereo width and mix | Faturator |
| Imprint | Effect | Convolution with trim, fade, stretch, reverse, pre-delay, feedback and tempo sync | Convolver |
| Prism | Effect | Wavetable-driven FFT filter with frame, resonance and phase modes | Filter Table |
| Fold | Effect | Wavetable waveshaper with 4x oversampling and a DC servo | Shaper Table |
| Divide | Effect | Up to five-band crossover rack with three effect slots per band, modulation matrix and macros | Multipass |
| Relay | Effect | Seven-lane serial/parallel effect rack with modulation matrix and macros | Snap Heap |
| Orbit | Instrument | Stereo MIDI synth with three generators per voice (oscillator, sample, granular, wavetable), cross-modulation and three effect lanes | Phase Plant |

User guides and verification notes for each plugin are next to the code in [`source/`](source/) (`*.md`). Screenshots of the editors are in [`screenshots/`](screenshots/) when present.

## Download

Built VST3 bundles for Windows x64 are attached to the [GitHub releases](https://github.com/ianlai2/megahearts/releases). Copy the `.vst3` folders to `C:\Program Files\Common Files\VST3` and rescan plugins in your host.

## Build from source

Requirements:

- Windows 10 or 11, x64
- Visual Studio 2022 Build Tools (MSVC, C++17)
- CMake 3.22 or later and Ninja
- JUCE 9.0.4, unpacked anywhere on disk

From a Developer Command Prompt for VS 2022 (x64):

```bat
cmake -S source -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=C:/path/to/JUCE-9.0.4
cmake --build build -j 8
```

Each plugin is written to `build/<Name>_artefacts/Release/VST3/PW <Name>.vst3`. Alternatively, set the `JUCE_DIR` environment variable and run `tools\build.cmd` from the repository root.

## Repository layout

| Path | Contents |
| --- | --- |
| `source/` | Plugin source, `CMakeLists.txt`, and per-plugin guides and QA notes |
| `screenshots/` | Editor screenshots |
| `tools/` | Build script and the measurement and test scripts used during development |
| `sync.ps1` | Maintainer script that copies the working tree into this repository and checks it for private data |

The measurement scripts in `tools/` use [Pedalboard](https://github.com/spotify/pedalboard) to load VST3 plugins in Python. Some of them compare these plugins against third-party plugins installed on the developer's machine. Those plugins are not part of this repository, and you need your own licensed copies to run those comparisons. The scripts expect the development layout (`outputs/Source` for the source and `work/b` for the build), so adjust the paths before running them here.

`tools/visrender/` builds two console tools: `visrender` draws any plugin's editor offscreen to PNG, and `statetest` checks that plugin state saves and restores correctly. Configure it with `-DPW_SOURCE=<repo>/source` and `-DJUCE_DIR=<JUCE 9.0.4>`.

## Licence

No licence has been chosen yet. JUCE 9 is available under the AGPLv3 or a commercial JUCE licence; anyone redistributing builds must comply with one of them.
