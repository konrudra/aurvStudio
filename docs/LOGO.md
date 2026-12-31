# AURVSTUDIO black logo

![AURVSTUDIO black logo](../resources/aurvstudio-logo-black.svg)

The AURVSTUDIO logo is original artwork made for this project: a
**black circle** (silver outline) on a **pure-black** background,
holding **three nested curved white/silver sound-wave arcs** that rise
to a shared apex and fall to two feet, forming an **"A"**-like mark,
with a small white dot beneath the inner arc. It has a
streaming/music feel, but it does not copy Spotify's or any other
product's logo, trademark, colour, or arc arrangement — the geometry,
orientation and letterform are distinct and original to AURVSTUDIO.

## Files

| File | Size | Use |
|---|---|---|
| `resources/aurvstudio-logo-black.png` | 512×512 PNG | README, docs, release pages |
| `resources/aurvstudio-logo-black-256.png` | 256×256 PNG | Portable zip, smaller placements |
| `resources/aurvstudio-logo-black.svg` | Vector (512 viewBox) | README header, GitHub, scaling |
| `resources/aurv.ico` | 16/32/48/64/128/256 ICO | Windows exe/installer icon (via `resources/aurv.rc`) |
| `resources/generate_logo.py` | Python + Pillow | Regenerates all of the above |

## Regenerate

```sh
python3 resources/generate_logo.py   # needs Pillow: pip install pillow
```

The script draws the circle and arcs at 4× size and downscales
(Lanczos) for clean edges, and writes the SVG from the same geometry,
so the PNG, SVG and ICO always match. Edit the arc geometry or colours
there — do not hand-edit the PNG/ICO/SVG.

## Usage notes

- Keep the black background: the logo is designed as white/silver on
  black, including at 16×16 in the taskbar/Explorer.
- The exe icon and version info (ProductName `AURVSTUDIO`, version
  3.0.0.0) come from `resources/aurv.rc`; rebuild with `./build.sh`
  after regenerating the icon.
- Licence: same as the project, GPL-3.0-or-later (see `LICENSE`).
