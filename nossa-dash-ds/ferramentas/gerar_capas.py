#!/usr/bin/env python3
"""Junta todas as capas de DS do libretro-thumbnails num arquivo só, o NossaDash/sistema/capas.dat. Precisa do Pillow.

uso: gerar_capas.py <pasta para as capas baixadas> <capas.dat de saída>

O arquivo, com números em little-endian:
  "NDCP", versão, número de capas, número de códigos, onde começam os nomes, quantos bytes eles têm, onde começam os códigos, 0
  capas, na ordem dos nomes: onde começa (u32), tamanho do JPEG (u16), tamanho da miniatura, que vem logo depois (u16), onde está o nome (u32)
  nomes, só com letras do ASCII e um zero no fim de cada um
  códigos, em ordem: 4 letras, número da capa (u16), 0 (u16)
  as imagens
"""
import hashlib
import io
import re
import struct
import sys
import unicodedata
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageFile

ImageFile.LOAD_TRUNCATED_IMAGES = True  # algumas têm o perfil de cor estragado, mas a imagem está boa
IMAGENS = "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_DS/master/Named_Boxarts/"
NOMES = Path(__file__).resolve().parent.parent / "cartao" / "NossaDash" / "sistema" / "nomes.txt"
LARGURA, QUALIDADE = 304, 74  # sem a faixa da caixa sobram 256, a largura da tela
MINIATURA = 56


def baixar(pasta, nome):
    arquivo = pasta / f"{nome}.webp"
    if arquivo.exists():
        return
    alvo = nome
    for _ in range(3):
        with urllib.request.urlopen(IMAGENS + urllib.parse.quote(alvo) + ".png", timeout=30) as r:
            b = r.read()
        if b[:4] == b"\x89PNG" or b[:2] == b"\xff\xd8":
            break
        alvo = b.decode().strip().split("/")[-1][:-4]  # um atalho: o conteúdo é o nome de outra
    i = Image.open(io.BytesIO(b)).convert("RGB")
    i = i.resize((320, round(320 * i.height / i.width)), Image.LANCZOS)
    novo = arquivo.with_suffix(".parte")
    i.save(novo, format="WEBP", quality=95)
    novo.rename(arquivo)


def jpeg(imagem, largura, qualidade):
    b = io.BytesIO()
    imagem.resize((largura, round(largura * imagem.height / imagem.width)), Image.LANCZOS).save(b, "JPEG", quality=qualidade, optimize=True)
    return b.getvalue()


def preparar(arquivo):
    i = Image.open(arquivo).convert("RGB")
    return jpeg(i, LARGURA, QUALIDADE), jpeg(i, MINIATURA, 70)


def ascii(nome):
    return unicodedata.normalize("NFKD", nome).encode("ascii", "ignore").decode()


def curto(nome):
    # do nome só interessa a região: "(USA) (En,Fr,Es) (Rev 1)" vira "(USA)"
    return re.sub(r"^([^(]*\([^)]*\)).*$", r"\1", ascii(nome)).replace(" _ ", " & ").strip()


def main():
    pasta, saida = Path(sys.argv[1]), Path(sys.argv[2])
    pasta.mkdir(parents=True, exist_ok=True)
    codigos = {p[0]: p[1] for p in (l.split("\t") for l in NOMES.read_text(encoding="utf-8").splitlines()) if len(p) == 3 and p[1]}
    todos = sorted(set(codigos.values()))

    def tentar(nome):
        try:
            baixar(pasta, nome)
        except (OSError, ValueError) as e:
            print("sem capa:", nome, e)

    with ThreadPoolExecutor(12) as e:
        list(e.map(tentar, todos))

    # a mesma imagem serve a várias versões do jogo: fica uma vez só
    primeira, capa_de = {}, {}
    for nome in sorted(todos, key=lambda n: (len(n), n)):
        arquivo = pasta / f"{nome}.webp"
        if arquivo.exists():
            capa_de[nome] = primeira.setdefault(hashlib.md5(arquivo.read_bytes()).digest(), nome)
    capas = sorted(set(capa_de.values()), key=lambda n: (curto(n).lower(), n))
    numero = {n: i for i, n in enumerate(capas)}
    with ThreadPoolExecutor() as e:
        prontas = list(e.map(lambda n: preparar(pasta / f"{n}.webp"), capas))

    nomes, onde = bytearray(), []
    for n in capas:
        onde.append(len(nomes))
        nomes += curto(n).encode()[:95] + b"\0"
    nomes += bytes(-len(nomes) % 4)
    lista = sorted((c.encode(), numero[capa_de[n]]) for c, n in codigos.items() if n in capa_de)
    nomes_em = 32 + 12 * len(capas)
    codigos_em = nomes_em + len(nomes)
    em = codigos_em + 8 * len(lista)
    with open(saida, "wb") as f:
        f.write(struct.pack("<4s7I", b"NDCP", 1, len(capas), len(lista), nomes_em, len(nomes), codigos_em, 0))
        for (grande, pequena), o in zip(prontas, onde):
            f.write(struct.pack("<IHHI", em, len(grande), len(pequena), o))
            em += len(grande) + len(pequena)
        f.write(nomes)
        for c, n in lista:
            f.write(struct.pack("<4sHH", c, n, 0))
        for grande, pequena in prontas:
            f.write(grande + pequena)
    print(f"{len(capas)} capas para {len(lista)} códigos, {saida.stat().st_size / 1e6:.1f} MB")


main()
