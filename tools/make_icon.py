"""Draws the app icon: the letters GV as neon tubes, white-hot with a light
blue glow, mounted on a weathered, rusted iron plate with corner bolts.

    python tools/make_icon.py        writes icons/app.png, icons/app.ico and
                                     the Android launcher images

Our own drawing (paths and noise below), so the icon carries nothing from
the game. Needs Pillow.
"""
import math
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter

S = 1024                                    # drawing size; scaled down after
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icons")

GLOW = (110, 200, 255)                      # the neon's light blue
TUBE = (200, 238, 255)                      # the tube's own colour
CORE = (255, 255, 255)                      # white-hot middle


def letters(fit):
    """The sign as a tube bender would make it: one continuous tube, bent
    with radiused corners (glass will not take a sharp one), lit along the
    letters and painted black (blocked out) where it crosses from the V to
    the G. Returns the lit runs, the blocked-out run and the two electrode
    ends (point, direction out of the tube), on the 1024 square scaled about
    its middle by `fit`."""
    def p(x, y):
        return 512 + (x - 512) * fit, 512 + (y - 512) * fit

    def arc(cx, cy, r, a0, a1, n=10):
        return [p(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
                  cy - r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]

    def bezier(p0, c, p1, n=12):
        return [p((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * c[0] + t * t * p1[0],
                  (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * c[1] + t * t * p1[1])
                for t in (i / n for i in range(n + 1))]

    # The V, from its electrode at the top right, down to a rounded point
    # and up the left stroke.
    vr, vb, vl = (825, 322), (700, 702), (575, 322)
    k = 0.16                                     # how far up the strokes the bend starts
    v = [p(*vr)]
    v += bezier((vb[0] + (vr[0] - vb[0]) * k, vb[1] + (vr[1] - vb[1]) * k), (vb[0], vb[1] + 6),
                (vb[0] + (vl[0] - vb[0]) * k, vb[1] + (vl[1] - vb[1]) * k))
    v += [p(*vl)]
    # The crossover: from the V's top, bent over and down into the G's top
    # bar, painted black.
    cross = bezier(vl, (558, 268), (528, 286), 8) + bezier((528, 286), (500, 300), (488, 322), 8)
    # The G, squared off: along the top from the right, down the left side,
    # along the bottom, up the right side to the middle, then in as the
    # crossbar to its electrode. Bends of a wide radius, as glass needs.
    x0, x1, y0, y1, rc = 160, 500, 322, 702, 72
    ym, xbar, rb = 526, 372, 40                  # crossbar height, inner end, its bend
    g = [p(488, y0)]
    g += arc(x0 + rc, y0 + rc, rc, 90, 180)      # top left
    g += arc(x0 + rc, y1 - rc, rc, 180, 270)     # bottom left
    g += arc(x1 - rc, y1 - rc, rc, 270, 360)     # bottom right
    g += arc(x1 - rb, ym + rb, rb, 0, 90)        # up the right side, bent in
    g += [p(xbar, ym)]
    ends = [(v[0], (125 / 400, -380 / 400)),     # the V's electrode, on up out of the stroke
            (g[-1], (-1.0, 0.0))]                # the G's, on in out of the crossbar
    return [v, g], cross, ends


def tube_mask(lines, width):
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    for line in lines:
        d.line(line, fill=255, width=int(width), joint="curve")
        for x, y in (line[0], line[-1]):          # rounded tube ends
            d.ellipse((x - width / 2, y - width / 2, x + width / 2, y + width / 2), fill=255)
    return m


def neon(fit, glow_scale=1.0):
    """The sign: glow, the blocked-out crossover, the electrodes and the lit
    tubes, transparent around them."""
    lines, cross, ends = letters(fit)
    w = 44 * fit
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    tube = tube_mask(lines, w)
    for blur, strength in ((60, 0.55), (28, 0.7), (12, 0.9)):   # the glow, wide to tight
        g = tube.filter(ImageFilter.GaussianBlur(blur * fit * glow_scale)).point(lambda v: min(255, v * strength * 1.6))
        img.paste(GLOW + (255,), (0, 0), g)
    # the crossover: glass painted black, a faint highlight along it
    img.paste((30, 28, 30, 255), (0, 0), tube_mask([cross], w))
    img.paste((88, 92, 104, 255), (0, 0), tube_mask([[(x - 6 * fit, y - 6 * fit) for x, y in cross]], w * 0.18))
    # the electrodes: a wider glass housing, a metal band, a dark cap
    d = ImageDraw.Draw(img)
    for (x, y), (dx, dy) in ends:
        a = (x + dx * 14 * fit, y + dy * 14 * fit)
        b = (x + dx * 60 * fit, y + dy * 60 * fit)
        d.line((a, b), fill=(96, 102, 116, 255), width=int(w * 1.3))
        d.ellipse((b[0] - w * 0.65, b[1] - w * 0.65, b[0] + w * 0.65, b[1] + w * 0.65), fill=(40, 40, 46, 255))
        band = (x + dx * 22 * fit, y + dy * 22 * fit)
        d.line((band, (band[0] + dx * 8 * fit, band[1] + dy * 8 * fit)), fill=(170, 150, 110, 255), width=int(w * 1.4))
    img.paste(TUBE + (255,), (0, 0), tube)
    img.paste(CORE + (255,), (0, 0), tube_mask(lines, w * 0.45).filter(ImageFilter.GaussianBlur(3 * fit)))
    return img


def brackets(fit):
    """The glass supports: small dark clips where the tube is held off the
    plate."""
    lines, _, _ = letters(fit)
    m = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(m)
    v, g = lines
    for x, y in (g[len(g) // 6], g[len(g) // 2], g[len(g) * 4 // 5], v[len(v) // 5], v[len(v) * 4 // 5]):
        d.rectangle((x - 10 * fit, y - 22 * fit, x + 10 * fit, y + 22 * fit), fill=(40, 34, 30, 255))
    return m


def plate():
    """A weathered iron plate: dark metal, grain, rust patches and streaks,
    a bevelled edge and four bolts."""
    rnd = random.Random(7)                       # the same plate every run
    box = (40, 40, S - 40, S - 40)
    shape = Image.new("L", (S, S), 0)
    ImageDraw.Draw(shape).rounded_rectangle(box, radius=120, fill=255)

    base = Image.new("RGB", (S, S), (46, 40, 38))
    # grain: noise, stretched sideways like rolled metal
    grain = Image.effect_noise((S // 8, S), 40).resize((S, S), Image.BICUBIC)
    base = Image.blend(base, Image.merge("RGB", (grain, grain, grain)), 0.12)
    # rust: blotches of brown and orange, soft
    rust = Image.new("L", (S, S), 0)
    rd = ImageDraw.Draw(rust)
    for _ in range(70):
        x, y, r = rnd.randint(40, S - 40), rnd.randint(40, S - 40), rnd.randint(20, 120)
        rd.ellipse((x - r, y - r * 0.7, x + r, y + r * 0.7), fill=rnd.randint(60, 160))
    # streaks running down from the bolts and the top edge
    for _ in range(26):
        x = rnd.randint(70, S - 70)
        y0 = rnd.choice((90, 110, rnd.randint(80, 300)))
        rd.line((x, y0, x + rnd.randint(-6, 6), y0 + rnd.randint(120, 520)), fill=rnd.randint(70, 140),
                width=rnd.randint(4, 14))
    rust = rust.filter(ImageFilter.GaussianBlur(14))
    speckle = Image.effect_noise((S, S), 90).point(lambda v: 255 if v > 200 else 0).filter(ImageFilter.GaussianBlur(1.2))
    rust = ImageChops.lighter(rust, ImageChops.multiply(speckle, rust.point(lambda v: min(255, v * 2))))
    base.paste((122, 58, 28), (0, 0), rust.point(lambda v: v * 0.75))
    base.paste((168, 86, 38), (0, 0), rust.point(lambda v: max(0, v - 90) * 1.6))

    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(base, (0, 0), shape)
    d = ImageDraw.Draw(img)
    # bevel: a light top-left edge, a dark bottom-right one
    d.rounded_rectangle(box, radius=120, outline=(92, 82, 76, 255), width=10)
    d.rounded_rectangle((box[0] + 10, box[1] + 10, box[2] - 10, box[3] - 10), radius=110,
                        outline=(24, 20, 18, 255), width=6)
    # vignette, darker towards the edges
    vig = Image.new("L", (S, S), 0)
    ImageDraw.Draw(vig).rounded_rectangle((150, 150, S - 150, S - 150), radius=200, fill=255)
    vig = ImageChops.invert(vig.filter(ImageFilter.GaussianBlur(120)))
    img.paste((10, 8, 8, 255), (0, 0), ImageChops.multiply(vig.point(lambda v: v * 0.7), shape))
    # bolts
    for x, y in ((120, 120), (S - 120, 120), (120, S - 120), (S - 120, S - 120)):
        d.ellipse((x - 30, y - 30, x + 30, y + 30), fill=(70, 60, 54, 255), outline=(20, 16, 14, 255), width=5)
        d.ellipse((x - 18, y - 22, x + 10, y + 4), fill=(110, 96, 86, 255))
        d.line((x - 18, y + 14, x + 18, y - 14), fill=(28, 22, 20, 255), width=6)
    return img


def draw(size_px):
    img = plate()
    fit = 0.86
    # the glow lights the plate around the letters
    light = neon(fit, glow_scale=2.2).getchannel("A").point(lambda v: v * 0.35)
    shape = img.getchannel("A")
    img.paste((140, 200, 235, 255), (0, 0), ImageChops.multiply(light, shape))
    img.alpha_composite(brackets(fit))
    img.alpha_composite(neon(fit))
    return img.resize((size_px, size_px), Image.LANCZOS)


def android(res):
    """Android: the adaptive icon's foreground (432 px, the lit letters inside
    the middle 66 % the launcher keeps; the background is a dark colour) and
    the pre-8.0 icon (144 px, the whole plate)."""
    fg = neon(0.62).resize((432, 432), Image.LANCZOS)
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
