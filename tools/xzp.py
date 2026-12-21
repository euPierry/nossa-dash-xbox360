#!/usr/bin/env python3
"""Extract/pack Aurora .xzp (XUIZ) skin packages. Usage: xzp.py x in.xzp outdir | xzp.py c indir out.xzp [template.xzp]"""
import struct, sys, os
def read(p):
    b = open(p,'rb').read()
    assert b[:4]==b'XUIZ'
    ver, total, z, tlen = struct.unpack('>IIII', b[4:20]); cnt, = struct.unpack('>H', b[20:22])
    pos, ents = 22, []
    for _ in range(cnt):
        size, off, nl = struct.unpack('>IIB', b[pos:pos+9]); pos += 9
        # XUIZ 3 (skins do sistema) usa nome ASCII; o Aurora (5) usa UTF-16
        w = 1 if ver <= 3 else 2
        name = b[pos:pos+nl*w].decode('ascii' if w == 1 else 'utf-16-be'); pos += nl*w
        ents.append((name, off, size))
    return b, ver, ents, pos
if __name__ == '__main__':
    op = sys.argv[1]
    if op == 'x':
        b, ver, ents, data = read(sys.argv[2]); out = sys.argv[3]
        for n, off, sz in ents:
            p = os.path.join(out, *n.replace('\\','/').split('/')); os.makedirs(os.path.dirname(p) or out, exist_ok=True)
            open(p,'wb').write(b[data+off:data+off+sz])
        print(len(ents), 'files, data@', hex(data), 'end', hex(data+max(o+s for _,o,s in ents)), 'filesize', hex(len(b)))
    elif op == 'c':
        src, out = sys.argv[2], sys.argv[3]
        names = sorted(os.path.relpath(os.path.join(r,f), src) for r,_,fs in os.walk(src) for f in fs if not f.startswith('.'))
        ver = 1
        if len(sys.argv) > 4:
            ver = read(sys.argv[4])[1]
            order = [n.replace('\\','/') for n,_,_ in read(sys.argv[4])[2]]
            names = [n for n in order if n in names] + [n for n in names if n not in order]
        tab, blob = b'', b''
        for n in names:
            d = open(os.path.join(src,n),'rb').read(); xn = n.replace('/','\\')
            tab += struct.pack('>IIB', len(d), len(blob), len(xn)) + xn.encode('ascii' if ver <= 3 else 'utf-16-be'); blob += d
        hdr = b'XUIZ' + struct.pack('>IIII', ver, 22+len(tab)+len(blob), 0, len(tab)) + struct.pack('>H', len(names))
        open(out,'wb').write(hdr + tab + blob); print(len(names), 'files packed')
