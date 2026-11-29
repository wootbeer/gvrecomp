"""Draws the app icon: swept jet wings in a V over an orange thrust flame,
on a dark round badge with a brass rim.

    python tools/make_icon.py        writes icons/app.png, icons/app.ico and
                                     the Android launcher images

Our own drawing (paths below), so the icon carries nothing from the game.
Needs Pillow.
"""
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


# Coordinates on a 1024 square. The left wing; the right one is its mirror.
WING = ["M", 500, 560,                       # root, at the V's point
        "C", 430, 470, 300, 340, 120, 250,   # leading edge, swept up and out
        "C", 175, 330, 210, 385, 235, 420,   # first feather step
        "L", 175, 425,
        "C", 230, 480, 265, 510, 300, 540,   # second step
        "L", 245, 560,
        "C", 330, 600, 410, 610, 470, 615,   # trailing edge back to the root
        "L", 500, 560]
FLAME = ["M", 512, 590, "C", 560, 650, 575, 730, 512, 880,
         "C", 449, 730, 464, 650, 512, 590]
CORE = ["M", 512, 620, "C", 540, 670, 545, 720, 512, 800,
        "C", 479, 720, 484, 670, 512, 620]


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


def emblem(fit):
    """The wings and flame, transparent around them, on the 1024 square."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    wings = Image.new("L", (S, S), 0)
    wd = ImageDraw.Draw(wings)
    for w in (WING, mirror(WING)):
        wd.polygon(shape(w, fit, -40 * fit), fill=255)
    flame = Image.new("L", (S, S), 0)
    ImageDraw.Draw(flame).polygon(shape(FLAME, fit, -40 * fit), fill=255)
    core = Image.new("L", (S, S), 0)
    ImageDraw.Draw(core).polygon(shape(CORE, fit, -40 * fit), fill=255)
    # glows first, so the shapes read on the dark badge
    img.paste((255, 120, 30, 255), (0, 0), flame.filter(ImageFilter.GaussianBlur(26)).point(lambda v: v * 0.8))
    img.paste((60, 200, 255, 255), (0, 0), wings.filter(ImageFilter.GaussianBlur(18)).point(lambda v: v * 0.7))
    img.paste((255, 140, 40, 255), (0, 0), flame)
    img.paste((255, 235, 170, 255), (0, 0), core)
    img.paste((225, 245, 255, 255), (0, 0), wings)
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
