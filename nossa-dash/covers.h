#ifndef DASH_COVERS_H
#define DASH_COVERS_H
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/texture.h"

typedef struct {
	XsdkTexture texture;
	int width, height;
} Cover;

// Começa a thread que procura e baixa capas.
void covers_start(bool download);
void covers_set_download(bool download);
// Capa do jogo desse .xex, ou NULL se ainda não há. Chamar só na thread da tela.
const Cover *cover_get(const char *xex);
// O mesmo para o banner deitado (fundo 1280x720, guardado pela metade).
const Cover *banner_get(const char *xex);
// Esquece o que não foi achado, para tentar de novo.
void covers_retry(void);

// TitleID de um XEX; 0 se não tiver.
uint32_t title_id(const char *xex);

#endif
