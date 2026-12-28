#!/bin/sh
# Monta o que vai para o cartão SD. uso: pacote.sh <pasta de saída>
set -eu
to=${1:?falta a pasta de saída}
mkdir -p "$to"
to=$(cd "$to" && pwd) # antes de mudar de pasta: o caminho é de quem chamou
cd "$(dirname "$0")"
[ -f nossa-dash.nds ] || { echo "compile antes: ./compilar.sh" >&2; exit 1; }
mkdir -p "$to/Capas" "$to/Jogos" "$to/NossaDash"
cp -R cartao/. "$to/"
cp nossa-dash.nds "$to/"
cp wifi-nds.nds "$to/NossaDash/sistema/wifi.nds"
cp ../LICENSE ../LICENCAS.txt "$to/NossaDash/"
