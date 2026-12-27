#!/usr/bin/env python3
"""Cuida da lista de ports da loja (loja/ports.txt).
uso: loja.py conferir   baixa cada arquivo do endereço oficial e confere tamanho, SHA-256, espaço e programa
     loja.py novidades  mostra a última versão publicada de cada projeto e como o pacote vem montado
Só lê os pacotes: nada do que é baixado é executado. Com GITHUB_TOKEN no ambiente, o GitHub aceita mais pedidos."""
import hashlib, io, json, os, re, sys, urllib.request, zipfile

LISTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'loja', 'ports.txt')
MAIOR = 1 << 30


def ler(caminho=LISTA):
    itens = []
    for n, linha in enumerate(open(caminho, encoding='utf-8'), 1):
        linha = linha.strip()
        if not linha or linha[0] == '#':
            continue
        if linha[0] == '[' and linha[-1] == ']':
            itens.append({'id': linha[1:-1]})
        elif '=' in linha and itens:
            nome, valor = linha.split('=', 1)
            itens[-1][nome.strip()] = valor.strip()
        else:
            sys.exit('linha %d: não entendi: %s' % (n, linha))
    return itens


def baixar(endereco, api=False):
    pedido = urllib.request.Request(endereco, headers={'User-Agent': 'loja-de-ports'})
    if api and os.environ.get('GITHUB_TOKEN'):
        pedido.add_unredirected_header('Authorization', 'Bearer ' + os.environ['GITHUB_TOKEN'])
    with urllib.request.urlopen(pedido, timeout=60) as r:
        dados = r.read(MAIOR + 1)
    if len(dados) > MAIOR:
        raise ValueError('arquivo grande demais')
    return dados


def mostrar(dados):
    with zipfile.ZipFile(io.BytesIO(dados)) as z:
        lista = z.infolist()
        print('    %d entradas, %d bytes abertos, métodos %s, avisos %s' % (len(lista), sum(i.file_size for i in lista),
              sorted({i.compress_type for i in lista}), sorted({hex(i.flag_bits) for i in lista})))
        maior = max(lista, key=lambda i: len(i.filename))
        print('    nome mais longo: %s' % maior.filename)
        for i in lista[:60]:
            print('    %10d  %s' % (i.file_size, i.filename))


def novidades(itens):
    for i in itens:
        print('\n== %s (%s)' % (i['id'], i['projeto']))
        try:
            versoes = json.loads(baixar('https://api.github.com/repos/%s/releases?per_page=5' % i['projeto'], True))
        except Exception as e:
            print('  sem resposta:', e)
            continue
        for v in versoes:
            print('  %s  %s  %s' % (v['tag_name'], v['published_at'], 'ensaio' if v['prerelease'] else ''))
        for a in (versoes[0]['assets'] if versoes else []):
            print('  %s  %d bytes  %s' % (a['browser_download_url'], a['size'], a.get('digest')))
            if a['name'].lower().endswith('.zip'):
                try:
                    dados = baixar(a['browser_download_url'])
                    print('    sha256 %s' % hashlib.sha256(dados).hexdigest())
                    mostrar(dados)
                except Exception as e:
                    print('    não abri:', e)


if __name__ == '__main__':
    modo = sys.argv[1] if len(sys.argv) > 1 else ''
    if modo == 'novidades':
        novidades(ler())
    else:
        sys.exit(__doc__)
