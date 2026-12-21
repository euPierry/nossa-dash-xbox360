#ifndef DASH_COVERS_H
#define DASH_COVERS_H
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/texture.h"

typedef struct {
	XsdkTexture texture;
	XsdkTexture blur; // versão pequena e bem desfocada, para fundos
	bool has_blur;
	bool boxart;      // capa do servidor, com a faixa "XBOX 360" em cima
	int width, height, levels;
} Cover;

enum { ART_COVER, ART_BANNER, ART_OWN, ART_SHOT, SHOTS = 5 };

// Começa a thread que procura e baixa as imagens.
void covers_start(bool download);
void covers_set_download(bool download);
// Chamar uma vez por quadro, antes das telas.
void covers_frame(void);
// Capa do jogo desse .xex, ou NULL se ainda não há. Chamar só na thread da tela.
const Cover *cover_get(const char *xex);
// O mesmo para o fundo deitado, 1280x720.
const Cover *banner_get(const char *xex);
// Print do jogo, n de 0 a SHOTS - 1.
const Cover *shot_get(const char *xex, int n);
// Esquece o que não foi achado, para tentar de novo.
void covers_retry(void);

// Imagens que vêm dentro da dash.
typedef enum { ART_WALLPAPER, ART_GLASS, ART_LOOK } Art; // ART_LOOK + número do tema: miniatura
const Cover *art_get(Art which);

// TitleID de um XEX; 0 se não tiver.
uint32_t title_id(const char *xex);

#endif
