# AURVSTUDIO + JUCE: status, module mapping, migration path

## Honest status (read this first)

AURVSTUDIO 3.0 is **C++17 + CMake, JUCE-ready — not JUCE-based yet.**

- JUCE is **not installed** in this build environment.
- Cross-compiling JUCE for Windows with **zig/MinGW is not feasible** here:
  JUCE's supported Windows toolchain is MSVC + the Windows SDK (its modules
  use COM, Direct2D/DirectWrite, WASAPI etc. through MSVC-oriented headers
  and build settings). The current exe is cross-compiled with
  `zig c++ -target x86_64-windows-gnu` against plain Win32.
- So the shipped v3 build is the native Win32 engine
  (`waveOut`/`waveIn`, GDI UI, original DSP). Nothing in the current
  sources calls JUCE, and claiming otherwise would be fake.
- What *is* in place: CMake option `AURV_USE_JUCE` (default `OFF`). With
  `ON`, CMake looks for an installed JUCE (`find_package(JUCE)`), or — only
  if you also pass `-DAURV_FETCH_JUCE=ON` — downloads it via FetchContent,
  then links the modules below and defines `AURV_USE_JUCE=1`. If JUCE can't
  be found it stops with a clear explanation instead of a cryptic error.
  That path is meant for a Windows/MSVC build (or a native macOS/Linux
  build), where JUCE is a supported configuration.

```sh
# Default (what ships): native Win32, no JUCE needed
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake
cmake --build build

# JUCE scaffold (Windows + MSVC + JUCE installed):
cmake -S . -B build-juce -DAURV_USE_JUCE=ON -DCMAKE_PREFIX_PATH=<juce-install>
cmake --build build-juce
```

## Why JUCE is the right next step

JUCE would give AURVSTUDIO, in order of user value: **ASIO/WASAPI low-latency
audio** (today: `waveOut`/`waveIn`), **VST3 plugin hosting** (today: no
plugins), proper **MP3/OGG/FLAC codecs** (today: WAV/AIFF + verbatim FLAC),
a real cross-platform GUI toolkit (today: hand-rolled GDI), and macOS/Linux
builds from the same code.

## Module mapping: AURVSTUDIO today → JUCE

| AURVSTUDIO module | Today (Win32/original) | JUCE module(s) | Migration notes |
|---|---|---|---|
| `src/core/model.h` | Plain C++ project model | `juce_core`, `juce_data_structures` | Keep the model as-is (16 channels, arp/CC/markers included); optionally back undo/redo with `juce::UndoManager` and project state with `juce::ValueTree`. No rewrite needed. |
| `src/audio/engine.*` | Sequencer + voices rendering into a buffer; `waveOut` playback, `waveIn` capture in UI layer | `juce_audio_basics`, `juce_audio_devices` | Engine already renders interleaved stereo blocks — wrap it in a `juce::AudioSource`/`AudioIODeviceCallback`. `AudioDeviceManager` replaces waveOut/waveIn and adds WASAPI + ASIO device choice. |
| MIDI in/out, MIDI files (`src/io`) | `winmm` MIDI-in, hand-written SMF read/write | `juce_audio_basics` (`MidiMessage`, `MidiFile`, `MidiKeyboardState`), `juce_audio_devices` (MIDI devices) | Swap device handling first; keep SMF code or move to `juce::MidiFile`. |
| `src/dsp/effects.*` | Original EQ/comp/gate/de-esser/filter/chorus/flanger/phaser/widener/pitch/delay/reverb/limiter | `juce_dsp`, `juce_audio_processors` | Keep the original FX (they're the sound of the app); optionally re-implement individual blocks with `juce::dsp` (filters, convolution reverb, oversampling) behind the same `FxParams`. |
| Plugin hosting (missing today) | — | `juce_audio_processors` (`AudioPluginFormatManager`, VST3) | New feature JUCE unlocks: scan/load VST3 instruments & effects per channel/bus. Needs the plugin-host UI + state save in `.aurv`. |
| `src/io/io.*` | WAV/AIFF hand-written, FLAC verbatim, no MP3/OGG | `juce_audio_formats` | `AudioFormatManager` adds real FLAC, OGG Vorbis and (platform-dependent) MP3 read/write. Keep `.aurv` project format unchanged. |
| `src/ui/ui.cpp`, `src/app/main.cpp` | Win32 window + GDI drawing, `wWinMain` | `juce_gui_basics`, `juce_gui_extra`, `juce_audio_utils` | Biggest chunk: re-implement the 8 workspaces as `juce::Component`s (Channel Rack, Piano Roll, Playlist, Mixer, Audio/Recording, Automation, Browser/Project/Settings, Mastering), use `juce::MidiKeyboardComponent`, file choosers, look-and-feel. Do this last, view by view. |
| `src/ai/ai.*` | Offline rule/statistical generators (chords/melody/beat/bass, auto-mix/master) | `juce_core` only (no change) | Pure model-level code; carries over untouched. |
| Installer / packaging | Native Win32 installer exe, portable zip | (unchanged) | JUCE doesn't replace the installer; a JUCE build still ships as exe + this installer. |

## Migration path (incremental, app keeps working at each step)

1. **Toolchain first:** set up a Windows build with MSVC + CMake +
   `-DAURV_USE_JUCE=ON` and confirm the scaffold links (no code changes).
   This is the step that cannot be done in the current Linux/zig build.
2. **Audio devices:** put `juce_audio_devices` behind the existing render
   callback — WASAPI/ASIO output + input, device settings dialog. Biggest
   quality jump (latency), smallest code change, engine untouched.
3. **Formats:** route import/export through `juce_audio_formats` → real
   FLAC/OGG/MP3. Keep verbatim-FLAC reading for old files.
4. **VST3 hosting:** `juce_audio_processors` plugin slots on channels/buses,
   plugin state stored in the project file.
5. **GUI:** port views to JUCE components one at a time (Mixer → Rack →
   Playlist → Piano Roll), keeping the model/engine/AI code as-is. This
   also unlocks macOS/Linux builds.
6. **Retire Win32 paths** once parity is reached; keep `build.sh`/installer
   packaging, pointing it at the JUCE-built exe.

## Licensing note

JUCE is dual-licensed (GPLv3 for open-source use, or a commercial licence
from JUCE Ltd). AURVSTUDIO is GPL-3.0-or-later, which fits the GPL route, but
check JUCE's current terms before distributing a JUCE build — and note ASIO
support additionally involves Steinberg's ASIO SDK licence. This document is
not legal advice.
