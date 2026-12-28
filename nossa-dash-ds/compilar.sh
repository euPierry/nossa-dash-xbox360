#!/bin/sh
# Compila com a imagem do BlocksDS 2.1.0: só precisa do Docker.
cd "$(dirname "$0")" && exec docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/obra" -w /obra skylyrac/blocksds@sha256:243a60f699c532b3b3d0a56a3931c1e7226bb3d34b283c0f789a684956c01832 sh -c 'make -j4 "$@" && make -j4 -f wifi.mk "$@"' - "$@"
