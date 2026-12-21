#!/usr/bin/env python3
"""Recria a tela inicial do protótipo SteamOS (xbox-dash/index.html) no Aurora_Main.xui.
uso: layout_main.py Aurora_Main.xui   (sempre a partir do original)

O protótipo é 1280x800; aqui tudo é escalado por 0,9 e centralizado na tela 1280x720:
    x' = 64 + 0,9*x      y' = 0,9*y
Peças:
- cabeçalho: arte do jogo em tela cheia com 55% de opacidade, some até y=423 (.hdr/.fade)
- "Jogos recentes" (.rgLabel)
- capa larga em foco: a arte do jogo selecionado num quadro 400x225 escalado 1,08 com contorno branco (.cap.wide.f)
- demais capas em pé 150x225 ao lado (fileira do Aurora, ver a fileira de capas do Aurora)
- nome do jogo + contador (.meta), abas (.tabs), 3 cartões (.news)
- barra de cima com relógio/perfil (.top), rodapé (.foot)
Mexe na Position E nos keyframes de Position das animações."""
import sys, copy
import xml.etree.ElementTree as ET

K = 0.9
def X(x): return 64 + K * x
def Y(y): return K * y

# posições finais (x, y) dos elementos que já existem
TARGET = {
    'GameTitleInfo':       (X(40), Y(56 + 430) - 4),
    'GameListCounterInfo': (X(40), Y(56 + 430) + 20),
    'DiscIndicator':       (X(40) + 330, Y(56 + 430) + 6),
    'SignedIn':            (700, 4),
    'GameDVD':             (700, 4),
    'StatusInfo':          (557, 12),
    'InfoButton':          (X(28) - 64 + 25, 682),     # esquerda: G Menu, ≡ Acesso rápido
    'SettingsButton':      (X(28) - 64 + 165, 682),
    'LaunchButton':        (760, 682),                  # direita: A Jogar, X Opções, B Voltar...
    'BrowseButton':        (890, 682),
    'DetailsButton':       (1020, 682),
    'ViewButton':          (1150, 682),
    'Filter':              (1150, 682),
}
SHIFT = {'texCoverflow': (0, -45)}          # fileira centrada em y'~315
HIDE = {'titlePanel', 'RSSFeed', 'buttonPanel'}
TEXTSTYLE_LEFT = '16400'                    # mesmo estilo do gamertag (alinhado à esquerda)

def vec(s): return [float(v) for v in s.split(',')]
def fmt(v): return ','.join('%f' % x for x in v)

def props(tag, **kv):
    e = ET.Element(tag); p = ET.SubElement(e, 'Properties')
    for k, v in kv.items():
        ET.SubElement(p, k).text = v
    return e

def image(id_, x, y, w, h, path):
    return props('XuiImage', Id=id_, Width='%f' % w, Height='%f' % h,
                 Position=fmt([x, y, 0]), ImagePath='Images\\Deck\\' + path, SizeMode='1')

def text(id_, x, y, w, px, s, color='0xffdcdedf', font='Segoe UI Semibold'):
    # texto desenhado em dobro e reduzido pela metade (padrão da skin, fica mais nítido)
    return props('XuiText', Id=id_, Width='%f' % (w * 2), Height='%f' % (px * 3),
                 Position=fmt([x, y, 0]), Scale='0.500000,0.500000,1.000000', Text=s,
                 TextColor=color, DropShadowColor='0x00000000', PointSize='%f' % (px * 2),
                 Font=font, TextStyle=TEXTSTYLE_LEFT)

def main(path):
    tree = ET.parse(path); root = tree.getroot()
    byid = {}
    for e in root.iter():
        p = e.find('Properties')
        if e.tag.startswith('Xui') and p is not None and p.find('Id') is not None:
            byid[p.find('Id').text] = e
    delta = {}
    for i, (tx, ty) in TARGET.items():
        p = byid[i].find('Properties'); pos = p.find('Position')
        if pos is None:
            pos = ET.SubElement(p, 'Position'); pos.text = '0,0,0'
        v = vec(pos.text); delta[i] = (tx - v[0], ty - v[1]); v[0], v[1] = tx, ty; pos.text = fmt(v)
    for i, d in SHIFT.items():
        p = byid[i].find('Properties'); pos = p.find('Position'); v = vec(pos.text)
        v[0] += d[0]; v[1] += d[1]; pos.text = fmt(v); delta[i] = d
    for i in HIDE:
        p = byid[i].find('Properties'); s = p.find('Show')
        if s is None: s = ET.SubElement(p, 'Show')
        s.text = 'false'
    for tl in root.iter('Timeline'):
        i = tl.findtext('Id'); pr = [t.text for t in tl.findall('TimelineProp')]
        if i in HIDE and 'Show' in pr:
            k = pr.index('Show')
            for kf in tl.findall('KeyFrame'): kf.findall('Prop')[k].text = 'false'
        if i in delta and 'Position' in pr:
            k = pr.index('Position'); dx, dy = delta[i]
            for kf in tl.findall('KeyFrame'):
                q = kf.findall('Prop')[k]; v = vec(q.text); v[0] += dx; v[1] += dy; q.text = fmt(v)
    # nome do jogo (18px, branco, negrito) e linha de baixo (14px, apagado)
    gp = byid['GameTitleInfo'].find('Properties')
    gp.find('PointSize').text = '%f' % (18 * K * 2); gp.find('Font').text = 'Segoe UI Bold'
    gp.find('TextColor').text = '0xffffffff'; gp.find('TextStyle').text = TEXTSTYLE_LEFT
    cp = byid['GameListCounterInfo'].find('Properties')
    cp.find('PointSize').text = '%f' % (14 * K * 2); cp.find('TextStyle').text = TEXTSTYLE_LEFT

    # cabeçalho: degradê por cima da arte
    wrap = byid['BackgroundWrapper']
    fade = props('XuiImage', Id='HeaderFade', Width='1280.000000', Height='720.000000',
                 ImagePath='Images\\Background\\Deck.Header.Fade.png')
    wrap.insert(list(wrap).index(byid['BackgroundPresenter']) + 1, fade)

    # peças novas, por cima da fileira de capas e por baixo dos botões
    app = byid['ApplicationLayer']; at = list(app).index(byid['CoverflowWrapper']) + 1
    new = []
    new.append(text('RowLabel', X(40), Y(56 + 150) - 12, 300, 15 * K, 'Jogos recentes'))
    # capa larga em foco: 400x225 * 1,08, crescendo a partir da base (transform-origin bottom)
    w, h = 400 * K * 1.08, 225 * K * 1.08
    x0 = X(40) - (w - 400 * K) / 2; y0 = Y(56 + 182) + 225 * K - h
    new.append(image('HeroPanel', x0, y0, w, h, 'Deck.Hero.Panel.png'))
    hero = copy.deepcopy(byid['BackgroundPresenter']); hp = hero.find('Properties')
    hp.find('Id').text = 'HeroArt'; hp.find('Width').text = '%f' % w; hp.find('Height').text = '%f' % h
    ET.SubElement(hp, 'Position').text = fmt([x0, y0, 0])
    new.append(hero)
    new.append(image('HeroFrame', x0 - 3, y0 - 3, w + 6, h + 6, 'Deck.Hero.Frame.png'))
    # abas
    tx = X(40)
    for i, t in enumerate(['Novidades', 'Homebrew', 'Recomendados']):
        new.append(text('Tab%d' % i, tx, Y(56 + 500), 200, 15 * K, t,
                        '0xffffffff' if i == 0 else '0xff8b929a'))
        if i == 0:
            new.append(image('TabLine', tx, Y(56 + 500) + 22, 74, 3, 'Deck.Tab.Underline.png'))
        tx += len(t) * 15 * K * 0.6 + 28 * K
    # cartões
    cards = [('Biblioteca', 'Jogos do HD e do pendrive'),
             ('Homebrew', 'XeXMenu, DashLaunch e apps'),
             ('Configurações', 'Start abre as opções')]
    cw = (1200 - 2 * 16) / 3 * K
    for i, (t, s) in enumerate(cards):
        cx = X(40) + i * (cw + 16 * K); cy = Y(56 + 548)
        new.append(image('Card%d' % i, cx, cy, cw, 150 * K, 'Deck.Card.%d.png' % (i + 1)))
        tx0 = cx + cw * 0.46 + 14 * K
        new.append(text('CardT%d' % i, tx0, cy + 14 * K, cw * 0.5, 15 * K, t, '0xffffffff', 'Segoe UI Bold'))
        new.append(text('CardS%d' % i, tx0, cy + 38 * K, cw * 0.5, 13 * K, s, '0xff8b929a', 'Segoe UI Regular'))
    # rodapé (48px no protótipo)
    new.append(image('Footer', 0, 720 - 48 * K, 1280, 48 * K, 'Deck.Footer.png'))
    for k, e in enumerate(new):
        app.insert(at + k, e)
    tree.write(path, encoding='utf-8', xml_declaration=False)
    print('ok', path, len(new), 'peças novas')

if __name__ == '__main__':
    main(sys.argv[1])
