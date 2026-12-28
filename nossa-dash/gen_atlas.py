# Gera atlas.h e arte/atlas.bin: fontes Inter 4.1, Anton e Archivo (OFL) e ícones Tabler 3.35 (MIT), um byte de opacidade por pixel.
# uso: gen_atlas.py <pasta com os .ttf da Inter e a Anton-Regular.ttf e a Archivo.ttf, variável em peso e largura> <tabler-icons.ttf> <tabler-icons.css>
import re, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
inter, tabler, css = sys.argv[1:4]
W, H, S = 2048, 2432, 4
atlas = Image.new('L', (W, H), 0)
x = y = 1
shelf = 0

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
# nome, arquivo, tamanho, espaço extra entre letras, só números? (nas da Anton e da Archivo: 0 maiúsculas, 1 números, 2 contorno dos números)
fonts = [('TINY', 'Inter-Medium', 14, .5, 0), ('SMALL', 'Inter-Medium', 15, 0, 0), ('SMALLB', 'Inter-SemiBold', 15, 0, 0),
         ('BODY', 'Inter-Medium', 18, 0, 0), ('BOLD', 'Inter-SemiBold', 18, 0, 0), ('NAME', 'Inter-Medium', 22, -.1, 0),
         ('HEAD', 'Inter-Bold', 25, -.4, 0), ('TITLE', 'InterDisplay-Bold', 34, 0, 0), ('LIGHT', 'InterDisplay-Light', 36, 0, 0),
         ('HUGE', 'InterDisplay-Light', 60, -.6, 0), ('CLOCK', 'InterDisplay-SemiBold', 64, -.8, 1),
         ('POSTER', 'Anton-Regular', 84, 0, 0), ('POSTERS', 'Anton-Regular', 40, 0, 0), ('RANK', 'Anton-Regular', 200, 0, 1),
         ('RANKLINE', 'Anton-Regular', 200, 0, 2), ('BIG', 'InterDisplay-Bold', 66, -2, 0),
         ('WIDE', 'Archivo', 96, -1.9, 0)]
out = ['// gerado por gen_atlas.py', '#include <stdint.h>',
       'typedef struct { uint16_t x, y, w, h; int16_t ox, oy, advance; } Glyph; // advance em 1/64 de pixel',
       'typedef struct { uint16_t x, y, w, h; } Sprite;']
tables = []
for tag, name, size, track, digits in fonts:
    font = ImageFont.truetype('%s/%s.ttf' % (inter, name), size * S, layout_engine=ImageFont.Layout.BASIC)
    if name == 'Archivo':
        font.set_variation_by_axes([900 if a['name'] == b'Weight' else 112 for a in font.get_variation_axes()])
    poster = name.startswith(('Anton', 'Archivo'))
    # nas letras de pôster o y é o topo das maiúsculas
    top = font.getbbox('H')[1] // S if poster else 0
    rows = []
    for c in chars:
        adv = round((font.getlength(c) / S + track) * 64)
        l, t, r, b = font.getbbox(c)
        if (digits and c not in ('0123456789' if poster else '0123456789:-')) or (poster and c != c.upper()) or r <= l or b <= t:
            rows.append((0, 0, 0, 0, 0, 0, adv))
            continue
        # caixa em pixels inteiros, com 1 de folga
        edge = 3 if poster and digits == 2 else 1
        l, t, r, b = l // S - edge, t // S - edge, -(-r // S) + edge, -(-b // S) + edge
        g = Image.new('L', ((r - l) * S, (b - t) * S), 0)
        ImageDraw.Draw(g).text((-l * S, -t * S), c, font=font, fill=255)
        if poster and digits == 2:
            # traço de 3 pixels, metade para cada lado da borda
            g = ImageChops.subtract(g.filter(ImageFilter.MaxFilter(3 * S + 1)), g.filter(ImageFilter.MinFilter(3 * S + 1)))
        rows.append(place(g.resize((r - l, b - t), Image.BOX)) + (l, t - top, adv))
    tables.append(rows)
out.append('enum { FONTS = %d, GLYPHS = %d };' % (len(fonts), len(chars)))
out.append('static const uint16_t atlas_chars[GLYPHS] = {%s};' % ','.join(str(ord(c)) for c in chars))
out.append('static const Glyph atlas_glyphs[FONTS][GLYPHS] = {')
for rows in tables:
    out.append('{' + ','.join('{%d,%d,%d,%d,%d,%d,%d}' % r for r in rows) + '},')
out.append('};')
out.append('static const Sprite SPR_WHITE = {%d,%d,%d,%d};' % place(Image.new('L', (8, 8), 255)))
icons = '''home layout-grid disc folder wifi device-gamepad-2 device-gamepad settings power info-circle palette bluetooth
database clock user chevron-right dots star star-filled player-play-filled circle-check-filled refresh apps activity
device-tv shield-check file-settings device-desktop eye-off cloud-download sort-ascending-letters file keyboard headphones
mouse photo check eye cpu x arrow-left users messages broadcast pencil shopping-bag'''.split()
names = '''HOME GRID DISC FOLDER WIFI PAD PAD_OLD GEAR POWER INFO PALETTE BLUETOOTH DATABASE CLOCK USER CHEVRON DOTS STAR
STAR_FULL PLAY CHECK_FULL REFRESH APPS ACTIVITY TV SHIELD FILE_GEAR DESKTOP HIDE DOWNLOAD SORT FILE KEYBOARD HEADPHONES
MOUSE PHOTO CHECK EYE CPU CLOSE BACK USERS MESSAGES ROOMS PENCIL BAG'''.split()
assert len(icons) == len(names)
# os que também aparecem grandes, nos estilos Xbox 360 e Painéis
large = 'DISC FOLDER PAD APPS DESKTOP REFRESH MESSAGES BAG USERS GEAR PALETTE WIFI'.split()
style = open(css).read()
out.append('typedef enum { %s, ICONS } UiIcon;' % ', '.join('ICON_' + n for n in names))
for px in (28, 56, 144):
    font = ImageFont.truetype(tabler, px * S, layout_engine=ImageFont.Layout.BASIC)
    row = []
    for i, n in zip(icons, names):
        if px > 56 and n not in large:
            row.append((0, 0, 0, 0))
            continue
        code = chr(int(re.search(r'\.ti-%s:before\s*\{\s*content:\s*"\\([0-9a-f]+)"' % re.escape(i), style).group(1), 16))
        g = Image.new('L', (px * S, px * S), 0)
        ImageDraw.Draw(g).text((px * S // 2, px * S // 2), code, font=font, fill=255, anchor='mm')
        row.append(place(g.resize((px, px), Image.BOX)))
    out.append('static const Sprite atlas_icons_%d[ICONS] = {%s};' % (px, ','.join('{%d,%d,%d,%d}' % r for r in row)))
out.append('enum { ATLAS_W = %d, ATLAS_H = %d };' % (W, H))
# o enum dos ícones também é usado pelas telas
i = [k for k, l in enumerate(out) if l.startswith('typedef enum')][0]
open('icons.h', 'w').write('// gerado por gen_atlas.py\n#ifndef DASH_ICONS_H\n#define DASH_ICONS_H\n%s\n#endif\n' % out.pop(i))
open('atlas.h', 'w').write('\n'.join(out) + '\n')
open('arte/atlas.bin', 'wb').write(atlas.tobytes())
atlas.save('/tmp/atlas-ver.png') if len(sys.argv) > 4 else None
print('ok, altura usada', y + shelf)
