#!/usr/bin/env python3
"""Faz os pacotes de package_test.c. uso: pacotes.py <pasta de trabalho>"""
import hashlib, os, random, struct, sys, zipfile
base = sys.argv[1]
for p in ('rede', 'hdd/Games', 'game'):
    os.makedirs(os.path.join(base, p), exist_ok=True)
lista = []
sorte = random.Random(3)
misto = bytes(sorte.randrange(256) if i % 3 else 65 for i in range(600000)) * 5


def caminho(nome): return os.path.join(base, 'rede', nome)


def anotar(nome):
    d = open(caminho(nome), 'rb').read()
    lista.append('%s %d %s' % (nome, len(d), hashlib.sha256(d).hexdigest()))


def feito(nome, itens, metodo=zipfile.ZIP_DEFLATED):
    with zipfile.ZipFile(caminho(nome), 'w', metodo) as z:
        for n, d in itens:
            i = zipfile.ZipInfo(n)
            i.filename = n  # mantém \ como veio
            i.compress_type = metodo if d else zipfile.ZIP_STORED
            z.writestr(i, d)
    anotar(nome)


def mexido(nome, muda):
    d = bytearray(open(caminho('bom.zip'), 'rb').read())
    open(caminho(nome), 'wb').write(muda(d))
    anotar(nome)


feito('Um.zip', [('Fora/', b''), ('Fora/default.xex', b'XEX2 um'), ('Fora/a/b/c.txt', b'fundo'), ('Fora\\Mods\\', b''),
                 ('Fora/vazio.txt', b''), ('Fora/grande.bin', misto)])
feito('Um2.zip', [('Fora/default.xex', b'XEX2 dois'), ('Fora/grande.bin', b'menor')])
feito('Solto.zip', [('jogo.xex', b'XEX2 solto'), ('LICENSE', b'x' * 5000)], zipfile.ZIP_STORED)
open(caminho('Sozinho.xex'), 'wb').write(b'XEX2 sozinho')
anotar('Sozinho.xex')
feito('Dentro.zip', [('LEIA.txt', b'nada'), ('apps/jogo/', b''), ('apps/jogo/default.xex', b'XEX2 dentro'), ('apps/jogo/dados/a.txt', b'dado'),
                     ('apps/jogo/' + 'l' * 43 + '.txt', b'licenca'),
                     ('apps/jogo2/x.txt', b'outro')])
feito('Grande.zip', [('default.xex', b'XEX2'), ('g.bin', misto)])
feito('sobe.zip', [('default.xex', b'x'), ('../escapou.txt', b'x')])
feito('sobe2.zip', [('default.xex', b'x'), ('a\\..\\..\\escapou.txt', b'x')])
feito('raiz.zip', [('/escapou.txt', b'x'), ('default.xex', b'x')])
feito('unidade.zip', [('hdd:\\escapou.txt', b'x'), ('default.xex', b'x')])
feito('longo.zip', [('default.xex', b'x'), ('n' * 43, b'x')])
feito('letra.zip', [('default.xex', b'x'), ('o que?.txt', b'x')])
feito('bom.zip', [('default.xex', b'XEX2' * 9000), ('b.bin', misto[:50000])])
lista.pop()
fim = lambda d: d.rindex(b'PK\5\6')
central = lambda d: struct.unpack_from('<I', d, fim(d) + 16)[0]


def senha(d): d[central(d) + 8] |= 1; return d
def trocado(d): d[20000] ^= 255; return d
def cortado(d): return d[:len(d) // 2]
def menor(d): struct.pack_into('<I', d, central(d) + 24, 10); return d
def longe(d): struct.pack_into('<I', d, central(d) + 42, len(d) - 5); return d
def lixo(d): return bytes(sorte.randrange(256) for _ in range(5000))
def contagem(d): struct.pack_into('<H', d, fim(d) + 10, 4000); return d


for f in (senha, trocado, cortado, menor, longe, lixo, contagem):
    mexido(f.__name__ + '.zip', f)
open(os.path.join(base, 'lista.txt'), 'w').write('\n'.join(lista) + '\n')
