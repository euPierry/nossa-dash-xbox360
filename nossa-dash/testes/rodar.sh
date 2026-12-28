#!/bin/sh
# Testa no PC a parte da loja que baixa e instala. Precisa do gcc, do python3 e do libmbedtls-dev.
set -e
cd "$(dirname "$0")"
casa=$(mktemp -d)
trap 'rm -rf "$casa"' EXIT
python3 pacotes.py "$casa"
mkdir -p "$casa/inc/xsdk"
echo 'void xsdk_log_write(const char *format, ...);' > "$casa/inc/xsdk/log.h"
gcc -std=gnu17 -D_GNU_SOURCE -g -Wall -Wextra -Wno-deprecated-declarations -fsanitize=address,undefined -include casa.h -I"$casa/inc" \
	package_test.c ../package.c ../miniz/miniz_tinfl.c -lmbedcrypto -lpthread -o "$casa/teste"
"$casa/teste" "$casa"
