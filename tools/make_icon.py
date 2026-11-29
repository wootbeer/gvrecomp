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
    """The two letters as centre lines (lists of points), on the 1024
    square, scaled about its middle by `fit`."""
    def p(x, y):
        return 512 + (x - 512) * fit, 512 + (y - 512) * fit

    # G: an arc from the upper right, over the top and round the left to
    # just below the middle on the right, then up and in as the crossbar.
    cx, cy, r = 335, 512, 190
    g = []
    for i in range(0, 61):
        a = math.radians(40 + 300 * i / 60)    # 40 deg round to 340 deg
        g.append(p(cx + r * math.cos(a), cy - r * math.sin(a)))
    end = g[-1]
    g += [p(cx + r * math.cos(math.radians(340)), 520), p(cx + 45, 520)]
    # V: two strokes meeting at the bottom.
    v = [p(575, 322), p(700, 702), p(825, 322)]
    return [g, v], end


def tube_mask(lines, width):
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    for line in lines:
        d.line(line, fill=255, width=int(width), joint="curve")
        for x, y in (line[0], line[-1]):          # rounded tube ends
            d.ellipse((x - width / 2, y - width / 2, x + width / 2, y + width / 2), fill=255)
    return m


def neon(fit, glow_scale=1.0):
    """The lit tubes and their glow, transparent around them."""
    lines, _ = letters(fit)
    w = 44 * fit
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    tube = tube_mask(lines, w)
    for blur, strength in ((60, 0.55), (28, 0.7), (12, 0.9)):   # the glow, wide to tight
        g = tube.filter(ImageFilter.GaussianBlur(blur * fit * glow_scale)).point(lambda v: min(255, v * strength * 1.6))
        img.paste(GLOW + (255,), (0, 0), g)
    img.paste(TUBE + (255,), (0, 0), tube)
    img.paste(CORE + (255,), (0, 0), tube_mask(lines, w * 0.45).filter(ImageFilter.GaussianBlur(3 * fit)))
    return img


def brackets(fit):
    """Small dark tube clips where the letters are held to the plate."""
    lines, _ = letters(fit)
    m = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(m)
    g, v = lines
    for x, y in (g[8], g[30], g[52], v[0], v[2], v[1]):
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
