#!/usr/bin/env python3
"""Gera a lista que liga o código de cada jogo (o que fica gravado na ROM) ao nome da capa no libretro-thumbnails.

uso: gerar_nomes.py <Nintendo - Nintendo DS.dat do libretro-database> <clone do libretro-thumbnails/Nintendo_-_Nintendo_DS>
"""
import re
import subprocess
import sys
from pathlib import Path

SAIDA = Path(__file__).resolve().parent.parent / "cartao" / "NossaDash" / "sistema" / "nomes.txt"

REGIOES = {"E": "USA", "P": "Europe", "J": "Japan", "K": "Korea", "D": "Germany", "F": "France", "I": "Italy", "S": "Spain"}


def lista(clone, pasta):
    r = subprocess.run(["git", "-C", clone, "-c", "core.quotePath=false", "ls-tree", "--name-only", "HEAD", pasta + "/"], capture_output=True, text=True, check=True)
    return {Path(l).name[:-4] for l in r.stdout.splitlines() if l.endswith(".png")}


def main():
    capas, prints = lista(sys.argv[2], "Named_Boxarts"), lista(sys.argv[2], "Named_Snaps")
    jogos = {}
    for m in re.finditer(r'^game \(\n\tname "(.*)"\n((?:\t.*\n)*?)\)', Path(sys.argv[1]).read_text(), re.M):
        codigo = re.search(r'^\tserial "([A-Z0-9]{4})"', m[2], re.M)
        if codigo:
            jogos.setdefault(codigo[1], []).append(re.sub(r'[&*/:`<>?\\|"]', "_", m[1]))
    linhas = []
    for codigo, nomes in sorted(jogos.items()):
        # a última letra do código é a região: programas caseiros copiam códigos de jogos e ficam para o fim, junto com as demonstrações
        regiao = REGIOES.get(codigo[3], "")
        nomes.sort(key=lambda n: (regiao not in n, bool(re.search(r"\((Beta|Proto|Demo|Kiosk|Aftermarket|Unl|Virtual Console|Rev|Wii U)", n)), len(n)))
        capa = next((n for n in nomes if n in capas), "")
        foto = next((n for n in nomes if n in prints), "")
        if capa or foto:
            linhas.append(f"{codigo}\t{capa}\t{'=' if foto == capa else foto}\n")
    SAIDA.write_text("# Gerado por ferramentas/gerar_nomes.py: código, capa e print de cada jogo no libretro-thumbnails.\n" + "".join(linhas), newline="\n")
    print(len(jogos), "códigos,", len(linhas), "com imagem")


main()
