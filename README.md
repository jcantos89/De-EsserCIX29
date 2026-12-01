# De-EsserCIX29

A de-esser VST3 plugin built with [JUCE 8](https://juce.com). It targets Linux first, then Windows and macOS.

![UI](Resources/screenshot.png)

## Features

- **Modes**
  - **Single Vocal**: a focused cut that follows the sibilance. A zero-crossing tracker on the band-limited side chain finds the dominant sibilance frequency inside *Frequency Low…High*, and the cut is centred there. Full ratio, 2 dB soft knee.
  - **Allround**: for full mixes. The band is widened (×0.8 below *Frequency Low*, ×1.25 above *Frequency High*). The ratio is halved, the knee is 6 dB and the release is 1.5× slower.
- **Band types**
  - **Wide Band**: a dynamic bell cut, `out = x + (g − 1)·BP(x)`. The band-pass has unity gain and zero phase at its centre, so the cut at the centre is exactly the computed gain. When there is no gain reduction, the output is a bit-exact copy of the input.
  - **Split Band**: a Linkwitz-Riley 4th-order crossover at *Frequency Low*. Only the high band is compressed, then the bands are recombined.
- **Detector**: 4th-order high-pass at *Frequency Low* plus 2nd-order low-pass at *Frequency High*, feeding an RMS envelope follower. Attack is 1 ms and release 50 ms by default; both are automatable and also adjustable from the DISPLAY menu.
  The detector reads 0 dB for a full-scale sine.
  Gain is `GR = −(env_dB − Threshold) · Range/24`, with a soft knee, limited to −Range and smoothed so there is no zipper noise.
- **Stereo link** 0–100 %: blends each channel's own detector with the louder channel's. The power button next to the knob turns linking off.
- **Side chain**: *In* (main input) or *Ext* (second stereo input bus). If no side chain is connected, Ext falls back to the main input; the Ext button is dimmed and its tooltip says so.
- **Lookahead** 0–15 ms: the audio is delayed while the detector is not. The delay is reported to the host with `setLatencySamples()`.
- **Oversampling** Off / 2× / 4× (`juce::dsp::Oversampling`, linear-phase FIR half-band filters). Its latency is included in the reported latency.
- **Audition** (headphones button): plays only what the de-esser removes.
- **MIDI Learn**: click *MIDI Learn*, click a control, then move a MIDI CC. Right-click *MIDI Learn* to remove or clear mappings. Mappings are saved with the session.
- **Display**:
  - Waveform: green; parts that trigger the de-esser are yellow-green.
  - Threshold line: yellow. Drag it to change the threshold.
  - Overlays: detector level trace and gain-reduction curve, both optional.
  - Readout of the detected sibilance frequency.
  - Freeze: double-click the waveform or use DISPLAY.
- **Meters**:
  - Output peak meter, 0 to −42 dB, with peak hold.
  - L/R gain-reduction readout with bars.
  - In/Out level readouts.
- **Host bypass** is supported. While bypassed the plugin keeps its latency, so the signal stays time-aligned.

All filters (TPT state-variable filters, LR4 crossover) are written from scratch. The only DSP library code used is JUCE's oversampler.

### Parameters (all automatable)

| ID | Name | Range | Default |
|----|------|-------|---------|
| `threshold` | Threshold | −20 … 0 dB (0.1) | −12 dB |
| `range` | Range | 0 … 24 dB (0.1) | 12 dB |
| `mode` | Mode | Single Vocal / Allround | Single Vocal |
| `bandType` | Band Type | Wide Band / Split Band | Wide Band |
| `freqLow` | Frequency Low | 4 … 10 kHz (100 Hz) | 7 kHz |
| `freqHigh` | Frequency High | 8 … 16 kHz (100 Hz) | 14 kHz |
| `stereoLink` | Stereo Link | 0 … 100 % (1) | 100 % |
| `stereoLinkOn` | Stereo Link On | on / off | on |
| `lookahead` | Lookahead | 0 … 15 ms (0.1) | 5 ms |
| `sideChain` | Side Chain | In / Ext | In |
| `oversampling` | Oversampling | Off / 2x / 4x | Off |
| `audition` | Audition | on / off | off |
| `attack` | Attack | 0.1 … 10 ms | 1 ms |
| `release` | Release | 5 … 250 ms | 50 ms |
| `bypass` | Bypass | on / off | off |

*Frequency Low* and *Frequency High* are set by dragging or scrolling the two kHz labels under the frequency bar. Double-click a label to reset it.

## Building

CMake (3.22 or newer) downloads JUCE 8.0.9 automatically. To use a local checkout instead, pass `-DJUCE_SOURCE_DIR=/path/to/JUCE` or set the `JUCE_SOURCE_DIR` environment variable for the scripts.

### Linux (Ubuntu 22.04+, x86_64)

```bash
./build_linux.sh --deps     # first time: installs the apt dependencies (sudo)
./build_linux.sh            # Release build, installs into ~/.vst3
```

Options: `--debug`, `--no-install`, and `--tests` (builds and runs the headless tests; uses `xvfb-run` when there is no display). The apt dependencies are `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev`.

Reaper, Bitwig and Carla all scan `~/.vst3`. To use the side chain, give the track 4 channels and route the key signal to inputs 3/4 (Reaper), or pick the side-chain source in the plugin's device header (Bitwig).

### Windows (Visual Studio 2022)

```bat
build_windows.bat            :: Release build + copy to C:\Program Files\Common Files\VST3 (Administrator prompt)
build_windows.bat noinstall  :: build only
build_windows.bat clang      :: use the ClangCL toolset
```

JUCE 8 has dropped MinGW support, so you need MSVC or ClangCL. The C runtime is linked statically, so the plugin does not need the VC++ redistributable.

### macOS (universal arm64 + x86_64)

```bash
./build_macos.sh                 # Ninja (or Makefiles), ad-hoc signed, installs to ~/Library/Audio/Plug-Ins/VST3
./build_macos.sh --xcode         # Xcode generator
./build_macos.sh --arch arm64    # single architecture
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" ./build_macos.sh   # hardened runtime, ready to notarise
```

### Continuous integration

`.github/workflows/build.yml` builds on Linux (and runs the tests), Windows and macOS on every push. It uploads the `.vst3` bundles as artifacts.

## Tests

Configure with `-DDEESSER_BUILD_TESTS=ON`, or run `./build_linux.sh --tests`. This builds two test programs.

`DeEsserTestHost` loads the built `.vst3` through JUCE's VST3 hosting code, the same path a DAW uses, and checks:
- that the plugin scans and loads, and that every parameter exists
- gain reduction on sibilant tones, including how Threshold and Range scale it
- that low frequencies are untouched in both Wide and Split Band
- Allround mode, Audition and Bypass
- bit-exact passthrough below threshold, with latency matching the reported value
- Oversampling Off/2×/4× (level and latency compensation)
- 44.1 to 192 kHz with blocks of 1 to 8192 samples
- In/Ext side chain, stereo link, and state save/restore

`DeEsserInProcessTest` builds the plugin sources directly and checks:
- that blocks larger than the size given to `prepareToPlay` are handled
- MIDI Learn from start to finish, including saving and restoring mappings
- that the editor renders to a PNG

## Project layout

```
Source/
  PluginProcessor.*      APVTS, buses (main + side chain), oversampling, latency, metering, MIDI learn, state
  PluginEditor.*         720×380 editor layout
  Parameters.*           parameter IDs + layout
  DSP/DeEsserEngine.*    detector, gain computer, stereo link, band processing, audition
  DSP/SplitBandProcessor.*  LR4 crossover, dynamic bell, detector filters
  DSP/LookaheadBuffer.*  circular delay line
  DSP/SvfFilter.h        TPT state-variable filter
  UI/LookAndFeelDeEsser.*  dark theme, yellow arc knobs, segmented toggles, meters, icons
  UI/WaveformDisplay.*   scrolling waveform + threshold
  UI/KnobComponent.*     knobs, drag-to-edit value labels, frequency range bar
  UI/ToggleButton.*      segmented choice buttons, icon buttons
  UI/LevelMeter.*        peak meter (0…−42 dB, hold) and GR meter
Tests/                   headless test programs
```

## Licence

The source in this repository is CC0 (see `LICENSE`). Binaries are built with JUCE, so they are also covered by JUCE's licence: AGPLv3, unless you hold a commercial JUCE licence. Check those terms before you distribute builds.
