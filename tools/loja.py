#!/usr/bin/env python3
"""Cuida da lista de ports da loja (loja/ports.txt).
uso: loja.py conferir   baixa cada arquivo do endereço oficial e confere tamanho, SHA-256, espaço e programa
     loja.py novidades  mostra a última versão publicada de cada projeto e como o pacote vem montado
Só lê os pacotes: nada do que é baixado é executado. Com GITHUB_TOKEN no ambiente, o GitHub aceita mais pedidos."""
import concurrent.futures, hashlib, io, json, os, re, sys, urllib.request, zipfile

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
        elif not itens and linha.startswith('lista ='):
            int(linha.split('=')[1])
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


PRECISOS = 'nome tipo grupo frase projeto autor licenca versao pasta programa endereco tamanho aberto sha256 arte'.split()
CONHECIDOS = PRECISOS + 'id precisa falta dica arquivo criar gravar dentro origem'.split()
CABE = {'id': 15, 'nome': 31, 'grupo': 23, 'dentro': 63, 'frase': 127, 'precisa': 63, 'falta': 47, 'dica': 159, 'arquivo': 95, 'autor': 31, 'licenca': 31,
        'versao': 23, 'pasta': 95, 'programa': 63, 'criar': 63, 'gravar': 42, 'endereco': 255}


def nome_bom(nome):
    """As mesmas regras de good_name em package.c."""
    return 0 < len(nome.encode()) < 200 and all(0 < len(p.encode()) <= 42 and p[-1] not in '. ' and not re.search(r'[/:*?"<>|\x00-\x1f]', p)
                                       for p in nome.split('\\'))


def sobra(nome):
    """A mesma regra de leave_out em package.c: documento de nome longo demais fica fora."""
    ultimo = nome.split('\\')[-1]
    return len(ultimo.encode()) > 42 and ultimo.lower().endswith(('.txt', '.md', '.cache'))


def problemas(i, dados):
    erros = ['falta ' + c for c in PRECISOS if not i.get(c)] + ['não conheço ' + c for c in i if c not in CONHECIDOS]
    erros += ['%s passa de %d letras' % (c, n) for c, n in CABE.items() if len(i.get(c, '').encode()) > n]
    if erros:
        return erros
    if i['tipo'] not in ('port', 'emulador', 'programa'):
        erros.append('tipo desconhecido')
    if bool(i.get('precisa')) != bool(i.get('arquivo')) or bool(i.get('precisa')) != bool(i.get('falta')) or bool(i.get('precisa')) != bool(i.get('dica')):
        erros.append('precisa, falta, dica e arquivo andam juntos')
    if not re.fullmatch(r'(Games|Apps|Content\\0{16})\\[^\\]+', i['pasta']) or not nome_bom(i['pasta']):
        erros.append('pasta fora do lugar')
    if not i['endereco'].startswith('https://github.com/%s/releases/download/' % i['projeto']):
        erros.append('o endereço não é da página oficial do projeto')
    if len(dados) != int(i['tamanho']):
        erros.append('tamanho = %d' % len(dados))
    if hashlib.sha256(dados).hexdigest() != i['sha256']:
        erros.append('sha256 = %s' % hashlib.sha256(dados).hexdigest())
    if i['endereco'].lower().endswith('.zip'):
        with zipfile.ZipFile(io.BytesIO(dados)) as z:
            lista = [(e.filename.replace('/', '\\'), e) for e in z.infolist()]
            lista = [(n, e) for n, e in lista if not sobra(n)]
            for nome, e in lista:
                if not nome_bom(nome.rstrip('\\')) or e.flag_bits & 1 or e.compress_type not in (0, 8):
                    erros.append('a dash não abre %s' % nome)
            if z.testzip():
                erros.append('zip com defeito')
        raizes = {n.split('\\')[0] for n, _ in lista}
        if len(raizes) == 1 and all('\\' in n for n, _ in lista):
            lista = [(n.split('\\', 1)[1], e) for n, e in lista]
        if i.get('dentro'):
            so = i['dentro'].lower() + '\\'
            lista = [(n[len(so):], e) for n, e in lista if n.lower().startswith(so)]
        nomes, aberto = [n for n, _ in lista if n], sum(e.file_size for _, e in lista)
    else:
        nomes, aberto = [i.get('gravar', '')], len(dados)
    if aberto != int(i['aberto']):
        erros.append('aberto = %d' % aberto)
    if i['programa'].lower() not in [n.lower() for n in nomes]:
        erros.append('não achei o programa entre %s' % nomes[:8])
    if any(len(('hdd:\\%s\\%s' % (i['pasta'], n)).encode()) > 250 for n in nomes):
        erros.append('caminho longo demais')
    for fim in ('', '_capa'):
        arte = os.path.join(os.path.dirname(LISTA), 'artes', i['id'] + fim + '.jpg')
        if not os.path.exists(arte) or os.path.getsize(arte) > 400 * 1024:
            erros.append('arte ausente ou com mais de 400 KB: ' + os.path.basename(arte))
    return erros


def um(i):
    try:
        return problemas(i, baixar(i['endereco']))
    except Exception as e:
        return ['%s: %s' % (type(e).__name__, e)]


def conferir(itens):
    ruins = 0
    if len({i['id'] for i in itens}) != len(itens) or len({i.get('pasta', '').lower() for i in itens}) != len(itens):
        sys.exit('id ou pasta repetidos')
    # três por vez: a lista é grande e cada pacote fica inteiro na memória
    for i, erros in zip(itens, concurrent.futures.ThreadPoolExecutor(3).map(um, itens)):
        print('%-12s %s' % (i['id'], 'certo' if not erros else 'ERRO\n    ' + '\n    '.join(erros)))
        ruins += bool(erros)
    sys.exit(1 if ruins else 0)


if __name__ == '__main__':
    modo = sys.argv[1] if len(sys.argv) > 1 else ''
    if modo == 'conferir':
        conferir(ler())
    elif modo == 'novidades':
        novidades(ler())
    else:
        sys.exit(__doc__)
