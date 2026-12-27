#include "ui.h"

#include <string.h>

#include "atlas.h"
#include "dash_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

enum { MAX_QUADS = 3500, FLOATS = 16, STRIDE = FLOATS * 4, FRAMES = 3 };

static const XsdkVertexElement layout[] = {
	{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
	{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 8 },
	{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 24 },
	{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 1, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 32 },
	{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 2, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 48 },
};

static const uint8_t atlas_alpha[ATLAS_W * ATLAS_H] = {
#embed "arte/atlas.bin"
};

static XsdkShader vertex_shader, pixel_shader;
static XsdkTexture texture;
static XsdkSamplerState sampler;
static XsdkBlendState blend;
static volatile uint32_t *buffers[FRAMES];
static float vertices[MAX_QUADS * 6 * FLOATS];
static int quads, frame;
static float scale = 1;
static const XsdkTexture *glass;

void ui_set_scale(int percent)
{
	scale = (float)percent / 100.0f;
}

float ui_margin(void)
{
	return 640 / scale - 640;
}

// Com a imagem reduzida, o que encosta na beirada da área continua até a beirada da TV; o fundo não vira uma moldura.
static void bleed(float *x0, float *y0, float *x1, float *y1)
{
	if (scale >= 1)
		return;
	const float across = 640 / scale, down = 360 / scale;
	const bool wide = *x0 <= 0 && *x1 >= 1280, tall = *y0 <= 0 && *y1 >= 720;
	if (wide || *x0 == 0)
		*x0 = 640 - across;
	if (wide || *x1 == 1280)
		*x1 = 640 + across;
	if (tall || *y0 == 0)
		*y0 = 360 - down;
	if (tall || *y1 == 720)
		*y1 = 360 + down;
}

// trechos seguidos do lote que usam a mesma textura (NULL = atlas) e o mesmo recorte
enum { MAX_RUNS = 768 };
static struct {
	const XsdkTexture *image;
	int first;
	uint16_t clip[4];
} runs[MAX_RUNS];
static int run_count;
static uint16_t clip[4] = { 0, 0, 1280, 720 };

static void use(const XsdkTexture *image)
{
	if (run_count) {
		const bool same = runs[run_count - 1].image == image && !memcmp(runs[run_count - 1].clip, clip, sizeof clip);
		if (same || run_count == MAX_RUNS)
			return;
	}
	runs[run_count].image = image;
	memcpy(runs[run_count].clip, clip, sizeof clip);
	runs[run_count++].first = quads;
}

void ui_clip(float x, float y, float w, float h)
{
	float x0 = x, y0 = y, x1 = x + w, y1 = y + h;
	bleed(&x0, &y0, &x1, &y1);
	x0 = 640 + (x0 - 640) * scale;
	y0 = 360 + (y0 - 360) * scale;
	x1 = 640 + (x1 - 640) * scale;
	y1 = 360 + (y1 - 360) * scale;
	clip[0] = (uint16_t)(x0 < 0 ? 0 : x0);
	clip[1] = (uint16_t)(y0 < 0 ? 0 : y0);
	clip[2] = (uint16_t)((x1 > 1280 ? 1280 : x1) - clip[0]);
	clip[3] = (uint16_t)((y1 > 720 ? 720 : y1) - clip[1]);
}

void ui_noclip(void)
{
	clip[0] = clip[1] = 0;
	clip[2] = 1280;
	clip[3] = 720;
}

bool ui_init(void)
{
	NTSTATUS status = xsdk_shader_load(&vertex_shader, ui_vert.container, ui_vert.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_load(&pixel_shader, ui_frag.container, ui_frag.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_set_vertex_layout(&vertex_shader, layout, 5, (const uint32_t[]){ STRIDE });
	if (NT_SUCCESS(status))
		status = xsdk_texture_create(&texture, XSDK_FORMAT_R8, ATLAS_W, ATLAS_H, 1, true);
	if (!NT_SUCCESS(status)) {
		xsdk_log_write("ui: falhou 0x%08X", (unsigned)status);
		return false;
	}
	// o byte vira a opacidade, sobre branco
	xsdk_texture_swizzle(&texture, (const uint32_t[4]){ XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_RED });
	xsdk_texture_upload(&texture, 0, atlas_alpha, ATLAS_W);
	xsdk_gpu_invalidate(texture.address, texture.size_bytes);
	const XsdkSampler s = { .mag_filter = XSDK_FILTER_LINEAR,
		.min_filter = XSDK_FILTER_LINEAR,
		.mip_filter = XSDK_FILTER_LINEAR,
		.address_u = XSDK_ADDRESS_CLAMP,
		.address_v = XSDK_ADDRESS_CLAMP };
	xsdk_texture_sampler_state(&sampler, &s);
	const XsdkBlend b = { .color_source = XSDK_BLEND_SRC_ALPHA,
		.color_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA,
		.color_op = XSDK_BLEND_OP_ADD,
		.alpha_source = XSDK_BLEND_ONE,
		.alpha_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA,
		.alpha_op = XSDK_BLEND_OP_ADD,
		.write_mask = XSDK_WRITE_ALL };
	xsdk_gpu_blend_state(&blend, &b);
	for (int i = 0; i < FRAMES; i++)
		if (!(buffers[i] = xsdk_gpu_alloc(sizeof vertices)))
			return false;
	return true;
}

void ui_begin(void)
{
	quads = 0;
	run_count = 0;
	ui_noclip();
}

void ui_end(void)
{
	if (!quads)
		return;
	const uint32_t bytes = (uint32_t)quads * 6 * STRIDE;
	volatile uint32_t *out = buffers[frame];
	frame = (frame + 1) % FRAMES;
	const uint32_t *in = (const uint32_t *)(const void *)vertices;
	for (uint32_t i = 0; i < bytes / 4; i++)
		out[i] = in[i];
	xsdk_gpu_invalidate(xsdk_gpu_address(out), bytes);
	xsdk_gpu_set_shaders(&vertex_shader, &pixel_shader);
	xsdk_built_shader_set_literals(&ui_vert);
	xsdk_built_shader_set_literals(&ui_frag);
	xsdk_gpu_set_blend(&blend);
	for (int i = 0; i < run_count; i++) {
		const int first = runs[i].first, end = i + 1 < run_count ? runs[i + 1].first : quads;
		if (end <= first)
			continue;
		const uint16_t *c = runs[i].clip;
		if (!c[2] || !c[3])
			continue;
		if (!i || memcmp(c, runs[i - 1].clip, sizeof runs[i].clip))
			xsdk_gpu_set_scissor(c[0], c[1], c[2], c[3]);
		xsdk_gpu_set_texture(UI_FRAG_SAMPLER_0_0, runs[i].image ? runs[i].image : &texture, &sampler);
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(out) + (uint32_t)first * 6 * STRIDE, (uint32_t)(end - first) * 6 * STRIDE);
		xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, (uint32_t)(end - first) * 6);
	}
}

typedef struct {
	float u0, v0, u1, v1;                 // textura nos cantos
	uint32_t corner[4];                   // cor: alto-esquerda, alto-direita, baixo-esquerda, baixo-direita
	float lx0, ly0, lx1, ly1;             // posição a partir do centro nos cantos
	float half_w, half_h, radius, soft, thick;
	bool turned;                          // a textura deitada, um quarto de volta para a direita
} Quad;

static void put(float x0, float y0, float x1, float y1, const Quad *q)
{
	if (quads >= MAX_QUADS || x1 <= x0 || y1 <= y0 || x1 <= 0 || y1 <= 0 || x0 >= 1280 || y0 >= 720)
		return;
	static const int corner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
	float *p = &vertices[quads++ * 6 * FLOATS];
	for (int i = 0; i < 6; i++, p += FLOATS) {
		const int cx = corner[i][0], cy = corner[i][1];
		const uint32_t c = q->corner[cy * 2 + cx];
		p[0] = 640 + ((cx ? x1 : x0) - 640) * scale;
		p[1] = 360 + ((cy ? y1 : y0) - 360) * scale;
		p[2] = (float)(c >> 16 & 255) / 255.0f;
		p[3] = (float)(c >> 8 & 255) / 255.0f;
		p[4] = (float)(c & 255) / 255.0f;
		p[5] = (float)(c >> 24) / 255.0f;
		p[6] = (q->turned ? cy : cx) ? q->u1 : q->u0;
		p[7] = (q->turned ? !cx : cy) ? q->v1 : q->v0;
		p[8] = cx ? q->lx1 : q->lx0;
		p[9] = cy ? q->ly1 : q->ly0;
		p[10] = q->half_w;
		p[11] = q->half_h;
		p[12] = q->radius;
		p[13] = 1 / q->soft;
		p[14] = q->thick;
		p[15] = 0;
	}
}

enum { FILLED = 8000 }; // espessura maior que qualquer forma: sem miolo vazio
#define WHITE_U ((SPR_WHITE.x + 4.0f) / ATLAS_W)
#define WHITE_V ((SPR_WHITE.y + 4.0f) / ATLAS_H)

// Forma cheia ou anel; a geometria passa um pouco da borda para caber a suavidade.
static void shape(float x, float y, float w, float h, float radius, float soft, float thick, uint32_t top, uint32_t bottom)
{
	const float pad = soft / 2 + 0.5f, m = (w < h ? w : h) / 2;
	use(NULL);
	const Quad q = { WHITE_U, WHITE_V, WHITE_U, WHITE_V, { top, top, bottom, bottom },
		-w / 2 - pad, -h / 2 - pad, w / 2 + pad, h / 2 + pad, w / 2, h / 2, radius < m ? radius : m, soft, thick, false };
	put(x - pad, y - pad, x + w + pad, y + h + pad, &q);
}

// sem cantos: a máscara fica sempre aberta
static void flat(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tl, uint32_t tr,
	uint32_t bl, uint32_t br)
{
	const Quad q = { u0, v0, u1, v1, { tl, tr, bl, br }, 0, 0, 0, 0, 1000, 1000, 0, 1, FILLED, false };
	put(x, y, x + w, y + h, &q);
}

void ui_rect(float x, float y, float w, float h, uint32_t argb)
{
	ui_gradient(x, y, w, h, argb, argb);
}

void ui_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom)
{
	float x1 = x + w, y1 = y + h;
	bleed(&x, &y, &x1, &y1);
	use(NULL);
	flat(x, y, x1 - x, y1 - y, WHITE_U, WHITE_V, WHITE_U, WHITE_V, top, top, bottom, bottom);
}

void ui_hgradient(float x, float y, float w, float h, uint32_t left, uint32_t right)
{
	float x1 = x + w, y1 = y + h;
	bleed(&x, &y, &x1, &y1);
	use(NULL);
	flat(x, y, x1 - x, y1 - y, WHITE_U, WHITE_V, WHITE_U, WHITE_V, left, right, left, right);
}

void ui_round(float x, float y, float w, float h, float radius, uint32_t top, uint32_t bottom)
{
	shape(x, y, w, h, radius, 1, FILLED, top, bottom);
}

void ui_ring(float x, float y, float w, float h, float radius, float gap, float thick, uint32_t argb)
{
	const float o = gap + thick;
	shape(x - o, y - o, w + 2 * o, h + 2 * o, radius + o, 1, thick, argb, argb);
}

void ui_border(float x, float y, float w, float h, float radius, float thick, uint32_t argb)
{
	shape(x, y, w, h, radius, 1, thick, argb, argb);
}

void ui_circle(float cx, float cy, float d, uint32_t argb)
{
	shape(cx - d / 2, cy - d / 2, d, d, d / 2, 1, FILLED, argb, argb);
}

void ui_shadow(float x, float y, float w, float h, float radius, float blur, uint32_t argb)
{
	shape(x, y, w, h, radius + blur / 3, blur * 1.5f, FILLED, argb, argb);
}

void ui_glow(float cx, float cy, float rx, float ry, uint32_t argb)
{
	// a distância é medida num círculo de raio 1000, esticado para o tamanho pedido
	use(NULL);
	const Quad q = { WHITE_U, WHITE_V, WHITE_U, WHITE_V, { argb, argb, argb, argb }, -1000, -1000, 1000, 1000, 500, 500, 500, 1000,
		FILLED, false };
	put(cx - rx, cy - ry, cx + rx, cy + ry, &q);
}

void ui_image(const XsdkTexture *image, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
	float radius, uint32_t argb)
{
	use(image);
	if (radius <= 0) {
		float x1 = x + w, y1 = y + h;
		if (x <= 0 && x1 >= 1280)
			bleed(&x, &y, &x1, &y1);
		flat(x, y, x1 - x, y1 - y, u0, v0, u1, v1, argb, argb, argb, argb);
		return;
	}
	const float du = (u1 - u0) / w, dv = (v1 - v0) / h, m = (w < h ? w : h) / 2;
	const Quad q = { u0 - du, v0 - dv, u1 + du, v1 + dv, { argb, argb, argb, argb }, -w / 2 - 1, -h / 2 - 1, w / 2 + 1, h / 2 + 1,
		w / 2, h / 2, radius < m ? radius : m, 1, FILLED, false };
	put(x - 1, y - 1, x + w + 1, y + h + 1, &q);
}

void ui_backdrop(const XsdkTexture *blurred)
{
	glass = blurred;
}

void ui_glass(float x, float y, float w, float h, float radius)
{
	ui_shadow(x, y + 14, w, h, radius, 40, 0x3006305A);
	if (glass)
		ui_image(glass, x, y, w, h, 0.5f + (x - 640) * scale / 1280, 0.5f + (y - 360) * scale / 720, 0.5f + (x + w - 640) * scale / 1280,
			0.5f + (y + h - 360) * scale / 720, radius, 0xFFFFFFFF);
	ui_round(x, y, w, h, radius, 0x8CFFFFFF, 0x52FFFFFF);
	ui_border(x, y, w, h, radius, 1, 0x70FFFFFF);
	// brilho que corre pela borda de cima
	ui_hgradient(x + radius * 0.7f, y, w * 0.25f, 1.5f, 0x20FFFFFF, 0xC0FFFFFF);
	ui_rect(x + radius * 0.7f + w * 0.25f, y, w * 0.5f - radius * 1.4f, 1.5f, 0xC0FFFFFF);
	ui_hgradient(x + w * 0.75f - radius * 0.7f, y, w * 0.25f, 1.5f, 0xC0FFFFFF, 0x20FFFFFF);
}

static void sprite(float x, float y, float w, float h, int sx, int sy, int sw, int sh, uint32_t argb)
{
	use(NULL);
	flat(x, y, w, h, (float)sx / ATLAS_W, (float)sy / ATLAS_H, (float)(sx + sw) / ATLAS_W, (float)(sy + sh) / ATLAS_H, argb,
		argb, argb, argb);
}

void ui_icon(UiIcon icon, float x, float y, float size, uint32_t argb)
{
	const Sprite s = size > 72 && atlas_icons_144[icon].w ? atlas_icons_144[icon] : size > 36 ? atlas_icons_56[icon] : atlas_icons_28[icon];
	sprite(x, y, size, size, s.x, s.y, s.w, s.h, argb);
}

// próximo caractere UTF-8 (até 3 bytes)
static uint32_t next(const char **s)
{
	const unsigned char *p = (const unsigned char *)*s;
	uint32_t c = *p++;
	if (c >= 0xE0 && p[0] && p[1]) {
		c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63);
		p += 2;
	} else if (c >= 0xC0 && p[0]) {
		c = (c & 31) << 6 | (p[0] & 63);
		p++;
	}
	*s = (const char *)p;
	return c;
}

static const Glyph *glyph(UiFont font, uint32_t c)
{
	// ASCII e Latin-1 ficam em ordem; o resto é procurado
	if (c >= 32 && c < 127)
		return &atlas_glyphs[font][c - 32];
	if (c >= 160 && c < 256)
		return &atlas_glyphs[font][95 + c - 160];
	for (int i = 95 + 96; i < GLYPHS; i++)
		if (atlas_chars[i] == c)
			return &atlas_glyphs[font][i];
	return &atlas_glyphs[font]['?' - 32];
}

float ui_width(UiFont font, const char *s)
{
	int w = 0;
	while (*s)
		w += glyph(font, next(&s))->advance;
	return w / 64.0f;
}

float ui_text_sized(float x, float y, UiFont font, float size, uint32_t argb, float max, const char *s)
{
	const bool cut = max > 0 && ui_width(font, s) * size > max;
	const float limit = cut ? max - glyph(font, 0x2026)->advance / 64.0f * size : 0;
	float pen = 0;
	while (*s) {
		const Glyph *g = glyph(font, next(&s));
		const float advance = g->advance / 64.0f * size;
		const bool stop = cut && pen + advance > limit;
		if (stop)
			g = glyph(font, 0x2026);
		// no tamanho original cada letra cai num pixel inteiro e fica nítida
		if (g->w && size == 1)
			sprite((float)(int)(x + pen + 0.5f) + g->ox, (float)(int)(y + 0.5f) + g->oy, g->w, g->h, g->x, g->y, g->w, g->h, argb);
		else if (g->w)
			sprite(x + pen + g->ox * size, y + g->oy * size, g->w * size, g->h * size, g->x, g->y, g->w, g->h, argb);
		pen += stop ? g->advance / 64.0f * size : advance;
		if (stop)
			break;
	}
	return pen;
}

float ui_text(float x, float y, UiFont font, uint32_t argb, float max, const char *s)
{
	return ui_text_sized(x, y, font, 1, argb, max, s);
}

float ui_text_down(float x, float y, UiFont font, float size, uint32_t argb, float max, const char *s)
{
	const bool cut = max > 0 && ui_width(font, s) * size > max;
	const float limit = cut ? max - glyph(font, 0x2026)->advance / 64.0f * size : 0;
	// altura de uma linha: as letras deitadas são medidas a partir da direita
	const float tall = (glyph(font, 'g')->oy + glyph(font, 'g')->h) * size;
	float pen = 0;
	use(NULL);
	while (*s) {
		const Glyph *g = glyph(font, next(&s));
		const float advance = g->advance / 64.0f * size;
		const bool stop = cut && pen + advance > limit;
		if (stop)
			g = glyph(font, 0x2026);
		if (g->w) {
			const Quad q = { (float)g->x / ATLAS_W, (float)g->y / ATLAS_H, (float)(g->x + g->w) / ATLAS_W, (float)(g->y + g->h) / ATLAS_H,
				{ argb, argb, argb, argb }, 0, 0, 0, 0, 1000, 1000, 0, 1, FILLED, true };
			const float right = x + tall - g->oy * size, top = y + pen + g->ox * size;
			put(right - g->h * size, top, right, top + g->w * size, &q);
		}
		pen += stop ? g->advance / 64.0f * size : advance;
		if (stop)
			break;
	}
	return pen;
}
