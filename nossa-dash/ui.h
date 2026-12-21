#ifndef DASH_UI_H
#define DASH_UI_H
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/texture.h"

// Desenho 2D: tudo em pixels de 1280x720, cores 0xAARRGGBB.
typedef enum { UI_SMALL, UI_BODY, UI_BOLD, UI_TITLE, UI_NAME } UiFont;
typedef enum { ICON_HOME, ICON_GRID, ICON_FOLDER, ICON_WIFI, ICON_GEAR, ICON_INFO, ICON_POWER, ICON_STAR } UiIcon;

bool ui_init(void);
// Tamanho da imagem na tela, em %, encolhida em direção ao centro (para TVs que cortam as bordas).
void ui_set_scale(int percent);
void ui_begin(void);
void ui_end(void);
void ui_rect(float x, float y, float w, float h, uint32_t argb);
void ui_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
// cantos arredondados; radius 4, 8, 12 ou 20
void ui_round(float x, float y, float w, float h, int radius, uint32_t top, uint32_t bottom);
// círculo cheio de diâmetro d
void ui_circle(float cx, float cy, float d, uint32_t argb);
// pedaço (u0, v0)-(u1, v1) de uma imagem, em frações, com cantos de raio radius
void ui_image(const XsdkTexture *image, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
	int radius, uint32_t argb);
void ui_shadow(float x, float y, float w, float h, uint32_t argb);
// mancha de luz redonda
void ui_glow(float x, float y, float w, float h, uint32_t argb);
void ui_icon(UiIcon icon, float x, float y, float size, uint32_t argb);
float ui_width(UiFont font, const char *s);
// y é o topo da linha; corta com "…" se passar de max (0 = sem limite). Devolve a largura.
float ui_text(float x, float y, UiFont font, uint32_t argb, float max, const char *s);

#endif
