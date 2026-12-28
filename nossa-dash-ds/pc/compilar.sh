#!/bin/sh
# Compila o ensaio da dash no PC, com os verificadores de memória ligados. uso: compilar.sh <programa de saída>
cd "$(dirname "$0")/.." && exec gcc -std=gnu2x -O2 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined fonte/*.c pc/ensaio.c -pthread -o "$1"
