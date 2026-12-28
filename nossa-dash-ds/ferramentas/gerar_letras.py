# Gera fonte/letras.h: letras Inter, Anton e Archivo (OFL) e ícones Tabler (MIT), 4 bits de opacidade por pixel.
# As letras pequenas são desenhadas já no tamanho final, para ficarem nítidas nas telas de 256x192.
# uso: gerar_letras.py <pasta da Inter .otf> <Anton-Regular.ttf> <Archivo.ttf> <tabler-icons.ttf> <tabler-icons.css>
import re, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
inter, anton, archivo, tabler, css = sys.argv[1:6]
data = bytearray()
chars = [chr(c) for c in range(32, 127)] + [chr(c) for c in range(160, 256)] + ['…', '—', '•', '’']
DIGITS = '0123456789:-'
# nome, arquivo, tamanho, espaço extra (1/64), aumento do desenho, quais letras
fonts = [('TINY', 'Inter-SemiBold', 8, 20, 1, None), ('SMALL', 'Inter-Medium', 9, 10, 1, None), ('SMALLB', 'Inter-SemiBold', 9, 8, 1, None),
         ('BODY', 'Inter-Medium', 10, 0, 1, None), ('BOLD', 'Inter-SemiBold', 10, 0, 1, None), ('NAME', 'Inter-SemiBold', 12, 0, 1, None),
         ('HEAD', 'Inter-Bold', 14, 0, 1, None), ('TITLE', 'InterDisplay-Bold', 18, 0, 4, None), ('LIGHT', 'InterDisplay-Light', 21, 0, 4, None),
         ('CLOCK', 'InterDisplay-SemiBold', 27, 0, 4, DIGITS), ('POSTER', 'Anton', 32, 0, 4, 'upper'), ('POSTERS', 'Anton', 18, 0, 4, 'upper'),
         ('RANK', 'Anton', 54, 0, 4, DIGITS[:10]), ('RANKLINE', 'Anton', 54, 0, 4, 'line'), ('BIG', 'InterDisplay-Bold', 24, -40, 4, None),
         ('WIDE', 'Archivo', 27, -20, 4, 'upper')]

def pack(img):
    at = len(data)
    w, h = img.size
    px = img.tobytes()
    for y in range(h):
        row = [(v * 15 + 127) // 255 for v in px[y * w:(y + 1) * w]] + [0]
        for x in range(0, w, 2):
            data.append(row[x] | row[x + 1] << 4)
    return at

def cut(img):
    box = img.getbbox()
    return (0, 0, 0, 0) if not box else box

out = ['// gerado por ferramentas/gerar_letras.py', '#include <stdint.h>',
       'typedef struct { uint32_t at; uint8_t w, h; int8_t ox, oy; int16_t advance; } Glyph; // advance em 1/64 de pixel',
       'enum { FONTS = %d, GLYPHS = %d };' % (len(fonts), len(chars)),
       'static const uint16_t letter_chars[GLYPHS] = {%s};' % ','.join(str(ord(c)) for c in chars),
       'static const Glyph letters[FONTS][GLYPHS] = {']
for tag, name, size, track, s, which in fonts:
    path = anton if name == 'Anton' else archivo if name == 'Archivo' else '%s/%s.otf' % (inter, name)
    font = ImageFont.truetype(path, size * s, layout_engine=ImageFont.Layout.BASIC)
    wide = ImageFont.truetype(path, size * 64, layout_engine=ImageFont.Layout.BASIC)
    if name == 'Archivo':
        for f in (font, wide):
            f.set_variation_by_axes([900 if a['name'] == b'Weight' else 112 for a in f.get_variation_axes()])
    poster = name in ('Anton', 'Archivo')
    # nas letras de pôster o y é o topo das maiúsculas
    top = font.getbbox('H')[1] // s if poster else 0
    rows = []
    for c in chars:
        adv = round(wide.getlength(c)) + track
        if s == 1:
            adv = round(adv / 64) * 64 if size < 9 else adv
        skip = (which in ('line', DIGITS, DIGITS[:10]) and c not in (DIGITS if which == DIGITS else DIGITS[:10])) or (poster and c != c.upper())
        W, H = (size * 2 + 8) * s, (size * 2 + 8) * s
        g = Image.new('L', (W, H), 0)
        if not skip:
            ImageDraw.Draw(g).text((4 * s, 4 * s), c, font=font, fill=255)
            if which == 'line':
                g = ImageChops.subtract(g.filter(ImageFilter.MaxFilter(s + 1)), g.filter(ImageFilter.MinFilter(s + 1)))
            if s > 1:
                g = g.resize((W // s, H // s), Image.BOX)
        l, t, r, b = cut(g)
        if r <= l:
            rows.append((0, 0, 0, 0, 0, adv))
            continue
        rows.append((pack(g.crop((l, t, r, b))), r - l, b - t, l - 4, t - 4 - top, adv))
    out.append('{' + ','.join('{%d,%d,%d,%d,%d,%d}' % r for r in rows) + '},')
out.append('};')

icons = '''home layout-grid device-sd-card folder device-gamepad-2 settings power info-circle palette database clock user chevron-right dots star
star-filled player-play-filled circle-check-filled refresh apps activity sun shield-check eye-off photo sort-ascending-letters file
check eye cpu x arrow-left users pencil shopping-bag battery-3 battery-1 device-nintendo volume plus trash bolt wifi'''.split()
names = '''HOME GRID CARTRIDGE FOLDER PAD GEAR POWER INFO PALETTE DATABASE CLOCK USER CHEVRON DOTS STAR STAR_FULL PLAY CHECK_FULL REFRESH APPS
ACTIVITY SUN SHIELD HIDE PHOTO SORT FILE CHECK EYE CPU CLOSE BACK USERS PENCIL BAG BATTERY BATTERY_LOW DS SOUND PLUS TRASH BOLT WIFI'''.split()
assert len(icons) == len(names)
sizes = (10, 14, 20, 32)
style = open(css).read()
out.append('enum { ICON_SIZES = %d };' % len(sizes))
out.append('static const uint8_t icon_px[ICON_SIZES] = {%s};' % ','.join(map(str, sizes)))
out.append('static const uint32_t icon_at[ICON_SIZES][%d] = {' % len(icons))
for px in sizes:
    S = 8
    font = ImageFont.truetype(tabler, px * S, layout_engine=ImageFont.Layout.BASIC)
    row = []
    for i in icons:
        m = re.search(r'\.ti-%s:before\s*\{\s*content:\s*"\\([0-9a-f]+)"' % re.escape(i), style)
        assert m, i
        g = Image.new('L', (px * S, px * S), 0)
        # nos pequenos o traço engorda um pouco, senão some
        ImageDraw.Draw(g).text((px * S // 2, px * S // 2), chr(int(m.group(1), 16)), font=font, fill=255, anchor='mm',
                               stroke_width=3 if px <= 10 else 1 if px <= 14 else 0, stroke_fill=255)
        row.append(pack(g.resize((px, px), Image.BOX)))
    out.append('{' + ','.join(map(str, row)) + '},')
out.append('};')
out.append('static const uint8_t letter_bits[%d] = {' % len(data))
for i in range(0, len(data), 32):
    out.append(','.join(map(str, data[i:i + 32])) + ',')
out.append('};')
open('fonte/letras.h', 'w').write('\n'.join(out) + '\n')
open('fonte/icones.h', 'w').write('// gerado por ferramentas/gerar_letras.py\n#pragma once\ntypedef enum { %s, ICONS } Icon;\n' % ', '.join('ICON_' + n for n in names))
print(len(data), 'bytes')
