# Draws logo.png and the button of the pause menu: python tools/logo.py
import math
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).parent.parent
S = 4  # drawn bigger and made smaller, for smooth edges


def gradient(n, a, b):
    g = Image.new("L", (256, 256))
    g.putdata([(x + y) // 2 for y in range(256) for x in range(256)])
    return Image.composite(Image.new("RGB", (n, n), b), Image.new("RGB", (n, n), a), g.resize((n, n)))


def logo(size, round_button=False):
    n = size * S
    u = n / 100
    shape = Image.new("L", (n, n))
    d = ImageDraw.Draw(shape)
    d.ellipse((2 * u, 2 * u, 98 * u, 98 * u), fill=255) if round_button else d.rounded_rectangle((3 * u, 3 * u, 97 * u, 97 * u), 22 * u, fill=255)
    out = Image.new("RGBA", (n, n))
    out.paste(Image.new("RGB", (n, n), (255, 255, 255) if round_button else (38, 20, 48)), mask=shape)
    inner = shape.filter(ImageFilter.MinFilter(3)).resize((int(n * .93), int(n * .93)))
    face = Image.new("L", (n, n))
    face.paste(inner, ((n - inner.width) // 2,) * 2)
    out.paste(gradient(n, (255, 120, 178), (112, 74, 226)), mask=face)
    # a softer light in the upper half
    light = Image.new("L", (n, n))
    ImageDraw.Draw(light).ellipse((-30 * u, -70 * u, 130 * u, 46 * u), fill=46)
    out.paste(Image.new("RGB", (n, n), (255, 255, 255)), mask=ImageChops.multiply(light, face))

    art = Image.new("RGBA", (n, n))

    def draw(f):  # with a shadow below it
        m = Image.new("L", (n, n))
        f(ImageDraw.Draw(m))
        shadow = ImageChops.offset(m, 0, int(2.2 * u)).filter(ImageFilter.GaussianBlur(1.6 * u))
        art.alpha_composite(Image.merge("RGBA", [Image.new("L", (n, n), c) for c in (40, 12, 60)] + [shadow.point(lambda v: v * 150 // 255)]))
        return m

    # the curve of a pen tool with its handles, and a block, a spike and an orb on it
    p = [(20, 72), (24, 10), (76, 96), (80, 30)]
    at = lambda t: tuple(sum(c * q[i] for c, q in zip(((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3), p)) * u for i in (0, 1))

    def curve(d):
        for k in range(401):
            x, y = at(k / 400)
            d.ellipse((x - 2.6 * u, y - 2.6 * u, x + 2.6 * u, y + 2.6 * u), fill=255)
    art.paste(Image.new("RGB", (n, n), (255, 255, 255)), mask=draw(curve))
    square = lambda x, y, r: lambda d: d.rounded_rectangle(((x - r) * u, (y - r) * u, (x + r) * u, (y + r) * u), 2 * u, fill=255)
    art.paste(Image.new("RGB", (n, n), (255, 255, 255)), mask=draw(square(20, 72, 9)))
    art.paste(Image.new("RGB", (n, n), (112, 74, 226)), mask=mask(n, square(20, 72, 5)))
    spike = lambda s: lambda d: d.polygon([(50 * u, (50 - 15 * s) * u), ((50 + 14 * s) * u, (50 + 10 * s) * u), ((50 - 14 * s) * u, (50 + 10 * s) * u)], fill=255)
    art.paste(Image.new("RGB", (n, n), (255, 255, 255)), mask=draw(spike(1)))
    art.paste(Image.new("RGB", (n, n), (232, 78, 150)), mask=mask(n, spike(.6)))
    orb = lambda r: lambda d: d.ellipse(((80 - r) * u, (30 - r) * u, (80 + r) * u, (30 + r) * u), fill=255)
    art.paste(Image.new("RGB", (n, n), (255, 255, 255)), mask=draw(orb(10)))
    art.paste(Image.new("RGB", (n, n), (255, 208, 80)), mask=mask(n, orb(6.4)))
    small = int(n * (.8 if round_button else 1))  # a circle has no corners
    art = art.resize((small, small), Image.LANCZOS)
    out.alpha_composite(art, ((n - small) // 2,) * 2)
    return out.resize((size, size), Image.LANCZOS)


def mask(n, f):
    m = Image.new("L", (n, n))
    f(ImageDraw.Draw(m))
    return m


if __name__ == "__main__":
    logo(336).save(ROOT / "logo.png")
    logo(166, True).save(ROOT / "resources/be-button.png")
