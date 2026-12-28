#include "gfx.h"

#include <stdlib.h>
#include <string.h>

#include "letras.h"

#ifdef __NDS__
#include <nds.h>
// os laços mais usados moram na memória rápida do processador
#define HOT __attribute__((section(".itcm.text"), long_call, target("arm"), noinline, optimize("O3")))
#else
#define HOT __attribute__((noinline))
#endif

#define SPREAD(c) (((c) | (uint32_t)(c) << 16) & 0x03E07C1F)
#define JOIN(v) ((uint16_t)(((v) | (v) >> 16) & 0x7FFF))
#define OPAQUE 0x8000 // bit que liga o pixel no DS

uint16_t *g_screen[2];
static uint16_t *out;
static int cx0, cy0, cx1 = SCREEN_W, cy1 = SCREEN_H;
static int only[2][2] = { { 0, SCREEN_H }, { 0, SCREEN_H } }; // as linhas de cada tela que podem mudar agora
static int from_y, to_y = SCREEN_H;                           // as do quadro onde se está desenhando

static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

void g_target(uint16_t *px)
{
	out = px;
	from_y = 0;
	to_y = SCREEN_H;
	for (int s = 0; s < 2; s++)
		if (px == g_screen[s]) {
			from_y = only[s][0];
			to_y = only[s][1];
		}
	g_noclip();
}

void g_only(int screen, int y0, int y1)
{
	only[screen][0] = y0 < 0 ? 0 : y0;
	only[screen][1] = y1 > SCREEN_H ? SCREEN_H : y1;
}

void g_clip(int x, int y, int w, int h)
{
	cx0 = x < 0 ? 0 : x;
	cy0 = y < from_y ? from_y : y;
	cx1 = x + w > SCREEN_W ? SCREEN_W : x + w;
	cy1 = y + h > to_y ? to_y : y + h;
}

void g_noclip(void)
{
	cx0 = 0;
	cy0 = from_y;
	cx1 = SCREEN_W;
	cy1 = to_y;
}

uint32_t fade(uint32_t argb, int alpha)
{
	alpha = alpha < 0 ? 0 : alpha > 256 ? 256 : alpha;
	return (argb >> 24) * (uint32_t)alpha >> 8 << 24 | (argb & 0xFFFFFF);
}

uint32_t shade(uint32_t c, int by)
{
	return 0xFF000000 | (((c >> 16 & 255) * by) >> 8) << 16 | (((c >> 8 & 255) * by) >> 8) << 8 | (((c & 255) * by) >> 8);
}

uint32_t mix(uint32_t a, uint32_t b, int t)
{
	uint32_t r = 0;
	for (int s = 0; s < 32; s += 8) {
		const int x = a >> s & 255, y = b >> s & 255;
		r |= (uint32_t)(x + ((y - x) * t >> 8)) << s;
	}
	return r;
}

static inline uint16_t pack(int r, int g, int b, int x, int y)
{
	// 255 vira 31 cheio; o pontilhado entra no que sobra
	const int d = bayer[y & 3][x & 3];
	r = (r * 249 + d * 128) >> 11;
	g = (g * 249 + d * 128) >> 11;
	b = (b * 249 + d * 128) >> 11;
	r = r > 31 ? 31 : r;
	g = g > 31 ? 31 : g;
	b = b > 31 ? 31 : b;
	return (uint16_t)(OPAQUE | r | g << 5 | b << 10);
}

uint16_t g_pack(int r, int g, int b, int x, int y) { return pack(r, g, b, x, y); }

static inline uint16_t flat(uint32_t argb)
{
	return (uint16_t)(OPAQUE | ((argb >> 16 & 255) * 249 + 1014) >> 11 | (((argb >> 8 & 255) * 249 + 1014) >> 11) << 5 | (((argb & 255) * 249 + 1014) >> 11) << 10);
}

// ---- laços ----
// Escrever ponto por ponto na memória principal do DS é a parte mais cara de um quadro: cada escrita solta espera a memória.
// O que é opaco vai em blocos de 32 bytes, e as contas são feitas antes numa linha na pilha, que fica na memória rápida.

// a e b: dois pontos cada, que se repetem
HOT static void fill(uint16_t *p, int n, uint32_t a, uint32_t b)
{
	if (n > 0 && (uintptr_t)p & 2) { // alinha em 4 bytes; o par seguinte começa um ponto adiante
		*p++ = (uint16_t)a;
		n--;
		const uint32_t was = a;
		a = a >> 16 | b << 16;
		b = b >> 16 | was << 16;
	}
#ifdef __NDS__
	int blocks = n >> 4;
	if (blocks > 0) {
		register uint32_t r3 asm("r3") = a, r4 asm("r4") = b, r5 asm("r5") = a, r6 asm("r6") = b, r7 asm("r7") = a, r8 asm("r8") = b, r9 asm("r9") = a, r10 asm("r10") = b;
		asm volatile("1: stmia %0!, {r3-r10}\n subs %1, %1, #1\n bne 1b" : "+r"(p), "+r"(blocks)
					 : "r"(r3), "r"(r4), "r"(r5), "r"(r6), "r"(r7), "r"(r8), "r"(r9), "r"(r10) : "cc", "memory");
	}
	n &= 15;
#endif
	const uint16_t k[4] = { (uint16_t)a, (uint16_t)(a >> 16), (uint16_t)b, (uint16_t)(b >> 16) };
	for (int i = 0; i < n; i++)
		p[i] = k[i & 3];
}

HOT static void span(uint16_t *p, int n, uint32_t colour, int a) // a de 0 a 32
{
	if (a >= 32) {
		if (n < 8) {
			while (n-- > 0)
				*p++ = (uint16_t)colour;
			return;
		}
		colour = (colour & 0xFFFF) | colour << 16;
		fill(p, n, colour, colour);
		return;
	}
	const uint32_t c = SPREAD(colour & 0x7FFF);
	while (n-- > 0) {
		const uint32_t d = SPREAD(*p & 0x7FFF);
		const uint32_t v = (d + ((c - d) * (uint32_t)a >> 5)) & 0x03E07C1F;
		*p++ = JOIN(v) | OPAQUE;
	}
}

// quatro cores e opacidades que se repetem: o pontilhado de uma linha
HOT static void span4(uint16_t *p, int x, int n, const uint32_t c[4], const uint8_t a[4])
{
	if (a[0] + a[1] + a[2] + a[3] == 128) { // opaca: só repete
		const uint32_t k[4] = { JOIN(c[x & 3]) | OPAQUE, JOIN(c[(x + 1) & 3]) | OPAQUE, JOIN(c[(x + 2) & 3]) | OPAQUE, JOIN(c[(x + 3) & 3]) | OPAQUE };
		fill(p, n, k[0] | k[1] << 16, k[2] | k[3] << 16);
		return;
	}
	for (; n > 0; n--, x++, p++) {
		const uint32_t d = SPREAD(*p & 0x7FFF);
		const uint32_t v = (d + ((c[x & 3] - d) * a[x & 3] >> 5)) & 0x03E07C1F;
		*p = JOIN(v) | OPAQUE;
	}
}

HOT static void bits4(uint16_t *p, const uint8_t *bits, int from, int n, uint32_t c, int a)
{
	for (int i = from; i < from + n; i++, p++) {
		const int v = bits[i >> 1] >> ((i & 1) * 4) & 15;
		if (!v)
			continue;
		const uint32_t k = (uint32_t)((v + 1) * a) >> 4;
		const uint32_t d = SPREAD(*p & 0x7FFF);
		const uint32_t m = (d + ((c - d) * k >> 5)) & 0x03E07C1F;
		*p = JOIN(m) | OPAQUE;
	}
}

// uma cor com a opacidade de cada pixel vinda de uma máscara de 0 a 32, lida para a frente ou para trás
HOT static void masked(uint16_t *p, const uint8_t *m, int way, int n, uint32_t c, int a)
{
	for (; n > 0; n--, p++, m += way) {
		if (!*m)
			continue;
		const uint32_t d = SPREAD(*p & 0x7FFF);
		const uint32_t v = (d + ((c - d) * (uint32_t)(*m * a >> 5) >> 5)) & 0x03E07C1F;
		*p = JOIN(v) | OPAQUE;
	}
}

// uma linha da imagem, com média dos quatro vizinhos; u e v em 16.16
HOT static void sample(uint16_t *p, int n, const uint16_t *r0, const uint16_t *r1, int fv, int32_t u, int32_t du, int last, int a)
{
	for (; n > 0; n--, p++, u += du) {
		int i = u >> 16;
		int fu = u >> 11 & 31;
		if (i < 0)
			i = fu = 0;
		const int j = i < last ? i + 1 : (i = last, last);
		uint32_t t = SPREAD(r0[i] & 0x7FFF), b = SPREAD(r1[i] & 0x7FFF);
		const uint32_t t1 = SPREAD(r0[j] & 0x7FFF), b1 = SPREAD(r1[j] & 0x7FFF);
		t = (t + ((t1 - t) * fu >> 5)) & 0x03E07C1F;
		b = (b + ((b1 - b) * fu >> 5)) & 0x03E07C1F;
		uint32_t c = (t + ((b - t) * fv >> 5)) & 0x03E07C1F;
		if (a < 32) {
			const uint32_t d = SPREAD(*p & 0x7FFF);
			c = (d + ((c - d) * a >> 5)) & 0x03E07C1F;
		}
		*p = JOIN(c) | OPAQUE;
	}
}

// um pedaço de linha indo de uma cor a outra, com o pontilhado
HOT static void blend_run(uint16_t *p, int n, const uint32_t c[3], const uint32_t step[3], const uint8_t dots[4], int x)
{
	uint32_t r = c[0], g = c[1], b = c[2];
	const uint32_t sr = step[0], sg = step[1], sb = step[2];
	const uint32_t d[4] = { dots[0] * 4096u, dots[1] * 4096u, dots[2] * 4096u, dots[3] * 4096u };
	for (; n > 0; n--, x++, r += sr, g += sg, b += sb) {
		const uint32_t k = d[x & 3];
		*p++ = (uint16_t)(OPAQUE | (r + k) >> 16 | ((g + k) >> 16) << 5 | ((b + k) >> 16) << 10);
	}
}

// a imagem no tamanho certo por cima do que já está desenhado
HOT static void over(uint16_t *p, const uint16_t *s, int n, int a)
{
	for (; n > 0; n--, p++, s++) {
		const uint32_t d = SPREAD(*p & 0x7FFF), c = SPREAD(*s & 0x7FFF);
		const uint32_t v = (d + ((c - d) * a >> 5)) & 0x03E07C1F;
		*p = JOIN(v) | OPAQUE;
	}
}

// ---- formas ----

static int root(uint32_t v)
{
	uint32_t r = 0, bit = 1u << 30;
	while (bit > v)
		bit >>= 2;
	for (; bit; bit >>= 2) {
		if (v >= r + bit) {
			v -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
	}
	return (int)r;
}

// Quanto cada pixel do canto de cima à esquerda está dentro da curva, de 0 a 32. Feito uma vez para cada raio.
enum { MAX_RADIUS = 72 };
static const uint8_t *corner(int r)
{
	static uint8_t *made[MAX_RADIUS + 1];
	if (r <= 0)
		return NULL;
	if (!made[r]) {
		uint8_t *m = malloc((size_t)(r * r));
		if (!m)
			return NULL;
		for (int y = 0; y < r; y++)
			for (int x = 0; x < r; x++) {
				const int dx = 2 * (r - x) - 1, dy = 2 * (r - y) - 1;
				// distância em 1/32 de pixel
				const int d = root((uint32_t)(dx * dx + dy * dy) * 256);
				const int in = 32 * r + 16 - d;
				m[y * r + x] = (uint8_t)(in < 0 ? 0 : in > 32 ? 32 : in);
			}
		made[r] = m;
	}
	return made[r];
}

static int limit(int r, int w, int h)
{
	r = r > w / 2 ? w / 2 : r;
	r = r > h / 2 ? h / 2 : r;
	return r > MAX_RADIUS ? MAX_RADIUS : r < 0 ? 0 : r;
}

// cobertura do pixel (x, y) de um retângulo w x h de cantos redondos; m é a máscara do raio r
static inline int inside(const uint8_t *m, int r, int x, int y, int w, int h)
{
	if (x < 0 || y < 0 || x >= w || y >= h)
		return 0;
	if (!m)
		return 32;
	const int cx = x < r ? x : x >= w - r ? w - 1 - x : -1, cy = y < r ? y : y >= h - r ? h - 1 - y : -1;
	return cx < 0 || cy < 0 ? 32 : m[cy * r + cx];
}

static void line(int x, int y, int n, uint32_t argb)
{
	if (y < cy0 || y >= cy1)
		return;
	if (x < cx0) {
		n -= cx0 - x;
		x = cx0;
	}
	if (x + n > cx1)
		n = cx1 - x;
	const int a = (int)((argb >> 24) * 33 >> 8);
	if (n > 0 && a > 0)
		span(out + y * SCREEN_W + x, n, flat(argb), a);
}

// a mesma linha com o pontilhado dos degradês
static void soft_line(int x, int y, int n, uint32_t argb)
{
	if (y < cy0 || y >= cy1)
		return;
	if (x < cx0) {
		n -= cx0 - x;
		x = cx0;
	}
	if (x + n > cx1)
		n = cx1 - x;
	if (n <= 0 || !(argb >> 24))
		return;
	uint32_t c[4];
	uint8_t a[4];
	for (int i = 0; i < 4; i++) {
		c[i] = SPREAD(g_pack(argb >> 16 & 255, argb >> 8 & 255, argb & 255, i, y) & 0x7FFF);
		const uint32_t v = ((argb >> 24) * 514 + bayer[(y + 1) & 3][(i + 2) & 3] * 256u) >> 12;
		a[i] = (uint8_t)(v > 32 ? 32 : v);
	}
	span4(out + y * SCREEN_W + x, x, n, c, a);
}

// as duas pontas de uma linha: a máscara na esquerda e, ao contrário, na direita
static void ends(int x, int y, int w, const uint8_t *m, int n, uint32_t argb)
{
	const int a = (int)((argb >> 24) * 33 >> 8);
	if (y < cy0 || y >= cy1 || n <= 0 || a <= 0)
		return;
	const uint32_t c = SPREAD(flat(argb) & 0x7FFF);
	uint16_t *row = out + y * SCREEN_W;
	int from = x < cx0 ? cx0 - x : 0, to = x + n > cx1 ? cx1 - x : n;
	if (from < to)
		masked(row + x + from, m + from, 1, to - from, c, a);
	const int r = x + w - n;
	from = r < cx0 ? cx0 - r : 0;
	to = r + n > cx1 ? cx1 - r : n;
	if (from < to)
		masked(row + r + from, m + n - 1 - from, -1, to - from, c, a);
}

static inline void dot(int x, int y, uint32_t argb, int cover) // cover de 0 a 32
{
	if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1 || cover <= 0)
		return;
	const int a = (int)((argb >> 24) * 33 >> 8) * cover >> 5;
	if (a > 0)
		span(out + y * SCREEN_W + x, 1, flat(argb), a);
}

void g_rect(int x, int y, int w, int h, uint32_t argb)
{
	for (int j = y < cy0 ? cy0 - y : 0; j < h && y + j < cy1; j++)
		line(x, y + j, w, argb);
}

void g_gradient(int x, int y, int w, int h, uint32_t top, uint32_t low)
{
	if (top == low) {
		g_rect(x, y, w, h, top);
		return;
	}
	for (int j = y < cy0 ? cy0 - y : 0; j < h && y + j < cy1; j++)
		soft_line(x, y + j, w, mix(top, low, h > 1 ? j * 256 / (h - 1) : 0));
}

// uma cor e uma opacidade (em 1/4096, com o que falta para o pontilhado) para cada coluna
HOT static void columns(uint16_t *p, int n, const uint32_t *c, const uint32_t *a, const uint16_t add[4])
{
	for (int i = 0; i < n; i++, p++) {
		const uint32_t k = (uint32_t)(a[i] + add[i & 3]) >> 12;
		if (!k)
			continue;
		const uint32_t d = SPREAD(*p & 0x7FFF);
		const uint32_t v = (d + ((c[i] - d) * k >> 5)) & 0x03E07C1F;
		*p = JOIN(v) | OPAQUE;
	}
}

void g_hgradient(int x, int y, int w, int h, uint32_t left, uint32_t right)
{
	uint32_t c[SCREEN_W];
	uint32_t a[SCREEN_W];
	uint16_t add[4];
	const int from = x < cx0 ? cx0 - x : 0, to = x + w > cx1 ? cx1 - x : w, top = y < cy0 ? cy0 : y, end = y + h > cy1 ? cy1 : y + h;
	if (from >= to || top >= end)
		return;
	for (int i = from; i < to; i++) {
		const uint32_t m = mix(left, right, w > 1 ? i * 256 / (w - 1) : 0);
		c[i - from] = SPREAD(flat(m) & 0x7FFF);
		a[i - from] = (m >> 24) * 498; // 255 dá 31; o pontilhado chega a 32
	}
	for (int j = top; j < end; j++) {
		for (int i = 0; i < 4; i++)
			add[i] = (uint16_t)(bayer[j & 3][(x + from + i) & 3] * 256u + 128);
		columns(out + j * SCREEN_W + x + from, to - from, c, a, add);
	}
}

void g_round(int x, int y, int w, int h, int radius, uint32_t top, uint32_t low)
{
	if (y >= cy1 || y + h <= cy0)
		return;
	const int r = limit(radius, w, h);
	const uint8_t *m = corner(r);
	for (int j = 0; j < h; j++) {
		if (y + j < cy0 || y + j >= cy1)
			continue;
		const uint32_t c = top == low ? top : mix(top, low, h > 1 ? j * 256 / (h - 1) : 0);
		int from = 0;
		if (m && (j < r || j >= h - r)) {
			const uint8_t *row = m + (j < r ? j : h - 1 - j) * r;
			for (from = r; from > 0 && row[from - 1] == 32; from--)
				;
			ends(x, y + j, w, row, from, c);
		}
		if (top == low)
			line(x + from, y + j, w - 2 * from, c);
		else
			soft_line(x + from, y + j, w - 2 * from, c);
	}
}

void g_ring(int x, int y, int w, int h, int radius, int gap, int thick, uint32_t argb)
{
	if (y - gap - thick >= cy1 || y + h + gap + thick <= cy0)
		return;
	const int iw = w + 2 * gap, ih = h + 2 * gap, ow = iw + 2 * thick, oh = ih + 2 * thick;
	const int ri = limit(radius ? radius + gap : 0, iw, ih), ro = limit(radius ? radius + gap + thick : 0, ow, oh);
	const uint8_t *mi = corner(ri), *mo = corner(ro);
	const int ox = x - gap - thick, oy = y - gap - thick, reach = ro > thick ? ro : thick;
	for (int j = 0; j < oh; j++) {
		if (oy + j < cy0 || oy + j >= cy1)
			continue;
		const bool edge = j < reach || j >= oh - reach;
		if (!edge) {
			line(ox, oy + j, thick, argb);
			line(ox + ow - thick, oy + j, thick, argb);
			continue;
		}
		uint8_t cover[MAX_RADIUS + 8];
		for (int i = 0; i < reach; i++)
			cover[i] = (uint8_t)(inside(mo, ro, i, j, ow, oh) - inside(mi, ri, i - thick, j - thick, iw, ih));
		ends(ox, oy + j, ow, cover, reach, argb);
		if (j < thick || j >= oh - thick)
			line(ox + reach, oy + j, ow - 2 * reach, argb);
	}
}

void g_border(int x, int y, int w, int h, int radius, uint32_t argb)
{
	g_ring(x + 1, y + 1, w - 2, h - 2, radius > 1 ? radius - 1 : 0, 0, 1, argb);
}

void g_circle(int cx, int cy, int d, uint32_t argb) { g_round(cx - d / 2, cy - d / 2, d, d, d / 2, argb, argb); }

// Um canto de sombra: forte encostado no objeto e mais fraca até sumir em `blur` pixels. Feito uma vez para cada tamanho.
static const uint8_t *shade_corner(int r, int blur)
{
	enum { KEPT = 16 };
	static struct {
		int r, blur;
		uint8_t *m;
	} kept[KEPT];
	static int turn;
	const int side = r + blur;
	for (int i = 0; i < KEPT; i++)
		if (kept[i].m && kept[i].r == r && kept[i].blur == blur)
			return kept[i].m;
	uint8_t *m = malloc((size_t)(side * side));
	if (!m)
		return NULL;
	for (int y = 0; y < side; y++)
		for (int x = 0; x < side; x++) {
			const int dx = 2 * (side - x) - 1, dy = 2 * (side - y) - 1;
			const int away = root((uint32_t)(dx * dx + dy * dy) * 64) - 16 * r; // em 1/16 de pixel
			const int left = away < 0 ? 16 * blur : 16 * blur - away;
			m[y * side + x] = (uint8_t)(left <= 0 || away < -64 ? 0 : 28 * left * left / (256 * blur * blur));
		}
	turn = (turn + 1) % KEPT;
	free(kept[turn].m);
	kept[turn].m = m;
	kept[turn].r = r;
	kept[turn].blur = blur;
	return m;
}

void g_shadow(int x, int y, int w, int h, int radius, int blur, uint32_t argb)
{
	const int r = limit(radius < 4 ? 4 : radius, w, h), side = r + blur, ow = w + 2 * blur, oh = h + 2 * blur;
	if (y - blur >= cy1 || y + h + blur <= cy0)
		return;
	const uint8_t *m = blur > 0 ? shade_corner(r, blur) : NULL;
	if (!m)
		return;
	for (int j = 0; j < oh; j++) {
		const int k = j < oh - 1 - j ? j : oh - 1 - j;
		const uint8_t *row = m + (k < side ? k : side - 1) * side;
		const bool middle = k >= side; // aqui só sobram as bordas; o objeto cobre o resto
		ends(x - blur, y - blur + j, ow, row, middle && blur + 4 < side ? blur + 4 : side, argb);
		if (!middle && row[side - 1])
			line(x - blur + side, y - blur + j, ow - 2 * side, fade(argb, row[side - 1] * 8));
	}
}

// ---- imagens ----

bool image_new(Image *im, int w, int h)
{
	*im = (Image){ .w = (int16_t)w, .h = (int16_t)h };
	im->px = malloc((size_t)(w * h) * 2);
	return im->px != NULL;
}

void image_free(Image *im)
{
	image_changed(im->px);
	free(im->px);
	*im = (Image){ 0 };
}

// Diminuir uma capa custa caro, e a mesma capa aparece do mesmo tamanho em todos os quadros: as últimas ficam prontas aqui.
enum { READY = 32, READY_MAX = 136 * 136 };
static struct {
	const uint16_t *of;
	int16_t w, h, u, v, pu, pv;
	uint32_t used;
	int room; // quantos pontos cabem em px
	uint16_t *px;
} ready[READY];
static uint32_t ready_clock;

void image_changed(const uint16_t *px)
{
	for (int i = 0; i < READY; i++)
		if (ready[i].of == px)
			ready[i].of = NULL;
}

void g_forget(void)
{
	for (int i = 0; i < READY; i++) {
		free(ready[i].px);
		ready[i].px = NULL;
		ready[i].room = 0;
		ready[i].of = NULL;
	}
}

typedef struct {
	const uint16_t *px;
	int w, h;
	int32_t us, vs, du, dv; // onde começa e quanto anda, em 16.16
} Source;

static void source_line(const Source *s, int j, uint16_t *to, int from, int n, int a)
{
	int32_t v = s->vs + j * s->dv;
	v = v < 0 ? 0 : v;
	int k = v >> 16;
	k = k > s->h - 1 ? s->h - 1 : k;
	const uint16_t *r0 = s->px + k * s->w, *r1 = k + 1 < s->h ? r0 + s->w : r0;
	const int32_t u = s->us + from * s->du;
	if (s->du == 65536 && !(u & 0xFFFF) && !(v & 0xFFFF)) {
		if (a >= 32)
			memcpy(to, r0 + (u >> 16), (size_t)n * 2);
		else
			over(to, r0 + (u >> 16), n, a);
		return;
	}
	if (a >= 32 && n > 4) {
		uint16_t row[SCREEN_W];
		sample(row, n, r0, r1, v >> 11 & 31, u, s->du, s->w - 1, a);
		memcpy(to, row, (size_t)n * 2);
		return;
	}
	sample(to, n, r0, r1, v >> 11 & 31, u, s->du, s->w - 1, a);
}

// Uma linha da imagem reduzida, pela média de todos os pontos que caem em cada um: a capa pequena sai nítida e sem serrilhado.
HOT static void gather(const uint16_t *src, int stride, int rows, int n, const uint8_t *edge, uint16_t *to)
{
	for (int i = 0; i < n; i++) {
		const int from = edge[i], wide = edge[i + 1] - from;
		uint32_t rb = 0, g = 0;
		const uint16_t *p = src + from;
		for (int y = 0; y < rows; y++, p += stride)
			for (int x = 0; x < wide; x++) {
				const uint32_t c = p[x];
				rb += (c & 0x1F) | (c & 0x7C00) << 6;
				g += c >> 5 & 0x1F;
			}
		const uint32_t all = (uint32_t)(rows * wide), k = 65536 / all;
		const uint32_t r = ((rb & 0xFFFF) * k + 32768) >> 16, b = ((rb >> 16) * k + 32768) >> 16;
		to[i] = (uint16_t)(OPAQUE | r | ((g * k + 32768) >> 16) << 5 | b << 10);
	}
}

// devolve um pouco do contorno que a redução tira
HOT static void sharpen_line(const uint16_t *up, const uint16_t *mid, const uint16_t *low, uint16_t *to, int n)
{
	to[0] = mid[0];
	to[n - 1] = mid[n - 1];
	for (int x = 1; x < n - 1; x++) {
		uint32_t v = OPAQUE;
		for (int s = 0; s < 15; s += 5) {
			const int c = mid[x] >> s & 31, around = (up[x] >> s & 31) + (low[x] >> s & 31) + (mid[x - 1] >> s & 31) + (mid[x + 1] >> s & 31);
			const int k = c + ((4 * c - around + 4) >> 3);
			v |= (uint32_t)(k < 0 ? 0 : k > 31 ? 31 : k) << s;
		}
		to[x] = (uint16_t)v;
	}
}

void image_sharpen(uint16_t *px, int w, int h)
{
	uint16_t a[SCREEN_W], b[SCREEN_W], done[SCREEN_W];
	uint16_t *up = a, *mid = b;
	if (w < 3 || w > SCREEN_W)
		return;
	memcpy(up, px, (size_t)w * 2);
	for (int y = 1; y < h - 1; y++) {
		memcpy(mid, px + y * w, (size_t)w * 2);
		sharpen_line(up, mid, px + (y + 1) * w, done, w);
		memcpy(px + y * w, done, (size_t)w * 2);
		uint16_t *t = up;
		up = mid;
		mid = t;
	}
}

static void shrink(const Source *s, uint16_t *to, int w, int h)
{
	uint8_t edge[SCREEN_W + 1];
	uint16_t row[SCREEN_W];
	const int32_t u = s->us + 32768 - s->du / 2, v = s->vs + 32768 - s->dv / 2;
	for (int i = 0; i <= w; i++) {
		const int at = (u + i * s->du + 32768) >> 16;
		edge[i] = (uint8_t)(at > 255 ? 255 : at);
	}
	for (int j = 0; j < h; j++) {
		const int a = (v + j * s->dv + 32768) >> 16;
		int b = (v + (j + 1) * s->dv + 32768) >> 16;
		b = b > s->h ? s->h : b;
		gather(s->px + a * s->w, s->w, b - a, w, edge, row);
		memcpy(to + j * w, row, (size_t)w * 2);
	}
	image_sharpen(to, w, h);
}

static void make_ready(Source *s, const uint16_t *of, int w, int h, int u, int v, int pu, int pv)
{
	int at = 0;
	for (int i = 0; i < READY; i++) {
		if (ready[i].of == of && ready[i].w == w && ready[i].h == h && ready[i].u == u && ready[i].v == v && ready[i].pu == pu && ready[i].pv == pv) {
			at = i;
			goto found;
		}
		if (!ready[i].of ? ready[at].of || (ready[i].px && !ready[at].px) : ready[at].of && ready[i].used < ready[at].used)
			at = i;
	}
	if (ready[at].room < w * h) {
		free(ready[at].px);
		ready[at].of = NULL;
		ready[at].px = malloc((size_t)(w * h) * 2);
		ready[at].room = ready[at].px ? w * h : 0;
		if (!ready[at].px)
			return;
	}
	if (s->du >= 65536 && s->dv >= 65536 && s->w <= 255)
		shrink(s, ready[at].px, w, h);
	else
		for (int j = 0; j < h; j++)
			source_line(s, j, ready[at].px + j * w, 0, w, 32);
	ready[at].of = of;
	ready[at].w = (int16_t)w;
	ready[at].h = (int16_t)h;
	ready[at].u = (int16_t)u;
	ready[at].v = (int16_t)v;
	ready[at].pu = (int16_t)pu;
	ready[at].pv = (int16_t)pv;
found:
	ready[at].used = ++ready_clock;
	*s = (Source){ ready[at].px, w, h, 0, 0, 65536, 65536 };
}

// pedaço da imagem, em 1/256 dela, na área; full: a largura da imagem inteira, da qual só o meio aparece
static void piece(const Image *im, int x, int y, int w, int h, int full, int u0, int v0, int pu, int pv, int radius, int alpha)
{
	if (!im || !im->px || w <= 0 || h <= 0 || x >= cx1 || y >= cy1 || x + w <= cx0 || y + h <= cy0)
		return;
	Source s = { im->px, im->w, im->h, 0, 0, 0, 0 };
	const int r = limit(radius, w, h), a = alpha >= 256 ? 32 : alpha >> 3;
	const uint8_t *m = corner(r);
	if (a <= 0)
		return;
	s.du = (int32_t)((int64_t)s.w * pu * 256 / full);
	s.dv = (int32_t)((int64_t)s.h * pv * 256 / h);
	s.us = s.w * u0 * 256 + s.du / 2 - 32768;
	s.vs = s.h * v0 * 256 + s.dv / 2 - 32768;
	if (full * h <= READY_MAX && (s.du != 65536 || s.dv != 65536))
		make_ready(&s, im->px, full, h, u0, v0, pu, pv);
	s.us += (full - w) / 2 * s.du;
	for (int j = y < cy0 ? cy0 - y : 0; j < h && y + j < cy1; j++) {
		uint16_t *row = out + (y + j) * SCREEN_W;
		int from = 0;
		if (m && (j < r || j >= h - r)) {
			const uint8_t *edge = m + (j < r ? j : h - 1 - j) * r;
			for (from = r; from > 0 && edge[from - 1] == 32; from--)
				;
			for (int i = 0; i < from; i++) {
				const int c = edge[i] * a >> 5, l = x + i, rr = x + w - 1 - i;
				if (!c)
					continue;
				if (l >= cx0 && l < cx1)
					source_line(&s, j, row + l, i, 1, c);
				if (rr >= cx0 && rr < cx1)
					source_line(&s, j, row + rr, w - 1 - i, 1, c);
			}
		}
		int l = x + from, e = x + w - from;
		l = l < cx0 ? cx0 : l;
		e = e > cx1 ? cx1 : e;
		if (l < e)
			source_line(&s, j, row + l, l - x, e - l, a);
	}
}

enum { STRIP = 38 }; // a faixa branca da caixa, em 1/256 da largura

static void crop(const Image *im, bool strip, int w, int h, int *u, int *v, int *pu, int *pv)
{
	const int base = strip ? STRIP : 0, full = 256 - base, iw = im->w * full / 256;
	*u = base;
	*v = 0;
	*pu = full;
	*pv = 256;
	if (w * im->h > h * iw) { // área mais larga que a imagem: corta em cima e embaixo
		*pv = 256 * iw * h / (w * im->h);
		*v = (256 - *pv) / 2;
	} else {
		*pu = full * im->h * w / (h * iw);
		*u = base + (full - *pu) / 2;
	}
}

void g_image(const Image *im, int x, int y, int w, int h, int radius, bool strip, int alpha)
{
	int u, v, pu, pv;
	if (!im || !im->px || w <= 0 || h <= 0)
		return;
	crop(im, strip, w, h, &u, &v, &pu, &pv);
	piece(im, x, y, w, h, w, u, v, pu, pv, radius, alpha);
}

void g_window(const Image *im, int x, int y, int w, int h, int full, int radius, bool strip)
{
	int u, v, pu, pv;
	if (!im || !im->px || w <= 0 || h <= 0)
		return;
	crop(im, strip, full, h, &u, &v, &pu, &pv);
	piece(im, x, y, w, h, full, u, v, pu, pv, radius, 256);
}

void g_stretch(const Image *im, int x, int y, int w, int h, int radius, int alpha) { piece(im, x, y, w, h, w, 0, 0, 256, 256, radius, alpha); }

void g_copy(const uint16_t *full)
{
	if (cy0 < cy1)
		memcpy(out + cy0 * SCREEN_W, full + cy0 * SCREEN_W, (size_t)((cy1 - cy0) * SCREEN_W) * 2);
}

void g_blurred(const Image *im, bool strip, int light)
{
	// médias numa grade pequena, suavizadas, e depois esticadas com 8 bits por cor para não formar faixas
	enum { GW = 12, GH = 9 };
	int grid[GH + 1][GW + 1][3], u, v, pu, pv;
	if (cy0 >= cy1)
		return;
	crop(im, strip, SCREEN_W, SCREEN_H, &u, &v, &pu, &pv);
	const uint16_t *src = im->px;
	const int sw = im->w, sh = im->h;
	for (int j = 0; j <= GH; j++)
		for (int i = 0; i <= GW; i++) {
			int r = 0, g = 0, b = 0, n = 0;
			const int cx = sw * (u * GW + pu * i) / (256 * GW), cy = sh * (v * GH + pv * j) / (256 * GH), reach = sw / 9 + 1, skip = sw / 40 + 1;
			for (int y = cy - reach; y <= cy + reach; y += skip)
				for (int x = cx - reach; x <= cx + reach; x += skip) {
					if (x < sw * u / 256 || y < 0 || x >= sw || y >= sh)
						continue;
					const uint16_t c = src[y * sw + x];
					r += c & 31;
					g += c >> 5 & 31;
					b += c >> 10 & 31;
					n++;
				}
			n = n ? n : 1;
			grid[j][i][0] = r * 8 * light / n;
			grid[j][i][1] = g * 8 * light / n;
			grid[j][i][2] = b * 8 * light / n;
		}
	for (int y = 0; y < SCREEN_H; y++) {
		const int gy = y * GH * 256 / SCREEN_H, j = gy >> 8, fy = gy & 255;
		int row[GW + 1][3];
		for (int i = 0; i <= GW; i++)
			for (int k = 0; k < 3; k++)
				row[i][k] = grid[j][i][k] + ((grid[j + 1][i][k] - grid[j][i][k]) * fy >> 8);
		uint16_t line[SCREEN_W];
		int at = 0;
		for (int i = 0; i < GW; i++) {
			const int end = SCREEN_W * (i + 1) / GW, n = end - at;
			uint32_t c[3], step[3];
			for (int k = 0; k < 3; k++) { // de 8.8 para 5.16, como em pack()
				c[k] = (uint32_t)(row[i][k] * 31);
				step[k] = (uint32_t)((row[i + 1][k] - row[i][k]) * 31 / n);
			}
			blend_run(line + at, n, c, step, bayer[y & 3], at);
			at = end;
		}
		memcpy(out + y * SCREEN_W, line, sizeof line);
	}
}

uint32_t g_average(const Image *im, bool strip)
{
	// as cores vivas pesam mais que o branco, o preto e o cinza
	const uint16_t *src = im->px;
	const int w = im->w, h = im->h;
	uint32_t r = 0, g = 0, b = 0, n = 1;
	for (int y = 1; y < h; y += 4)
		for (int x = strip ? w * STRIP / 256 : 0; x < w; x += 4) {
			const uint16_t c = src[y * w + x];
			const int cr = c & 31, cg = c >> 5 & 31, cb = c >> 10 & 31;
			const int hi = cr > cg ? (cr > cb ? cr : cb) : (cg > cb ? cg : cb), lo = cr < cg ? (cr < cb ? cr : cb) : (cg < cb ? cg : cb);
			const uint32_t k = (uint32_t)((hi - lo) * (hi - lo) + 1);
			r += (uint32_t)cr * k;
			g += (uint32_t)cg * k;
			b += (uint32_t)cb * k;
			n += k;
		}
	return 0xFF000000 | (r * 8 / n) << 16 | (g * 8 / n) << 8 | b * 8 / n;
}

// ---- letras e ícones ----

static void bitmap(uint32_t at, int w, int h, int x, int y, uint32_t argb)
{
	const int step = (w + 1) / 2, a = (int)((argb >> 24) * 33 >> 8);
	const uint32_t c = SPREAD(flat(argb) & 0x7FFF);
	const int from = x < cx0 ? cx0 - x : 0, to = x + w > cx1 ? cx1 - x : w;
	if (from >= to || !a || y >= cy1 || y + h <= cy0)
		return;
	for (int j = 0; j < h; j++)
		if (y + j >= cy0 && y + j < cy1)
			bits4(out + (y + j) * SCREEN_W + x + from, letter_bits + at + (size_t)(j * step), from, to - from, c, a);
}

void g_icon(Icon icon, int x, int y, int size, uint32_t argb)
{
	if (icon == ICON_DS) { // o console aberto, desenhado aqui: a coleção de ícones só tem o Switch
		const int w = size * 3 / 4, h = size * 7 / 16, r = size / 8, l = x + (size - w) / 2, m = y + size / 2, in = size / 5 > 3 ? size / 5 : 3;
		const uint32_t soft = fade(argb, 150);
		g_ring(l + 1, m - h, w - 2, h - 1, r, 0, size > 20 ? 2 : 1, argb);
		g_rect(l + in, m - h + in / 2 + 1, w - 2 * in, h - in - 2, soft);
		g_ring(l + 1, m + 1 + (size > 20), w - 2, h - 1, r, 0, size > 20 ? 2 : 1, argb);
		g_rect(l + in + 1, m + in / 2 + 2 + (size > 20), w - 2 * in - 2, h - in - 2, argb);
		return;
	}
	int k = 0;
	while (k < ICON_SIZES - 1 && icon_px[k + 1] <= size)
		k++;
	const int px = icon_px[k], off = (size - px) / 2;
	bitmap(icon_at[k][icon], px, px, x + off, y + off, argb);
}

static const char *next(const char *s, int *glyph)
{
	const uint8_t *p = (const uint8_t *)s;
	uint32_t c = *p++;
	if (c >= 0xF0 && p[0] && p[1] && p[2]) {
		c = '?';
		p += 3;
	} else if (c >= 0xE0 && p[0] && p[1]) {
		c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u);
		p += 2;
	} else if (c >= 0xC0 && p[0]) {
		c = (c & 31) << 6 | (p[0] & 63u);
		p++;
	}
	if (c >= 32 && c < 127)
		*glyph = (int)c - 32;
	else if (c >= 160 && c < 256)
		*glyph = (int)c - 160 + 95;
	else {
		*glyph = '?' - 32;
		for (int i = 191; i < GLYPHS; i++)
			if (letter_chars[i] == c)
				*glyph = i;
	}
	return (const char *)p;
}

enum { DOTS_GLYPH = 191 };

int g_width(Font font, const char *s)
{
	int w = 0, g;
	while (*s) {
		s = next(s, &g);
		w += letters[font][g].advance;
	}
	return (w + 63) >> 6;
}

int g_text(int x, int y, Font font, uint32_t argb, int max, const char *s)
{
	const Glyph *set = letters[font];
	const bool cut = max > 0 && g_width(font, s) > max;
	int at = 0, g;
	while (*s) {
		s = next(s, &g);
		if (cut && (at + set[g].advance + set[DOTS_GLYPH].advance) >> 6 > max) {
			const Glyph *d = &set[DOTS_GLYPH];
			bitmap(d->at, d->w, d->h, x + ((at + 32) >> 6) + d->ox, y + d->oy, argb);
			at += d->advance;
			break;
		}
		if (set[g].w)
			bitmap(set[g].at, set[g].w, set[g].h, x + ((at + 32) >> 6) + set[g].ox, y + set[g].oy, argb);
		at += set[g].advance;
	}
	return (at + 63) >> 6;
}

int g_text_down(int x, int y, Font font, uint32_t argb, int max, const char *s)
{
	const Glyph *set = letters[font];
	const bool cut = max > 0 && g_width(font, s) > max;
	int at = 0, g;
	while (*s) {
		s = next(s, &g);
		const bool end = cut && (at + set[g].advance + set[DOTS_GLYPH].advance) >> 6 > max;
		const Glyph *d = end ? &set[DOTS_GLYPH] : &set[g];
		const int step = (d->w + 1) / 2, top = y + ((at + 32) >> 6) + d->ox;
		for (int j = 0; j < d->h; j++)
			for (int i = 0; i < d->w; i++) {
				const int v = letter_bits[d->at + (size_t)(j * step + (i >> 1))] >> ((i & 1) * 4) & 15;
				if (v)
					dot(x + 14 - d->oy - j, top + i, argb, v * 32 / 15);
			}
		at += d->advance;
		if (end)
			break;
	}
	return (at + 63) >> 6;
}

void g_center(int cx, int y, Font font, uint32_t argb, int max, const char *s)
{
	const int w = g_width(font, s);
	g_text(cx - (max > 0 && w > max ? max : w) / 2, y, font, argb, max, s);
}

void g_right(int x, int y, Font font, uint32_t argb, const char *s) { g_text(x - g_width(font, s), y, font, argb, 0, s); }
