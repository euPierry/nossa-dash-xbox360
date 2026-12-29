#!/usr/bin/env python3
"""Desenha no PC as telas da dash do Switch e guarda as imagens. Precisa do gcc (ou clang) e do Pillow.
uso: rodar.py <pasta de saída>
Os jogos são inventados e as capas, desenhadas aqui."""
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image, ImageDraw

AQUI = Path(__file__).resolve().parent
SWITCH, DASH = AQUI.parent, AQUI.parent.parent / 'nossa-dash'
FONTES = ['main.c', 'ui.c', 'covers.c', 'looks.c', 'work.c', 'community.c', 'ftp.c', 'pipe.c']
ESTILOS = ['tahoe', 'steamos', 'ps5', 'xbox-series', 'switch-2', 'catalogo', 'xbox-360', 'paineis', 'estante']
JOGOS = ['Lua de Papel', 'Corrida Neon', 'Vale das Raposas', 'Nave Perdida', 'Reino de Vidro', 'Ilha do Farol', 'Pixel Futebol', 'Torre Azul']
CORES = [((38, 48, 110), (240, 200, 120)), ((60, 10, 80), (0, 230, 220)), ((40, 100, 60), (240, 130, 50)), ((15, 20, 40), (150, 170, 255)),
         ((90, 40, 110), (200, 240, 255)), ((20, 110, 150), (255, 230, 120)), ((30, 130, 50), (255, 255, 255)), ((30, 70, 170), (250, 120, 140))]


def capa(n):
    fundo, frente = CORES[n]
    im = Image.new('RGB', (256, 256))
    d = ImageDraw.Draw(im)
    for y in range(256):
        d.line((0, y, 256, y), fill=tuple(int(c * (0.55 + 0.6 * y / 256)) for c in fundo))
    d.ellipse((70, 40, 186, 156), fill=frente)
    d.polygon([(0, 256), (0, 190), (70 + n * 8, 120), (150, 205), (205, 150), (256, 200), (256, 256)], fill=tuple(c // 2 for c in fundo))
    return im


def copia_fontes(para):
    """O gcc antes do 15 não tem #embed: vira uma lista de números. switch/ e nossa-dash/ ficam lado a lado, como no repositório."""
    (para / 'nossa-dash').mkdir()
    for f in DASH.iterdir():
        if f.suffix not in ('.c', '.h', '.inc'):
            continue
        def troca(m):
            return ','.join(map(str, (DASH / m.group(1)).read_bytes()))
        (para / 'nossa-dash' / f.name).write_text(re.sub(r'^#embed "([^"]+)".*$', troca, f.read_text(), flags=re.M))
    os.symlink(SWITCH, para / 'switch')


def compila(t):
    copia_fontes(t)
    dash = t / 'dash'
    fontes = [t / 'nossa-dash' / f for f in FONTES] + [t / 'switch' / f for f in ('comum.c', 'ausente.c', 'rede.c', 'testes/tela_pc.c')]
    opcoes = ['-std=gnu17', '-D_GNU_SOURCE=', '-DNOSSA_SWITCH', '-g', '-O2', '-Wall', '-Wextra', '-Wno-unused-function', '-Wno-format-truncation',
              '-fsanitize=address,undefined', '-include', 'caminho.h', f'-I{t}/switch/inc', f'-I{t}/switch/testes/inc', f'-I{t}/nossa-dash']
    def um(f):
        subprocess.run(['gcc', *opcoes, '-c', str(f), '-o', str(t / (f.stem + '.o'))], check=True)
        return str(t / (f.stem + '.o'))
    with ThreadPoolExecutor(os.cpu_count()) as p:
        objetos = list(p.map(um, fontes))
    subprocess.run(['gcc', '-fsanitize=address,undefined', *objetos, '-lm', '-lpthread', '-o', str(dash)], check=True)
    return dash


def main():
    saida = Path(sys.argv[1]).resolve()
    saida.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        dash = compila(t)
        with ThreadPoolExecutor(os.cpu_count()) as p:
            list(p.map(lambda x: roda(t, dash, saida, *x), enumerate(ESTILOS)))


def roda(t, dash, saida, e, estilo):
    casa = t / estilo / 'casa'
    pasta = casa / 'nossa-dash'
    linhas = []
    for i, nome in enumerate(JOGOS):
        (pasta / 'jogos' / f'{i:016X}').mkdir(parents=True)
        capa(i).save(pasta / 'jogos' / f'{i:016X}' / 'cover.jpg', quality=92)
        linhas.append(f'J {i:016X}|{nome}')
    linhas.append('P hdd:\\switch\\arquivos.nro|Arquivos do SD')
    (casa / 'jogos.txt').write_text('\n'.join(linhas) + '\n')
    (pasta / 'primeira-vez.txt').write_text('feito\n')
    (pasta / 'dados.txt').write_text(f'E {e}\nI 1FF\nK 0\n')
    # depois da procura: início, biblioteca (R troca de área) e configurações (menu)
    roteiro = casa / 'roteiro.txt'
    roteiro.write_text(f'260 foto {estilo}-inicio.ppm\n270 0008\n274 0008\n420 foto {estilo}-andar.ppm\n'
                       f'430 0010\n470 foto {estilo}-menu.ppm\n480 2000\n490 0200\n560 foto {estilo}-direita.ppm\n'
                       # o botão HOME com o menu aberto por cima de outra área: tem de voltar ao começo
                       f'570 0010\n590 casa\n680 foto {estilo}-volta.ppm\n690 fim\n')
    r = subprocess.run([str(dash)], cwd=t / estilo, env={**os.environ, 'PORTE_ROTEIRO': 'casa/roteiro.txt', 'ASAN_OPTIONS': 'detect_leaks=0'},
                       capture_output=True, text=True, timeout=60)
    erros = [l for l in r.stderr.splitlines() if 'runtime error' in l or 'ERROR' in l]
    print(estilo, 'ok' if r.returncode == 0 and not erros else 'FALHOU')
    if r.returncode or erros:
        print(r.stderr[-4000:])
        sys.exit(1)
    for f in (t / estilo).glob('*.ppm'):
        Image.open(f).save(saida / (f.stem + '.png'))


if __name__ == '__main__':
    main()
