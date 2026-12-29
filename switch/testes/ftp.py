#!/usr/bin/env python3
"""Abre a dash do Switch no PC e usa o FTP dela como um programa de FTP usaria. uso: ftp.py [imagem.png da tela Rede e FTP]"""
import ftplib, hashlib, io, os, re, socket, subprocess, sys, tempfile, threading, time
from pathlib import Path
from PIL import Image
from rodar import compila

GRANDE = os.urandom(1 << 20) * 40


def entra(senha, usuario='nossa'):
    f = ftplib.FTP()
    f.connect('127.0.0.1', 2121, 20)
    f.login(usuario, senha)
    return f


def recusa(acao, *a):
    try:
        acao(*a)
    except ftplib.Error:
        return
    raise SystemExit(f'deixou passar: {a}')


def baixa(f, nome, desde=None):
    b = io.BytesIO()
    f.retrbinary('RETR ' + nome, b.write, rest=desde)
    return b.getvalue()


def testa(casa):
    cfg = casa / 'nossa-dash' / 'ftp.cfg'
    for _ in range(100):
        try:
            socket.create_connection(('127.0.0.1', 2121), 1).close()
            break
        except OSError:
            time.sleep(0.1)
    usuario, senha = cfg.read_text().split()
    assert usuario == 'nossa' and re.fullmatch('[a-z2-9]{8}', senha), cfg.read_text()
    recusa(entra, 'errada')
    solto = ftplib.FTP()
    solto.connect('127.0.0.1', 2121, 20)
    recusa(solto.sendcmd, 'PASV')
    recusa(solto.sendcmd, 'DELE nossa-dash/dados.txt')

    f = entra(senha)
    assert 'UTF8' in f.sendcmd('FEAT')
    assert {'switch', 'nossa-dash', 'jogos.txt'} <= set(f.nlst()), f.nlst()
    f.mkd('/atmosphere')
    f.mkd('/atmosphere/contents')
    f.cwd('/atmosphere/contents')
    assert f.pwd() == '/atmosphere/contents'
    # nome comprido e com acento, como os dos jogos
    nome = 'Coração de Vidro Edição Completa ' + 'x' * 90 + ' [0100ABCD00000000][v0].nsp'
    f.storbinary('STOR ' + nome, io.BytesIO(GRANDE))
    assert (casa / 'atmosphere/contents' / nome).read_bytes() == GRANDE
    assert f.size(nome) == len(GRANDE) and nome in f.nlst()
    assert baixa(f, nome) == GRANDE
    assert baixa(f, nome, 1000) == GRANDE[1000:]
    f.storbinary('STOR meio', io.BytesIO(GRANDE[:5000]))
    f.storbinary('STOR meio', io.BytesIO(GRANDE[5000:9000]), rest=5000)
    assert (casa / 'atmosphere/contents/meio').read_bytes() == GRANDE[:9000]
    f.storbinary('STOR vazio', io.BytesIO(b''))
    assert baixa(f, 'vazio') == b''
    f.rename('meio', '/switch/outro nome.txt')
    assert f.size('/switch/outro nome.txt') == 9000
    f.rename('vazio', '/switch/outro nome.txt')
    assert f.size('/switch/outro nome.txt') == 0
    recusa(f.rename, '/switch/outro nome.txt', '/atmosphere')
    recusa(f.rename, 'nada', 'coisa')
    f.delete(nome)
    f.cwd('/')
    f.rmd('/atmosphere/contents')
    assert not (casa / 'atmosphere/contents').exists()
    # nada fora do cartão
    for fora in ('../segredo', '/../segredo', 'switch/../../segredo', '..\\segredo', 'sdmc:/x', 'hdd:x', '/etc/../../segredo', 'a' * 256, 'b/' * 300 + 'c'):
        recusa(f.size, fora)
        recusa(f.cwd, fora)
        recusa(f.delete, fora)
        recusa(f.storbinary, 'STOR ' + fora, io.BytesIO(b'x'))
        recusa(f.rename, '/switch/outro nome.txt', fora)
    recusa(f.rmd, '/')
    recusa(f.sendcmd, 'PORT 127,0,0,1,9,9')

    # várias conexões ao mesmo tempo, e uma que cai no meio
    erros = []
    def envia(n):
        try:
            g = entra(senha)
            for k in range(3):
                g.storbinary(f'STOR /switch/v{n}-{k}', io.BytesIO(GRANDE[n * 1000:8000000]))
            g.quit()
        except Exception as e:
            erros.append(e)
    linhas = [threading.Thread(target=envia, args=(n,)) for n in range(4)]
    for t in linhas:
        t.start()
    for t in linhas:
        t.join()
    assert not erros, erros
    for n in range(4):
        for k in range(3):
            assert (casa / f'switch/v{n}-{k}').read_bytes() == GRANDE[n * 1000:8000000]
    g = entra(senha)
    dados = g.transfercmd('STOR /switch/caiu')
    dados.sendall(GRANDE[:100000])
    g.sock.close()
    dados.close()
    parados = [socket.create_connection(('127.0.0.1', 2121), 5) for _ in range(12)]
    for p in parados:
        p.settimeout(5)
    primeiras = [p.recv(100) for p in parados]
    assert any(p.startswith(b'421') for p in primeiras), primeiras
    for p in parados:
        p.close()
    f.voidcmd('NOOP')
    # a porta é aberta de novo a cada 15 s: a conexão antiga segue e uma nova entra
    time.sleep(17)
    f.voidcmd('NOOP')
    entra(senha).quit()
    return f


def main():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        dash = compila(t)
        casa = t / 'casa'
        (casa / 'nossa-dash').mkdir(parents=True)
        (casa / 'switch').mkdir()
        (casa / 'jogos.txt').write_text('J 0000000000000001|Teste\n')
        (t / 'segredo').write_text('fora do cartão')
        (casa / 'nossa-dash/primeira-vez.txt').write_text('feito\n')
        (casa / 'nossa-dash/dados.txt').write_text('E 4\nI 1FF\nK 0\n')
        # estilo Switch: baixo vai para a barra, e o oitavo botão dela é Rede e FTP
        roteiro = casa / 'roteiro.txt'
        roteiro.write_text('100 0002\n' + ''.join(f'{120 + 15 * i} 0008\n' for i in range(7)) + '240 1000\n320 foto rede.ppm\n')
        p = subprocess.Popen([str(dash)], cwd=t, stderr=open(t / 'erros', 'w'),
                             env={**os.environ, 'PORTE_ROTEIRO': 'casa/roteiro.txt', 'PORTE_REDE': '1', 'ASAN_OPTIONS': 'detect_leaks=0'})
        try:
            f = testa(casa)
            assert p.poll() is None, 'a dash caiu'
            assert (t / 'segredo').read_text() == 'fora do cartão'
            f.quit()
        finally:
            p.terminate()
            p.wait()
            erros = (t / 'erros').read_text()
            if 'runtime error' in erros or 'Sanitizer' in erros or sys.exc_info()[0]:
                print(erros[-4000:])
        assert 'runtime error' not in erros and 'Sanitizer' not in erros
        if len(sys.argv) > 1:
            Image.open(t / 'rede.ppm').save(sys.argv[1])
    print('ftp ok')


main()
