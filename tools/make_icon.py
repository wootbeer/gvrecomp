"""Draws the app icon: one great swept wing with a Victorian sci-fi pistol
laid across it (a long ribbed barrel with brass cooling rings, a brass
drum, a heavy frame, a wooden grip), on a dark round badge with a brass
rim.

    python tools/make_icon.py        writes icons/app.png, icons/app.ico and
                                     the Android launcher images

Our own drawing (paths below), so the icon carries nothing from the game.
Needs Pillow.
"""
import math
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


# Coordinates on a 1024 square. The left wing; the right one is its mirror.
WING = ["M", 500, 560,                       # root, at the V's point
        "C", 430, 470, 300, 340, 120, 250,   # leading edge, swept up and out
        "C", 175, 330, 210, 385, 235, 420,   # first feather step
        "L", 175, 425,
        "C", 230, 480, 265, 510, 300, 540,   # second step
        "L", 245, 560,
        "C", 330, 600, 410, 610, 470, 615,   # trailing edge back to the root
        "L", 500, 560]
STEEL = (190, 200, 214, 255)
STEEL_DARK = (120, 130, 148, 255)
BRASS = (222, 168, 78, 255)
BRASS_DARK = (150, 104, 40, 255)
WOOD = (120, 66, 38, 255)
INK = (16, 18, 34, 255)


def gun_layer():
    """The pistol on its own transparent 1024 square, muzzle to the right,
    tilted up a little, lying across the wings' middle."""
    L = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(L)
    ox, oy = 470, 500                     # the frame's middle

    def r(x0, y0, x1, y1, fill):
        d.rectangle((ox + x0, oy + y0, ox + x1, oy + y1), fill=fill)

    # grip, raked back
    d.polygon([(ox - 150, oy + 26), (ox - 88, oy + 26), (ox - 104, oy + 150),
               (ox - 132, oy + 168), (ox - 178, oy + 156), (ox - 170, oy + 120)], fill=WOOD)
    d.line([(ox - 140, oy + 60), (ox - 120, oy + 140)], fill=(90, 48, 26, 255), width=8)
    # trigger guard
    d.arc((ox - 96, oy + 10, ox - 40, oy + 70), 0, 180, fill=STEEL_DARK, width=10)
    # under-barrel tube
    r(-40, 6, 250, 26, STEEL_DARK)
    # barrel
    r(-60, -32, 300, 4, STEEL)
    r(-60, -32, 300, -24, (225, 232, 240, 255))           # its highlight
    # cooling rings
    for x in (40, 95, 150, 205):
        r(x, -44, x + 18, 14, BRASS)
    # muzzle
    r(290, -44, 336, 14, BRASS)
    r(326, -26, 342, -4, INK)                             # the bore
    # frame, with a hammer spur
    d.rounded_rectangle((ox - 168, oy - 48, ox - 40, oy + 34), radius=18, fill=STEEL)
    d.polygon([(ox - 160, oy - 44), (ox - 196, oy - 74), (ox - 182, oy - 40)], fill=STEEL_DARK)
    # the drum
    d.ellipse((ox - 140, oy - 58, ox - 58, oy + 24), fill=BRASS)
    d.ellipse((ox - 124, oy - 42, ox - 74, oy + 8), fill=BRASS_DARK)
    d.ellipse((ox - 108, oy - 26, ox - 90, oy - 8), fill=BRASS)
    L = L.rotate(14, resample=Image.BICUBIC, center=(ox, oy))
    # dark outline under it, to lift it off the wings
    a = L.getchannel("A").point(lambda v: 255 if v > 40 else 0)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(INK, (0, 0), a.filter(ImageFilter.MaxFilter(15)))
    out.alpha_composite(L)
    return out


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


# The wing: six primaries fanning up and back from a root under the
# pistol's frame, longest at the top, with a layer of coverts over their
# bases. Angles in degrees (0 = right, -90 = up), lengths on the 1024 square.
WING_ROOT = (540, 560)
FEATHERS = [(-118, 560, 44), (-127, 535, 44), (-136, 505, 42),
            (-145, 470, 40), (-154, 430, 38), (-163, 385, 36), (-172, 335, 34)]
COVERTS = (-130, 280, 110)


def feather(angle, length, width, fit):
    """A long feather: narrow at the root, full width most of its length,
    then a rounded point."""
    a = math.radians(angle)
    ux, uy = math.cos(a), math.sin(a)          # along the feather
    px, py = -uy, ux                           # across it
    rx, ry = WING_ROOT
    pts = []
    for t, w in ((0.0, 0.2), (0.25, 0.5), (0.78, 0.5), (0.9, 0.42), (0.97, 0.25), (1.0, 0.0),
                 (0.97, -0.25), (0.9, -0.42), (0.78, -0.5), (0.25, -0.5), (0.0, -0.2)):
        x = rx + ux * length * t + px * width * w * 2
        y = ry + uy * length * t + py * width * w * 2
        pts.append((512 + (x - 512) * fit, 512 + (y - 512) * fit))
    return pts


def emblem(fit):
    """The wing and the pistol, transparent around them, on the 1024 square."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    pale, edge = (225, 245, 255, 255), (16, 18, 34, 255)
    whole = Image.new("L", (S, S), 0)
    layers = []
    for spec in FEATHERS + [COVERTS]:
        m = Image.new("L", (S, S), 0)
        ImageDraw.Draw(m).polygon(feather(*spec, fit), fill=255)
        layers.append(m)
        whole = ImageChops.lighter(whole, m)
    img.paste((60, 200, 255, 255), (0, 0), whole.filter(ImageFilter.GaussianBlur(22)).point(lambda v: v * 0.7))
    for m in layers:                           # each over the last, with a dark edge
        img.paste(edge, (0, 0), m.filter(ImageFilter.MaxFilter(9)))
        img.paste(pale, (0, 0), m)
    g = gun_layer()
    n = int(S * fit)
    g = g.resize((n, n), Image.LANCZOS)
    img.alpha_composite(g, ((S - n) // 2, (S - n) // 2))
    return img


def draw(size_px):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse((24, 24, S - 24, S - 24), fill=(16, 18, 34, 255))
    d.ellipse((24, 24, S - 24, S - 24), outline=(185, 140, 70, 255), width=22)      # brass rim
    d.ellipse((60, 60, S - 60, S - 60), outline=(95, 75, 45, 255), width=6)
    em = emblem(0.86)
    img.alpha_composite(em)
    return img.resize((size_px, size_px), Image.LANCZOS)


def android(res):
    """Android: the adaptive icon's foreground (432 px, the emblem inside the
    middle 66 % the launcher keeps; the background is a colour) and the
    pre-8.0 icon (144 px, the whole badge)."""
    fg = emblem(0.62).resize((432, 432), Image.LANCZOS)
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
