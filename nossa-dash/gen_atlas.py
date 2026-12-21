# Gera atlas.h: fonte Inter (OFL), cantos, sombra e ícones, só o canal alfa. Rodar no container xsdk-ui.
import glob
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W = H = 1024
atlas = Image.new('L', (W, H), 0)
x = y = shelf = 1

def place(img):
    global x, y, shelf
    w, h = img.size
    if x + w + 2 > W:
        x, y, shelf = 1, y + shelf + 2, 0
    assert y + h < H, 'atlas cheio'
    atlas.paste(img, (x, y))
    pos = (x, y, w, h)
    x += w + 2
    shelf = max(shelf, h)
    return pos

chars = [chr(c) for c in range(32, 127)] + [chr(c) for c in range(160, 256)] + ['…', '—', '•']
path = lambda name: glob.glob('/usr/share/fonts/**/Inter-%s.otf' % name, recursive=True)[0]
fonts = [('SMALL', 'Medium', 15), ('BODY', 'Medium', 18), ('BOLD', 'SemiBold', 18),
         ('TITLE', 'Bold', 30), ('NAME', 'Medium', 24)]
out = ['// gerado por gen_atlas.py', '#include <stdint.h>',
       'typedef struct { uint16_t x, y, w, h; int16_t ox, oy, advance; } Glyph;',
       'typedef struct { uint16_t x, y, w, h; } Sprite;']
out.append('enum { ' + ', '.join('FONT_' + f[0] for f in fonts) + ', FONTS };')
tables, heights = [], []
for tag, weight, size in fonts:
    font = ImageFont.truetype(path(weight), size)
    ascent, descent = font.getmetrics()
    heights.append(ascent + descent)
    rows = []
    for c in chars:
        box = font.getbbox(c)
        adv = round(font.getlength(c))
        # a fonte enorme só serve para a inicial das capas
        skip = tag == 'HUGE' and not (c.isalnum() and ord(c) < 128)
        if skip or box[2] <= box[0] or box[3] <= box[1]:
            rows.append((0, 0, 0, 0, 0, 0, adv))
            continue
        g = Image.new('L', (box[2] - box[0] + 2, box[3] - box[1] + 2), 0)
        ImageDraw.Draw(g).text((1 - box[0], 1 - box[1]), c, font=font, fill=255)
        rows.append(place(g) + (box[0] - 1, box[1] - 1, adv))
    tables.append(rows)
out.append('static const uint16_t atlas_chars[%d] = {%s};' % (len(chars), ','.join(str(ord(c)) for c in chars)))
out.append('enum { GLYPHS = %d };' % len(chars))
out.append('static const Glyph atlas_glyphs[FONTS][GLYPHS] = {')
for rows in tables:
    out.append('{' + ','.join('{%d,%d,%d,%d,%d,%d,%d}' % r for r in rows) + '},')
out.append('};')
out.append('static const int atlas_heights[FONTS] = {%s};' % ','.join(map(str, heights)))

sprites = {}
white = Image.new('L', (8, 8), 255)
sprites['WHITE'] = place(white)
S = 4
for r in (4, 8, 12, 20, 40):
    big = Image.new('L', (2 * r * S, 2 * r * S), 0)
    ImageDraw.Draw(big).ellipse((0, 0, 2 * r * S - 1, 2 * r * S - 1), fill=255)
    sprites['DOT%d' % r] = place(big.resize((2 * r, 2 * r), Image.LANCZOS))
shadow = Image.new('L', (128, 128), 0)
ImageDraw.Draw(shadow).rounded_rectangle((32, 32, 95, 95), radius=10, fill=255)
sprites['SHADOW'] = place(shadow.filter(ImageFilter.GaussianBlur(13)))
glow = Image.new('L', (128, 128), 0)
for i in range(64, 0, -1):
    ImageDraw.Draw(glow).ellipse((64 - i, 64 - i, 63 + i, 63 + i), fill=int(255 * (1 - i / 64) ** 1.4))
sprites['GLOW'] = place(glow)

# ícones desenhados em 4x e reduzidos
def icon(draw_fn):
    big = Image.new('L', (96, 96), 0)
    draw_fn(ImageDraw.Draw(big))
    return place(big.resize((24, 24), Image.LANCZOS))

L = 8
def home(d):
    d.line([(10, 46), (48, 14), (86, 46)], fill=255, width=L, joint='curve')
    d.line([(20, 42), (20, 82), (76, 82), (76, 42)], fill=255, width=L, joint='curve')
def grid(d):
    for gx in (12, 54):
        for gy in (12, 54):
            d.rounded_rectangle((gx, gy, gx + 30, gy + 30), 6, outline=255, width=L)
def folder(d):
    d.line([(10, 78), (10, 20), (38, 20), (48, 32), (86, 32), (86, 78), (10, 78)], fill=255, width=L, joint='curve')
def wifi(d):
    for r in (62, 42, 22):
        d.arc((48 - r, 76 - r, 48 + r, 76 + r), 225, 315, fill=255, width=L + 1)
    d.ellipse((41, 69, 55, 83), fill=255)
def gear(d):
    import math
    for k in range(8):
        a = k * math.pi / 4
        d.line([(48 + 24 * math.cos(a), 48 + 24 * math.sin(a)), (48 + 40 * math.cos(a), 48 + 40 * math.sin(a))], fill=255, width=14)
    d.ellipse((20, 20, 76, 76), outline=255, width=14)
def info(d):
    d.ellipse((10, 10, 86, 86), outline=255, width=L)
    d.rectangle((44, 42, 52, 68), fill=255)
    d.ellipse((42, 24, 54, 36), fill=255)
def power(d):
    d.arc((14, 16, 82, 84), 300, 240, fill=255, width=L + 1)
    d.line([(48, 8), (48, 46)], fill=255, width=L + 1)
def star(d):
    import math
    d.polygon([(48 + (42 if k % 2 == 0 else 18) * math.sin(k * math.pi / 5),
                50 - (42 if k % 2 == 0 else 18) * math.cos(k * math.pi / 5)) for k in range(10)], fill=255)
for name, fn in (('HOME', home), ('GRID', grid), ('FOLDER', folder), ('WIFI', wifi), ('GEAR', gear),
                 ('INFO', info), ('POWER', power), ('STAR', star)):
    sprites[name] = icon(fn)

for name, p in sprites.items():
    out.append('static const Sprite SPR_%s = {%d,%d,%d,%d};' % ((name,) + p))
out.append('enum { ATLAS_W = %d, ATLAS_H = %d };' % (W, H))
data = atlas.tobytes()
out.append('static const uint8_t atlas_alpha[%d] = {' % len(data))
for i in range(0, len(data), 64):
    out.append(','.join(map(str, data[i:i + 64])) + ',')
out.append('};')
open('atlas.h', 'w').write('\n'.join(out) + '\n')
print('ok', y + shelf)
