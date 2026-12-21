#!/usr/bin/env python3
"""Prévia da tela inicial desenhada a partir das posições do Aurora_Main.xui.
uso: preview.py <pasta_skin> <Aurora_Main.xui> <arte.png> <saida.png>"""
import sys, xml.etree.ElementTree as ET
from PIL import Image, ImageDraw, ImageFont
sk, xui, art, out = sys.argv[1:]
W,H=1280,720
F={'Segoe UI Bold':'/System/Library/Fonts/Supplemental/Arial Bold.ttf','Segoe UI Semibold':'/System/Library/Fonts/Supplemental/Arial Bold.ttf','Segoe UI Regular':'/System/Library/Fonts/Supplemental/Arial.ttf'}
root=ET.parse(xui).getroot()
el={}
for e in root.iter():
    p=e.find('Properties')
    if e.tag.startswith('Xui') and p is not None and p.find('Id') is not None: el[p.findtext('Id')]=(e.tag,p)
def g(p,k,d=None): v=p.findtext(k); return v if v is not None else d
def pos(p): v=[float(x) for x in g(p,'Position','0,0,0').split(',')]; return v[0],v[1]
def size(p): return float(g(p,'Width','0')),float(g(p,'Height','0'))
im=Image.open(sk+'/Images/Background/Aurora.Background.jpg').convert('RGBA')
a=Image.open(art).convert('RGBA'); s=max(W/a.width,H/a.height); a=a.resize((int(a.width*s),int(a.height*s))).crop((0,0,W,H))
im.alpha_composite(a)
im.alpha_composite(Image.open(sk+'/Images/Background/Deck.Header.Fade.png'))
d=ImageDraw.Draw(im)
def img(i):
    t,p=el[i]; x,y=pos(p); w,h=size(p); src=Image.open(sk+'/'+g(p,'ImagePath').replace('\\','/')).convert('RGBA').resize((round(w),round(h)))
    im.alpha_composite(src,(round(x),round(y)))
def txt(i,s=None):
    t,p=el[i]; x,y=pos(p); px=float(g(p,'PointSize'))*0.5
    c=g(p,'TextColor'); col=tuple(int(c[k:k+2],16) for k in (4,6,8))
    d.text((x,y+2),s or g(p,'Text'),font=ImageFont.truetype(F.get(g(p,'Font'),F['Segoe UI Regular']),round(px*0.95)),fill=col)
# capas em pé (posição calculada do layout de capas)
hx,hy=pos(el['HeroPanel'][1]); hw,hh=size(el['HeroPanel'][1])
cols=[(120,60,70),(60,110,80),(110,90,50),(80,70,120),(50,100,110),(130,80,40),(90,60,100)]
x=64+0.9*456; bottom=0.9*(56+182)+0.9*225
for c in cols:
    w,h=135,202.5; gimg=Image.new('RGBA',(round(w),round(h))); gd=ImageDraw.Draw(gimg)
    for yy in range(round(h)): gd.line((0,yy,w,yy),fill=tuple(int(v*(0.6+0.6*yy/h)) for v in c)+(255,))
    im.alpha_composite(gimg,(round(x),round(bottom-h))); x+=0.9*166
img('HeroPanel')
hp=el['HeroArt'][1]; x,y=pos(hp); w,h=size(hp); im.alpha_composite(a.resize((round(w),round(h))),(round(x),round(y)))
img('HeroFrame')
txt('RowLabel')
txt('GameTitleInfo','Nome do Jogo'); txt('GameListCounterInfo','1 de 12')
for i in range(3): txt('Tab%d'%i)
img('TabLine')
for i in range(3): img('Card%d'%i); txt('CardT%d'%i); txt('CardS%d'%i)
img('Footer')
f=lambda sz,b=False: ImageFont.truetype(F['Segoe UI Bold' if b else 'Segoe UI Regular'],sz)
for bid,b,label,col in [('InfoButton','BK','Menu',(220,222,223)),('SettingsButton','ST','Acesso rápido',(220,222,223)),('LaunchButton','A','Jogar',(89,191,64)),('BrowseButton','X','Navegar',(26,159,255)),('DetailsButton','Y','Detalhes',(255,200,44)),('ViewButton','B','Ver',(229,72,77))]:
    x,y=pos(el[bid][1]); cy=y+16
    d.ellipse((x,cy-10,x+20,cy+10),fill=(61,68,80)); d.text((x+10,cy),b,font=f(10 if len(b)>1 else 11,True),fill=col,anchor='mm'); d.text((x+27,cy),label,font=f(13),fill=(184,188,191),anchor='lm')
x,y=pos(el['SignedIn'][1]); d.text((1240,14),'21:40',font=f(14),fill=(220,222,223),anchor='ra'); d.rectangle((1190,30,1218,58),fill=(127,179,74)); d.text((1180,44),'Perfil',font=f(14,True),fill=(220,222,223),anchor='rm')
im.convert('RGB').save(out)
