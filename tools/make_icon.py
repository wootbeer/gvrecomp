"""Draws the app icon: the silhouette of a woman in a long dress, a pistol
in each outstretched hand, with great feathered wings behind her: a flat
white emblem on a red-orange disc with a white rim, its details cut out in
the disc's red.

    python tools/make_icon.py        writes icons/app.png, icons/app.ico and
                                     the Android launcher images

Our own drawing (paths below), so the icon carries nothing from the game.
Needs Pillow.
"""
import math
import os
from PIL import Image, ImageDraw, ImageFilter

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
WING = ["M", 468, 330,                        # root, behind the shoulder blade
        "C", 420, 230, 300, 120, 140, 60,     # leading edge, high and out
        "C", 175, 110, 195, 150, 200, 185,
        "L", 120, 160,                        # primaries, each tip a step down
        "C", 160, 215, 185, 245, 195, 270,
        "L", 110, 260,
        "C", 150, 310, 180, 340, 200, 360,
        "L", 125, 370,
        "C", 175, 410, 215, 430, 245, 445,
        "L", 185, 475,
        "C", 260, 500, 330, 505, 390, 495,
        "C", 430, 470, 455, 430, 470, 400,    # trailing edge back to the body
        "L", 468, 330]
# The body's left half, from the crown down to the hem's middle.
HALF = ["M", 512, 140,
        "C", 492, 140, 482, 155, 484, 172,    # hair bun
        "C", 462, 182, 455, 210, 460, 235,    # head
        "C", 465, 262, 482, 280, 497, 286,
        "L", 495, 305,                        # neck
        "C", 465, 310, 440, 316, 425, 330,    # shoulder
        "L", 300, 388,                        # top of the arm, out and down
        "L", 282, 392,                        # the fist
        "L", 280, 422,
        "L", 302, 424,
        "L", 432, 376,                        # under the arm, back in
        "C", 445, 400, 462, 430, 474, 455,    # bodice
        "C", 478, 465, 478, 472, 474, 480,    # waist
        "C", 450, 540, 385, 640, 300, 760,    # skirt, flaring
        "C", 270, 805, 255, 835, 262, 858,
        "C", 300, 872, 340, 852, 382, 868,    # ruffled hem
        "C", 420, 882, 455, 860, 490, 874,
        "C", 500, 878, 506, 876, 512, 874,
        "L", 512, 140]
# A pistol, in its own frame: the hand at the origin, the muzzle out along
# -x, the grip down and back. Placed in the left fist, muzzle a little up.
PISTOL_LOCAL = [(18, -16), (-150, -16), (-156, -22), (-162, -16), (-168, -16),   # slide, front sight
                (-168, 6), (-40, 6), (-36, 20), (-20, 22), (-14, 6),             # barrel, trigger guard
                (-6, 6), (8, 66), (34, 62), (24, 6), (18, -16)]                  # grip
GUN_AT, GUN_TURN = (292, 404), 0.22


def pistol():
    c, s_ = math.cos(GUN_TURN), math.sin(GUN_TURN)
    pts = [(GUN_AT[0] + x * c - y * s_, GUN_AT[1] + x * s_ + y * c) for x, y in PISTOL_LOCAL]
    cmds = ["M", *pts[0]]
    for p in pts[1:]:
        cmds += ["L", *p]
    return cmds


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


RED = (226, 72, 34, 255)          # the disc
RED_LIGHT = (246, 120, 60, 255)   # its middle
WHITE = (252, 250, 246, 255)


def emblem(fit, cut=RED):
    """The figure, her pistols and wings in white, the lines between them cut
    in `cut`, transparent around them, on the 1024 square."""
    dy = 30 * fit
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    wings = mask([WING, mirror(WING)], fit, dy)
    body = mask([HALF, mirror(HALF)], fit, dy)
    guns = mask([pistol(), mirror(pistol())], fit, dy)
    img.paste(WHITE, (0, 0), wings)
    img.paste(cut, (0, 0), body.filter(ImageFilter.MaxFilter(17)))      # wings apart from her
    img.paste(WHITE, (0, 0), body)
    img.paste(cut, (0, 0), guns.filter(ImageFilter.MaxFilter(13)))      # pistols apart from her arms
    img.paste(WHITE, (0, 0), guns)
    # the waist sash: a band cut across the dress
    sash = Image.new("L", (S, S), 0)
    y = 512 + (478 - 512) * fit + dy
    ImageDraw.Draw(sash).rectangle((0, y - 9 * fit, S, y + 9 * fit), fill=255)
    img.paste(cut, (0, 0), Image.composite(sash, Image.new("L", (S, S), 0), body))
    return img


def disc():
    """The red-orange disc, lighter in the middle, with a white rim."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    glow = Image.new("L", (S, S), 0)
    ImageDraw.Draw(glow).ellipse((262, 262, S - 262, S - 262), fill=255)
    base = Image.new("RGBA", (S, S), RED)
    base.paste(RED_LIGHT, (0, 0), glow.filter(ImageFilter.GaussianBlur(160)))
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).ellipse((24, 24, S - 24, S - 24), fill=255)
    img.paste(base, (0, 0), m)
    d = ImageDraw.Draw(img)
    d.ellipse((24, 24, S - 24, S - 24), outline=WHITE, width=30)          # white rim
    d.ellipse((70, 70, S - 70, S - 70), outline=(150, 40, 20, 255), width=6)
    return img


def draw(size_px):
    img = disc()
    img.alpha_composite(emblem(0.86))
    return img.resize((size_px, size_px), Image.LANCZOS)


def android(res):
    """Android: the adaptive icon's foreground (432 px, the emblem inside the
    middle 66 % the launcher keeps; the background is a colour) and the
    pre-8.0 icon (144 px, the whole badge)."""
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
