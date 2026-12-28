#ifndef DASH_UI_H
#define DASH_UI_H
#include <stdbool.h>
#include <stdint.h>

#include "icons.h"
#include "xsdk/texture.h"

// Desenho 2D: tudo em pixels de 1280x720, cores 0xAARRGGBB. Os cantos redondos, anéis e sombras são feitos no
// shader (distância até a borda), então qualquer raio sai liso.
typedef enum {
	UI_TINY,   // 14, com espaço entre letras: rótulos em maiúsculas
	UI_SMALL,  // 15
	UI_SMALLB, // 15 forte
	UI_BODY,   // 18
	UI_BOLD,   // 18 forte
	UI_NAME,   // 22
	UI_HEAD,   // 25 forte
	UI_TITLE,  // 34 forte
	UI_LIGHT,  // 36 fina
	UI_HUGE,   // 60 fina
	UI_CLOCK,  // 64, só números
	// letras de pôster (Anton), só maiúsculas: aqui o y é o topo das letras
	UI_POSTER,       // 84
	UI_POSTER_SMALL, // 40
	UI_RANK,         // 200, só números
	UI_RANK_LINE,    // o contorno de UI_RANK
	UI_BIG,          // 66 forte e apertada: nomes do estilo Painéis
	UI_WIDE,         // 96, letras largas (Archivo) dos títulos da Estante, só maiúsculas; y é o topo das letras
} UiFont;

bool ui_init(void);
// Tamanho da imagem na tela, em %, encolhida em direção ao centro (para TVs que cortam as bordas).
void ui_set_scale(int percent);
float ui_margin(void); // quanto sobra de cada lado até a beirada da TV com a imagem reduzida; em cima e embaixo, 9/16 disso
void ui_begin(void);
void ui_end(void);
// O que vier depois só aparece dentro deste retângulo; ui_noclip volta à tela inteira.
void ui_clip(float x, float y, float w, float h);
void ui_noclip(void);

void ui_rect(float x, float y, float w, float h, uint32_t argb);
void ui_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
void ui_hgradient(float x, float y, float w, float h, uint32_t left, uint32_t right);
void ui_round(float x, float y, float w, float h, float radius, uint32_t top, uint32_t bottom);
// anel por fora do retângulo, com um vão entre os dois
void ui_ring(float x, float y, float w, float h, float radius, float gap, float thick, uint32_t argb);
// linha fina por dentro da borda
void ui_border(float x, float y, float w, float h, float radius, float thick, uint32_t argb);
// círculo cheio de diâmetro d
void ui_circle(float cx, float cy, float d, uint32_t argb);
// pedaço (u0, v0)-(u1, v1) de uma imagem, em frações, com cantos de raio radius
void ui_image(const XsdkTexture *image, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
	float radius, uint32_t argb);
void ui_shadow(float x, float y, float w, float h, float radius, float blur, uint32_t argb);
// mancha de luz oval com centro em cx, cy
void ui_glow(float cx, float cy, float rx, float ry, uint32_t argb);
// Vidro: o pedaço desfocado do papel de parede, clareado, com brilho na borda. ui_backdrop diz qual é a imagem.
void ui_backdrop(const XsdkTexture *blurred);
void ui_glass(float x, float y, float w, float h, float radius);
void ui_icon(UiIcon icon, float x, float y, float size, uint32_t argb);
float ui_width(UiFont font, const char *s);
// y é o topo da linha; corta com "…" se passar de max (0 = sem limite). Devolve a largura.
float ui_text(float x, float y, UiFont font, uint32_t argb, float max, const char *s);
// o mesmo com a letra em outro tamanho: 0.5 é a metade
float ui_text_sized(float x, float y, UiFont font, float size, uint32_t argb, float max, const char *s);
// Texto de cima para baixo, como numa lombada; x é o lado esquerdo da coluna e y, o começo.
float ui_text_down(float x, float y, UiFont font, float size, uint32_t argb, float max, const char *s);

#endif
