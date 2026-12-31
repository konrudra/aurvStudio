AURVSTUDIO 3.0 - example projects
==================================

Demo projects are built into the app as templates, so this folder does
not need to ship binary project files:

  1. Start AURVSTUDIO (a demo song, "AURV Demo - Am F C G", 128 BPM,
     loads by default).
  2. Open the template picker / New Project (Ctrl+N) and choose one of:
       - Demo          Am-F-C-G progression, drums + bass + pad + lead
       - Empty         blank project, 120 BPM
       - EDM           132 BPM four-on-the-floor starter (try the 808
                       and Perc channels, arpeggiator and markers)
       - LoFi          82 BPM, swing, warm filtered chords
       - Piano Ballad  72 BPM piano + E.Piano + pad starter
  3. Press Space to play, then make it yours. Tab cycles the
     8 workspaces (Channel Rack, Piano Roll, Playlist, Mixer,
     Audio/Recording, Automation, Mastering, Browser/Project/Settings).

Example .aurv files in this folder (demo/edm/lofi/piano-ballad/
ai-edm-song/empty) can be opened with Ctrl+O, by dragging a file onto
the AURVSTUDIO window, or from the command line:

    AURVSTUDIO.exe my-song.aurv

Compatibility: .aurv projects saved by AURVWave v1 and v2 still load in
AURVSTUDIO v3. Saving from v3 writes the v3 format, so keep a copy of
an old project file if you still need to open it in AURVWave 2.0.

To keep an example (or your own version of a template) as a file, use
File > Save (Ctrl+S) and save it as a .aurv project - for example into
this examples folder. Projects are plain-text .aurv files; recorded
takes and sampler audio are embedded in the file, so a saved project
is self-contained.
