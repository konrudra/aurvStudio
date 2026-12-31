#!/usr/bin/env python3
"""Generate the original AURVSTUDIO black logo (no external assets).

Design: a black circle on a pure-black background, outlined in silver,
containing three nested curved white/silver sound-wave arcs. The arcs
rise to a shared apex and fall to two feet, so together they form an
"A"-like mark. This gives a streaming/music vibe while remaining an
original, distinct logo -- it does not copy Spotify's or any other
product's trademark, geometry, colour, or arc arrangement.

Drawn at 4x and downscaled for clean edges.

Outputs (next to this script):
  aurvstudio-logo-black.png       512x512
  aurvstudio-logo-black-256.png   256x256
  aurvstudio-logo-black.svg       vector version (same geometry)
  aurv.ico                        16/32/48/64/128/256 multi-size icon

Requires Pillow (PIL). Usage: python3 resources/generate_logo.py
"""
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SS = 4  # supersampling factor
SIZE = 512 * SS

# Geometry in 512-space. Three nested "A" arcs: (half-width, apex-y,
# foot-y, stroke-width, colour). Outer arc is brightest/largest.
ARCS = [
    (150, 128, 386, 34, (255, 255, 255)),   # white
    (112, 196, 386, 30, (216, 222, 229)),   # light silver
    (74, 264, 386, 26, (158, 166, 176)),    # mid silver
]
CIRCLE = (36, 36, 476, 476)  # black disc, silver outline
CENTER_X = 256


def arc_points(half_w, apex_y, foot_y, steps=72):
    """Points along one curved A arc: left foot -> apex -> right foot.

    Each leg is a quadratic Bezier bowed slightly outward, so the mark
    reads as curved sound-wave arcs rather than straight letter strokes.
    """
    pts = []
    left = (CENTER_X - half_w, foot_y)
    apex = (CENTER_X, apex_y)
    right = (CENTER_X + half_w, foot_y)
    # Control points bow the legs outward/upward for a wave feel.
    lc = (CENTER_X - half_w * 0.92, apex_y + (foot_y - apex_y) * 0.42)
    rc = (CENTER_X + half_w * 0.92, apex_y + (foot_y - apex_y) * 0.42)
    for i in range(steps + 1):
        t = i / steps
        if t <= 0.5:
            u = t * 2
            p0, pc, p1 = left, lc, apex
        else:
            u = (t - 0.5) * 2
            p0, pc, p1 = apex, rc, right
        x = (1 - u) ** 2 * p0[0] + 2 * (1 - u) * u * pc[0] + u ** 2 * p1[0]
        y = (1 - u) ** 2 * p0[1] + 2 * (1 - u) * u * pc[1] + u ** 2 * p1[1]
        pts.append((x, y))
    return pts


def draw_logo(size=SIZE):
    img = Image.new("RGB", (size, size), (0, 0, 0))  # pure black bg
    d = ImageDraw.Draw(img)
    s = size / 512.0

    # Black disc with a silver outline so it reads on the black ground
    # (and stays visible at 16x16 in the taskbar/Explorer).
    box = [c * s for c in CIRCLE]
    d.ellipse(box, fill=(0, 0, 0), outline=(196, 203, 212),
              width=max(2, round(7 * s)))
    inner = [(CIRCLE[0] + 14) * s, (CIRCLE[1] + 14) * s,
             (CIRCLE[2] - 14) * s, (CIRCLE[3] - 14) * s]
    d.ellipse(inner, outline=(52, 58, 66), width=max(1, round(3 * s)))

    for half_w, apex_y, foot_y, width, colour in ARCS:
        pts = [(x * s, y * s) for x, y in arc_points(half_w, apex_y, foot_y)]
        w = max(2, round(width * s))
        d.line(pts, fill=colour, width=w, joint="curve")
        # Stamp round joints along the path: smooth curve, round caps
        # at both feet and a smooth round apex, no segment seams.
        r = w / 2
        for cx, cy in pts:
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=colour)

    # Small silver dot under the apex gap: the "playhead" of the A,
    # centred between the inner arc's feet.
    r = 13 * s
    cx, cy = CENTER_X * s, 386 * s
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 255, 255))
    return img


def svg_text():
    paths = []
    for half_w, apex_y, foot_y, width, colour in ARCS:
        pts = arc_points(half_w, apex_y, foot_y, steps=36)
        d = "M " + " L ".join("%.1f %.1f" % p for p in pts)
        paths.append(
            '<path d="%s" fill="none" stroke="#%02x%02x%02x" '
            'stroke-width="%d" stroke-linecap="round" '
            'stroke-linejoin="round"/>' % (d, colour[0], colour[1],
                                           colour[2], width))
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" '
        'width="256" height="256" role="img" '
        'aria-label="AURVSTUDIO black logo">\n'
        '<rect width="512" height="512" fill="#000000"/>\n'
        '<circle cx="256" cy="256" r="220" fill="#000000" '
        'stroke="#c4cbd4" stroke-width="7"/>\n'
        '<circle cx="256" cy="256" r="206" fill="none" '
        'stroke="#343a42" stroke-width="3"/>\n'
        + "\n".join(paths)
        + '\n<circle cx="256" cy="386" r="13" fill="#ffffff"/>\n</svg>\n'
    )


def main():
    master = draw_logo()
    logo512 = master.resize((512, 512), Image.LANCZOS)
    logo256 = master.resize((256, 256), Image.LANCZOS)
    logo512.save(os.path.join(HERE, "aurvstudio-logo-black.png"))
    logo256.save(os.path.join(HERE, "aurvstudio-logo-black-256.png"))
    with open(os.path.join(HERE, "aurvstudio-logo-black.svg"), "w") as f:
        f.write(svg_text())
    logo512.save(os.path.join(HERE, "aurv.ico"), format="ICO",
                 sizes=[(16, 16), (32, 32), (48, 48), (64, 64),
                        (128, 128), (256, 256)])
    print("wrote aurvstudio-logo-black.png (512), "
          "aurvstudio-logo-black-256.png (256), "
          "aurvstudio-logo-black.svg, aurv.ico (16-256)")


if __name__ == "__main__":
    main()
