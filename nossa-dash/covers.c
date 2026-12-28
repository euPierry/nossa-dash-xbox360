#define _GNU_SOURCE
// Capas, fundos e prints: arquivo na pasta do jogo, senão o que já foi baixado, senão o servidor de imagens do Xbox.
#include "covers.h"

#include <math.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "work.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_DXT_STATIC
#define STB_DXT_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_dxt.h"
#pragma GCC diagnostic pop

enum { MAX_COVERS = 1200, MAX_FILE = 2 * 1024 * 1024, MAX_SIDE = 1920, MAX_LEVELS = 5 };
// limites da imagem que a pessoa escolhe: foto de celular passa, o que não cabe na memória não
enum { MAX_PICTURE_FILE = 12 * 1024 * 1024, MAX_PICTURE_PIXELS = 12600000 };
enum { WAITING, WORKING, DECODED, READY, NONE };

typedef struct {
	char xex[256];
	uint32_t hash;
	int kind;
	const uint8_t *data; // imagem que já vem na dash
	size_t size;
	bool import;         // vem de import_from, a imagem que a pessoa acabou de escolher
	bool gone;           // trocada por outra: não vale mais, e a memória sai alguns quadros depois
	volatile int state;
	volatile uint32_t asked; // quadro em que foi pedida por último: a mais recente é feita antes
	void *levels[MAX_LEVELS];
	uint32_t *blur;
	int blur_w, blur_h;
	Cover cover;
} Entry;

// arte genérica que o servidor manda para o que não tem capa ou fundo próprio
enum { GENERIC_SIZE = 42263, GENERIC_COVER_SIZE = 7095 };
#define GENERIC_HASH 0xDC49FF5Du
#define GENERIC_COVER_HASH 0x19086288u

static Entry entries[MAX_COVERS];
static volatile int used;
static volatile bool downloading;
static volatile uint32_t clock_now;
static char import_from[256];
static volatile bool importing;
static volatile int import_result;

static uint32_t big_endian(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// TitleID do cabeçalho XEX2 (informações de execução, chave 0x00040006); 0 se não achar.
uint32_t title_id(const char *xex)
{
	enum { HEAD = 64 * 1024 };
	uint8_t *head = malloc(HEAD);
	FILE *f = head ? fopen(xex, "rb") : NULL;
	size_t n = 0;
	if (f) {
		n = fread(head, 1, HEAD, f);
		fclose(f);
	}
	uint32_t id = 0;
	// pacote STFS (GOD, Arcade): o TitleID fica em 0x360
	if (n > 0x364 && (!memcmp(head, "LIVE", 4) || !memcmp(head, "PIRS", 4) || !memcmp(head, "CON ", 4)))
		id = big_endian(head + 0x360);
	else if (n > 24 && !memcmp(head, "XEX2", 4)) {
		const uint32_t count = big_endian(head + 0x14);
		for (uint32_t i = 0; i < count && 0x18 + i * 8 + 8 <= n; i++) {
			if (big_endian(head + 0x18 + i * 8) != 0x00040006)
				continue;
			const uint32_t at = big_endian(head + 0x1C + i * 8);
			if (at < n && n - at >= 16)
				id = big_endian(head + at + 12);
			break;
		}
	}
	free(head);
	return id;
}

// Sem isto a biblioteca lê e grava de pouco em pouco, e uma imagem grande demora mais no HD do que para preparar.
static FILE *open_whole(const char *path, const char *mode)
{
	FILE *f = fopen(path, mode);
	if (f)
		setvbuf(f, NULL, _IONBF, 0);
	return f;
}

static uint8_t *read_file(const char *path, size_t *size, size_t max)
{
	FILE *f = open_whole(path, "rb");
	if (!f)
		return NULL;
	uint8_t *data = malloc(max);
	*size = data ? fread(data, 1, max, f) : 0;
	fclose(f);
	if (!*size) {
		free(data);
		return NULL;
	}
	return data;
}

// MD5 (RFC 1321), só para conferir o que foi baixado contra o ETag do servidor.
static void md5(const uint8_t *data, size_t size, char hex[33])
{
	static const uint8_t turn[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
	uint32_t k[64];
	for (int i = 0; i < 64; i++)
		k[i] = (uint32_t)(int64_t)(fabs(sin(i + 1.0)) * 4294967296.0);
	uint32_t h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	const size_t blocks = (size + 8) / 64 + 1;
	for (size_t b = 0; b < blocks; b++) {
		uint32_t m[16] = { 0 };
		for (size_t i = 0; i < 64; i++) {
			const size_t at = b * 64 + i;
			const uint8_t c = at < size ? data[at] : at == size ? 0x80 : 0;
			m[i / 4] |= (uint32_t)c << i % 4 * 8;
		}
		if (b + 1 == blocks) {
			m[14] = (uint32_t)size << 3;
			m[15] = (uint32_t)((uint64_t)size >> 29);
		}
		uint32_t v[4] = { h[0], h[1], h[2], h[3] };
		for (int i = 0; i < 64; i++) {
			const int r = i / 16;
			const uint32_t f = r == 0 ? (v[1] & v[2]) | (~v[1] & v[3]) : r == 1 ? (v[3] & v[1]) | (~v[3] & v[2])
				: r == 2 ? v[1] ^ v[2] ^ v[3] : v[2] ^ (v[1] | ~v[3]);
			const int g = r == 0 ? i : r == 1 ? (5 * i + 1) % 16 : r == 2 ? (3 * i + 5) % 16 : 7 * i % 16;
			const uint32_t x = v[0] + f + k[i] + m[g];
			const int s = turn[r][i % 4];
			v[0] = v[3];
			v[3] = v[2];
			v[2] = v[1];
			v[1] += x << s | x >> (32 - s);
		}
		for (int i = 0; i < 4; i++)
			h[i] += v[i];
	}
	for (int i = 0; i < 16; i++)
		snprintf(hex + i * 2, 3, "%02x", (unsigned)(h[i / 4] >> i % 4 * 8 & 255));
}

// GET simples em HTTP/1.0; devolve só o corpo de uma resposta 200.
static uint8_t *fetch(uint32_t id, const char *name, size_t *size, bool *missing, bool *broken)
{
	*broken = false;
	*missing = false;
	const char *host = "download.xbox.com";
	struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *where = NULL;
	if (getaddrinfo(host, "80", &hints, &where) != 0 || !where)
		return NULL;
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	uint8_t *data = NULL;
	if (fd >= 0) {
		const struct timeval wait = { .tv_sec = 15 };
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
		char request[256];
		const int length = snprintf(request, sizeof request,
			"GET /content/images/66acd000-77fe-1000-9115-d802%08x/1033/%s HTTP/1.0\r\nHost: %s\r\n\r\n",
			(unsigned)id, name, host);
		data = malloc(MAX_FILE + 1);
		if (data && connect(fd, where->ai_addr, where->ai_addrlen) == 0 && send(fd, request, length, 0) == length) {
			size_t have = 0;
			int got;
			while (have < MAX_FILE && !work_closing() && (got = recv(fd, data + have, MAX_FILE - have, 0)) > 0)
				have += (size_t)got;
			data[have] = 0;
			const char *body = strstr((const char *)data, "\r\n\r\n");
			if (body && have > 12 && !memcmp(data + 9, "200", 3)) {
				const size_t skip = (size_t)(body + 4 - (const char *)data);
				*size = have - skip;
				// o ETag desse servidor é o MD5 do arquivo; sem ele, vale o tamanho anunciado
				char want[33] = "", is[33];
				data[skip - 1] = 0;
				const char *tag = strcasestr((const char *)data, "\netag: \""), *length_at = strcasestr((const char *)data, "\ncontent-length:");
				if (tag && strspn(tag + 8, "0123456789abcdef") == 32)
					memcpy(want, tag + 8, 32);
				*broken = length_at && strtoul(length_at + 16, NULL, 10) != *size;
				memmove(data, data + skip, *size);
				if (!*broken && want[0]) {
					md5(data, *size, is);
					*broken = strcmp(want, is) != 0;
				}
			} else {
				*missing = have > 12 && !memcmp(data + 9, "404", 3);
				free(data);
				data = NULL;
			}
		} else {
			free(data);
			data = NULL;
		}
		close(fd);
	}
	freeaddrinfo(where);
	return data;
}

// De vez em quando a rede do console entrega um trecho estragado: confere e tenta de novo.
static uint8_t *download(uint32_t id, const char *name, size_t *size, bool *missing)
{
	for (int i = 0; i < 4 && !work_closing(); i++) {
		bool broken;
		uint8_t *data = fetch(id, name, size, missing, &broken);
		if (!broken || !data)
			return data;
		xsdk_log_write("capas: %08X %s veio estragada, tentando de novo", (unsigned)id, name);
		free(data);
	}
	return NULL;
}

static uint32_t average(const uint32_t *p[4])
{
	uint32_t c = 0;
	for (int shift = 0; shift < 32; shift += 8)
		c |= (((*p[0] >> shift & 255) + (*p[1] >> shift & 255) + (*p[2] >> shift & 255) + (*p[3] >> shift & 255) + 2) / 4) << shift;
	return c;
}

static uint32_t *half(const uint32_t *in, int w, int h, int hw, int hh)
{
	uint32_t *out = malloc((size_t)hw * hh * 4);
	for (int y = 0; out && y < hh; y++)
		for (int x = 0; x < hw; x++) {
			const int x0 = x * 2 < w ? x * 2 : w - 1, y0 = y * 2 < h ? y * 2 : h - 1;
			const int x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0;
			const uint32_t *p[4] = { &in[y0 * w + x0], &in[y0 * w + x1], &in[y1 * w + x0], &in[y1 * w + x1] };
			out[y * hw + x] = average(p);
		}
	return out;
}

// Média de área para um tamanho qualquer, menor ou parecido.
static uint32_t *resize(const uint32_t *in, int w, int h, int nw, int nh)
{
	uint32_t *out = malloc((size_t)nw * nh * 4);
	for (int y = 0; out && y < nh; y++)
		for (int x = 0; x < nw; x++) {
			const int x0 = x * w / nw, y0 = y * h / nh;
			int x1 = (x + 1) * w / nw, y1 = (y + 1) * h / nh;
			x1 = x1 > x0 ? x1 : x0 + 1;
			y1 = y1 > y0 ? y1 : y0 + 1;
			uint32_t sum[4] = { 0 }, n = 0;
			for (int j = y0; j < y1; j++)
				for (int i = x0; i < x1; i++, n++)
					for (int k = 0; k < 4; k++)
						sum[k] += in[j * w + i] >> k * 8 & 255;
			out[y * nw + x] = sum[3] / n << 24 | sum[2] / n << 16 | sum[1] / n << 8 | sum[0] / n;
		}
	return out;
}

// Três passadas de média em cada direção: quase igual a um desfoque gaussiano.
static void soften(uint32_t *image, int w, int h, int radius)
{
	uint32_t *line = malloc((size_t)(w > h ? w : h) * 4);
	if (!line)
		return;
	for (int pass = 0; pass < 6; pass++) {
		const bool across = pass % 2 == 0;
		const int n = across ? w : h, lines = across ? h : w, step = across ? 1 : w;
		for (int l = 0; l < lines; l++) {
			uint32_t *p = image + (across ? l * w : l);
			for (int i = 0; i < n; i++)
				line[i] = p[i * step];
			for (int i = 0; i < n; i++) {
				uint32_t sum[3] = { 0 };
				for (int k = -radius; k <= radius; k++) {
					const int at = i + k < 0 ? 0 : i + k >= n ? n - 1 : i + k;
					for (int c = 0; c < 3; c++)
						sum[c] += line[at] >> c * 8 & 255;
				}
				const uint32_t d = (uint32_t)radius * 2 + 1;
				p[i * step] = 0xFF000000 | sum[2] / d << 16 | sum[1] / d << 8 | sum[0] / d;
			}
		}
	}
	free(line);
}

// Blocos DXT1: um oitavo da memória de uma imagem comum.
static uint16_t *compress(const uint32_t *in, int w, int h)
{
	const int bw = (w + 3) / 4, bh = (h + 3) / 4;
	uint16_t *out = malloc((size_t)bw * bh * 8);
	for (int by = 0; out && by < bh; by++)
		for (int bx = 0; bx < bw; bx++) {
			uint8_t block[64], packed[8];
			for (int i = 0; i < 16; i++) {
				const int x = bx * 4 + i % 4, y = by * 4 + i / 4;
				const uint32_t c = in[(y < h ? y : h - 1) * w + (x < w ? x : w - 1)];
				block[i * 4] = (uint8_t)(c >> 16);
				block[i * 4 + 1] = (uint8_t)(c >> 8);
				block[i * 4 + 2] = (uint8_t)c;
				block[i * 4 + 3] = 255;
			}
			stb_compress_dxt_block(packed, block, 0, STB_DXT_NORMAL);
			for (int k = 0; k < 4; k++)
				out[(by * bw + bx) * 4 + k] = (uint16_t)(packed[k * 2] | packed[k * 2 + 1] << 8);
		}
	return out;
}

static bool shrink_and_pack(Entry *e, uint32_t *pixels, int w, int h);

static bool decode(Entry *e, const uint8_t *data, size_t size)
{
	int w, h, channels;
	if (!stbi_info_from_memory(data, (int)size, &w, &h, &channels) || w > MAX_SIDE || h > MAX_SIDE)
		return false;
	uint8_t *rgba = stbi_load_from_memory(data, (int)size, &w, &h, &channels, 4);
	if (!rgba)
		return false;
	uint32_t *pixels = (uint32_t *)(void *)rgba;
	for (int i = 0; i < w * h; i++) {
		const uint8_t *p = rgba + i * 4;
		pixels[i] = 0xFF000000 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
	}
	return shrink_and_pack(e, pixels, w, h);
}

// Prepara os níveis da textura; pixels passa a ser desta função.
static bool shrink_and_pack(Entry *e, uint32_t *pixels, int w, int h)
{
	Cover *c = &e->cover;
	c->boxart = w == 219 && h == 300;
	// prints aparecem pequenos; o resto fica no tamanho original, arredondado para blocos de 4
	int nw = e->kind >= ART_SHOT ? 500 : w > 1280 ? 1280 : w, nh = h * nw / w;
	nw = (nw + 3) / 4 * 4;
	nh = (nh + 3) / 4 * 4;
	c->width = nw;
	c->height = nh;
	uint32_t *level = nw == w && nh == h ? NULL : resize(pixels, w, h, nw, nh);
	if (level) {
		free(pixels);
		pixels = level;
	} else if (nw != w || nh != h) {
		free(pixels);
		return false;
	}
	if (e->kind == ART_OWN) {
		// arte da própria dash, com degradês: fica sem compressão
		e->levels[0] = pixels;
		c->levels = 1;
		return true;
	}
	if (e->kind == ART_COVER || e->kind == ART_BANNER) {
		e->blur_w = e->kind == ART_BANNER ? 160 : 56;
		e->blur_h = e->kind == ART_BANNER ? 90 : 76;
		e->blur = resize(pixels, nw, nh, e->blur_w, e->blur_h);
		if (e->blur)
			soften(e->blur, e->blur_w, e->blur_h, 3);
	}
	bool ok = true;
	c->levels = 0;
	for (int l = 0; l < 4 && ok; l++) {
		ok = (e->levels[l] = compress(pixels, nw, nh)) != NULL;
		c->levels += ok;
		const int hw = nw / 2, hh = nh / 2;
		uint32_t *smaller = l < 3 && hw >= 8 && hh >= 8 ? half(pixels, nw, nh, hw, hh) : NULL;
		free(pixels);
		pixels = smaller;
		nw = hw;
		nh = hh;
		if (!smaller)
			break;
	}
	free(pixels);
	return c->levels > 0;
}

static uint32_t fnv(const void *data, size_t size)
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < size; i++)
		h = (h ^ ((const uint8_t *)data)[i]) * 16777619u;
	return h;
}

// ---- imagem escolhida pela pessoa ----

// game:\capas\escolhida_<número da pasta>_<tipo>.bin: "ND" e o tamanho, depois RGB. Já reduzida, abre rápido.
static void picture_path(char *out, size_t size, const Entry *e)
{
	// o mesmo pendrive pode ser usb: hoje e usb1: amanhã
	const char *tail = strchr(e->xex, ':');
	const bool stick = tail && (!strncasecmp(e->xex, "usb", 3) || !strncasecmp(e->xex, "xusb", 4));
	const char *key = stick ? tail : e->xex;
	snprintf(out, size, "game:\\capas\\escolhida_%08X_%s.bin", (unsigned)fnv(key, strlen(key)), e->kind == ART_BANNER ? "fundo" : "capa");
}

static bool load_picture(Entry *e)
{
	char path[64];
	uint8_t head[6];
	picture_path(path, sizeof path, e);
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	uint32_t *pixels = NULL;
	int w = 0, h = 0;
	if (fread(head, 1, 6, f) == 6 && head[0] == 'N' && head[1] == 'D') {
		w = head[2] << 8 | head[3];
		h = head[4] << 8 | head[5];
		const size_t count = (size_t)w * h;
		if (w >= 8 && h >= 8 && w <= MAX_SIDE && h <= MAX_SIDE && (pixels = malloc(count * 4)) != NULL) {
			// o RGB entra encostado no fim do bloco e é aberto da frente para trás dele, sem outra memória
			uint8_t *rgb = (uint8_t *)pixels + count;
			if (fread(rgb, 3, count, f) != count) {
				free(pixels);
				pixels = NULL;
			}
			for (size_t i = 0; pixels && i < count; i++) {
				const uint32_t r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2];
				pixels[i] = 0xFF000000 | r << 16 | g << 8 | b;
			}
		}
	}
	fclose(f);
	return pixels && shrink_and_pack(e, pixels, w, h);
}

static bool save_picture(const Entry *e, const uint32_t *pixels, int w, int h)
{
	char path[64];
	picture_path(path, sizeof path, e);
	mkdir("game:\\capas", 0777);
	const size_t size = 6 + (size_t)w * h * 3;
	uint8_t *out = malloc(size), *p = out;
	if (!out)
		return false;
	const uint8_t head[6] = { 'N', 'D', (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 8), (uint8_t)h };
	memcpy(p, head, 6);
	p += 6;
	for (int i = 0; i < w * h; i++) {
		*p++ = (uint8_t)(pixels[i] >> 16);
		*p++ = (uint8_t)(pixels[i] >> 8);
		*p++ = (uint8_t)pixels[i];
	}
	FILE *f = fopen(path, "wb");
	bool ok = f && fwrite(out, 1, size, f) == size;
	ok = f && fclose(f) == 0 && ok;
	if (f && !ok)
		remove(path);
	free(out);
	return ok;
}

static bool import_picture(Entry *e)
{
	size_t size = 0;
	int w, h, channels;
	uint8_t *data = read_file(import_from, &size, MAX_PICTURE_FILE);
	uint8_t *rgba = data && size < MAX_PICTURE_FILE && stbi_info_from_memory(data, (int)size, &w, &h, &channels) && w >= 8 && h >= 8 &&
		(int64_t)w * h <= MAX_PICTURE_PIXELS ? stbi_load_from_memory(data, (int)size, &w, &h, &channels, 4) : NULL;
	free(data);
	if (!rgba) {
		xsdk_log_write("capas: %s nao serve", import_from);
		return false;
	}
	uint32_t *pixels = (uint32_t *)(void *)rgba;
	for (int i = 0; i < w * h; i++) {
		const uint8_t *p = rgba + i * 4;
		pixels[i] = 0xFF000000 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
	}
	const int most_w = e->kind == ART_BANNER ? 1280 : 600, most_h = 900;
	const float by = fminf(1, fminf((float)most_w / w, (float)most_h / h));
	const int nw = (int)(w * by) < 8 ? 8 : (int)(w * by), nh = (int)(h * by) < 8 ? 8 : (int)(h * by);
	uint32_t *small = resize(pixels, w, h, nw, nh);
	free(rgba);
	if (!small)
		return false;
	if (!save_picture(e, small, nw, nh)) {
		free(small);
		return false;
	}
	return shrink_and_pack(e, small, nw, nh);
}

// ---- imagem já pronta ----

// Abrir um JPG, reduzir e comprimir leva um bom tempo no Xbox. O resultado fica em game:\capas\pronta_<número>.bin e nas
// próximas vezes é só ler. Vale enquanto o arquivo de origem for o mesmo (tamanho e data).
enum { PACK_MARK = 0x4E445031 }; // "NDP1": mudar quando o preparo mudar

typedef struct {
	uint32_t mark, source_size, source_time, kind;
	uint32_t width, height, levels, boxart, blur_w, blur_h;
	uint32_t sum; // do que vem depois
} PackHead;

static size_t level_bytes(int w, int h, int l) { return (size_t)((w >> l) + 3) / 4 * (((h >> l) + 3) / 4) * 8; }

static size_t pack_bytes(const PackHead *p)
{
	size_t n = (size_t)p->blur_w * p->blur_h * 4;
	for (uint32_t l = 0; l < p->levels; l++)
		n += level_bytes((int)p->width, (int)p->height, (int)l);
	return n;
}

static void pack_path(char *out, size_t size, const char *source)
{
	snprintf(out, size, "game:\\capas\\pronta_%08X.bin", (unsigned)fnv(source, strlen(source)));
}

static bool load_pack(Entry *e, const char *source, const struct stat *st)
{
	char path[64];
	PackHead p;
	pack_path(path, sizeof path, source);
	FILE *f = open_whole(path, "rb");
	if (!f)
		return false;
	uint8_t *data = NULL;
	size_t size = 0;
	if (fread(&p, 1, sizeof p, f) == sizeof p && p.mark == PACK_MARK && p.source_size == (uint32_t)st->st_size
		&& p.source_time == (uint32_t)st->st_mtime && p.kind == (uint32_t)e->kind && p.levels >= 1 && p.levels <= 4 && p.width >= 4
		&& p.width <= 1280 && p.height >= 4 && p.height <= MAX_SIDE && p.blur_w <= 160 && p.blur_h <= 90) {
		size = pack_bytes(&p);
		data = malloc(size);
		if (data && (fread(data, 1, size, f) != size || fnv(data, size) != p.sum)) {
			free(data);
			data = NULL;
		}
	}
	fclose(f);
	if (!data)
		return false;
	const uint8_t *at = data;
	bool ok = true;
	for (uint32_t l = 0; l < p.levels; l++) {
		const size_t n = level_bytes((int)p.width, (int)p.height, (int)l);
		if ((e->levels[l] = malloc(n)) != NULL)
			memcpy(e->levels[l], at, n);
		ok &= e->levels[l] != NULL;
		at += n;
	}
	const size_t blur = (size_t)p.blur_w * p.blur_h * 4;
	if (blur && (e->blur = malloc(blur)) != NULL)
		memcpy(e->blur, at, blur);
	free(data);
	for (int l = 0; !ok && l < 4; l++) {
		free(e->levels[l]);
		e->levels[l] = NULL;
	}
	if (!ok) {
		free(e->blur);
		e->blur = NULL;
		return false;
	}
	e->blur_w = (int)p.blur_w;
	e->blur_h = (int)p.blur_h;
	e->cover.width = (int)p.width;
	e->cover.height = (int)p.height;
	e->cover.levels = (int)p.levels;
	e->cover.boxart = p.boxart;
	return true;
}

static void save_pack(const Entry *e, const char *source, const struct stat *st)
{
	const Cover *c = &e->cover;
	PackHead p = { .mark = PACK_MARK, .source_size = (uint32_t)st->st_size, .source_time = (uint32_t)st->st_mtime, .kind = (uint32_t)e->kind,
		.width = (uint32_t)c->width, .height = (uint32_t)c->height, .levels = (uint32_t)c->levels, .boxart = c->boxart };
	if (e->blur) {
		p.blur_w = (uint32_t)e->blur_w;
		p.blur_h = (uint32_t)e->blur_h;
	}
	const size_t size = pack_bytes(&p);
	uint8_t *data = malloc(sizeof p + size), *at = data + sizeof p;
	if (!data)
		return;
	for (int l = 0; l < c->levels; l++) {
		const size_t n = level_bytes(c->width, c->height, l);
		memcpy(at, e->levels[l], n);
		at += n;
	}
	if (e->blur)
		memcpy(at, e->blur, (size_t)e->blur_w * e->blur_h * 4);
	p.sum = fnv(data + sizeof p, size);
	memcpy(data, &p, sizeof p);
	char path[64];
	pack_path(path, sizeof path, source);
	mkdir("game:\\capas", 0777);
	FILE *f = open_whole(path, "wb");
	const bool whole = f && fwrite(data, 1, sizeof p + size, f) == sizeof p + size;
	if (f && (fclose(f) != 0 || !whole))
		remove(path);
	free(data);
}

// Lê o arquivo de origem, ou direto o resultado pronto dele: aí *done vira true e não há dados para devolver.
static uint8_t *read_source(Entry *e, const char *path, size_t *size, struct stat *st, bool *done)
{
	if (stat(path, st) != 0)
		return NULL;
#ifdef NOSSA_DEBUG
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
#endif
	*done = load_pack(e, path, st);
#ifdef NOSSA_DEBUG
	clock_gettime(CLOCK_MONOTONIC, &b);
	xsdk_log_write("tempo: pronta %s, %dx%d, %d ms", *done ? "sim" : "nao", e->cover.width, e->cover.height,
		(int)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000));
#endif
	return *done ? NULL : read_file(path, size, MAX_FILE);
}

static bool find_cover(Entry *e)
{
	if (e->data)
		return decode(e, e->data, e->size);
	if ((e->kind == ART_COVER || e->kind == ART_BANNER) && load_picture(e))
		return true;
	char path[300], file[32], remote[32];
	const char *slash = strrchr(e->xex, '\\');
	const int folder = slash ? (int)(slash - e->xex) : 0;
	const int shot = e->kind - ART_SHOT + 1;
	static const char *const local[2][2] = { { "cover.jpg", "cover.png" }, { "banner.jpg", "background.jpg" } };
	size_t size = 0;
	uint8_t *data = NULL;
	struct stat st = { 0 };
	bool done = false;
	if (shot >= 1) {
		snprintf(path, sizeof path, "%.*s\\print%d.jpg", folder, e->xex, shot);
		data = read_source(e, path, &size, &st, &done);
	}
	for (int i = 0; shot < 1 && i < 2 && !data && !done; i++) {
		snprintf(path, sizeof path, "%.*s\\%s", folder, e->xex, local[e->kind == ART_BANNER][i]);
		data = read_source(e, path, &size, &st, &done);
	}
	if (!data && !done) {
		const uint32_t id = title_id(e->xex);
		if (!id)
			return false;
		if (shot >= 1) {
			snprintf(file, sizeof file, "_print%d", shot);
			snprintf(remote, sizeof remote, "screenlg%d.jpg", shot);
		} else {
			snprintf(file, sizeof file, "%s", e->kind == ART_BANNER ? "_fundo" : "");
			snprintf(remote, sizeof remote, "%s", e->kind == ART_BANNER ? "background.jpg" : "boxartlg.jpg");
		}
		snprintf(path, sizeof path, "game:\\capas\\%08X%s.jpg", (unsigned)id, file);
		data = read_source(e, path, &size, &st, &done);
		bool missing = false;
		if (!data && !done && downloading && (data = download(id, remote, &size, &missing)) != NULL) {
			mkdir("game:\\capas", 0777);
			FILE *f = fopen(path, "wb");
			if (f) {
				const bool whole = fwrite(data, 1, size, f) == size;
				if (fclose(f) != 0 || !whole)
					remove(path);
			}
			xsdk_log_write("capas: baixada %08X%s, %u bytes", (unsigned)id, file, (unsigned)size);
		} else if (missing) {
			// marca de um byte: o servidor não tem esta imagem, não precisa perguntar de novo
			mkdir("game:\\capas", 0777);
			FILE *f = fopen(path, "wb");
			if (f) {
				fputc('-', f);
				fclose(f);
			}
		}
	}
	// alguns têm no lugar da capa ou do fundo uma arte genérica da Xbox Live, sem nada do jogo
	const bool generic = data && ((size == GENERIC_SIZE && fnv(data, size) == GENERIC_HASH) ||
		(size == GENERIC_COVER_SIZE && fnv(data, size) == GENERIC_COVER_HASH));
	const bool ok = data && !generic && decode(e, data, size);
	free(data);
	if (ok && !work_closing() && stat(path, &st) == 0)
		save_pack(e, path, &st);
	return ok || done;
}

static void *work(void *core)
{
	// dois ajudantes, cada um num núcleo longe da thread da tela, para a animação não engasgar
	xsdk_thread_move((uint32_t)(uintptr_t)core);
	for (;;) {
		Entry *best = NULL;
		const int n = used;
		for (int i = 0; i < n; i++)
			if (entries[i].state == WAITING && !entries[i].gone && (!best || entries[i].asked > best->asked))
				best = &entries[i];
		WORK_SCOPE(allowed);
		if (allowed && best && __sync_bool_compare_and_swap(&best->state, WAITING, WORKING)) {
			bool ok = best->import && import_picture(best);
			if (best->import) {
				import_result = ok ? 1 : -1;
				__sync_synchronize();
				importing = false;
			}
#ifdef NOSSA_DEBUG
			struct timespec a, b;
			clock_gettime(CLOCK_MONOTONIC, &a);
#endif
			ok = ok || find_cover(best);
#ifdef NOSSA_DEBUG
			clock_gettime(CLOCK_MONOTONIC, &b);
			xsdk_log_write("tempo: imagem tipo %d %s, %d ms", (int)best->kind, ok ? "ok" : "sem",
				(int)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000));
#endif
			__sync_synchronize();
			best->state = ok ? DECODED : work_closing() ? WAITING : NONE;
			continue;
		}
		nanosleep(&(struct timespec){ .tv_nsec = 30000000 }, NULL);
	}
	return NULL;
}

void covers_start(bool download_them)
{
	downloading = download_them;
	static const uint8_t cores[] = { 4, 2 };
	for (int i = 0; i < 2; i++) {
		pthread_t thread;
		if (pthread_create(&thread, NULL, work, (void *)(uintptr_t)cores[i]) == 0)
			pthread_detach(thread);
	}
}

void covers_set_download(bool download_them)
{
	downloading = download_them;
}

void covers_retry(void)
{
	for (int i = 0; i < used; i++)
		if (entries[i].state == NONE && !entries[i].gone)
			entries[i].state = WAITING;
}

// A cor que mais aparece, dando mais peso às vivas, escurecida para servir de fundo.
static uint32_t mood(const uint32_t *p, int n)
{
	float sum[3] = { 0 }, all = 0;
	for (int i = 0; i < n; i++) {
		const float c[3] = { p[i] >> 16 & 255, p[i] >> 8 & 255, p[i] & 255 };
		const float w = fmaxf(c[0], fmaxf(c[1], c[2])) - fminf(c[0], fminf(c[1], c[2])) + 4;
		for (int k = 0; k < 3; k++)
			sum[k] += c[k] * w;
		all += w * 255;
	}
	for (int k = 0; k < 3; k++)
		sum[k] /= all;
	const float high = fmaxf(sum[0], fmaxf(sum[1], sum[2])), low = fminf(sum[0], fminf(sum[1], sum[2])), span = high - low;
	const float both = high + low, strong = span / fmaxf(both > 1 ? 2 - both : both, 0.01f);
	if (strong < 0.036f)
		return 0xFF141A1F; // arte sem cor: um cinza azulado
	const float s = fminf(0.62f, strong * 1.87f);
	uint32_t c = 0xFF;
	// mesma cor, com brilho de 10%
	for (int k = 0; k < 3; k++)
		c = c << 8 | (uint32_t)(255 * (0.1f * (1 - s) + 0.2f * s * (sum[k] - low) / span) + 0.5f);
	return c;
}

static float channel_light(float u)
{
	return u <= 0.03928f ? u / 12.92f : powf((u + 0.055f) / 1.055f, 2.4f);
}

// O tom que mais aparece, forte e com o brilho no ponto em que letra branca ainda se lê bem. blocks: um nível DXT1;
// as duas cores de cada bloco bastam como amostra.
static uint32_t vivid(const uint16_t *blocks, int n)
{
	enum { HUES = 24 };
	float weight[HUES] = { 0 }, all = 0;
	// na primeira volta conta os tons; na segunda tira a média do vencedor e dos vizinhos dele
	int best = 0;
	float turn = 0, strong = 0;
	int near = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < n * 2; i++) {
			const uint16_t p = blocks[i / 2 * 4 + i % 2];
			const float c[3] = { (p >> 11) / 31.0f, (p >> 5 & 63) / 63.0f, (p & 31) / 31.0f };
			const float high = fmaxf(c[0], fmaxf(c[1], c[2])), span = high - fminf(c[0], fminf(c[1], c[2]));
			if (high <= 0.2f || span / high <= 0.25f)
				continue;
			float hue = (high == c[0] ? (c[1] - c[2]) / span : high == c[1] ? 2 + (c[2] - c[0]) / span : 4 + (c[0] - c[1]) / span) / 6;
			hue = (hue < 0 ? hue + 1 : hue) * HUES;
			if (!pass) {
				// ao quadrado, um pouco de cor forte vale mais que muito marrom; laranja e amarelo pesam menos, porque
				// escurecidos também viram marrom
				weight[(int)hue % HUES] += span * span * (hue >= 1.5f && hue < 4.5f ? 0.5f : 1);
				all += span;
				continue;
			}
			float off = hue - best - 0.5f;
			off = off > HUES / 2 ? off - HUES : off < -HUES / 2 ? off + HUES : off;
			if (off < 1.5f && off > -1.5f) {
				turn += off;
				strong += span / high;
				near++;
			}
		}
		float top = -1;
		for (int h = 0; h < HUES && !pass; h++) {
			const float w = weight[h] + (weight[(h + 1) % HUES] + weight[(h + HUES - 1) % HUES]) / 2;
			if (w > top) {
				top = w;
				best = h;
			}
		}
	}
	// arte quase sem cor: um tom apagado
	const bool dull = !near || all / (n * 2) < 0.05f;
	const float s = dull ? 0.25f : fminf(0.86f, fmaxf(0.7f, strong / near + 0.15f));
	const float h = near ? (best + 0.5f + turn / near) / HUES * 6 : 3.6f;
	float pure[3];
	for (int i = 0; i < 3; i++) {
		const float k = fmodf((i == 0 ? 5 : i == 1 ? 3 : 1) + h + 6, 6);
		pure[i] = 1 - s * fmaxf(0, fminf(1, fminf(k, 4 - k)));
	}
	float v = 0.85f;
	while (v > 0.2f && 0.2126f * channel_light(pure[0] * v) + 0.7152f * channel_light(pure[1] * v) + 0.0722f * channel_light(pure[2] * v) > 0.178f)
		v -= 0.01f;
	uint32_t c = 0xFF;
	for (int i = 0; i < 3; i++)
		c = c << 8 | (uint32_t)(255 * pure[i] * v + 0.5f);
	return c;
}

// A textura é criada na thread que desenha. No máximo uma por quadro, para não engasgar.
static bool finish(Entry *e)
{
	Cover *c = &e->cover;
	const bool raw = e->kind == ART_OWN;
	NTSTATUS status = xsdk_texture_create(&c->texture, raw ? XSDK_FORMAT_A8R8G8B8 : XSDK_FORMAT_DXT1, (uint32_t)c->width,
		(uint32_t)c->height, (uint32_t)c->levels, true);
	if (NT_SUCCESS(status)) {
		for (int l = 0; l < c->levels; l++) {
			const uint32_t w = (uint32_t)c->width >> l;
			xsdk_texture_upload(&c->texture, (uint32_t)l, e->levels[l], raw ? w * 4 : (w + 3) / 4 * 8);
		}
		xsdk_gpu_invalidate(c->texture.address, c->texture.size_bytes);
	}
	if (e->blur)
		c->mood = mood(e->blur, e->blur_w * e->blur_h);
	if (!raw && (e->kind == ART_COVER || e->kind == ART_BANNER)) {
		// um nível pequeno já dá a cor
		const int l = c->levels > 2 ? 2 : c->levels - 1;
		c->vivid = vivid((const uint16_t *)e->levels[l], ((c->width >> l) + 3) / 4 * (((c->height >> l) + 3) / 4));
	}
	if (NT_SUCCESS(status) && e->blur &&
		NT_SUCCESS(xsdk_texture_create(&c->blur, XSDK_FORMAT_A8R8G8B8, (uint32_t)e->blur_w, (uint32_t)e->blur_h, 1, true))) {
		xsdk_texture_upload(&c->blur, 0, e->blur, (uint32_t)e->blur_w * 4);
		xsdk_gpu_invalidate(c->blur.address, c->blur.size_bytes);
		c->has_blur = true;
	}
	for (int l = 0; l < MAX_LEVELS; l++) {
		free(e->levels[l]);
		e->levels[l] = NULL;
	}
	free(e->blur);
	e->blur = NULL;
	return NT_SUCCESS(status);
}

static uint32_t finished_at;

bool covers_working(void)
{
	for (int i = 0; i < used; i++)
		if (!entries[i].gone && (entries[i].state == WAITING || entries[i].state == WORKING))
			return true;
	return false;
}

void covers_frame(void)
{
	clock_now++;
	for (int i = 0; i < used; i++) {
		Entry *e = &entries[i];
		// asked guarda aqui o quadro da troca; a placa de vídeo já terminou os quadros que usavam a imagem
		if (!e->gone || (e->state != READY && e->state != DECODED) || clock_now - e->asked < 30)
			continue;
		if (e->state == READY) {
			xsdk_texture_free(&e->cover.texture);
			if (e->cover.has_blur)
				xsdk_texture_free(&e->cover.blur);
		}
		for (int l = 0; l < MAX_LEVELS; l++) {
			free(e->levels[l]);
			e->levels[l] = NULL;
		}
		free(e->blur);
		e->blur = NULL;
		e->state = NONE;
	}
}

static const Cover *get(const char *xex, int kind, const uint8_t *data, size_t size)
{
	const uint32_t hash = fnv(xex, strlen(xex));
	for (int i = 0; i < used; i++) {
		Entry *e = &entries[i];
		if (e->gone || e->hash != hash || e->kind != kind || strcmp(e->xex, xex))
			continue;
		e->asked = clock_now;
		if (e->state == DECODED && finished_at != clock_now) {
			finished_at = clock_now;
			__sync_synchronize();
			e->state = finish(e) ? READY : NONE;
		}
		return e->state == READY ? &e->cover : NULL;
	}
	if (used < MAX_COVERS) {
		Entry *e = &entries[used];
		snprintf(e->xex, sizeof e->xex, "%s", xex);
		e->hash = hash;
		e->kind = kind;
		e->data = data;
		e->size = size;
		e->asked = clock_now;
		e->state = WAITING;
		__sync_synchronize();
		used++;
	}
	return NULL;
}

bool cover_set(const char *xex, int kind, const char *picture)
{
	if (importing || used >= MAX_COVERS)
		return false;
	const uint32_t hash = fnv(xex, strlen(xex));
	for (int i = 0; i < used; i++)
		if (!entries[i].gone && entries[i].hash == hash && entries[i].kind == kind && !strcmp(entries[i].xex, xex)) {
			entries[i].asked = clock_now;
			entries[i].gone = true;
		}
	Entry *e = &entries[used];
	snprintf(e->xex, sizeof e->xex, "%s", xex);
	e->hash = hash;
	e->kind = kind;
	e->asked = clock_now;
	e->state = WAITING;
	if (picture) {
		snprintf(import_from, sizeof import_from, "%s", picture);
		import_result = 0;
		importing = e->import = true;
	} else {
		char path[64];
		picture_path(path, sizeof path, e);
		remove(path);
	}
	__sync_synchronize();
	used++;
	return true;
}

void cover_forget(const char *xex)
{
	const uint32_t hash = fnv(xex, strlen(xex));
	for (int i = 0; i < used; i++)
		if (!entries[i].gone && entries[i].hash == hash && !strcmp(entries[i].xex, xex)) {
			entries[i].asked = clock_now;
			entries[i].gone = true;
		}
	const char *slash = strrchr(xex, '\\');
	char path[300], pack[64];
	snprintf(path, sizeof path, "%.*s\\banner.jpg", slash ? (int)(slash - xex) : 0, xex);
	pack_path(pack, sizeof pack, path);
	remove(pack);
}

int cover_set_result(void)
{
	const int r = importing ? 0 : import_result;
	if (r)
		import_result = 0;
	return r;
}

const Cover *picture_get(const char *name, const uint8_t *data, size_t size)
{
	return get(name, ART_OWN, data, size);
}

const Cover *cover_get(const char *xex)
{
	return get(xex, ART_COVER, NULL, 0);
}

const Cover *banner_get(const char *xex)
{
	return get(xex, ART_BANNER, NULL, 0);
}

const Cover *shot_get(const char *xex, int n)
{
	return get(xex, ART_SHOT + n, NULL, 0);
}

static const uint8_t wallpaper[] = {
#embed "arte/fundo.jpg"
};
static const uint8_t wallpaper_glass[] = {
#embed "arte/fundo_vidro.jpg"
};
static const uint8_t look_tahoe[] = {
#embed "arte/tema_tahoe.jpg"
};
static const uint8_t look_steamos[] = {
#embed "arte/tema_steamos.jpg"
};
static const uint8_t look_ps5[] = {
#embed "arte/tema_ps5.jpg"
};
static const uint8_t look_xbox[] = {
#embed "arte/tema_xbox.jpg"
};
static const uint8_t look_switch2[] = {
#embed "arte/tema_switch2.jpg"
};

static const uint8_t look_catalog[] = {
#embed "arte/tema_catalogo.jpg"
};

static const uint8_t look_blocks[] = {
#embed "arte/tema_xbox360.jpg"
};
static const uint8_t look_panels[] = {
#embed "arte/tema_paineis.jpg"
};
static const uint8_t look_shelf[] = {
#embed "arte/tema_estante.jpg"
};

const Cover *art_get(Art which)
{
	static const struct {
		const char *name;
		const uint8_t *data;
		size_t size;
	} all[] = {
		{ "@fundo", wallpaper, sizeof wallpaper },
		{ "@vidro", wallpaper_glass, sizeof wallpaper_glass },
		{ "@tahoe", look_tahoe, sizeof look_tahoe },
		{ "@steamos", look_steamos, sizeof look_steamos },
		{ "@ps5", look_ps5, sizeof look_ps5 },
		{ "@xbox", look_xbox, sizeof look_xbox },
		{ "@switch2", look_switch2, sizeof look_switch2 },
		{ "@catalogo", look_catalog, sizeof look_catalog },
		{ "@xbox360", look_blocks, sizeof look_blocks },
		{ "@paineis", look_panels, sizeof look_panels },
		{ "@estante", look_shelf, sizeof look_shelf },
	};
	return get(all[which].name, ART_OWN, all[which].data, all[which].size);
}

// a arte dos estilos na loja de temas, deitada e em pé
static const uint8_t loja_tahoe[] = {
#embed "arte/loja_tahoe.jpg"
};
static const uint8_t capa_tahoe[] = {
#embed "arte/capa_tahoe.jpg"
};
static const uint8_t loja_steamos[] = {
#embed "arte/loja_steamos.jpg"
};
static const uint8_t capa_steamos[] = {
#embed "arte/capa_steamos.jpg"
};
static const uint8_t loja_ps5[] = {
#embed "arte/loja_ps5.jpg"
};
static const uint8_t capa_ps5[] = {
#embed "arte/capa_ps5.jpg"
};
static const uint8_t loja_xbox[] = {
#embed "arte/loja_xbox.jpg"
};
static const uint8_t capa_xbox[] = {
#embed "arte/capa_xbox.jpg"
};
static const uint8_t loja_switch2[] = {
#embed "arte/loja_switch2.jpg"
};
static const uint8_t capa_switch2[] = {
#embed "arte/capa_switch2.jpg"
};
static const uint8_t loja_catalogo[] = {
#embed "arte/loja_catalogo.jpg"
};
static const uint8_t capa_catalogo[] = {
#embed "arte/capa_catalogo.jpg"
};
static const uint8_t loja_xbox360[] = {
#embed "arte/loja_xbox360.jpg"
};
static const uint8_t capa_xbox360[] = {
#embed "arte/capa_xbox360.jpg"
};
static const uint8_t loja_paineis[] = {
#embed "arte/loja_paineis.jpg"
};
static const uint8_t capa_paineis[] = {
#embed "arte/capa_paineis.jpg"
};
static const uint8_t loja_estante[] = {
#embed "arte/loja_estante.jpg"
};
static const uint8_t capa_estante[] = {
#embed "arte/capa_estante.jpg"
};

const Cover *look_get(int style, bool tall)
{
	static const struct {
		const char *name;
		const uint8_t *data;
		size_t size;
	} all[][2] = {
		{ { "@loja_tahoe", loja_tahoe, sizeof loja_tahoe }, { "@capa_tahoe", capa_tahoe, sizeof capa_tahoe } },
		{ { "@loja_steamos", loja_steamos, sizeof loja_steamos }, { "@capa_steamos", capa_steamos, sizeof capa_steamos } },
		{ { "@loja_ps5", loja_ps5, sizeof loja_ps5 }, { "@capa_ps5", capa_ps5, sizeof capa_ps5 } },
		{ { "@loja_xbox", loja_xbox, sizeof loja_xbox }, { "@capa_xbox", capa_xbox, sizeof capa_xbox } },
		{ { "@loja_switch2", loja_switch2, sizeof loja_switch2 }, { "@capa_switch2", capa_switch2, sizeof capa_switch2 } },
		{ { "@loja_catalogo", loja_catalogo, sizeof loja_catalogo }, { "@capa_catalogo", capa_catalogo, sizeof capa_catalogo } },
		{ { "@loja_xbox360", loja_xbox360, sizeof loja_xbox360 }, { "@capa_xbox360", capa_xbox360, sizeof capa_xbox360 } },
		{ { "@loja_paineis", loja_paineis, sizeof loja_paineis }, { "@capa_paineis", capa_paineis, sizeof capa_paineis } },
		{ { "@loja_estante", loja_estante, sizeof loja_estante }, { "@capa_estante", capa_estante, sizeof capa_estante } },
	};
	// como um fundo de jogo: comprimida, com a versão desfocada e as cores
	return get(all[style][tall].name, ART_BANNER, all[style][tall].data, all[style][tall].size);
}
