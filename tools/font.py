# Draws the font of the Studio as a .fnt from any copy of Inter: python tools/font.py path/to/Inter.woff2
import os, sys
from PIL import Image, ImageDraw, ImageFont
OUT = os.path.join(os.path.dirname(__file__), '..', 'resources', 'geostudio', 'font')
CHARS = [*range(32, 127), *(c for c in range(160, 384) if c not in (173, 329)), *map(ord, '–—‘’“”•…←↑→↓−×')]
SIZE = 10  # points
def make(name, weight, scale, suffix):
    size = SIZE * scale
    font = ImageFont.truetype(sys.argv[1], size)
    font.set_variation_by_axes([14, weight])
    up, down = font.getmetrics()
    wide = {1: 256, 2: 512, 4: 1024}[scale]
    sheet = Image.new('L', (wide, wide))
    x = y = tall = 0
    rows = []
    for c in CHARS:
        l, t, r, b = font.getbbox(chr(c))
        w, h = max(r - l, 0), max(b - t, 0)
        if x + w + 4 > wide: x, y, tall = 0, y + tall + 4, 0
        if w and h: ImageDraw.Draw(sheet).text((x + 2 - l, y + 2 - t), chr(c), 255, font)
        rows.append(f'char id={c} x={x} y={y} width={w + 4} height={h + 4} xoffset={l - 2} yoffset={t - 2} xadvance={round(font.getlength(chr(c)))} page=0 chnl=0')
        x, tall = x + w + 4, max(tall, h)
    assert y + tall + 4 <= wide, (name, suffix, y + tall)
    Image.merge('LA', (Image.new('L', sheet.size, 255), sheet)).convert('RGBA').save(f'{OUT}/{name}{suffix}.png', optimize=True)
    with open(f'{OUT}/{name}{suffix}.fnt', 'w', newline='\n') as f:
        f.write(f'info face="Inter" size={size} bold=0 italic=0 charset="" unicode=1 stretchH=100 smooth=1 aa=1 padding=0,0,0,0 spacing=0,0\n'
                f'common lineHeight={up + down} base={up} scaleW={wide} scaleH={wide} pages=1 packed=0\npage id=0 file="{name}{suffix}.png"\n'
                f'chars count={len(rows)}\n' + '\n'.join(rows) + '\nkernings count=0\n')
    print(name + suffix, y + tall, 'of', wide)
for name, weight in (('studio', 500), ('studio-bold', 680)):
    for scale, suffix in ((1, ''), (2, '-hd'), (4, '-uhd')): make(name, weight, scale, suffix)
