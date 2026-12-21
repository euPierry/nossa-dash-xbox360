#!/usr/bin/env python3
"""Troca a paleta Catppuccin Mocha pela paleta SteamOS do protótipo.
uso: recolor.py xui <arquivos.xui...>   |   recolor.py img <pasta>"""
import re, sys, os

# Catppuccin Mocha -> SteamOS (index.html: --bg #0e141b, --panel #1a1f27, --panel2 #23262e,
# --txt #dcdedf, --dim #8b929a, --acc #1a9fff, botão #3d4450)
MAP = {
    'cdd6f4': 'dcdedf',  # texto
    'bac2de': 'b8bcbf',  # texto secundário
    'a6adc8': '8b929a',  # texto apagado
    '9399b2': '7f868e',
    '7f849c': '737a82',
    '6c7086': '67707b',
    '585b70': '3d4450',  # botões/bordas
    '45475a': '2f343d',
    '313244': '23262e',  # painel 2
    '1e1e2e': '0e141b',  # fundo
    '181825': '0b1016',
    '11111b': '070a0e',
    '89b4fa': '1a9fff',  # destaque azul Steam
    'b4befe': '66c0f4',
    'a6e3a1': '59bf40',  # verde
    'f9e2af': 'ffc82c',  # amarelo
    'fab387': 'ff8c33',  # laranja
    'f38ba8': 'e5484d',  # vermelho
}

def xui(paths):
    pat = re.compile(r'0x([0-9a-fA-F]{2})(' + '|'.join(MAP) + r')', re.I)
    for p in paths:
        s = open(p, encoding='utf-8-sig').read()
        n = len(pat.findall(s))
        s = pat.sub(lambda m: '0x' + m.group(1) + MAP[m.group(2).lower()], s)
        open(p, 'w', encoding='utf-8-sig').write(s)
        print(n, 'cores', os.path.basename(p))

def img(root):
    from PIL import Image
    src = [tuple(int(k[i:i+2], 16) for i in (0, 2, 4)) for k in MAP]
    dst = [tuple(int(v[i:i+2], 16) for i in (0, 2, 4)) for v in MAP.values()]
    for d, _, fs in os.walk(root):
        for f in fs:
            if not f.lower().endswith(('.png', '.jpg')):
                continue
            p = os.path.join(d, f)
            im = Image.open(p); mode = im.mode; im = im.convert('RGBA'); px = im.load()
            cache, changed = {}, 0
            for y in range(im.height):
                for x in range(im.width):
                    r, g, b, a = px[x, y]
                    if a == 0:
                        continue
                    k = (r, g, b)
                    if k not in cache:
                        best, bd = None, 30 ** 2 * 3   # só troca cores próximas da paleta
                        for i, c in enumerate(src):
                            dd = (r - c[0]) ** 2 + (g - c[1]) ** 2 + (b - c[2]) ** 2
                            if dd < bd:
                                best, bd = i, dd
                        if best is None:
                            cache[k] = None
                        else:  # desloca mantendo a diferença (preserva sombreado/antialias)
                            c, t = src[best], dst[best]
                            cache[k] = tuple(max(0, min(255, t[j] + k[j] - c[j])) for j in range(3))
                    if cache[k]:
                        px[x, y] = cache[k] + (a,); changed += 1
            if changed:
                (im.convert('RGB') if p.lower().endswith('.jpg') else im).save(p)
                print(changed, 'px', os.path.relpath(p, root))

if __name__ == '__main__':
    xui(sys.argv[2:]) if sys.argv[1] == 'xui' else img(sys.argv[2])
