# AURVSTUDIO 3.0

![AURVSTUDIO black logo](resources/aurvstudio-logo-black.svg)

Original native **C++17 Win32 DAW** for Windows — the successor to
AURVWave 2.0, renamed **AURVSTUDIO** with a new black logo (a black
circle holding three curved white/silver sound-wave arcs that form an
"A", on a pure-black background — an original mark, see
`docs/LOGO.md`). FL-style **Channel Rack +
Piano Roll**, Logic-style **Playlist + Mixer**, plus recording,
automation, mastering and project workspaces in one small portable exe.
All code, synthesis and sounds are original; no FL Studio, Logic Pro,
Cubase or ProWave code/assets are used, and the name/logo are original to
avoid trademark confusion. Licensed GPL-3.0-or-later (see `LICENSE`).

[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-blue)](#get-it-running-windows-1011-64-bit) [![Language](https://img.shields.io/badge/language-C%2B%2B17-00599C)](#build-from-source) [![License](https://img.shields.io/badge/license-GPL--3.0--or--later-green)](LICENSE) [![Version](https://img.shields.io/badge/version-3.0.0-orange)](#whats-inside-v3)

> **Screenshots:** coming after the first real-Windows test — no mockups here. The black logo above is the shipped app icon.

## ⬇️ Download

**[Download AURVSTUDIO from the Releases page](https://github.com/konrudra/aurvStudio/releases/latest)**
(all versions: [github.com/konrudra/aurvStudio/releases](https://github.com/konrudra/aurvStudio/releases))

AURVSTUDIO is a **Windows desktop app**, so the downloads are **`.exe`
files — there is no Android APK**. On the Releases page, download one of:

- **`AURVSTUDIO-Setup.exe`** — installer (recommended). Per-user install,
  no admin needed, adds Desktop + Start Menu shortcuts and an uninstaller.
- **`AURVSTUDIO-Portable.zip`** — portable version: unzip anywhere and
  double-click `AURVSTUDIO.exe`. Nothing is installed.
- **`AURVSTUDIO.exe`** — just the app, runs on its own.

The exe is unsigned, so Windows SmartScreen may warn: *More info → Run
anyway*. Every push to `main` also builds the same files automatically —
see the **Actions** tab (workflow **Build Windows**, artifact
`AURVSTUDIO-Windows-x64`), and pushing a `v*` tag publishes a new Release
with the downloads above.

## Get it running (Windows 10/11, 64-bit)

Pick one (files from the [Releases page](https://github.com/konrudra/aurvStudio/releases/latest),
or from a local `./build.sh` build in `dist/`):

- **Installer:** run `AURVSTUDIO-Setup.exe`. It installs per-user
  (no admin) to `%LOCALAPPDATA%\AURVSTUDIO`, adds Desktop + Start Menu
  shortcuts (`AURVSTUDIO.lnk`), and registers an uninstaller (Settings →
  Apps → AURVSTUDIO 3.0, or `Uninstall.exe` in the install folder).
  Silent install: `AURVSTUDIO-Setup.exe /S`; silent uninstall:
  `Uninstall.exe --uninstall /S`. It installs beside any AURVWave 2.0
  install and does not delete your projects.
- **Portable:** unzip `AURVSTUDIO-Portable.zip` anywhere and
  double-click `AURVSTUDIO.exe`. Nothing is installed.
- **Just the exe:** `AURVSTUDIO.exe` runs on its own.
- **Source:** the GitHub source (Code → Download ZIP) has the full source
  (GPL-3.0-or-later).

The exe is unsigned, so Windows SmartScreen may warn: *More info → Run
anyway*. Command line: `AURVSTUDIO.exe --play`, `AURVSTUDIO.exe --piano`,
`AURVSTUDIO.exe song.aurv` (or drag a `.aurv` project onto the window).
**`.aurv` projects from AURVWave v1/v2 still load in v3.**

> Cross-compiled and PE-verified on Linux; **not yet run on a real
> Windows PC**, so the first launch / audio / MIDI check is on Rudra's
> machine.

## Interface: menus, toolbar, 8 workspaces, settings

- **Menu bar** — File (new/open/save/save-as, import, export, recent
  projects), Edit (undo/redo, cut/copy/paste/duplicate/delete,
  quantize), View (the 8 workspaces, zoom), Transport (play/stop/record,
  metronome, loop, tempo), Track/Channel (add/rename/mute/solo/arm,
  routing), Tools (audio editing, arpeggiator, AI generators), AI,
  Settings, and Help. Every menu action does what it says or is shown
  disabled with a reason — no dead buttons.
- **Toolbar** — transport (play/pause, stop, record, metronome), BPM and
  time signature, Song/Pattern mode, loop range, master volume/meter,
  and one-click workspace tabs.
- **8 workspaces** (`Tab` cycles, or click the tabs):
  1. **Channel Rack** — step sequencer for all 16 channels.
  2. **Piano Roll** — notes, velocity, arpeggiator and MIDI CC lanes.
  3. **Playlist** — arrangement, audio clips, markers/sections.
  4. **Mixer** — channel strips, buses, sends, meters.
  5. **Audio / Recording** — arm, record, takes and comping, clip edit.
  6. **Automation** — parameter and MIDI CC automation lanes.
  7. **Mastering** — master chain, loudness/metering, export presets.
  8. **Browser / Project / Settings** — templates, examples, project
     info and all settings.
- **Settings** — categories for Audio (output/input device, buffer),
  MIDI (input device, channel, velocity), Editing (snap/quantize,
  scale), Appearance (theme/accent, zoom), Project (autosave, default
  template/tempo), and Export (format, sample rate, bit depth).
  Settings persist between runs.

## What's inside (v3)

- **16 channels** — Kick, Snare, Hat, Clap, **808** (tuned 808-style
  kick/bass synth), **Perc** (synthesized percussion), Bass, Lead, Pad,
  Pluck, Piano, **E.Piano** (electric piano), **Multi** (layered
  multi-oscillator synth), Sampler (your own WAV/AIFF/FLAC-verbatim
  sample, pitched from a root note), and 2 Audio tracks. Drums are
  fully synthesized — no samples needed.
- **Channel Rack / Step Sequencer** — 4 patterns (A–D), 64 steps each
  (4 bars of 16ths), per-step velocity (right-click = accent), swing.
- **Piano Roll** — notes for the melodic channels, scale highlighting
  (major/minor/dorian/pentatonic), piano-key preview, mouse-wheel pitch
  scroll, **arpeggiator** (up/down/up-down/random, rate, gate, octave
  range), and **MIDI CC lanes** (draw/record controller automation such
  as mod wheel, sustain and filter CC).
- **Playlist / Timeline** — 32-bar arrangement; each bar cell picks
  which pattern (A–D) that channel plays, or off. **Markers/sections**
  name and jump to song parts (intro/verse/chorus…). Pattern mode loops
  one pattern; loop range, tempo map (BPM changes per bar) and
  automation lanes (master volume, reverb/delay mix, filter cutoff,
  distortion, widener, plus CC).
- **Mixer** — per-channel volume/pan/mute/solo/arm, reverb + delay
  sends, routing to Master / Bus A / Bus B, level meters, master volume.
- **Effects** (all original DSP) — 3-band EQ, compressor, noise gate,
  **de-esser** (tames harsh "s" sounds on vocals), resonant filter,
  distortion + saturation, chorus, flanger, phaser, stereo widener,
  pitch shifter, feedback delay, Schroeder reverb, soft-clip limiter.
- **Audio recording + editing** — record from the default input
  (`waveIn`) onto the Audio tracks, multiple takes per track with
  per-bar comping, and clip editing in the Playlist/Audio workspace:
  trim, split, move/duplicate, fade in/out, reverse, normalize and
  gain. (No time-stretch — see limits.)
- **MIDI** — first MIDI-in device auto-opens; notes play the selected
  instrument and record into the Piano Roll when Record is on, CC
  included. Computer keyboard plays too (see shortcuts). MIDI file
  import/export included.
- **Import** — WAV / AIFF audio, MIDI, and FLAC files written by
  AURVSTUDIO/AURVWave itself (verbatim frames, see limits). Samples
  load into the Sampler or Audio tracks.
- **Export** — WAV / AIFF (16/24-bit, mono/stereo, sample-rate choice),
  FLAC (verbatim), MIDI, and per-channel stems; export Song or Pattern,
  any bar range. `Ctrl+E`.
- **Projects** — `.aurv` text project files (`Ctrl+S` / `Ctrl+O`), takes
  and sampler audio embedded, **v1/v2 projects still load**. Built-in
  templates: Demo (Am–F–C–G, 128 BPM, loads by default), Empty, EDM,
  LoFi, Piano Ballad — see `examples/README.txt`.
- **Offline AI assistant** — deterministic rule/statistical generators
  (no cloud, no fake "AI" claims): chords, melody, beat and bassline
  generation in pop/EDM/lofi/cinematic styles respecting the project
  scale/tempo, smart quantize (grid + scale snap), auto-mix and
  auto-master with a plain-language explanation of what changed.
  Full-song generation lays out patterns + playlist for you to edit.
- **Transport** — Play/Pause, Stop, BPM, Song/Pattern, Record,
  metronome, markers, loop.

Full walkthrough: `docs/USER_GUIDE.md`. Logo: `docs/LOGO.md`. JUCE
status/migration: `docs/JUCE.md`.

## Keyboard shortcuts

| Keys | Action |
|---|---|
| `Space` | Play / pause |
| `Tab` | Cycle the 8 workspaces |
| `X` | Open Mixer |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New / Open / Save project |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+E` | Export audio |
| `A W S E D F T G Y H U J K` | Play notes (piano layout, selected channel) |
| `Z` / `X` (while playing notes) | Octave down / up |
| Mouse wheel (Piano Roll) | Scroll pitch |
| Right-click step (Channel Rack) | Accent velocity |

Menus also show their shortcuts; if a key differs in the build you have,
the menu label is the truth.

## Build from source

Packaging build (Linux, zig 0.13 cross-compile — app + installer + zips):

```sh
./build.sh            # or ZIG=/path/to/zig ./build.sh
```

This compiles `src/app/main.cpp src/ui/ui.cpp src/audio/engine.cpp
src/dsp/effects.cpp src/io/io.cpp src/ai/ai.cpp`, embeds the exe into
`dist/AURVSTUDIO-Setup.exe` (via a generated `installer/payload.h`,
deleted afterwards), packs `dist/AURVSTUDIO-Portable.zip` and
`dist/AURVSTUDIO-Source.zip` (source zip excludes `dist/` and
`payload.h`), verifies both exes are Windows x86-64 PE files and both
zips are intact, and prints SHA-256 sums. Old `dist/AURVWave*` (v2)
files are left untouched. If sources are missing it stops with a clear
list instead of a compiler error dump.

CMake build (MinGW-w64, or zig via the toolchain file):

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake
cmake --build build                 # -> dist/AURVSTUDIO.exe
(cd build && cpack -G ZIP)          # optional CPack portable zip
# zig instead of MinGW: add -DZIG_EXECUTABLE=/path/to/zig at configure time
```

Black-logo icon + version info (3.0.0.0, ProductName `AURVSTUDIO`) come
from `resources/aurv.rc` / `resources/aurv.ico` (compiled with `zig rc`
/ windres; `build.sh` warns and continues without them if resource
compilation ever fails). Regenerate the logo with
`python3 resources/generate_logo.py` (needs Pillow).

### JUCE

AURVSTUDIO is **C++17 + CMake and JUCE-ready, not JUCE-based yet**: JUCE
is not installed in this build environment and cross-compiling JUCE for
Windows with zig/MinGW is not a supported configuration, so v3 ships
the native Win32 engine. CMake has an `AURV_USE_JUCE` option (default
`OFF`); turning it `ON` on a Windows/MSVC build with JUCE installed (or
`-DAURV_FETCH_JUCE=ON` to download it) links the JUCE audio/DSP/GUI
modules as a migration scaffold, and stops with a clear message if JUCE
is missing. Module mapping (engine → `juce_audio_devices`, FX →
`juce_dsp`, VST3 hosting → `juce_audio_processors`, UI →
`juce_gui_basics`, …) and the step-by-step migration path are in
`docs/JUCE.md`.

## Honest limits vs FL Studio / Logic Pro / Cubase / ProWave

This is a compact original DAW core, **not** a clone and not
feature-equal:

- **No VST3/VST/AU plugins** — built-in synth/drums/sampler only, no
  preset library. (VST3 hosting is the main thing the planned JUCE
  migration unlocks; see `docs/JUCE.md`.)
- **Not JUCE-based yet** — JUCE-ready CMake scaffold only
  (`AURV_USE_JUCE`, default off); JUCE isn't installed here and can't be
  zig-cross-compiled for Windows in this build, so no JUCE code runs in
  v3.
- **No ASIO** — playback uses Windows `waveOut`, recording `waveIn`
  (default devices); expect normal Windows audio latency, not
  pro-interface latency.
- **No MP3/OGG codec** — MP3/OGG import/export is not supported (the
  app says so instead of failing silently); export WAV/AIFF and convert
  with another tool if you need MP3.
- **FLAC is verbatim-frame only** — AURVSTUDIO writes valid FLAC using
  uncompressed (verbatim) frames and reads those back; it does not
  decode normally-compressed FLAC files from other tools, and its FLAC
  files are about as large as WAV.
- Fixed structure: 16 channels, 4 patterns × 64 steps, 32 playlist
  bars, one piano-roll note set per pattern; audio editing has no
  time-stretch/warping, no plugin delay compensation, no surround.
- Unsigned exe (SmartScreen warning), Windows 10/11 64-bit only.
- **Untested on Windows** so far: cross-compiled and PE-verified on
  Linux; first real launch/audio/MIDI/recording test still pending.

FL/Logic/Cubase are decades of professional development; AURVSTUDIO
gives the core loop — sequence drums (incl. 808/Perc), write melodies
and arps in the piano roll, arrange with markers, record and edit
audio, mix with FX (incl. de-esser), play/record MIDI + CC, export
WAV/stems — in one small exe.
