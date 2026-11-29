"""Draws the app icon: an iron-maiden Valkyrie in red-orange with a dark
outline. A great hooded arch with rigid wing-fins at its shoulders runs
down on each side as a long arm ending in a rifle barrel; inside it stands
the maiden, a visored head over a rigid bell-shaped dress. Details are cut
out as gaps.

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


# Coordinates on a 1024 square, the figure facing us. Left-hand pieces;
# the right ones are their mirror images.
# The hood's left half: an arch from the crest, down the side as a long arm
# that narrows to a rifle barrel at the bottom.
HOOD = ["M", 512, 96,
        "L", 494, 118,                              # crest
        "C", 380, 125, 285, 200, 262, 320,          # outer curve of the hood
        "C", 250, 380, 250, 440, 256, 500,          # shoulder, down the side
        "L", 262, 640,                              # the arm
        "L", 250, 660, "L", 252, 700,               # the fist
        "L", 268, 708,
        "L", 266, 928, "L", 286, 928,               # the barrel, down
        "L", 290, 708,
        "L", 304, 700, "L", 306, 662, "L", 298, 640,
        "L", 304, 505,                              # inner side of the arm, up
        "C", 302, 420, 312, 330, 350, 262,          # inner curve of the hood
        "C", 395, 192, 450, 168, 512, 165,
        "L", 512, 96]
# A rigid wing-fin at the hood's shoulder, swept up and out.
FIN = ["M", 300, 220, "L", 150, 120, "L", 228, 228, "L", 132, 205,
       "L", 236, 285, "L", 268, 290, "L", 300, 220]
# The maiden inside: head, collar, and a bell-shaped dress.
MAIDEN = ["M", 512, 228,
          "C", 472, 228, 450, 258, 452, 296,        # head
          "C", 454, 330, 474, 352, 494, 358,
          "L", 492, 378,                            # neck
          "C", 455, 384, 425, 395, 410, 420,        # shoulders, small
          "C", 404, 440, 410, 460, 420, 470,
          "C", 432, 560, 420, 650, 380, 760,        # the bell
          "C", 360, 815, 350, 850, 352, 872,
          "L", 512, 880,
          "L", 512, 228]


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
    """The Valkyrie in red-orange, her details cut out as gaps, with a dark
    outline, transparent around her, on the 1024 square."""
    def at(x, y):
        return 512 + (x - 512) * fit, 512 + (y - 512) * fit
    fins = mask([FIN, mirror(FIN)], fit, 0)
    hood = mask([HOOD, mirror(HOOD)], fit, 0)
    maiden = mask([MAIDEN, mirror(MAIDEN)], fit, 0)
    # Parts laid on each other, each cutting a gap around the next.
    shape_ = fins
    for part, gap in ((hood, 15), (maiden, 19)):
        shape_ = ImageChops.subtract(shape_, part.filter(ImageFilter.MaxFilter(gap)))
        shape_ = ImageChops.lighter(shape_, part)
    # Cut details: her visor, the collar line, the dress's centre seam and
    # a band at the waist; a seam down the middle of the hood's crest.
    det = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(det)
    d.rectangle((*at(462, 288), *at(562, 306)), fill=255)            # visor
    d.rectangle((*at(418, 400), *at(606, 410)), fill=255)            # collar
    d.rectangle((*at(507, 420), *at(517, 880)), fill=255)            # centre seam
    d.rectangle((*at(420, 520), *at(604, 534)), fill=255)            # waist band
    shape_ = ImageChops.subtract(shape_, ImageChops.multiply(det, maiden))
    # The colour: red-orange, lighter towards the top.
    grad = Image.linear_gradient("L").resize((S, S))
    colour = Image.composite(Image.new("RGBA", (S, S), RED + (255,)),
                             Image.new("RGBA", (S, S), RED_LIGHT + (255,)), grad)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    outline = ImageChops.lighter(ImageChops.lighter(fins, hood), maiden)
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
