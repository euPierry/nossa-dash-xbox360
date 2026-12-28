#!/bin/sh
# Faz o arquivo que abre a dash ao ligar, para cartuchos R4 da família R4iLS (menu em _DSMENU.DAT e __rpg).
# É o flashcard-bootstrap, que troca o menu do cartucho por um programa seu, procurando /nossa-dash.nds primeiro.
# uso: partida.sh <pasta de saída>    precisa de docker, git e c++
set -eu
to=${1:?falta a pasta de saída}
mkdir -p "$to"
to=$(cd "$to" && pwd)
image=$(sed -n 's/.*\(skylyrac\/blocksds@sha256:[0-9a-f]*\).*/\1/p' "$(dirname "$0")/compilar.sh" | head -1)
[ -n "$image" ] || { echo "não achei a imagem do compilador em compilar.sh" >&2; exit 1; }
work=$(mktemp -d)
git clone -q https://github.com/lifehackerhansol/flashcard-bootstrap "$work/fb"
cd "$work/fb"
git checkout -q 29270944c4decd32d6788010107829f5a2cd86bd
git submodule -q update --init
line='	int err = runNdsFile("/BOOT.nds", 0, NULL);'
grep -qF "$line" arm9/source/main.c
awk -v line="$line" '$0 == line {
	print "\tconst char *dash = \"/nossa-dash.nds\";"
	print "\tint err = runNdsFile(dash, 1, &dash);"
	print "\tif (err) err = runNdsFile(\"/BOOT.nds\", 0, NULL);"
	next } { print }' arm9/source/main.c > main.new
mv main.new arm9/source/main.c
# o Makefile exige um python, que a imagem não tem e este alvo não usa
docker run --rm --entrypoint sh -v "$PWD:/s" -w /s "$image" -ec '
	printf "#!/bin/sh\nexit 1\n" > /usr/local/bin/python3; chmod +x /usr/local/bin/python3
	mkdir -p data
	make -C bootloader LOADBIN=/s/data/load.bin NO_SDMMC=1
	make bootstrap_r4ils.nds
	/opt/wonderful/thirdparty/blocksds/core/tools/dldipatch/dldipatch patch DLDI/ace3ds_sd.dldi bootstrap_r4ils.nds'
c++ -O1 -o r4denc resource/r4denc/r4denc.cpp
cp bootstrap_r4ils.nds partida.nds
./r4denc --key 0x4002 partida.nds partida.dat
cp partida.dat "$to/_DSMENU.DAT"
echo "pronto: $to/_DSMENU.DAT"
