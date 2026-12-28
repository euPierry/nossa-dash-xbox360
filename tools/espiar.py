#!/usr/bin/env python3
"""Temporário: junta, de cada candidato, a versão publicada, a lista de arquivos do pacote, o LEIA-ME e as imagens.
Só lê, nada é executado. uso: espiar.py lista.txt pasta-de-saída"""
import hashlib, io, json, os, re, sys, urllib.parse, urllib.request, zipfile
from PIL import Image
T = os.environ.get('GITHUB_TOKEN')
Image.MAX_IMAGE_PIXELS = 60_000_000

def pega(u, api=False, teto=400 << 20):
    p = urllib.request.Request(u, headers={'User-Agent': 'loja-de-ports'})
    if api and T:
        p.add_unredirected_header('Authorization', 'Bearer ' + T)
    with urllib.request.urlopen(p, timeout=90) as r:
        d = r.read(teto + 1)
    if len(d) > teto:
        raise ValueError('grande')
    return d

def guarda(d, f):
    im = Image.open(io.BytesIO(d))
    w, h = im.size
    if w < 200 or h < 120:
        return None
    im = im.convert('RGBA')
    im.thumbnail((1280, 1280))
    fundo = Image.new('RGBA', im.size, (24, 26, 30, 255))
    fundo.alpha_composite(im)
    fundo.convert('RGB').save(f, quality=88)
    return [w, h]

saida = sys.argv[2]
for r in open(sys.argv[1]).read().split():
    s = {'repo': r, 'imagens': [], 'pacotes': []}
    P = os.path.join(saida, r.replace('/', '__'))
    os.makedirs(P, exist_ok=True)
    try:
        i = json.loads(pega('https://api.github.com/repos/' + r, True))
        s.update(lic=(i.get('license') or {}).get('spdx_id'), desc=i.get('description'), site=i.get('homepage'))
        ramo, vistos = i['default_branch'], set()
        def imagem(u, d=None):
            if u in vistos or len(s['imagens']) >= 16:
                return
            vistos.add(u)
            try:
                f = '%02d.jpg' % len(s['imagens'])
                t = guarda(d or pega(u, teto=12 << 20), os.path.join(P, f))
                if t:
                    s['imagens'].append([f, t, u])
            except Exception:
                pass
        try:
            l = json.loads(pega('https://api.github.com/repos/%s/readme' % r, True))
            texto = pega(l['download_url']).decode('utf-8', 'replace')
            open(os.path.join(P, 'LEIAME.md'), 'w').write(texto)
            for u in re.findall(r'!\[[^\]]*\]\(\s*<?([^)\s>]+)', texto) + re.findall(r'<img[^>]+src=["\']([^"\']+)', texto):
                u = urllib.parse.urljoin(l['download_url'], u).replace('/blob/', '/raw/')
                if re.match(r'https://(raw\.githubusercontent|github|user-images\.githubusercontent)\.com/', u) and not u.endswith('.svg') and 'badge' not in u:
                    imagem(u)
        except Exception as e:
            s['leiame'] = repr(e)[:100]
        try:
            a = json.loads(pega('https://api.github.com/repos/%s/git/trees/%s?recursive=1' % (r, ramo), True))['tree']
            a = [x for x in a if re.search(r'\.(png|jpe?g)$', x['path'], re.I) and 15000 < x.get('size', 0) < 8 << 20]
            a.sort(key=lambda x: (not re.search(r'screen|shot|cover|banner|logo|icon|splash|captur|print|docs|media|preview|art', x['path'], re.I), x['path'].count('/')))
            for x in a[:20]:
                imagem('https://raw.githubusercontent.com/%s/%s/%s' % (r, ramo, urllib.parse.quote(x['path'])))
        except Exception as e:
            s['arvore'] = repr(e)[:100]
        achou = False
        for x in json.loads(pega('https://api.github.com/repos/%s/releases?per_page=8' % r, True)):
            if achou:
                break
            for a in x['assets'][:8]:
                if not re.search(r'\.(zip|xex)$', a['name'], re.I) or a['size'] > 400 << 20:
                    continue
                b = {'versao': x['tag_name'], 'em': x['published_at'][:10], 'u': a['browser_download_url'], 't': a['size']}
                try:
                    d = pega(b['u'])
                    b['h'] = hashlib.sha256(d).hexdigest()
                    if d[:4] == b'XEX2':
                        b['l'] = [[len(d), a['name'], 0]]
                    elif d[:4] == b'PK\3\4':
                        with zipfile.ZipFile(io.BytesIO(d)) as z:
                            b['l'] = [[e.file_size, e.filename, e.compress_type] for e in z.infolist()]
                            ims = [e for e in z.infolist() if re.search(r'\.(png|jpe?g)$', e.filename, re.I) and 20000 < e.file_size < 8 << 20]
                            for e in sorted(ims, key=lambda e: -e.file_size)[:5]:
                                imagem('zip:' + e.filename, z.read(e))
                    achou = achou or any(q[1].lower().endswith('.xex') for q in b.get('l', []))
                except Exception as e:
                    b['erro'] = repr(e)[:150]
                s['pacotes'].append(b)
    except Exception as e:
        s['erro'] = repr(e)[:200]
    json.dump(s, open(os.path.join(P, 'dados.json'), 'w'), ensure_ascii=False)
    print(r, len(s['pacotes']), len(s['imagens']), s.get('erro', ''), flush=True)
