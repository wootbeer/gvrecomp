"""Draws the app icon: a great domed hood filling the top half, two small
swept wing-fins on its crown, thin limbs splaying down from under it (the
outer pair ending as rifle barrels), and between them a small girl in a
bell-shaped dress. Red-orange with a dark outline; details cut out as gaps.

    python tools/make_icon.py        writes icons/app.png, icons/app.ico and
                                     the Android launcher images

Our own drawing (paths below), so the icon carries nothing from the game.
Needs Pillow.
"""
import os
from PIL import Image, ImageChops, ImageDraw, ImageFilter

S = 1024                                    # drawing size; scaled down after
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icons")


def bezier(p0, p1, p2, p3, n=24):
    pts = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        pts.append((u**3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t**3 * p3[0],
                    u**3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t**3 * p3[1]))
    return pts


def path(cmds):
    """M x y / L x y / C x1 y1 x2 y2 x y, as a flat list, to a polygon."""
    pts, cur, i = [], None, 0
    while i < len(cmds):
        c = cmds[i]
        if c in ("M", "L"):
            cur = (cmds[i + 1], cmds[i + 2])
            pts.append(cur)
            i += 3
        elif c == "C":
            p1, p2, p3 = (cmds[i + 1], cmds[i + 2]), (cmds[i + 3], cmds[i + 4]), (cmds[i + 5], cmds[i + 6])
            pts += bezier(cur, p1, p2, p3)
            cur = p3
            i += 7
        else:
            raise ValueError(c)
    return pts


# Coordinates on a 1024 square, facing us. Left-hand pieces; the right
# ones are their mirror images.
# The dome's left half, with a notch cut at its crest.
DOME = ["M", 470, 150,                       # the notch's left corner
        "C", 330, 160, 205, 250, 165, 380,   # the dome's curve
        "C", 150, 430, 150, 490, 162, 540,   # its side, drooping like a hood
        "C", 230, 520, 300, 480, 380, 470,   # the underside, arching up
        "C", 430, 465, 480, 464, 512, 464,
        "L", 512, 200,                       # up the middle to the notch's floor
        "L", 488, 200,
        "L", 470, 150]
# A small swept wing-fin rising from the dome's crown.
FIN = ["M", 410, 172, "L", 300, 40, "L", 372, 108, "L", 290, 86,
       "L", 362, 150, "L", 300, 140, "L", 380, 186, "L", 410, 172]
# The outer limb: from the hood's lower corner, splaying down and out,
# ending as a rifle barrel.
LIMB_OUT = ["M", 168, 548, "L", 210, 528,
            "L", 150, 800,                    # the limb
            "L", 122, 935, "L", 106, 932,     # the barrel
            "L", 118, 795, "L", 168, 548]
# The inner limb: from under the dome, down and out, a pointed foot.
LIMB_IN = ["M", 322, 486, "L", 364, 478, "L", 268, 860, "L", 244, 890,
           "L", 240, 860, "L", 322, 486]
# The girl: a round head and a bell-shaped dress.
GIRL = ["M", 512, 540,
        "C", 485, 540, 470, 560, 470, 584,   # head
        "C", 470, 607, 485, 622, 500, 626,
        "L", 498, 640,                       # neck
        "C", 470, 644, 452, 656, 448, 678,   # shoulders
        "C", 440, 760, 418, 830, 392, 900,   # the bell
        "L", 512, 906,
        "L", 512, 540]


def mirror(cmds):
    out = []
    i = 0
    while i < len(cmds):
        c = cmds[i]
        n = 2 if c in ("M", "L") else 6
        vals = cmds[i + 1:i + 1 + n]
        out.append(c)
        for k in range(0, n, 2):
            out += [1024 - vals[k], vals[k + 1]]
        i += 1 + n
    return out


def shape(cmds, fit=1.0, dy=0):
    return [(512 + (x - 512) * fit, 512 + (y - 512) * fit + dy) for x, y in path(cmds)]


def mask(pieces, fit, dy):
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    for p in pieces:
        d.polygon(shape(p, fit, dy), fill=255)
    return m


RED = (232, 78, 36)              # the figure
RED_LIGHT = (250, 130, 64)        # lighter at the top
OUTLINE = (38, 12, 8, 255)


def emblem(fit):
    """The figure in red-orange, its details cut out as gaps, with a dark
    outline, transparent around it, on the 1024 square."""
    parts = [mask([p, mirror(p)], fit, 0) for p in (FIN, DOME, LIMB_OUT, LIMB_IN, GIRL)]
    # Parts laid on each other, each cutting a gap around the next.
    shape_ = parts[0]
    for part in parts[1:]:
        shape_ = ImageChops.subtract(shape_, part.filter(ImageFilter.MaxFilter(15)))
        shape_ = ImageChops.lighter(shape_, part)
    # The colour: red-orange, lighter towards the top.
    grad = Image.linear_gradient("L").resize((S, S))
    colour = Image.composite(Image.new("RGBA", (S, S), RED + (255,)),
                             Image.new("RGBA", (S, S), RED_LIGHT + (255,)), grad)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    outline = parts[0]
    for part in parts[1:]:
        outline = ImageChops.lighter(outline, part)
    img.paste(OUTLINE, (0, 0), outline.filter(ImageFilter.MaxFilter(13)))
    img.paste(colour, (0, 0), shape_)
    return img


def draw(size_px):
    return emblem(1.0).resize((size_px, size_px), Image.LANCZOS)


def android(res):
    """Android: the adaptive icon's foreground (432 px, the emblem inside the
    middle 66 % the launcher keeps; the background is a colour) and the
    pre-8.0 icon (144 px, the figure alone)."""
    fg = emblem(0.64).resize((432, 432), Image.LANCZOS)
    fg.save(os.path.join(res, "drawable-nodpi", "ic_launcher_foreground.png"))
    draw(144).save(os.path.join(res, "mipmap-xxhdpi", "ic_launcher.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    big = draw(256)
    big.save(os.path.join(OUT, "app.png"))
    big.save(os.path.join(OUT, "app.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    android(os.path.join(os.path.dirname(OUT), "android", "app", "src", "main", "res"))


if __name__ == "__main__":
    main()
