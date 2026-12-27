#!/usr/bin/env python3
"""Confere os temas da comunidade e gera temas/lista.txt, que a loja de temas da dash baixa.

uso: python3 temas/gerar.py            confere e grava a lista
     python3 temas/gerar.py --conferir só confere, sem gravar

Cada tema é uma pasta com tema.txt e, se quiser, papel.jpg e previa.jpg. Veja temas/LEIA-ME.md.
"""
import hashlib
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
# os mesmos nomes de style_keys, em nossa-dash/styles.inc
BASES = ["tahoe", "steamos", "ps5", "xbox-series", "switch-2", "catalogo", "xbox-360", "paineis", "estante"]
# em bytes, os mesmos limites de nossa-dash/looks.h, menos o zero do fim
LIMITS = {"nome": 39, "autor": 39, "descricao": 127}
IMAGES = {"papel": (1280, 720), "previa": (960, 540)}
MOST_THEMES, MOST_BYTES = 24, 600 * 1024


def jpeg_size(data):
    """Largura e altura de um JPG comum; None para o que não é JPG ou é progressivo com defeito."""
    if data[:2] != b"\xff\xd8":
        return None
    at = 2
    while at + 9 < len(data):
        if data[at] != 0xFF:
            return None
        kind = data[at + 1]
        if kind in (0xC0, 0xC1, 0xC2):
            height, width = struct.unpack(">HH", data[at + 5 : at + 9])
            return width, height
        at += 2 + struct.unpack(">H", data[at + 2 : at + 4])[0]
    return None


def read(folder):
    """Devolve (linhas do bloco, erros)."""
    errors, fields = [], {}
    name = folder.name
    if not re.fullmatch(r"[a-z0-9-]{1,31}", name):
        errors.append("o nome da pasta só pode ter letras minúsculas sem acento, números e traço, até 31")
    try:
        text = (folder / "tema.txt").read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return [], ["falta o tema.txt, ou ele não está em UTF-8"]
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        key, _, value = line.partition(" ")
        value = value.strip()
        if key not in ("nome", "autor", "descricao", "base", "cores"):
            errors.append(f"campo desconhecido: {key}")
        elif key in fields:
            errors.append(f"campo repetido: {key}")
        else:
            fields[key] = value
    for key in ("nome", "autor", "descricao", "base", "cores"):
        if not fields.get(key):
            errors.append(f"falta o campo {key}")
    for key, most in LIMITS.items():
        if len(fields.get(key, "").encode()) > most:
            errors.append(f"{key} passa de {most} letras (as com acento contam duas)")
    if fields.get("base") and fields["base"] not in BASES:
        errors.append("base precisa ser um destes: " + ", ".join(BASES))
    colours = fields.get("cores", "").split()
    if colours and (len(colours) != 7 or not all(re.fullmatch(r"[0-9A-Fa-f]{8}", c) for c in colours)):
        errors.append("cores precisa de sete cores no formato AARRGGBB")

    lines = ["[tema]", f"id {name}"] + [f"{k} {fields.get(k, '')}" for k in ("nome", "autor", "descricao", "base")]
    lines.append("cores " + " ".join(c.upper() for c in colours))
    allowed = {"tema.txt"}
    for key, size in IMAGES.items():
        file = folder / f"{key}.jpg"
        allowed.add(file.name)
        if not file.exists():
            continue
        data = file.read_bytes()
        if jpeg_size(data) != size:
            errors.append(f"{file.name} precisa ser um JPG de {size[0]}x{size[1]}")
        if len(data) > MOST_BYTES:
            errors.append(f"{file.name} passa de {MOST_BYTES // 1024} KB")
        lines.append(f"{key} {name}/{file.name} {len(data)} {hashlib.sha256(data).hexdigest()}")
    # tema é só dado: qualquer outro arquivo fica de fora do repositório
    errors += [f"arquivo que não faz parte de um tema: {f.name}" for f in folder.iterdir() if f.name not in allowed]
    return lines, errors


def main():
    folders = sorted(f for f in HERE.iterdir() if f.is_dir() and not f.name.startswith((".", "__")))
    out, bad = ["# Gerado por temas/gerar.py. Não mude aqui: mude a pasta do tema."], False
    if len(folders) > MOST_THEMES:
        print(f"a loja mostra até {MOST_THEMES} temas; há {len(folders)}")
        bad = True
    for folder in folders:
        lines, errors = read(folder)
        for e in errors:
            print(f"{folder.name}: {e}")
        bad = bad or bool(errors)
        out += lines
    if bad:
        return 1
    if "--conferir" not in sys.argv:
        (HERE / "lista.txt").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(folders)} temas, tudo certo")
    return 0


if __name__ == "__main__":
    sys.exit(main())
