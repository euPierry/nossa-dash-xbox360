# Serve, só para leitura, os jogos extraídos de /jogos (uma pasta por jogo, com default.xex).
#   /lista              -> "bytes<TAB>pasta"
#   /jogo?n=PASTA       -> "bytes<TAB>caminho", com default.xex por último
#   /arquivo?n=PASTA&p=CAMINHO   (aceita Range: bytes=N-)
import os, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit, parse_qs

ROOT = os.path.realpath(sys.argv[1])
PORT = int(sys.argv[2])
BAD = set('<>:"/\\|?*+,;=')

def valid(name):
    # limites do HD do Xbox (FATX) e do protocolo
    return 0 < len(name) <= 42 and name.isascii() and name.isprintable() and not (set(name) & BAD) and name not in (".", "..")

def inside(*parts):
    path = os.path.realpath(os.path.join(ROOT, *parts))
    return path if path.startswith(ROOT + os.sep) else None

def files(game):
    base = inside(game)
    out = []
    for folder, _, names in os.walk(base):
        for name in names:
            rel = os.path.relpath(os.path.join(folder, name), base)
            if all(valid(p) for p in rel.split(os.sep)) and inside(game, rel):
                out.append((os.path.getsize(os.path.join(base, rel)), rel.replace(os.sep, "\\")))
    return sorted(out, key=lambda f: (f[1].lower() == "default.xex", f[1].lower()))

def games():
    out = []
    for name in sorted(os.listdir(ROOT), key=str.lower):
        path = inside(name)
        if path and valid(name) and os.path.isdir(path) and any(f.lower() == "default.xex" for f in os.listdir(path)):
            out.append((sum(f[0] for f in files(name)), name))
    return out

class Handler(BaseHTTPRequestHandler):
    def text(self, rows):
        body = "".join("%d\t%s\n" % r for r in rows).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urlsplit(self.path)
        q = {k: v[0] for k, v in parse_qs(url.query).items()}
        name = q.get("n", "")
        if url.path == "/lista":
            return self.text(games())
        if not valid(name) or not inside(name):
            return self.send_error(404)
        if url.path == "/jogo":
            return self.text(files(name))
        path = inside(name, q.get("p", "").replace("\\", "/"))
        if url.path != "/arquivo" or not path or not os.path.isfile(path):
            return self.send_error(404)
        size = os.path.getsize(path)
        start = 0
        value = self.headers.get("Range", "")
        if value.startswith("bytes=") and value.endswith("-") and value[6:-1].isdigit():
            start = min(int(value[6:-1]), size)
        self.send_response(206 if start else 200)
        self.send_header("Content-Length", str(size - start))
        self.end_headers()
        with open(path, "rb") as f:
            f.seek(start)
            while True:
                block = f.read(1 << 18)
                if not block:
                    break
                self.wfile.write(block)

ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
