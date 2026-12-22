#!/usr/bin/env python3
"""Gera roots.inc: os certificados raiz que o GitHub usa ou pode vir a usar.
Uso: gen_roots.py cacert.pem > roots.inc   (cacert.pem: https://curl.se/docs/caextract.html)"""
import re
import sys

NAMES = ["ISRG Root X1", "ISRG Root X2", "USERTrust ECC Certification Authority", "USERTrust RSA Certification Authority",
         "Sectigo Public Server Authentication Root E46", "Sectigo Public Server Authentication Root R46",
         "DigiCert Global Root G2", "DigiCert Global Root G3", "DigiCert TLS ECC P384 Root G5", "DigiCert TLS RSA4096 Root G5"]
text = open(sys.argv[1]).read()
found = dict(re.findall(r"\n([^\n]+)\n=+\n(-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----)", text, re.S))
print("// Gerado por gen_roots.py a partir da lista da Mozilla (MPL 2.0). Não editar.")
print("static const char roots_pem[] =")
for name in NAMES:
    print(f"\t// {name}")
    for line in found[name].splitlines():
        print(f'\t"{line}\\n"')
print("\t;")
