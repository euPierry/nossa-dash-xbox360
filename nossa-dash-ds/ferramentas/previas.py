#!/usr/bin/env python3
"""Refaz as imagens da tela Temas a partir do ensaio no PC.

uso: previas.py <ensaio compilado> <pasta de cartão com jogos e capas>
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

CARTAO = Path(__file__).resolve().parent.parent / "cartao" / "NossaDash"
ESTILOS = ["tahoe", "steamos", "ps5", "xbox-series", "switch-2", "catalogo", "xbox-360", "paineis", "estante"]


def tirar(ensaio, base, linha, destino):
    with tempfile.TemporaryDirectory() as t:
        pasta = Path(t) / "c"
        shutil.copytree(base, pasta)
        shutil.copytree(CARTAO, pasta / "NossaDash", dirs_exist_ok=True)
        perfil = pasta / "NossaDash" / "perfil1.txt"
        antigo = perfil.read_text() if perfil.exists() else ""
        perfil.write_text(linha + "\n" + "".join(l + "\n" for l in antigo.splitlines() if l[:1] not in "ES"))
        dados = pasta / "NossaDash" / "dados.txt"
        dados.write_text("D 0\nN 0 Pierry\n")
        subprocess.run([ensaio, str(pasta), "wait:40", f"shot:{t}/x.ppm"], check=True, stdout=subprocess.DEVNULL)
        # o dobro do tamanho em que aparece ficaria bom, mas aqui vale mais abrir rápido
        Image.open(f"{t}/x.ppm").convert("RGB").resize((104, 156), Image.LANCZOS).save(destino)


def main():
    ensaio, base = str(Path(sys.argv[1]).resolve()), sys.argv[2]
    for i, nome in enumerate(ESTILOS):
        tirar(ensaio, base, f"E {i}", CARTAO / "sistema" / f"estilo-{nome}.png")
    for tema in sorted((CARTAO / "temas").iterdir()):
        tirar(ensaio, base, f"S {tema.name}", tema / "previa-ds.png")


main()
