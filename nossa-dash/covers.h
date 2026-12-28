#ifndef DASH_COVERS_H
#define DASH_COVERS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "xsdk/texture.h"

typedef struct {
	XsdkTexture texture;
	XsdkTexture blur; // versão pequena e bem desfocada, para fundos
	bool has_blur;
	bool boxart;      // capa do servidor, com a faixa "XBOX 360" em cima
	int width, height, levels;
	uint32_t mood;    // a cor da imagem, bem escura, para o fundo do estilo Catálogo; 0 se não há
	uint32_t vivid;   // o tom que mais aparece, forte, para o estilo Estante; 0 se não há
} Cover;

enum { ART_COVER, ART_BANNER, ART_OWN, ART_SHOT, SHOTS = 5 };

// Começa a thread que procura e baixa as imagens.
void covers_start(bool download);
void covers_set_download(bool download);
// Chamar uma vez por quadro, antes das telas.
void covers_frame(void);
bool covers_working(void); // ainda há imagem pedida para carregar
// Capa do jogo desse .xex, ou NULL se ainda não há. Chamar só na thread da tela.
const Cover *cover_get(const char *xex);
// O mesmo para o fundo deitado, 1280x720.
const Cover *banner_get(const char *xex);
// Print do jogo, n de 0 a SHOTS - 1.
const Cover *shot_get(const char *xex, int n);
// Esquece o que não foi achado, para tentar de novo.
void covers_retry(void);

// Põe no jogo a imagem de um arquivo, JPG ou PNG; picture NULL volta à original. false se outra troca ainda está em andamento.
bool cover_set(const char *xex, int kind, const char *picture);
// Como terminou a última troca: 1 deu certo, -1 a imagem não serve, 0 nada novo.
int cover_set_result(void);
// Tira da memória as imagens desse nome, com o que ficou preparado do banner.jpg dele. Só na thread da tela.
void cover_forget(const char *xex);
// Imagem que já está na memória, como a foto de um perfil. O nome começa com '@'.
const Cover *picture_get(const char *name, const uint8_t *data, size_t size);

// Imagens que vêm dentro da dash.
typedef enum { ART_WALLPAPER, ART_GLASS, ART_LOOK } Art; // ART_LOOK + número do tema: miniatura
const Cover *art_get(Art which);
// A arte de um estilo na loja de temas, pelo número dele; tall: a capa em pé.
const Cover *look_get(int style, bool tall);

// TitleID de um XEX; 0 se não tiver.
uint32_t title_id(const char *xex);

#endif
