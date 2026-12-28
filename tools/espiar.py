#!/usr/bin/env python3
"""Temporário: olha as versões publicadas de cada candidato e o que vem nos pacotes. Só lê, nada é executado."""
import hashlib, io, json, os, re, subprocess, sys, tempfile, urllib.request, urllib.error, zipfile
T=os.environ.get('GITHUB_TOKEN')
def pega(u, api=False, teto=400<<20):
    p=urllib.request.Request(u,headers={'User-Agent':'loja-de-ports'})
    if api and T: p.add_unredirected_header('Authorization','Bearer '+T)
    with urllib.request.urlopen(p,timeout=90) as r:
        d=r.read(teto+1)
    if len(d)>teto: raise ValueError('grande')
    return d
def lista(nome,d):
    if d[:4]==b'PK\3\4':
        with zipfile.ZipFile(io.BytesIO(d)) as z:
            return [(i.file_size,i.filename,i.compress_type,i.flag_bits&1) for i in z.infolist()]
    if d[:4]==b'XEX2': return [(len(d),nome,0,0)]
    with tempfile.TemporaryDirectory() as t:
        f=os.path.join(t,'p'); open(f,'wb').write(d)
        s=subprocess.run(['7z','l','-slt','-p',f],capture_output=True,text=True,stdin=subprocess.DEVNULL).stdout
    o=[];c={}
    for l in s.split('----------')[-1].splitlines()+['']:
        if ' = ' in l: k,v=l.split(' = ',1);c[k]=v
        elif not l and c.get('Path'): o.append((int(c.get('Size') or 0),c['Path'],99,0));c={}
    return o
for r in open(sys.argv[1]).read().split():
    s={'repo':r}
    try:
        i=json.loads(pega('https://api.github.com/repos/'+r,True)); s['lic']=(i.get('license')or{}).get('spdx_id'); s['branch']=i['default_branch']; s['pai']=(i.get('parent')or{}).get('full_name')
        v=json.loads(pega('https://api.github.com/repos/%s/releases?per_page=8'%r,True)); s['v']=[]
        olhou=0
        for x in v:
            e={'tag':x['tag_name'],'em':x['published_at'],'pre':x['prerelease'],'nota':(x['body']or'')[:700] if not olhou else '','a':[]}
            tem=False
            for a in x['assets']:
                b={'n':a['name'],'t':a['size'],'u':a['browser_download_url']}
                if olhou<1 and re.search(r'\.(zip|7z|rar|xex)$',a['name'],re.I) and a['size']<400<<20 and len(e['a'])<8:
                    try:
                        d=pega(a['browser_download_url']); b['h']=hashlib.sha256(d).hexdigest()
                        L=lista(a['name'],d); b['q']=len(L); b['ab']=sum(q[0] for q in L); b['m']=sorted({q[2] for q in L}); b['longo']=max((len(p) for q in L for p in re.split(r'[\\/]',q[1])),default=0)
                        b['xex']=[q[1] for q in L if q[1].lower().endswith('.xex')]; b['l']=[(q[0],q[1]) for q in L][:9000]; b['grandes']=sorted(L,reverse=True)[:4]
                        tem=tem or bool(b['xex'])
                    except Exception as y: b['erro']=repr(y)[:150]
                e['a'].append(b)
            olhou+=tem; s['v'].append(e)
    except Exception as y: s['erro']=repr(y)[:200]
    print('@@'+json.dumps(s,ensure_ascii=False),flush=True)
