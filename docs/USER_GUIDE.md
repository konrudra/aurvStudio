# AURVSTUDIO 3.0 — User Guide

![AURVSTUDIO black logo](../resources/aurvstudio-logo-black-256.png)

AURVSTUDIO is a small native Windows DAW by Rudra (successor to
AURVWave 2.0): sequence drums in the Channel Rack, write melodies in
the Piano Roll, arrange in the Playlist, record and edit audio, mix,
master, and export — all in one exe with a black logo. This guide
covers the whole workflow. For install options and honest limits, see
`README.md`.

## 1. Install / first run

- **Installer:** run `AURVSTUDIO-Setup.exe`, click **Install**. It
  installs to `%LOCALAPPDATA%\AURVSTUDIO` (per-user, no admin), adds
  Desktop and Start Menu shortcuts (`AURVSTUDIO.lnk`), and can launch
  the app straight away. Uninstall from Windows Settings → Apps →
  AURVSTUDIO 3.0, or run `Uninstall.exe` in the install folder. Silent
  install: `AURVSTUDIO-Setup.exe /S`; silent uninstall:
  `Uninstall.exe --uninstall /S`. Your saved `.aurv` projects are never
  deleted by uninstalling, and an old AURVWave 2.0 install is left
  alone.
- **Portable:** unzip `AURVSTUDIO-Portable.zip` and double-click
  `AURVSTUDIO.exe`. Nothing is installed; delete the folder to remove
  it.
- The exe is unsigned, so SmartScreen may show a warning the first
  time: *More info → Run anyway*.

On first launch the **Demo** template loads (Am–F–C–G, 128 BPM) so you
can press `Space` and hear something immediately. **`.aurv` projects
saved in AURVWave v1/v2 open in v3** (`Ctrl+O`, drag onto the window,
or `AURVSTUDIO.exe song.aurv`).

## 2. Menus and toolbar

- **File** — New (template picker), Open, Save, Save As, Import
  (audio/MIDI), Export (`Ctrl+E`), recent projects, Exit.
- **Edit** — Undo/Redo (`Ctrl+Z`/`Ctrl+Y`), cut/copy/paste/duplicate/
  delete for notes, steps and clips, quantize, select all.
- **View** — jump to any of the 8 workspaces, zoom in/out.
- **Transport** — Play/Pause (`Space`), Stop, Record, metronome, loop
  on/off and loop range, Song/Pattern mode, tempo.
- **Track/Channel** — select, rename, mute/solo/arm, routing
  (Master/Bus A/Bus B), clear pattern/channel.
- **Tools** — audio clip editing (trim/split/fade/reverse/normalize),
  arpeggiator settings, smart quantize.
- **AI** — offline generators: chords, melody, beat, bassline, full
  song, auto-mix, auto-master (each explains what it changed; no cloud).
- **Settings** — opens the settings categories (section 9).
- **Help** — this guide, shortcuts, about/version.

The **toolbar** under the menus has the transport buttons, BPM, time
signature, Song/Pattern switch, loop and metronome toggles, master
volume/meter, and the 8 workspace tabs. Disabled controls are greyed
out rather than silently doing nothing.

## 3. The 8 workspaces

Press `Tab` to cycle workspaces, or click the tabs.

### 1. Channel Rack (step sequencer)
- 16 channels: Kick, Snare, Hat, Clap, **808**, **Perc**, Bass, Lead,
  Pad, Pluck, Piano, **E.Piano**, **Multi**, Sampler, Audio 1, Audio 2.
- Each pattern (A–D, switch at the top) has 64 steps = 4 bars of 16th
  notes. Click a step to toggle it; **right-click** sets an accent
  velocity. Drums, 808 and Perc are synthesized — no samples needed.
- Per channel you can set waveform (melodic channels), volume, pan,
  filter cutoff, and reverb/delay sends (also in the Mixer).

### 2. Piano Roll
- For Bass/Lead/Pad/Pluck/Piano/E.Piano/Multi/Sampler: click to add a
  note, click a note to remove it, drag to move/resize. Notes belong
  to the current pattern.
- The piano keys on the left preview pitches; the mouse wheel scrolls
  the pitch range. Scale highlighting (root + major/minor/dorian/
  pentatonic) shades notes that fit the chosen scale.
- **Arpeggiator:** turn it on for the selected channel and pick a
  pattern (up / down / up-down / random), rate, gate length and octave
  range; held/written chords are played as an arp.
- **MIDI CC lanes:** below the notes, draw or record controller
  automation (e.g. CC1 mod wheel, CC64 sustain, filter CC) per
  pattern; CC is saved in the project and exported to MIDI.
- Play notes live with a MIDI keyboard (first MIDI-in device opens
  automatically) or the computer keyboard: `A W S E D F T G Y H U J K`
  (white/black keys), `Z` octave down. With **Record** on and playback
  running, played notes and CC are written into the Piano Roll.

### 3. Playlist (arrangement)
- 32 bars across, one lane per channel. Click a bar cell to choose
  which pattern (A–D) that channel plays in that bar, or off. Audio
  lanes show recorded/imported clips instead.
- **Markers/sections:** add named markers (Intro, Verse, Chorus…) on
  the ruler; click a marker to jump playback there, and use markers to
  set the loop/export range.
- **Song mode** plays the arrangement; **Pattern mode** loops the
  current pattern so you can edit it. Set a loop range to repeat a
  section.
- **Tempo map:** BPM can change at chosen bars. **Swing** shuffles the
  16th notes.

### 4. Mixer (`X`)
- Per channel: volume, pan, mute, solo, arm (for recording),
  reverb/delay sends, and routing to Master, Bus A or Bus B. Level
  meters show peaks; watch the master meter and keep it out of
  constant red — the limiter is a safety net, not a mixing strategy.

### 5. Audio / Recording
- Arm an Audio track, choose the start bar, press **Record** + Play
  (section 6). Takes, per-bar comping and clip editing live here and
  on the Playlist audio lanes.

### 6. Automation
- Lanes that move master volume, reverb mix, delay mix, filter cutoff,
  distortion, stereo widener and MIDI CC over the song. Click to add
  points, drag to shape, right-click to delete a point.

### 7. Mastering
- Master chain (EQ → compressor → de-esser where needed → widener →
  limiter), master meter/loudness readout, auto-master, and export
  presets. Master gently: fix balance in the Mixer first.

### 8. Browser / Project / Settings
- Templates and example projects, project info (name, tempo, scale,
  length), recent files, and all settings categories (section 9).

## 4. Sounds: synth, 808/Perc, E.Piano/Multi, sampler, audio

- **Drums + 808 + Perc:** fully synthesized kick/snare/hat/clap, a
  tuned 808 kick/bass (play it from the Piano Roll for pitched 808
  lines), and synthesized percussion hits.
- **Synth channels** (Bass/Lead/Pad/Pluck/Piano): sine/saw/square/
  triangle oscillators with ADSR envelope and a per-voice low-pass
  filter. Pad is detuned for width.
- **E.Piano:** electric-piano voice for chords/keys. **Multi:** layered
  multi-oscillator synth for thick leads/pads. Change waveform/cutoff
  per channel in the Rack.
- **Sampler:** load a WAV/AIFF sample (or an AURVSTUDIO/AURVWave-written
  FLAC), set its root note, then play it from the Piano Roll /
  keyboard / MIDI at any pitch.
- **Audio 1 / Audio 2:** import WAV/AIFF files as clips, or record.

## 5. Recording and editing audio

1. Arm an Audio track (Mixer or Rack) and choose the bar to start from.
2. Press **Record** and Play; AURVSTUDIO captures the default Windows
   input device (`waveIn`) — check Windows Sound settings / Settings →
   Audio if the wrong mic is used. There is no ASIO support, so expect
   ordinary Windows latency; record to the metronome and nudge clips if
   needed.
3. Stop to keep the take. Record again for another take; per-bar
   comping lets you pick which take plays in each bar.
4. **Edit clips** (Playlist or Audio workspace, Tools menu): trim the
   edges, split at the playhead, move/duplicate, fade in/out, reverse,
   normalize, and adjust clip gain. There is no time-stretch/warping.

## 6. Effects

Built-in, original DSP: 3-band EQ, compressor, noise gate, **de-esser**
(reduces harsh "s"/"sh" sounds — put it on vocal audio tracks before
the compressor), resonant filter, distortion/saturation, chorus,
flanger, phaser, stereo widener, pitch shifter, feedback delay and
Schroeder reverb (fed by the per-channel sends), and a soft-clip
limiter at the end. Start with EQ + a little reverb/delay send; add
the rest to taste. Automation can move several of these over time
(workspace 6).

## 7. Projects and templates

- `Ctrl+S` saves a `.aurv` project (plain text; recorded takes and
  sampler audio are embedded, so the file is self-contained). `Ctrl+O`
  opens one; you can also drag a `.aurv` file onto the window or pass
  it on the command line. **v1 and v2 (AURVWave) projects still load
  in v3**; saving writes the v3 format.
- `Ctrl+N` starts new from a template: **Demo, Empty, EDM, LoFi, Piano
  Ballad**. To keep a template as an example file, save it as `.aurv`
  (see `examples/README.txt`). Autosave (Settings → Project) keeps a
  recovery copy.

## 8. Import / export

- **Import:** WAV and AIFF audio (Sampler/Audio tracks), MIDI files
  (notes + CC into a chosen channel/pattern), and FLAC files written
  by AURVSTUDIO/AURVWave. Compressed FLAC from other tools, MP3 and
  OGG are **not** decoded — the app tells you instead of failing
  silently.
- **Export (`Ctrl+E`):** WAV / AIFF (16/24-bit, mono/stereo,
  sample-rate choice), FLAC (verbatim frames — valid FLAC, but roughly
  WAV-sized), MIDI (notes, CC, tempo, markers), or **stems** (one WAV
  per used channel). Choose Song or Pattern and the bar/marker range.
  For MP3/OGG, export WAV and convert with another tool.

## 9. Settings categories

Open from the Settings menu or workspace 8; changes persist.

- **Audio** — output/input device (default `waveOut`/`waveIn`), buffer
  size, master volume. No ASIO (see limits).
- **MIDI** — input device, channel filter, velocity curve, CC record
  on/off.
- **Editing** — snap/quantize grid, project scale/root, swing default,
  metronome volume/count-in.
- **Appearance** — theme/accent colour, UI zoom, meter style.
- **Project** — autosave interval, default template/tempo, author name
  written into exports.
- **Export** — default format, sample rate, bit depth, stems folder.

## 10. Keyboard shortcuts

| Keys | Action |
|---|---|
| `Space` | Play / pause |
| `Tab` | Cycle the 8 workspaces |
| `X` | Open Mixer |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New / Open / Save project |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+E` | Export audio |
| `A W S E D F T G Y H U J K` | Play notes (selected channel) |
| `Z` | Octave down |
| Mouse wheel (Piano Roll) | Scroll pitch |
| Right-click step (Channel Rack) | Accent velocity |

## 11. Troubleshooting

- **No sound:** check the Windows output device and volume;
  AURVSTUDIO uses the default `waveOut` device (Settings → Audio).
  Make sure the master/channel isn't muted and Song/Pattern mode
  matches what you arranged.
- **MIDI keyboard not playing:** connect it before starting
  AURVSTUDIO (the first MIDI-in device is opened at launch), then
  select a melodic channel.
- **Recording silent/wrong mic:** set the default input in Windows
  Sound settings; arm the Audio track before pressing Record.
- **Harsh vocals:** add the de-esser on that audio channel and lower
  its threshold until the "s" sounds sit down.
- **SmartScreen warning:** expected for an unsigned exe — *More info →
  Run anyway*.
- **MP3/OGG won't import:** by design (no MP3/OGG codec); convert to
  WAV first. Same for compressed FLAC from other tools.
- **Old project won't open:** v1/v2 `.aurv` files should load; if one
  doesn't, keep the original file untouched and report it — do not
  re-save over it from another tool.
- **Installer says "no payload embedded":** that setup file was built
  incorrectly; rebuild with `build.sh` or use the portable zip.

## 12. Honest limits

No VST3/VST/AU plugins, not JUCE-based yet (JUCE-ready scaffold only —
see `docs/JUCE.md`), no ASIO, no MP3/OGG codec, FLAC is verbatim-frame
only, fixed 16 channels / 4 patterns / 32 bars, no audio
time-stretch, unsigned exe, Windows 10/11 64-bit only, and v3 was
cross-compiled on Linux and **not yet tested on a real Windows PC** —
please report first-launch, audio, MIDI and recording results so they
can be fixed.
