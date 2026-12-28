#!/usr/bin/env python3
"""O mesmo que o "Baixar capas.bat", para Mac e Linux. Precisa do Pillow: pip install pillow

uso: python3 baixar-capas.py [pasta do cartão]
"""
import io
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

from PIL import Image, ImageFile

AQUI = Path(__file__).resolve().parent
IMAGENS = "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_DS/master"
BOOTSTRAP = os.environ.get("NOSSA_DASH_BOOTSTRAP", "https://api.github.com/repos/DS-Homebrew/nds-bootstrap/releases/latest")
ImageFile.LOAD_TRUNCATED_IMAGES = True  # algumas capas têm o perfil de cor estragado, mas a imagem está boa
FORA = {"nossadash", "_nds", "system volume information", "$recycle.bin"}


def baixar(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "NossaDash"}), timeout=30) as r:
        return r.read()


def imagem(pasta, nome):
    for _ in range(3):
        if not nome:
            break
        try:
            b = baixar(f"{IMAGENS}/{pasta}/{urllib.parse.quote(nome)}.png")
        except urllib.error.HTTPError as e:
            if e.code == 404:
                return None
            raise
        if b[:4] == b"\x89PNG":
            try:
                Image.open(io.BytesIO(b)).load()
                return b
            except OSError:
                return None  # arquivo estragado
        # algumas são só um atalho para outra: o conteúdo é o nome dela
        if len(b) > 300 or not b.strip().endswith(b".png"):
            return None
        nome = b.decode().strip().split("/")[-1][:-4]
    return None


def codigo(arquivo):
    with open(arquivo, "rb") as f:
        b = f.read(18)
    return b[12:16].decode() if len(b) == 18 and re.fullmatch(rb"[A-Z0-9]{4}", b[12:16]) and any(b[16:18]) else ""


def ler_nomes():
    return {p[0]: p for p in (l.split("\t") for l in (AQUI / "nomes.txt").read_text(encoding="utf-8").splitlines()) if len(p) == 3}


def recortar(caixa):
    """A capa inteira, e o fundo: a caixa sem a faixa da esquerda, no formato da tela."""
    i = caixa.convert("RGB")
    x = round(i.width * .15)
    w = min(i.width - x, i.height * 4 // 3)
    h = w * 3 // 4
    y = (i.height - h) // 2
    return i.resize((160, round(160 * i.height / i.width)), Image.LANCZOS), i.crop((x, y, x + w, y + h)).resize((256, 192), Image.LANCZOS)


def main():
    cartao = Path(sys.argv[1]) if len(sys.argv) > 1 else AQUI.parent.parent
    dash = cartao / "NossaDash"
    for p in ("capas", "fundos", "prints"):
        (dash / p).mkdir(parents=True, exist_ok=True)

    def tem(pasta, c):
        return any((dash / pasta / f"{c}.{e}").exists() for e in ("jpg", "png"))

    nomes = ler_nomes()
    jogos = [f for d in sorted(cartao.iterdir()) if d.name.lower() not in FORA
             for f in (sorted(d.rglob("*")) if d.is_dir() else [d]) if f.suffix.lower() == ".nds" and f.is_file() and not f.name.startswith("._")]
    novas, faltou = 0, []
    for n, j in enumerate(jogos, 1):
        c = codigo(j)
        if not c or all(tem(p, c) for p in ("capas", "fundos", "prints")):
            continue
        print(f"[{n}/{len(jogos)}] {j.stem}")
        if c not in nomes:
            faltou.append(j.stem)
            continue
        _, capa, foto = nomes[c]
        if not tem("capas", c) or not tem("fundos", c):
            b = imagem("Named_Boxarts", capa)
            if b:
                for pasta, i in zip(("capas", "fundos"), recortar(Image.open(io.BytesIO(b)))):
                    if not tem(pasta, c):
                        i.save(dash / pasta / f"{c}.jpg", quality=90)
                novas += 1
            else:
                faltou.append(j.stem)
        if not tem("prints", c):
            b = imagem("Named_Snaps", capa if foto == "=" else foto)
            if b:
                (dash / "prints" / f"{c}.png").write_bytes(b)
        # a dash reduz de novo o que mudou
        for f in (dash / "cache").glob(f"?/{c}.IMG"):
            f.unlink()

    nds = cartao / "_nds"
    if not (nds / "nds-bootstrap-release.nds").exists():
        print("Baixando o nds-bootstrap, que abre os jogos ...")
        try:
            r = json.loads(baixar(BOOTSTRAP))
            pacote = next(a for a in r["assets"] if a["name"].endswith(".zip"))
            nds.mkdir(exist_ok=True)
            with zipfile.ZipFile(io.BytesIO(baixar(pacote["browser_download_url"]))) as z:
                for e in z.infolist():
                    nome = e.filename.split("/")[-1]
                    if nome.startswith("nds-bootstrap"):
                        (nds / nome).write_bytes(z.read(e))
            print("Pronto." if (nds / "nds-bootstrap-release.nds").exists() else "O nds-bootstrap-release.nds não veio no pacote.")
        except (OSError, StopIteration, KeyError, zipfile.BadZipFile) as e:
            print("Não deu para baixar o nds-bootstrap:", e)
            print("Baixe o .zip em https://github.com/DS-Homebrew/nds-bootstrap/releases e copie o nds-bootstrap-release.nds para a pasta _nds do cartão.")

    print(f"\nPronto: {novas} jogos ganharam imagens.")
    if faltou:
        print("Sem capa na internet:", *faltou, sep="\n  ")


if __name__ == "__main__":
    main()
