# Tira dos pacotes do compilador só o que o plugin precisa: microcódigo, registradores e literais.
import re, struct
src = open("shaders.h").read()
out = ["// gerado por filtro/extrair.py a partir de filtro.vert e filtro.frag"]
for nome, curto in (("filtro_vert", "vs"), ("filtro_frag", "ps")):
    c = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{8}", re.search(nome + r"_container\[\] = \{(.*?)\};", src, re.S).group(1))]
    r = c[c[6] // 4:]
    ini, n = (c[1] + r[0]) // 4, r[1] // 4
    code = c[ini:ini + n]; assert len(code) == n
    out.append("static const uint32_t %s_code[%d] = {%s};" % (curto, n, ",".join("0x%08X" % w for w in code)))
    out.append("#define %s_PROGRAM 0x%08Xu\n#define %s_CONTEXT 0x%08Xu" % (curto.upper(), r[2], curto.upper(), r[3]))
    lits = re.findall(r"\{ (\d+), \{ ([^}]*) \} \}", re.search(nome + r"_literals\[\] = \{(.*?)\n\};", src, re.S).group(1))
    linhas = []
    for reg, vals in lits:
        bits = [struct.unpack(">I", struct.pack(">f", float(v.strip().rstrip("f"))))[0] for v in vals.split(",")]
        linhas.append("{%s,{%s}}" % (reg, ",".join("0x%08X" % b for b in bits)))
    out.append("static const struct { uint32_t reg, v[4]; } %s_lit[%d] = {%s};" % (curto, len(linhas), ",".join(linhas)))
    print(nome, "microcodigo", n, "palavras, program %08X context %08X" % (r[2], r[3]))
open("../filtro.h", "w").write("\n".join(out) + "\n")
print([ "%08X" % struct.unpack(">I", struct.pack(">f", v))[0] for v in (-0.5, 0.0, 1279.5, 719.5, 640.0, -360.0, 360.0, 1.0, 0.5)])
