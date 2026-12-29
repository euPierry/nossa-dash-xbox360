#!/bin/bash
# Monta os arquivos da dash do Switch: o zip para copiar no cartão e o que a atualização pela internet lê.
# Uso: tools/pacote-switch.sh <pasta com nossa-dash.nro e menu.nsp> <pasta de saída> <versão>
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
built=${1:?falta a pasta com os programas} out=${2:?falta a pasta de saída} version=${3:?falta a versão}
[[ $version =~ ^[0-9]+\.[0-9]+$ ]] || { echo "::error::versão estranha: $version" >&2; exit 1; }
grep -aqF "Nossa Dash $version instalada" "$built/nossa-dash.nro" || { echo "::error::o .nro não é a $version" >&2; exit 1; }
mkdir -p "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/switch" "$stage/nossa-dash" "$stage/atmosphere/hosts"
cp "$built/nossa-dash.nro" "$stage/switch/"
cp "$built/menu.nsp" "$root/LICENSE" "$root/LICENCAS.txt" "$root/switch/LICENCAS-SWITCH.txt" "$root/switch/LEIA-ME.txt" "$stage/nossa-dash/"
cp "$root/switch/emummc.txt" "$stage/atmosphere/hosts/"
(cd "$stage" && zip -qr pacote.zip switch nossa-dash atmosphere) && mv "$stage/pacote.zip" "$out/NossaDash-Switch.zip"
cp "$built/nossa-dash.nro" "$built/menu.nsp" "$out/"
sheet() { printf 'versao %s\narquivo %s %s %s\n' "$version" "$1" "$(stat -c %s "$out/$1")" "$(sha256sum "$out/$1" | cut -d' ' -f1)"; }
sheet nossa-dash.nro > "$out/atualizar-nro.txt"
sheet menu.nsp > "$out/atualizar-menu.txt"
cat "$out"/atualizar-*.txt
