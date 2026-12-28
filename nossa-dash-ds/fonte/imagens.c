#include "imagens.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sistema.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 1600
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "stb_image.h"
#pragma GCC diagnostic pop

enum { MAGIC = 0x3149444E, COVERS = 26, BACKS = 2, SHOTS = 4, FILES = 6, TILES = 25, SLOTS = COVERS + BACKS + SHOTS + FILES + TILES };
enum { EMPTY, WAITING, READY, MISSING };

typedef struct {
	int state;
	Art art;
	char key[12], path[160];
	Picture picture;
	uint32_t used;
} Slot;

static Slot slots[SLOTS];
static uint32_t clock_now;

static const struct {
	int first, count, w, h;
} kinds[ARTS] = { { 0, COVERS, 128, 128 }, { COVERS, BACKS, 256, 192 }, { COVERS + BACKS, SHOTS, 128, 96 }, { COVERS + BACKS, SHOTS, 128, 96 },
	{ COVERS + BACKS + SHOTS, FILES, 128, 192 }, { COVERS + BACKS + SHOTS + FILES, TILES, 56, 56 } };

static int file_read(void *user, char *data, int size) { return (int)fread(data, 1, (size_t)size, user); }
static void file_skip(void *user, int n) { fseek(user, n, SEEK_CUR); }
static int file_end(void *user) { return feof((FILE *)user); }

static uint8_t *decode(const char *path, int *w, int *h)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	static const stbi_io_callbacks calls = { file_read, file_skip, file_end };
	int n;
	uint8_t *rgb = NULL;
	// o que não cabe na memória do DS é recusado antes de tentar
	if (stbi_info_from_callbacks(&calls, f, w, h, &n) && *w * *h <= (sys_dsi ? 1600 * 1200 : 640 * 520)) {
		fseek(f, 0, SEEK_SET);
		rgb = stbi_load_from_callbacks(&calls, f, w, h, &n, 3);
	}
	fclose(f);
	return rgb;
}

// uma área de rgb reduzida para w x h, pela média
static bool reduce(const uint8_t *rgb, int sw, int y0, int sh, int w, int h, Image *im)
{
	if (!image_new(im, w, h))
		return false;
	for (int y = 0; y < h; y++) {
		const int a = y * sh / h;
		int b = (y + 1) * sh / h;
		b = b > a ? b : a + 1;
		for (int x = 0; x < w; x++) {
			const int c = x * sw / w;
			int d = (x + 1) * sw / w, r = 0, g = 0, l = 0;
			d = d > c ? d : c + 1;
			for (int j = a; j < b; j++)
				for (int i = c; i < d; i++) {
					const uint8_t *p = rgb + ((y0 + j) * sw + i) * 3;
					r += p[0];
					g += p[1];
					l += p[2];
				}
			const int n = (b - a) * (d - c);
			im->px[y * w + x] = g_pack(r / n, g / n, l / n, x, y);
		}
	}
	return true;
}

static void fit(int sw, int sh, int *w, int *h)
{
	const int mw = *w, mh = *h;
	if (sw <= mw && sh <= mh) {
		*w = sw;
		*h = sh;
	} else if (sw * mh > sh * mw) {
		*h = sh * mw / sw > 0 ? sh * mw / sw : 1;
	} else {
		*w = sw * mh / sh > 0 ? sw * mh / sh : 1;
	}
}

// As caixas de DS têm uma faixa clara à esquerda, com o nome do console em pé.
static bool has_strip(const Image *im)
{
	const int shape = im->w * 100 / im->h;
	if (shape < 104 || shape > 120)
		return false;
	int light = 0, all = 0;
	for (int y = im->h / 10; y < im->h * 9 / 10; y++)
		for (int x = im->w / 40; x < im->w / 9; x++, all++) {
			const uint16_t c = im->px[y * im->w + x];
			light += (c & 31) > 24 && (c >> 5 & 31) > 24 && (c >> 10 & 31) > 24;
		}
	return light * 100 > all * 45;
}

bool picture_load(const char *file, int max_w, int max_h, Picture *out)
{
	int sw, sh;
	uint8_t *rgb = decode(file, &sw, &sh);
	if (!rgb)
		return false;
	int w = max_w, h = max_h;
	fit(sw, sh, &w, &h);
	const bool ok = reduce(rgb, sw, 0, sh, w, h, &out->image);
	free(rgb);
	out->strip = ok && has_strip(&out->image);
	return ok;
}

// ---- as reduzidas, em NossaDash/cache ----

static bool raw_read(const char *path, Picture *p)
{
	FILE *f = fopen(path, "rb");
	int32_t head[3];
	bool ok = false;
	if (!f)
		return false;
	if (fread(head, 4, 3, f) == 3 && head[0] == MAGIC && head[1] > 0) {
		const int w = head[1] & 0xFFFF, h = head[1] >> 16;
		if (w > 0 && w <= 256 && h > 0 && h <= 192 && image_new(&p->image, w, h)) {
			ok = fread(p->image.px, 2, (size_t)(w * h), f) == (size_t)(w * h);
			p->strip = head[2] & 1;
			if (!ok)
				image_free(&p->image);
		}
	}
	fclose(f);
	return ok;
}

static void raw_write(const char *path, const Picture *p)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return;
	const int32_t head[3] = { MAGIC, p->image.w | p->image.h << 16, p->strip };
	const size_t n = (size_t)(p->image.w * p->image.h);
	const bool ok = fwrite(head, 4, 3, f) == 3 && fwrite(p->image.px, 2, n, f) == n;
	if (fclose(f) || !ok)
		remove(path);
}

static const char letters_of[ARTS] = { 'c', 'f', 't', 'b', 'x', 'p' };

static void raw_name(char *to, size_t size, Art art, const char *key, bool own)
{
	snprintf(to, size, "%s/NossaDash/%s/%s-%c.img", sys_root, own ? "minhas" : "cache", key, letters_of[art]);
}

static void own_back(char *to, size_t size, const char *key) { snprintf(to, size, "%s/NossaDash/minhas/%s-a.img", sys_root, key); }

// ---- onde procurar ----

static bool try_file(char *to, size_t size, const char *folder, const char *name, const char *end)
{
	struct stat st;
	return snprintf(to, size, "%s/%s/%s%s", sys_root, folder, name, end) < (int)size && !stat(to, &st);
}

static bool find_file(Art art, const char *key, const char *path, char *to, size_t size)
{
	static const char *const ends[] = { ".jpg", ".png" };
	const char *const folder = art == ART_COVER ? "NossaDash/capas" : art == ART_BACK ? "NossaDash/fundos" : "NossaDash/prints";
	const char *file = strrchr(path, '/');
	char plain[128];
	file = file ? file + 1 : path;
	snprintf(plain, sizeof plain, "%s", file);
	char *dot = strrchr(plain, '.');
	if (dot)
		*dot = 0;
	for (int e = 0; e < 2; e++)
		if (try_file(to, size, folder, key, ends[e]) || try_file(to, size, folder, plain, ends[e]))
			return true;
	// uma capa com o nome do jogo na pasta Capas
	for (int e = 0; e < 2 && art == ART_COVER; e++)
		if (try_file(to, size, "Capas", plain, ends[e]))
			return true;
	// as capas de quem já usa o TWiLight Menu++
	return art == ART_COVER &&
		(try_file(to, size, "_nds/TWiLightMenu/boxart", key, ".png") || try_file(to, size, "_nds/TWiLightMenu/boxart", file, ".png"));
}

static bool load(Slot *s)
{
	char file[300], raw[200];
	const int w = kinds[s->art].w, h = kinds[s->art].h;
	if (s->art == ART_FILE) {
		snprintf(file, sizeof file, "%s%s", sys_root, s->path);
		return picture_load(file, w, h, &s->picture);
	}
	if (s->art == ART_TILE) {
		// o tamanho entra na conta: outra imagem com o mesmo nome é lida de novo
		struct stat st;
		snprintf(file, sizeof file, "%s%s", sys_root, s->path);
		if (stat(file, &st))
			return false;
		uint32_t sum = 2166136261u ^ (uint32_t)st.st_size;
		for (const char *c = s->path; *c; c++)
			sum = (sum ^ (uint8_t)*c) * 16777619u;
		char key[12];
		snprintf(key, sizeof key, "%08X", (unsigned)sum);
		raw_name(raw, sizeof raw, ART_TILE, key, false);
		if (raw_read(raw, &s->picture))
			return true;
		if (!picture_load(file, w, h, &s->picture))
			return false;
		raw_write(raw, &s->picture);
		return true;
	}
	raw_name(raw, sizeof raw, s->art, s->key, true);
	if (raw_read(raw, &s->picture))
		return true;
	if (s->art == ART_BACK) {
		// quem escolheu uma capa e não escolheu um fundo vê a capa escolhida também em cima
		own_back(raw, sizeof raw, s->key);
		if (raw_read(raw, &s->picture))
			return true;
	}
	raw_name(raw, sizeof raw, s->art, s->key, false);
	if (raw_read(raw, &s->picture))
		return true;
	if (!find_file(s->art, s->key, s->path, file, sizeof file))
		return false;
	if (s->art == ART_SHOT_TOP || s->art == ART_SHOT_LOW) {
		// um print tem as duas telas, uma em cima da outra
		int sw, sh;
		uint8_t *rgb = decode(file, &sw, &sh);
		if (!rgb)
			return false;
		const bool both = sh > sw;
		const bool ok = (both || s->art == ART_SHOT_TOP) &&
			reduce(rgb, sw, both && s->art == ART_SHOT_LOW ? sh / 2 : 0, both ? sh / 2 : sh, w, h, &s->picture.image);
		free(rgb);
		if (!ok)
			return false;
	} else if (!picture_load(file, w, h, &s->picture)) {
		return false;
	}
	raw_write(raw, &s->picture);
	return true;
}

const Picture *art_get(Art art, const char *key, const char *path)
{
	Slot *const set = slots + kinds[art].first, *old = set;
	const int n = kinds[art].count;
	clock_now++;
	for (int i = 0; i < n; i++)
		if (set[i].state != EMPTY && set[i].art == art && !strcmp(set[i].key, key) && !strcmp(set[i].path, path)) {
			set[i].used = clock_now;
			return set[i].state == READY ? &set[i].picture : NULL;
		}
	for (int i = 0; i < n; i++) {
		if (set[i].state == EMPTY) {
			old = &set[i];
			break;
		}
		if (set[i].used < old->used)
			old = &set[i];
	}
	image_free(&old->picture.image);
	old->state = WAITING;
	old->art = art;
	old->used = clock_now;
	snprintf(old->key, sizeof old->key, "%s", key);
	snprintf(old->path, sizeof old->path, "%s", path);
	return NULL;
}

static Slot *waiting(void)
{
	// a pedida por último é a que está na tela agora
	Slot *s = NULL;
	for (int i = 0; i < SLOTS; i++)
		if (slots[i].state == WAITING && (!s || slots[i].used > s->used))
			s = &slots[i];
	return s;
}

bool art_waiting(void) { return waiting() != NULL; }

bool art_step(void)
{
	Slot *s = waiting();
	if (!s)
		return false;
	const bool ok = load(s);
	if (ok && s->art != ART_BACK && s->art != ART_TILE)
		image_half(&s->picture.image);
	s->state = ok ? READY : MISSING;
	return ok;
}

void art_forget(void)
{
	for (int i = 0; i < SLOTS; i++) {
		image_free(&slots[i].picture.image);
		slots[i].state = EMPTY;
		slots[i].used = 0;
	}
}

void art_clean(void)
{
	char path[300];
	art_forget();
	snprintf(path, sizeof path, "%s/NossaDash/cache", sys_root);
	// apagar durante a leitura pode pular arquivos: repete até a pasta ficar vazia
	for (bool some = true; some;) {
		some = false;
		DIR *d = opendir(path);
		struct dirent *e;
		while (d && (e = readdir(d))) {
			const char *dot = strrchr(e->d_name, '.');
			if (!dot || strcmp(dot, ".img"))
				continue;
			snprintf(path, sizeof path, "%s/NossaDash/cache/%.180s", sys_root, e->d_name);
			some = !remove(path) || some;
		}
		if (d)
			closedir(d);
		snprintf(path, sizeof path, "%s/NossaDash/cache", sys_root);
	}
}

// tira a faixa branca da caixa
static void cut_strip(Picture *p)
{
	const int w = p->image.w, h = p->image.h, from = w * 38 / 256;
	if (!p->strip)
		return;
	for (int y = 0; y < h; y++)
		memmove(p->image.px + y * (w - from), p->image.px + y * w + from, (size_t)(w - from) * 2);
	p->image.w = (int16_t)(w - from);
	p->strip = false;
}

static bool set_one(const char *raw, const char *file, int w, int h)
{
	Picture p = { 0 };
	char full[300];
	if (!file)
		return !remove(raw);
	snprintf(full, sizeof full, "%s%s", sys_root, file);
	const bool ok = picture_load(full, w, h, &p);
	if (ok && w > 128) // o fundo
		cut_strip(&p);
	if (ok)
		raw_write(raw, &p);
	image_free(&p.image);
	return ok;
}

bool art_set(Art art, const char *key, const char *file)
{
	char raw[200];
	raw_name(raw, sizeof raw, art, key, true);
	const bool ok = set_one(raw, file, kinds[art].w, kinds[art].h) || !file;
	if (ok && art == ART_COVER) {
		own_back(raw, sizeof raw, key);
		set_one(raw, file, kinds[ART_BACK].w, kinds[ART_BACK].h);
	}
	art_forget();
	return ok;
}

bool art_shot(const char *key, const char *path, uint16_t *top, uint16_t *low)
{
	char file[300];
	int w, h;
	if (!find_file(ART_SHOT_TOP, key, path, file, sizeof file))
		return false;
	uint8_t *rgb = decode(file, &w, &h);
	if (!rgb)
		return false;
	const bool both = h > w;
	for (int s = 0; s < 2; s++) {
		uint16_t *to = s ? low : top;
		const int part = both ? h / 2 : h;
		for (int y = 0; y < SCREEN_H; y++)
			for (int x = 0; x < SCREEN_W; x++) {
				const uint8_t *p = rgb + ((y * part / SCREEN_H + (both && s ? part : 0)) * w + x * w / SCREEN_W) * 3;
				to[y * SCREEN_W + x] = s && !both ? 0x8000 : g_pack(p[0], p[1], p[2], x, y);
			}
	}
	free(rgb);
	return true;
}
