// Desenho 2D por programa nas duas telas de 256x192. Cores 0xAARRGGBB; na tela, 15 bits.
// Tudo é desenhado na memória e copiado de uma vez, então nada pisca. O mesmo código roda no DS e no PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "icones.h"

enum { SCREEN_W = 256, SCREEN_H = 192, TOP = 0, BOTTOM = 1 };

typedef enum {
	F_TINY,   // 8 forte
	F_SMALL,  // 9
	F_SMALLB, // 9 forte
	F_BODY,   // 10
	F_BOLD,   // 10 forte
	F_NAME,   // 12 forte
	F_HEAD,   // 14 forte
	F_TITLE,  // 18 forte
	F_LIGHT,  // 21 fina
	F_CLOCK,  // 30, só números
	// letras de pôster, só maiúsculas: aqui o y é o topo das letras
	F_POSTER,       // 32, Anton
	F_POSTER_SMALL, // 18, Anton
	F_RANK,         // 54, só números
	F_RANK_LINE,    // o contorno de F_RANK
	F_BIG,          // 24 forte e apertada
	F_WIDE,         // 27, Archivo larga; y é o topo das letras
} Font;

// Uma imagem de 15 bits.
typedef struct {
	int16_t w, h;
	uint16_t *px;
} Image;

extern uint16_t *g_screen[2]; // o que vai para cada tela

void g_target(uint16_t *px); // onde desenhar: g_screen[TOP], g_screen[BOTTOM] ou outro quadro do mesmo tamanho
void g_only(int screen, int y0, int y1); // daqui em diante, só estas linhas dessa tela podem mudar; vale a partir do próximo g_target
void g_clip(int x, int y, int w, int h);
void g_noclip(void);

void g_rect(int x, int y, int w, int h, uint32_t argb);
void g_gradient(int x, int y, int w, int h, uint32_t top, uint32_t low);
void g_hgradient(int x, int y, int w, int h, uint32_t left, uint32_t right);
void g_round(int x, int y, int w, int h, int radius, uint32_t top, uint32_t low);
// anel por fora do retângulo, com um vão entre os dois
void g_ring(int x, int y, int w, int h, int radius, int gap, int thick, uint32_t argb);
void g_border(int x, int y, int w, int h, int radius, uint32_t argb); // linha de 1 pixel por dentro
void g_circle(int cx, int cy, int d, uint32_t argb);
void g_shadow(int x, int y, int w, int h, int radius, int blur, uint32_t argb);

// A imagem preenche a área, cortando a sobra. strip: antes, corta a faixa branca da esquerda das caixas de DS.
void g_image(const Image *im, int x, int y, int w, int h, int radius, bool strip, int alpha);
// O meio da imagem que caberia em full de largura: serve para abrir e fechar sem reduzir de novo a cada quadro.
void g_window(const Image *im, int x, int y, int w, int h, int full, int radius, bool strip);
// A imagem inteira, esticada na área.
void g_stretch(const Image *im, int x, int y, int w, int h, int radius, int alpha);
void g_copy(const uint16_t *full); // um quadro inteiro
void g_blurred(const Image *im, bool strip, int light); // a imagem desfocada na tela inteira; light de 0 a 256
uint32_t g_average(const Image *im, bool strip);        // a cor que mais representa a imagem

void g_icon(Icon icon, int x, int y, int size, uint32_t argb); // 10, 14, 20 e 32 saem perfeitos
int g_width(Font font, const char *s);
// y é o topo da linha; corta com "…" se passar de max (0 = sem limite). Devolve a largura.
int g_text(int x, int y, Font font, uint32_t argb, int max, const char *s);
int g_text_down(int x, int y, Font font, uint32_t argb, int max, const char *s); // de cima para baixo, como numa lombada
void g_center(int cx, int y, Font font, uint32_t argb, int max, const char *s);
void g_right(int x, int y, Font font, uint32_t argb, const char *s);

uint32_t fade(uint32_t argb, int alpha);         // alpha de 0 a 256
uint32_t shade(uint32_t argb, int by);           // mais escura; by de 0 a 256
uint32_t mix(uint32_t a, uint32_t b, int t);     // de a para b; t de 0 a 256
uint16_t g_pack(int r, int g, int b, int x, int y); // 8 bits por cor para 15 bits, com pontilhado
bool image_new(Image *im, int w, int h);
void image_sharpen(uint16_t *px, int w, int h); // realça os contornos; até 256 de largura
void image_free(Image *im);
void image_changed(const uint16_t *px); // os pontos mudaram no mesmo lugar da memória
void g_forget(void); // devolve a memória das capas já diminuídas
