#!/usr/bin/env python3
"""Temporário: escreve no registro do Actions os textos e uma folha com as miniaturas de cada candidato."""
import base64, glob, io, json, os, sys, zlib
from PIL import Image, ImageDraw
def solta(nome, d):
    b = base64.b64encode(d).decode()
    print('@@>' + nome)
    for k in range(0, len(b), 8000):
        print('@@' + b[k:k + 8000])
    print('@@<', flush=True)
so = open(sys.argv[2]).read().split() if len(sys.argv) > 2 else None
if so is not None:
    for f in so:                       # imagens escolhidas, inteiras
        g = glob.glob(os.path.join(sys.argv[1], '*', f)) + glob.glob(os.path.join(sys.argv[1], f))
        solta(f, open(g[0], 'rb').read())
    sys.exit()
for p in sorted(glob.glob(sys.argv[1] + '/**/dados.json', recursive=True)):
    P = os.path.dirname(p); n = os.path.basename(P)
    s = json.load(open(p))
    try: s['texto'] = open(P + '/LEIAME.md').read()[:9000]
    except OSError: pass
    solta(n + '.json.z', zlib.compress(json.dumps(s, ensure_ascii=False).encode(), 9))
    ims = s['imagens']
    if ims:
        L = 4; f = Image.new('RGB', (L * 260, ((len(ims) + L - 1) // L) * 200), 'black'); d = ImageDraw.Draw(f)
        for k, (a, t, u) in enumerate(ims):
            im = Image.open(P + '/' + a); im.thumbnail((256, 180)); x, y = k % L * 260, k // L * 200
            f.paste(im, (x, y + 14)); d.text((x + 2, y + 1), '%s %dx%d' % (a[:2], *t), fill='white')
        b = io.BytesIO(); f.save(b, 'JPEG', quality=70); solta(n + '.jpg', b.getvalue())
