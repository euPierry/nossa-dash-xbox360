#!/usr/bin/env python3
"""O lado do Raspberry das capas por Wi-Fi: responde ao DS com as imagens de cada jogo e com as da pasta "capas".

uso: servidor.py [--endereco 192.168.36.1] [--pasta /home/pi/capas] [--guardadas /var/lib/nossa-dash]
"""
import argparse
import importlib.util
import io
import re
import threading
import unicodedata
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from PIL import Image, ImageOps

AQUI = Path(__file__).resolve().parent
PORTA = 8360
PASTAS = {"capa": "capas", "fundo": "fundos", "print": "prints"}
uma_vez = threading.Lock()


def carregar_baixador():
    # o mesmo programa que baixa as capas no computador
    arquivo = next(p for p in (AQUI / "baixar-capas.py", AQUI.parent / "sistema" / "baixar-capas.py") if p.exists())
    spec = importlib.util.spec_from_file_location("baixador", arquivo)
    modulo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(modulo)
    return modulo


def jpeg(imagem, qualidade=88):
    b = io.BytesIO()
    imagem.convert("RGB").save(b, "JPEG", quality=qualidade)
    return b.getvalue()


def gravar(arquivo, b):
    novo = arquivo.with_suffix(".parte")
    novo.write_bytes(b)
    novo.rename(arquivo)


class Imagens:
    def __init__(self, pasta, guardadas):
        self.baixador = carregar_baixador()
        self.nomes = self.baixador.ler_nomes()
        self.pasta, self.guardadas = pasta, guardadas
        for p in (*PASTAS.values(), "minhas"):
            (guardadas / p).mkdir(parents=True, exist_ok=True)

    def do_jogo(self, tipo, codigo):
        """O JPEG, ou None se não existe. Sem internet, dá erro: aí o DS pede de novo outro dia."""
        arquivo = self.guardadas / PASTAS[tipo] / f"{codigo}.jpg"
        if arquivo.exists():
            return arquivo.read_bytes()
        if codigo not in self.nomes:
            return None
        _, capa, foto = self.nomes[codigo]
        if tipo == "print":
            b = self.baixador.imagem("Named_Snaps", capa if foto == "=" else foto)
            prontas = {"print": jpeg(Image.open(io.BytesIO(b)))} if b else {}
        else:
            b = self.baixador.imagem("Named_Boxarts", capa)
            prontas = dict(zip(("capa", "fundo"), map(jpeg, self.baixador.recortar(Image.open(io.BytesIO(b)))))) if b else {}
        for t, conteudo in prontas.items():
            gravar(self.guardadas / PASTAS[t] / f"{codigo}.jpg", conteudo)
        return prontas.get(tipo)

    def minhas(self):
        """As imagens da pasta da pessoa, já no tamanho do DS: [(nome, arquivo)]."""
        lista, usados = [], set()
        for f in sorted(self.pasta.iterdir()) if self.pasta.is_dir() else ():
            if f.suffix.lower() not in (".jpg", ".jpeg", ".png", ".webp") or not f.is_file() or f.name.startswith("."):
                continue
            # sem o que o cartão do DS não aceita, e curto; o acento junto da letra, como o Windows grava
            nome = re.sub(r'[\\/:*?"<>|\x00-\x1f]', "_", unicodedata.normalize("NFC", f.stem)).strip(" .")
            while len(nome.encode()) > 95:
                nome = nome[:-1]
            if not nome or nome.lower() in usados:
                continue
            st = f.stat()
            pronta = self.guardadas / "minhas" / f"{st.st_mtime_ns:x}-{st.st_size:x}-{st.st_ino:x}.jpg"
            if not pronta.exists():
                try:
                    i = ImageOps.exif_transpose(Image.open(f)).convert("RGB")
                    i.thumbnail((320, 320), Image.LANCZOS)
                    gravar(pronta, jpeg(i))
                except (OSError, ValueError, Image.DecompressionBombError) as e:
                    print("não deu para ler", f.name, e, flush=True)
                    continue
            usados.add(nome.lower())
            lista.append((nome, pronta))
        return lista


class Pedido(BaseHTTPRequestHandler):
    imagens = None
    lista = []
    timeout = 60

    def responder(self, codigo, b=b"", tipo="image/jpeg"):
        self.send_response(codigo)
        self.send_header("Content-Type", tipo)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        partes = self.path.strip("/").split("/")
        try:
            if partes == ["1", "oi"]:
                self.responder(200, b"nossa-dash 1\n", "text/plain")
            elif partes == ["1", "minhas"]:
                with uma_vez:
                    Pedido.lista = self.imagens.minhas()
                self.responder(200, "".join(f"{n} {p.stat().st_size} {nome}\n" for n, (nome, p) in enumerate(self.lista)).encode(), "text/plain; charset=utf-8")
            elif len(partes) == 3 and partes[:2] == ["1", "minha"] and partes[2].isdecimal() and int(partes[2]) < len(self.lista):
                self.responder(200, self.lista[int(partes[2])][1].read_bytes())
            elif len(partes) == 3 and partes[0] == "1" and partes[1] in PASTAS and re.fullmatch("[A-Z0-9]{4}", partes[2]):
                with uma_vez:
                    b = self.imagens.do_jogo(partes[1], partes[2])
                self.responder(200 if b else 404, b or b"")
            else:
                self.responder(404)
        except OSError as e:
            if isinstance(e, ConnectionError):
                return  # o DS desistiu
            print("sem imagem agora:", self.path, e, flush=True)
            self.responder(503)


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("--endereco", default="192.168.36.1")
    a.add_argument("--pasta", type=Path, default=Path.home() / "capas")
    a.add_argument("--guardadas", type=Path, default=Path("/var/lib/nossa-dash"))
    o = a.parse_args()
    Pedido.imagens = Imagens(o.pasta, o.guardadas)
    print(f"Nossa Dash: esperando o DS em {o.endereco}:{PORTA}, com as capas de {o.pasta}", flush=True)
    ThreadingHTTPServer((o.endereco, PORTA), Pedido).serve_forever()


if __name__ == "__main__":
    main()
