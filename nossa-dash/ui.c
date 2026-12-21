#include "ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "atlas.h"
#include "dash_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

enum { MAX_QUADS = 6000, FLOATS = 8, STRIDE = FLOATS * 4, FRAMES = 3 };

static const XsdkVertexElement layout[] = {
	{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
	{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 8 },
	{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 24 },
};

static XsdkShader vertex_shader, pixel_shader;
static XsdkTexture texture;
static XsdkSamplerState sampler;
static XsdkBlendState blend;
static volatile uint32_t *buffers[FRAMES];
static float vertices[MAX_QUADS * 6 * FLOATS];
static int quads, frame;
static float scale = 1;

void ui_set_scale(int percent)
{
	scale = (float)percent / 100.0f;
}

// trechos seguidos do lote que usam a mesma textura (NULL = atlas)
enum { MAX_RUNS = 512 };
static struct {
	const XsdkTexture *image;
	int first;
} runs[MAX_RUNS];
static int run_count;

static void use(const XsdkTexture *image)
{
	if (run_count && (runs[run_count - 1].image == image || run_count == MAX_RUNS))
		return;
	runs[run_count].image = image;
	runs[run_count++].first = quads;
}

bool ui_init(void)
{
	NTSTATUS status = xsdk_shader_load(&vertex_shader, ui_vert.container, ui_vert.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_load(&pixel_shader, ui_frag.container, ui_frag.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_set_vertex_layout(&vertex_shader, layout, 3, (const uint32_t[]){ STRIDE });
	if (NT_SUCCESS(status))
		status = xsdk_texture_create(&texture, XSDK_FORMAT_A8R8G8B8, ATLAS_W, ATLAS_H, 1, true);
	uint32_t *texels = NT_SUCCESS(status) ? malloc((size_t)ATLAS_W * ATLAS_H * 4) : NULL;
	if (!texels) {
		xsdk_log_write("ui: falhou 0x%08X", (unsigned)status);
		return false;
	}
	for (int i = 0; i < ATLAS_W * ATLAS_H; i++)
		texels[i] = (uint32_t)atlas_alpha[i] << 24 | 0x00FFFFFF;
	xsdk_texture_upload(&texture, 0, texels, ATLAS_W * 4);
	xsdk_gpu_invalidate(texture.address, texture.size_bytes);
	free(texels);
	const XsdkSampler s = { .mag_filter = XSDK_FILTER_LINEAR,
		.min_filter = XSDK_FILTER_LINEAR,
		.mip_filter = XSDK_FILTER_POINT,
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
		xsdk_gpu_set_texture(UI_FRAG_SAMPLER_0_0, runs[i].image ? runs[i].image : &texture, &sampler);
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(out) + (uint32_t)first * 6 * STRIDE, (uint32_t)(end - first) * 6 * STRIDE);
		xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, (uint32_t)(end - first) * 6);
	}
}

// Um retângulo com um pedaço do atlas (u, v em texels) e cor em cima e embaixo.
static void raw_quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t top, uint32_t bottom)
{
	if (quads >= MAX_QUADS || w <= 0 || h <= 0)
		return;
	static const int corner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
	float *p = &vertices[quads++ * 6 * FLOATS];
	for (int i = 0; i < 6; i++, p += FLOATS) {
		const int cx = corner[i][0], cy = corner[i][1];
		const uint32_t c = cy ? bottom : top;
		p[0] = 640 + (x + (cx ? w : 0) - 640) * scale;
		p[1] = 360 + (y + (cy ? h : 0) - 360) * scale;
		p[2] = (float)(c >> 16 & 255) / 255.0f;
		p[3] = (float)(c >> 8 & 255) / 255.0f;
		p[4] = (float)(c & 255) / 255.0f;
		p[5] = (float)(c >> 24) / 255.0f;
		p[6] = u + (cx ? uw : 0);
		p[7] = v + (cy ? vh : 0);
	}
}

static void quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t top, uint32_t bottom)
{
	use(NULL);
	raw_quad(x, y, w, h, u / ATLAS_W, v / ATLAS_H, uw / ATLAS_W, vh / ATLAS_H, top, bottom);
}

void ui_image(const XsdkTexture *image, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
	int radius, uint32_t argb)
{
	use(image);
	const float du = (u1 - u0) / w, dv = (v1 - v0) / h;
	const int r = radius < h / 2 ? radius : (int)(h / 2);
	// os cantos redondos saem em faixas de 2 pixels, cada uma recuada conforme o círculo
	for (int edge = 0; edge < r; edge += 2) {
		const float step = edge + 2 > r ? (float)(r - edge) : 2.0f;
		const float d = r - edge - step / 2;
		const float inset = r - sqrtf((float)r * r - d * d);
		const float ys[2] = { (float)edge, h - edge - step };
		for (int k = 0; k < 2; k++)
			raw_quad(x + inset, y + ys[k], w - 2 * inset, step, u0 + inset * du, v0 + ys[k] * dv,
				(w - 2 * inset) * du, step * dv, argb, argb);
	}
	raw_quad(x, y + r, w, h - 2 * r, u0, v0 + r * dv, u1 - u0, (h - 2 * r) * dv, argb, argb);
}

// meio do quadrado branco, sem vizinhos
static void solid(float x, float y, float w, float h, uint32_t top, uint32_t bottom)
{
	quad(x, y, w, h, SPR_WHITE.x + 4, SPR_WHITE.y + 4, 0, 0, top, bottom);
}

void ui_rect(float x, float y, float w, float h, uint32_t argb)
{
	solid(x, y, w, h, argb, argb);
}

void ui_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom)
{
	solid(x, y, w, h, top, bottom);
}

static uint32_t mix(uint32_t a, uint32_t b, float t)
{
	uint32_t c = 0;
	for (int shift = 0; shift < 32; shift += 8) {
		const float x = (float)(a >> shift & 255), y = (float)(b >> shift & 255);
		c |= (uint32_t)(x + (y - x) * t + 0.5f) << shift;
	}
	return c;
}

void ui_round(float x, float y, float w, float h, int radius, uint32_t top, uint32_t bottom)
{
	const Sprite dot = radius <= 4 ? SPR_DOT4 : radius <= 8 ? SPR_DOT8 : radius <= 12 ? SPR_DOT12 : SPR_DOT20;
	const float r = dot.w / 2.0f;
	const uint32_t upper = mix(top, bottom, r / h), lower = mix(top, bottom, 1 - r / h);
	quad(x, y, r, r, dot.x, dot.y, r, r, top, upper);
	quad(x + w - r, y, r, r, dot.x + r, dot.y, r, r, top, upper);
	quad(x, y + h - r, r, r, dot.x, dot.y + r, r, r, lower, bottom);
	quad(x + w - r, y + h - r, r, r, dot.x + r, dot.y + r, r, r, lower, bottom);
	solid(x + r, y, w - 2 * r, r, top, upper);
	solid(x, y + r, w, h - 2 * r, upper, lower);
	solid(x + r, y + h - r, w - 2 * r, r, lower, bottom);
}

void ui_circle(float cx, float cy, float d, uint32_t argb)
{
	quad(cx - d / 2, cy - d / 2, d, d, SPR_DOT40.x, SPR_DOT40.y, SPR_DOT40.w, SPR_DOT40.h, argb, argb);
}

void ui_shadow(float x, float y, float w, float h, uint32_t argb)
{
	// 9 fatias: bordas de 48 texels, 32 delas para fora do retângulo
	const float b = 48, o = 28;
	const float xs[4] = { x - o, x - o + b, x + w + o - b, x + w + o };
	const float ys[4] = { y - o, y - o + b, y + h + o - b, y + h + o };
	const float t[4] = { 0, 48, 80, 128 };
	for (int j = 0; j < 3; j++)
		for (int i = 0; i < 3; i++)
			quad(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], SPR_SHADOW.x + t[i], SPR_SHADOW.y + t[j],
				t[i + 1] - t[i], t[j + 1] - t[j], argb, argb);
}

void ui_glow(float x, float y, float w, float h, uint32_t argb)
{
	quad(x, y, w, h, SPR_GLOW.x, SPR_GLOW.y, SPR_GLOW.w, SPR_GLOW.h, argb, argb);
}

void ui_icon(UiIcon icon, float x, float y, float size, uint32_t argb)
{
	const Sprite all[] = { SPR_HOME, SPR_GRID, SPR_FOLDER, SPR_WIFI, SPR_GEAR, SPR_INFO, SPR_POWER, SPR_STAR };
	const Sprite s = all[icon];
	quad(x, y, size, size, s.x, s.y, s.w, s.h, argb, argb);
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
	for (int i = 0; i < GLYPHS; i++)
		if (atlas_chars[i] == c)
			return &atlas_glyphs[font][i];
	return &atlas_glyphs[font]['?' - 32];
}

float ui_width(UiFont font, const char *s)
{
	float w = 0;
	while (*s)
		w += glyph(font, next(&s))->advance;
	return w;
}

float ui_text(float x, float y, UiFont font, uint32_t argb, float max, const char *s)
{
	const bool cut = max > 0 && ui_width(font, s) > max;
	const float limit = cut ? max - glyph(font, 0x2026)->advance : 0;
	float pen = 0;
	while (*s) {
		const Glyph *g = glyph(font, next(&s));
		const bool stop = cut && pen + g->advance > limit;
		if (stop)
			g = glyph(font, 0x2026);
		quad((float)(int)(x + pen) + g->ox, (float)(int)y + g->oy, g->w, g->h, g->x, g->y, g->w, g->h, argb, argb);
		pen += g->advance;
		if (stop)
			break;
	}
	return pen;
}
