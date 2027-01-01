# Draws the icons of the Studio: python tools/icons.py
import math, os
from PIL import Image, ImageDraw
S = 24  # of one unit, 32 units a side, shrunk by 8 at the end
OUT = os.path.join(os.path.dirname(__file__), '..', 'resources', 'geostudio')
W = (255, 255, 255, 255); N = (0, 0, 0, 0); H = (255, 255, 255, 110)

class Pen:
    def __init__(s): s.i = Image.new('RGBA', (32 * S, 32 * S), (255, 255, 255, 0)); s.d = ImageDraw.Draw(s.i)
    def p(s, pts): return [(x * S, y * S) for x, y in pts]
    def line(s, pts, w=2.4, c=W, close=False):
        q = s.p(pts + ([pts[0]] if close else []))
        s.d.line(q, fill=c, width=int(w * S), joint='curve')
        for x, y in q: r = w * S / 2; s.d.ellipse([x - r, y - r, x + r, y + r], fill=c)
    def poly(s, pts, c=W): s.d.polygon(s.p(pts), fill=c)
    def dot(s, x, y, r, c=W): s.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=c)
    def ring(s, x, y, r, w=2.4, c=W): s.dot(x, y, r + w / 2, c); s.dot(x, y, r - w / 2, N)
    def oval(s, x0, y0, x1, y1, c=W): s.d.ellipse([x0 * S, y0 * S, x1 * S, y1 * S], fill=c)
    def box(s, x0, y0, x1, y1, r=1.5, c=W): s.d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], r * S, fill=c)
    def frame(s, x0, y0, x1, y1, r=2, w=2.4, c=W): s.box(x0, y0, x1, y1, r, c); s.box(x0 + w, y0 + w, x1 - w, y1 - w, max(r - w / 2, 0.3), N)
    def turn(s, a): s.i = s.i.rotate(a, Image.BICUBIC, center=(16 * S, 16 * S)); s.d = ImageDraw.Draw(s.i)
def arc(x, y, r, a, b, n=40): return [(x + r * math.cos(math.radians(a + (b - a) * i / n)), y + r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]
icons = {}
def icon(f): icons[f.__name__.replace('_', '-')] = f; return f
@icon
def move(p):
    p.line([(16, 4), (16, 28)]); p.line([(4, 16), (28, 16)])
    for a in range(4):
        c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][a]
        p.poly([(16 + 14.5 * c, 16 + 14.5 * s), (16 + 9 * c - 4.5 * s, 16 + 9 * s + 4.5 * c), (16 + 9 * c + 4.5 * s, 16 + 9 * s - 4.5 * c)])
@icon
def brush(p):
    p.box(14, 1.5, 18, 15, 2); p.box(12.5, 13.5, 19.5, 18, 1)
    p.poly([(12, 19), (20, 19), (21, 24), (16, 31.5), (11, 24)]); p.turn(-45)
@icon
def eraser(p): p.box(10, 3, 22, 29, 2.5); p.box(12.2, 5.2, 19.8, 17, 1, N); p.turn(-45)
@icon
def bucket(p):
    p.poly([(5, 17), (15, 7), (26, 18), (16, 28)]); p.poly([(9.5, 17), (15, 11.4), (20.8, 17)], N); p.line([(15, 7), (10.5, 2.8)], 2)
    p.dot(28, 26, 2.7); p.poly([(25.5, 25), (28, 19.5), (30.5, 25)])
@icon
def gradient(p):
    for i in range(24): p.d.rectangle([(4 + i) * S, 6 * S, (5 + i) * S, 26 * S], fill=(255, 255, 255, int(255 - 235 * i / 23)))
    p2 = Pen(); p2.frame(3, 5, 29, 27, 2.5, 2); p.i = Image.alpha_composite(p.i, p2.i)
@icon
def wand(p):
    p.line([(5, 27), (18, 14)], 3.6)
    for x, y, r in [(22.5, 9.5, 7), (10, 7.5, 4), (26.5, 21.5, 4)]: p.poly([(x + (r if i % 2 == 0 else r * .28) * math.cos(math.pi * i / 4 - math.pi / 2), y + (r if i % 2 == 0 else r * .28) * math.sin(math.pi * i / 4 - math.pi / 2)) for i in range(8)])
@icon
def dropper(p):
    p.box(12, 1, 20, 11, 4); p.box(9.5, 10, 22.5, 13.5, 1.5); p.frame(13, 13.5, 19, 27, 1, 2); p.poly([(13, 26), (19, 26), (16, 31)]); p.turn(-45)
@icon
def rect(p): p.frame(4, 7, 28, 25, 1.5, 2.8)
@icon
def ellipse(p): p.oval(3, 6, 29, 26); p.oval(5.8, 8.8, 26.2, 23.2, N)
@icon
def star(p): p.line([(16 + (13 if i % 2 == 0 else 5.8) * math.cos(math.pi * i / 5 - math.pi / 2), 17 + (13 if i % 2 == 0 else 5.8) * math.sin(math.pi * i / 5 - math.pi / 2)) for i in range(10)], 2.4, close=True)
@icon
def line(p): p.line([(6, 26), (26, 6)], 2.8); p.dot(6, 26, 3.4); p.dot(26, 6, 3.4)
@icon
def pen(p):
    p.poly([(16, 2), (24, 14), (20.5, 22), (11.5, 22), (8, 14)]); p.box(11, 23.8, 21, 28.6, 1); p.line([(16, 2), (16, 13)], 1.5, N); p.dot(16, 14, 2.3, N); p.turn(-135)
@icon
def text(p): p.box(5, 5, 27, 8.6, .6); p.box(14.1, 5, 17.9, 27, .6); p.box(5, 5, 8, 11.5, .6); p.box(24, 5, 27, 11.5, .6); p.box(11, 24.4, 21, 27.4, .6)
@icon
def hand(p):
    for x, y in [(10.5, 8), (14.6, 5), (18.7, 6), (22.6, 9.5)]: p.line([(x, y), (x, 18)], 3.3)
    p.box(8.9, 14, 24.2, 27, 5); p.line([(6, 16), (11, 23)], 3.6)
@icon
def eye(p):
    a = arc(16, 24, 15.5, -149, -31); b = arc(16, 8, 15.5, 31, 149); p.line(a + b, 2.2, close=True); p.dot(16, 16, 4.6)
@icon
def eye_off(p): p.line(arc(16, 8, 15.5, 31, 149), 2.2, H); p.line([(9, 24), (7.5, 27)], 2, H); p.line([(16, 25), (16, 28)], 2, H); p.line([(23, 24), (24.5, 27)], 2, H)
@icon
def lock(p): p.line([(10, 15)] + arc(16, 10.5, 6, 180, 360) + [(22, 15)], 2.8); p.box(6.5, 14, 25.5, 28, 2.5); p.dot(16, 20.4, 2, N); p.box(15, 20.5, 17, 24.5, .5, N)
@icon
def unlock(p): p.line([(10, 15)] + arc(16, 9.5, 6, 180, 340), 2.4, H); p.box(6.5, 14, 25.5, 28, 2.5, H)
@icon
def plus(p): p.line([(16, 6), (16, 26)], 3.6); p.line([(6, 16), (26, 16)], 3.6)
@icon
def trash(p): p.box(5, 7, 27, 10, 1); p.box(12, 3.5, 20, 7.5, 1); p.poly([(7.5, 12), (24.5, 12), (23, 29), (9, 29)]); [p.line([(x, 15), (x, 25.5)], 1.6, N) for x in (12.5, 16, 19.5)]
@icon
def up(p): p.line([(7, 20), (16, 11), (25, 20)], 3.6)
@icon
def down(p): p.line([(7, 12), (16, 21), (25, 12)], 3.6)
@icon
def copy(p): p.box(3, 3, 21, 21, 2.5, H); p.box(9.6, 9.6, 29, 29, 2.5, N); p.frame(11, 11, 29, 29, 2.5, 2.6)
@icon
def merge(p): p.line([(16, 3), (16, 18)], 3); p.poly([(9, 14), (23, 14), (16, 22)]); p.box(5, 25, 27, 28.6, 1)
@icon
def glow(p):
    p.dot(16, 16, 6)
    for i in range(8): c, s = math.cos(math.pi * i / 4), math.sin(math.pi * i / 4); p.line([(16 + 9.6 * c, 16 + 9.6 * s), (16 + 13.4 * c, 16 + 13.4 * s)], 2.4)
@icon
def undo(p): p.line([(9, 11), (19, 11)] + arc(19, 18, 7, -90, 90) + [(9, 25)], 3); p.poly([(11.5, 4), (3, 11), (11.5, 18)])
@icon
def redo(p): undo(p); p.i = p.i.transpose(Image.FLIP_LEFT_RIGHT)
@icon
def picture(p): p.frame(3, 5, 29, 27, 2.5, 2.4); p.poly([(6, 24), (13, 14), (18, 20), (21, 17), (26, 24)]); p.dot(21.5, 11.5, 2.4)
@icon
def paste(p): p.frame(5, 5, 27, 29, 2.5, 2.4); p.box(10.5, 2.5, 21.5, 9, 1.5); [p.box(10, y, 22, y + 2, .8) for y in (13.5, 18, 22.5)]
@icon
def vectors(p):
    p.line([(6, 25)] + [((1 - t) ** 3 * 6 + 3 * (1 - t) ** 2 * t * 6 + 3 * (1 - t) * t * t * 26 + t ** 3 * 26, (1 - t) ** 3 * 25 + 3 * (1 - t) ** 2 * t * 4 + 3 * (1 - t) * t * t * 4 + t ** 3 * 25) for t in [i / 30 for i in range(31)]], 2.4)
    p.line([(5, 7), (27, 7)], 1.6); [p.box(x - 2.6, y - 2.6, x + 2.6, y + 2.6, .5) for x, y in ((6, 25), (26, 25), (16, 8))]; p.dot(4.6, 7, 2.2); p.dot(27.4, 7, 2.2)
@icon
def save(p): p.poly([(4, 4), (23, 4), (28, 9), (28, 28), (4, 28)]); p.box(9, 4, 20, 11.5, .6, N); p.box(15.4, 5.2, 18, 10.2, .4); p.box(8, 16.5, 24, 28, .8, N); p.box(10, 19, 22, 21, .5); p.box(10, 23, 22, 25, .5)
@icon
def open(p): p.poly([(3, 6), (12, 6), (15, 9.5), (27, 9.5), (27, 13), (9, 13), (4.6, 25), (3, 25)]); p.poly([(10, 15), (31, 15), (26.5, 27), (5, 27)])
@icon
def new(p): p.line([(6, 4), (19, 4), (26, 11), (26, 28), (6, 28)], 2.4, close=True); p.line([(18.5, 4), (18.5, 11.5), (26, 11.5)], 2)
@icon
def adjust(p):
    for y, x in ((8, 20), (16, 10), (24, 18)): p.line([(4, y), (28, y)], 2.2); p.dot(x, y, 4)
@icon
def mirror(p): p.poly([(13, 7), (13, 25), (3, 25)]); p.line([(19.8, 9.5), (19.8, 24), (27.5, 24)], 2.2, close=True); [p.line([(16, y), (16, y + 2)], 1.6) for y in (3, 8.5, 14, 19.5, 25)]
@icon
def place(p): p.box(3, 20, 10.4, 27.4, 1); p.box(12.3, 20, 19.7, 27.4, 1); p.box(21.6, 20, 29, 27.4, 1); p.line([(16, 3), (16, 13)], 3.2); p.poly([(9.5, 10), (22.5, 10), (16, 17.6)])
@icon
def level(p): p.box(4, 4, 18, 18, 2, H); p.box(12.5, 12.5, 29.5, 29.5, 2.5, N); p.box(14, 14, 28, 28, 2)
@icon
def close(p): p.line([(8, 8), (24, 24)], 3.6); p.line([(24, 8), (8, 24)], 3.6)
@icon
def crop(p): p.line([(9, 2), (9, 23), (30, 23)], 2.8); p.line([(2, 9), (23, 9), (23, 30)], 2.8)
@icon
def flip_x(p): mirror(p)
@icon
def flip_y(p): mirror(p); p.i = p.i.transpose(Image.ROTATE_90)
@icon
def turn(p): p.line(arc(16, 17, 10, -30, 250), 3); p.poly([(19, 11.5), (30, 14), (27.5, 3.5)])
@icon
def pixels(p):
    for x, y, c in ((0, 0, W), (1, 0, H), (2, 0, W), (0, 1, H), (1, 1, W), (2, 1, H), (0, 2, W), (1, 2, H), (2, 2, W)): p.box(4 + x * 8.4, 4 + y * 8.4, 11.6 + x * 8.4, 11.6 + y * 8.4, .8, c)
@icon
def studio(p): # the button in the editor: a pen over a triangle
    p.line([(4, 27), (14, 7), (21, 20)], 2.6); p.line([(4, 27), (15, 27)], 2.6); q = Pen(); q.poly([(16, 4), (21, 12), (21, 27), (11, 27), (11, 12)]); q.box(11, 23, 21, 24.6, .1, N); q.dot(16, 11, 1.4, N); q.turn(-40)
    small = q.i.resize((24 * S, 24 * S), Image.LANCZOS); p.i.alpha_composite(small, (10 * S, 8 * S))
@icon
def help(p): p.line(arc(16, 11, 6.5, 190, 400), 3.2); p.line([(20.9, 15.2), (16, 19), (16, 21.5)], 3.2); p.dot(16, 27.4, 2.1)
@icon
def minus(p): p.line([(7, 16), (25, 16)], 3.4)
@icon
def fit(p):
    for x, y in ((0, 0), (1, 0), (0, 1), (1, 1)):
        q = lambda a, b: (32 - a if x else a, 32 - b if y else b)
        p.line([q(4.5, 12), q(4.5, 4.5), q(12, 4.5)], 2.8)
@icon
def swap(p): p.line([(6, 11), (25, 11)], 2.8); p.line([(7, 21), (26, 21)], 2.8); p.line([(19.5, 5.5), (26, 11), (19.5, 16)], 2.8); p.line([(12.5, 16), (6, 21), (12.5, 26.5)], 2.8)
@icon
def objects(p): p.frame(3.5, 3.5, 17, 17, 2, 2.6); p.box(19.5, 15, 28.5, 24, 2); p.box(8, 20, 16, 28, 2, H)
# parts of the cards, stretched in the middle
def shape(name, size, f):
    from PIL import ImageChops, ImageFilter
    a = f(Image.new('L', (size * 8, size * 8)), ImageFilter, ImageChops)
    a = a.resize((size, size), Image.LANCZOS)
    Image.merge('RGBA', (Image.new('L', a.size, 255),) * 3 + (a,)).save(os.path.join(OUT, f'st-{name}.png'), optimize=True)
def full(i, *_): ImageDraw.Draw(i).rounded_rectangle([0, 0, i.width - 1, i.height - 1], 24 * 8, 255); return i
def corners(i, _, chops): return chops.invert(full(i))
def shadow(i, blur, _): ImageDraw.Draw(i).rounded_rectangle([40 * 8, 40 * 8, i.width - 40 * 8, i.height - 40 * 8], 12 * 8, 255); return i.filter(blur.GaussianBlur(15 * 8))
if __name__ == '__main__':
    made = []
    shape('round', 64, full), shape('corners', 64, corners), shape('shadow', 128, shadow)
    for name, f in icons.items():
        p = Pen(); f(p); i = p.i.resize((96, 96), Image.LANCZOS)
        r, g, b, a = i.split(); i = Image.merge('RGBA', (Image.new('L', a.size, 255),) * 3 + (a,)) # no dark edges
        i.save(os.path.join(OUT, f'st-{name}.png'), optimize=True); made.append((name, i))
    sheet = Image.new('RGB', (12 * 110, (len(made) + 11) // 12 * 125), (34, 32, 46)); d = ImageDraw.Draw(sheet)
    for k, (name, i) in enumerate(made): x, y = k % 12 * 110 + 7, k // 12 * 125 + 5; sheet.paste(i, (x, y), i); d.text((x, y + 100), name, fill=(200, 190, 230))
    sheet.save(os.environ.get('SHEET', 'icons-sheet.png')) if os.environ.get('SHEET') else None
