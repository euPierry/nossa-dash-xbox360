#!/bin/sh
# Monta o que vai para o cartão SD. uso: pacote.sh <pasta de saída>
set -eu
cd "$(dirname "$0")"
to=${1:?falta a pasta de saída}
[ -f nossa-dash.nds ] || { echo "compile antes: ./compilar.sh" >&2; exit 1; }
mkdir -p "$to/Capas" "$to/Jogos" "$to/NossaDash"
cp -R cartao/. "$to/"
cp nossa-dash.nds "$to/"
cp ../LICENSE ../LICENCAS.txt "$to/NossaDash/"
