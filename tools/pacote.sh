#!/bin/bash
# Monta os arquivos de um lançamento a partir da dash e dos plugins já compilados.
# Uso: tools/pacote.sh <pasta com os .xex> <pasta de saída>
# Saída: dash.xex, NossaDash.zip, atualizar.txt e notas.md
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
built=${1:?falta a pasta com os .xex} out=${2:?falta a pasta de saída}
stop() { echo "::error::$1" >&2; exit 1; }

version=$(sed -n 's/^#define VERSION "\([0-9][0-9.]*\)"$/\1/p' "$root/nossa-dash/main.c")
[ -n "$version" ] || stop "não achei a versão em nossa-dash/main.c"
notes=$root/docs/NOTAS-$version.md
[ -f "$notes" ] || stop "falta docs/NOTAS-$version.md"
! grep -qi '\[pendente\]' "$notes" || stop "docs/NOTAS-$version.md ainda tem [pendente]"
head -1 "$root/docs/INSTALAR.txt" | grep -qF "NOSSA DASH $version " || stop "a primeira linha de docs/INSTALAR.txt não é da $version"

mkdir -p "$out"
[ -z "$(ls -A "$out")" ] || stop "a pasta de saída não está vazia"
find_one() { # o caminho dentro do artefato pode mudar; o nome não
	local found
	found=$(find "$built" -type f -name "$1")
	[ -n "$found" ] && [ "$(wc -l <<<"$found")" = 1 ] || stop "esperava um $1 em $built"
	echo "$found"
}
dash=$(find_one dash.xex) fsr=$(find_one fsr-forza.xex) menu=$(find_one menu-xbox.xex)
for f in "$dash" "$fsr" "$menu"; do
	[ "$(head -c 4 "$f")" = XEX2 ] || stop "$(basename "$f") não é um programa do Xbox 360"
done
grep -aqF "Nossa Dash $version instalada" "$dash" || stop "a dash.xex compilada não é a $version"

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/NossaDash"
cp "$dash" "$fsr" "$menu" "$root/plugins/plugins.txt" "$root/LICENSE" "$root/LICENCAS.txt" "$stage/NossaDash/"
cp "$root/docs/INSTALAR.txt" "$stage/NossaDash/LEIA-ME.txt"
cp "$dash" "$out/dash.xex"
(cd "$stage" && zip -qr pacote.zip NossaDash) && mv "$stage/pacote.zip" "$out/NossaDash.zip"
printf 'versao %s\narquivo dash.xex %s %s\n' "$version" "$(stat -c %s "$dash")" "$(sha256sum "$dash" | cut -d' ' -f1)" > "$out/atualizar.txt"
# o título do documento já é o nome do lançamento
sed '1{/^# /d}' "$notes" | sed '/./,$!d' > "$out/notas.md"
echo "Nossa Dash $version"
cat "$out/atualizar.txt"
