#include "imagens.h"

#include <ctype.h>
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
enum { EMPTY, WAITING, LOADING, READY, MISSING };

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
} kinds[ARTS] = { { 0, COVERS, 150, 136 }, { COVERS, BACKS, 256, 192 }, { COVERS + BACKS, SHOTS, 128, 96 }, { COVERS + BACKS, SHOTS, 128, 96 },
	{ COVERS + BACKS + SHOTS, FILES, 128, 192 }, { COVERS + BACKS + SHOTS + FILES, TILES, 56, 56 } };

// quem decodifica descansa de vez em quando, para a tela não parar
static int file_read(void *user, char *data, int size)
{
	sys_rest();
	return (int)fread(data, 1, (size_t)size, user);
}
static void file_skip(void *user, int n) { fseek(user, n, SEEK_CUR); }
static int file_end(void *user) { return feof((FILE *)user); }

// uma imagem de dentro do capas.dat, já na memória: o arquivo fica livre para quem estiver procurando nomes
typedef struct {
	uint8_t *data;
	int size, at;
} Held;
static int held_read(void *user, char *data, int size)
{
	Held *h = user;
	sys_rest();
	size = size > h->size - h->at ? h->size - h->at : size;
	memcpy(data, h->data + h->at, (size_t)size);
	h->at += size;
	return size;
}
static void held_skip(void *user, int n)
{
	Held *h = user;
	h->at = n > h->size - h->at ? h->size : h->at + n;
}
static int held_end(void *user) { return ((Held *)user)->at >= ((Held *)user)->size; }

// ---- as capas prontas ----

typedef struct {
	char magic[4];
	uint32_t version, covers, codes, names_at, names_bytes, codes_at, zero;
} PackHead;
typedef struct {
	uint32_t at;
	uint16_t bytes, tile_bytes;
	uint32_t name_at;
} PackCover;

static FILE *pack; // fica aberto
static PackHead pack_head;

int ready_count(void)
{
	static bool tried;
	if (!tried) {
		char path[200];
		tried = true;
		snprintf(path, sizeof path, "%s/NossaDash/sistema/capas.dat", sys_root);
		pack = fopen(path, "rb");
		if (pack && (fread(&pack_head, sizeof pack_head, 1, pack) != 1 || memcmp(pack_head.magic, "NDCP", 4) || pack_head.version != 1 || pack_head.covers > 0xFFFF)) {
			fclose(pack);
			pack = NULL;
		}
		if (pack)
			sys_quick_seek(pack);
	}
	return pack ? (int)pack_head.covers : 0;
}

static bool pack_read(uint32_t at, void *to, size_t bytes) { return !fseek(pack, (long)at, SEEK_SET) && fread(to, 1, bytes, pack) == bytes; }

static bool ready_info(int n, PackCover *c)
{
	return n >= 0 && n < ready_count() && pack_read((uint32_t)sizeof pack_head + (uint32_t)n * (uint32_t)sizeof *c, c, sizeof *c);
}

const char *ready_name(int n)
{
	static char name[96];
	static int of = -1;
	PackCover c;
	if (n == of)
		return name;
	name[0] = 0;
	if (ready_info(n, &c) && !fseek(pack, (long)(pack_head.names_at + c.name_at), SEEK_SET)) {
		const size_t got = fread(name, 1, sizeof name - 1, pack);
		name[got] = 0;
	}
	of = n;
	return name;
}

// a capa de um código de jogo, ou -1
static int ready_of(const char *code)
{
	struct {
		char code[4];
		uint16_t cover, zero;
	} e;
	if (!ready_count() || strlen(code) != 4)
		return -1;
	int from = 0, to = (int)pack_head.codes;
	while (from < to) {
		const int mid = (from + to) / 2;
		if (!pack_read(pack_head.codes_at + (uint32_t)mid * 8, &e, 8))
			return -1;
		const int order = memcmp(code, e.code, 4);
		if (!order)
			return e.cover;
		if (order < 0)
			to = mid;
		else
			from = mid + 1;
	}
	return -1;
}

// só letras e números, em minúsculas e sem acento: "Pokémon: Diamond" vira "pokemon diamond"
static void plain_words(const char *s, char *to, size_t size)
{
	static const char marks[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
	size_t n = 0;
	while (*s && n + 1 < size) {
		int c = (uint8_t)*s++;
		if (c == 0xC3 && ((uint8_t)*s & 0xC0) == 0x80)
			c = marks[(uint8_t)*s++ & 63];
		if (c == '\'')
			continue; // "Yoshi's" e "yoshis" são a mesma palavra
		c = c < 128 && isalnum(c) ? tolower(c) : ' ';
		if (c != ' ' || (n && to[n - 1] != ' '))
			to[n++] = (char)c;
	}
	while (n && to[n - 1] == ' ')
		n--;
	to[n] = 0;
}

int ready_find(const char *words, uint16_t *found, int most)
{
	enum { CHUNK = 4096 };
	char want[80], name[96], plain[100];
	int n = 0, count = 0;
	size_t length = 0;
	const int all = ready_count();
	plain_words(words, want, sizeof want);
	if (!want[0]) {
		for (; count < all && count < most; count++)
			found[count] = (uint16_t)count;
		return count;
	}
	char *const chunk = all ? malloc(CHUNK) : NULL;
	if (!chunk)
		return 0;
	for (uint32_t at = 0; at < pack_head.names_bytes && n < all && count < most; at += CHUNK) {
		const uint32_t left = pack_head.names_bytes - at, bytes = left < CHUNK ? left : CHUNK;
		if (!pack_read(pack_head.names_at + at, chunk, bytes))
			break;
		for (uint32_t i = 0; i < bytes && n < all && count < most; i++) {
			if (length < sizeof name)
				name[length++] = chunk[i];
			if (chunk[i])
				continue;
			name[sizeof name - 1] = 0;
			plain_words(name, plain, sizeof plain);
			bool ok = true;
			for (const char *w = want; ok && *w;) {
				char word[80];
				const size_t size = strcspn(w, " ");
				snprintf(word, sizeof word, "%.*s", (int)size, w);
				// a palavra conta do começo: "art" acha "Art Academy" e não acha "Mario Kart"
				ok = false;
				for (const char *p = plain; !ok && (p = strstr(p, word)); p++)
					ok = p == plain || p[-1] == ' ';
				w += size + (w[size] == ' ');
			}
			if (ok)
				found[count++] = (uint16_t)n;
			n++;
			length = 0;
		}
	}
	free(chunk);
	return count;
}

static void whole_path(char *to, size_t size, const char *path) { snprintf(to, size, "%s%s", path[0] == '@' ? "" : sys_root, path); }

static uint8_t *decode(const char *path, int *w, int *h)
{
	static const stbi_io_callbacks from_file = { file_read, file_skip, file_end }, from_memory = { held_read, held_skip, held_end };
	const stbi_io_callbacks *calls = &from_file;
	Held held = { 0 };
	FILE *f = NULL;
	void *user;
	int n;
	uint8_t *rgb = NULL;
	if (path[0] == '@') {
		PackCover c;
		if (!ready_info(atoi(path + 1), &c))
			return NULL;
		const bool small = strchr(path, 'p');
		held.size = small ? c.tile_bytes : c.bytes;
		held.data = malloc((size_t)held.size);
		if (!held.data || !pack_read(c.at + (small ? c.bytes : 0), held.data, (size_t)held.size)) {
			free(held.data);
			return NULL;
		}
		calls = &from_memory;
		user = &held;
	} else {
		f = fopen(path, "rb");
		if (!f)
			return NULL;
		user = f;
	}
	// o que não cabe na memória do DS é recusado antes de tentar
	if (stbi_info_from_callbacks(calls, user, w, h, &n) && *w * *h <= (sys_dsi ? 1600 * 1200 : 640 * 520)) {
		held.at = 0;
		if (!f || !fseek(f, 0, SEEK_SET))
			rgb = stbi_load_from_callbacks(calls, user, w, h, &n, 3);
	}
	free(held.data);
	if (f)
		fclose(f);
	return rgb;
}

// uma área de rgb, com linhas de `stride` pontos, reduzida para w x h pela média; se for menor, esticada
static bool reduce(const uint8_t *rgb, int stride, int x0, int sw, int y0, int sh, int w, int h, Image *im)
{
	if (!image_new(im, w, h))
		return false;
	if (sw < w || sh < h) {
		for (int y = 0; y < h; y++) {
			const int v = sh > 1 ? y * (sh - 1) * 256 / (h > 1 ? h - 1 : 1) : 0, a = v >> 8, b = a + 1 < sh ? a + 1 : a, fv = v & 255;
			sys_rest();
			for (int x = 0; x < w; x++) {
				const int u = sw > 1 ? x * (sw - 1) * 256 / (w > 1 ? w - 1 : 1) : 0, c = u >> 8, d = c + 1 < sw ? c + 1 : c, fu = u & 255;
				int k[3];
				for (int i = 0; i < 3; i++) {
					const uint8_t *p = rgb + ((y0 + a) * stride + x0) * 3 + i, *q = rgb + ((y0 + b) * stride + x0) * 3 + i;
					const int t = p[c * 3] * (256 - fu) + p[d * 3] * fu, l = q[c * 3] * (256 - fu) + q[d * 3] * fu;
					k[i] = (t * (256 - fv) + l * fv) >> 16;
				}
				im->px[y * w + x] = g_pack(k[0], k[1], k[2], x, y);
			}
		}
		return true;
	}
	for (int y = 0; y < h; y++) {
		sys_rest();
		const int a = y * sh / h;
		int b = (y + 1) * sh / h;
		b = b > a ? b : a + 1;
		for (int x = 0; x < w; x++) {
			const int c = x * sw / w;
			int d = (x + 1) * sw / w, r = 0, g = 0, l = 0;
			d = d > c ? d : c + 1;
			for (int j = a; j < b; j++)
				for (int i = c; i < d; i++) {
					const uint8_t *p = rgb + ((y0 + j) * stride + x0 + i) * 3;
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
static bool has_strip(const uint8_t *rgb, int w, int h)
{
	const int shape = w * 100 / h;
	if (shape < 104 || shape > 120)
		return false;
	int light = 0, all = 0;
	for (int y = h / 10; y < h * 9 / 10; y += 2)
		for (int x = w / 40; x < w / 9; x++, all++) {
			const uint8_t *p = rgb + (y * w + x) * 3;
			light += p[0] > 200 && p[1] > 200 && p[2] > 200;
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
	const bool ok = reduce(rgb, sw, 0, sw, 0, sh, w, h, &out->image);
	out->strip = has_strip(rgb, sw, sh);
	free(rgb);
	return ok;
}

// O fundo enche a tela de cima: sem a faixa da caixa, cortado no meio e do tamanho exato, para não ser esticado depois.
static bool back_load(const char *file, Picture *out)
{
	int sw, sh, x = 0, y = 0;
	uint8_t *rgb = decode(file, &sw, &sh);
	if (!rgb)
		return false;
	if (has_strip(rgb, sw, sh))
		x = sw * 40 / 256;
	int w = sw - x, h = sh;
	if (w * SCREEN_H < h * SCREEN_W) {
		h = w * SCREEN_H / SCREEN_W > 0 ? w * SCREEN_H / SCREEN_W : 1;
		y = (sh - h) / 2;
	} else {
		w = h * SCREEN_W / SCREEN_H > 0 ? h * SCREEN_W / SCREEN_H : 1;
		x += (sw - x - w) / 2;
	}
	const bool ok = reduce(rgb, sw, x, w, y, h, SCREEN_W, SCREEN_H, &out->image);
	free(rgb);
	if (ok)
		image_sharpen(out->image.px, SCREEN_W, SCREEN_H);
	out->strip = false;
	return ok;
}

// ---- as reduzidas, em NossaDash/cache ----

enum { BIT = 8192 }; // lê e grava aos poucos, para a tela não parar

static bool raw_part(void *data, size_t bytes, FILE *f, bool write)
{
	for (size_t at = 0; at < bytes; at += BIT) {
		const size_t n = bytes - at < BIT ? bytes - at : BIT;
		sys_rest();
		if ((write ? fwrite((char *)data + at, 1, n, f) : fread((char *)data + at, 1, n, f)) != n)
			return false;
	}
	return true;
}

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
			ok = raw_part(p->image.px, (size_t)(w * h) * 2, f, false);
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
	const bool ok = fwrite(head, 4, 3, f) == 3 && raw_part(p->image.px, n * 2, f, true);
	if (fclose(f) || !ok)
		remove(path);
}

static const char letters_of[ARTS] = { 'c', 'f', 't', 'b', 'x', 'p' };

static void raw_name(char *to, size_t size, Art art, const char *key, bool own)
{
	// na cache, nomes curtos em pastas separadas: o cartão acha bem mais rápido
	if (own)
		snprintf(to, size, "%s/NossaDash/minhas/%s-%c.img", sys_root, key, letters_of[art]);
	else
		snprintf(to, size, "%s/NossaDash/cache/%c/%s.IMG", sys_root, letters_of[art], key);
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
	// primeiro a que a pessoa pôs na pasta Capas com o nome do arquivo do jogo; ela vale também para o fundo
	for (int e = 0; e < 2 && (art == ART_COVER || art == ART_BACK); e++)
		if (try_file(to, size, "Capas", plain, ends[e]))
			return true;
	for (int e = 0; e < 2; e++)
		if (try_file(to, size, folder, key, ends[e]) || try_file(to, size, folder, plain, ends[e]))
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
		whole_path(file, sizeof file, s->path);
		return picture_load(file, w, h, &s->picture);
	}
	if (s->art == ART_TILE) {
		if (s->path[0] == '@')
			return picture_load(s->path, w, h, &s->picture);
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
	if (!find_file(s->art, s->key, s->path, file, sizeof file)) {
		const int n = s->art == ART_COVER || s->art == ART_BACK ? ready_of(s->key) : -1;
		if (n < 0)
			return false;
		snprintf(file, sizeof file, "@%d", n);
	}
	if (s->art == ART_SHOT_TOP || s->art == ART_SHOT_LOW) {
		// um print tem as duas telas, uma em cima da outra
		int sw, sh;
		uint8_t *rgb = decode(file, &sw, &sh);
		if (!rgb)
			return false;
		const bool both = sh > sw;
		const bool ok = (both || s->art == ART_SHOT_TOP) &&
			reduce(rgb, sw, 0, sw, both && s->art == ART_SHOT_LOW ? sh / 2 : 0, both ? sh / 2 : sh, w, h, &s->picture.image);
		free(rgb);
		if (!ok)
			return false;
	} else if (!(s->art == ART_BACK ? back_load(file, &s->picture) : picture_load(file, w, h, &s->picture))) {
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
		if (set[i].state != LOADING && (old->state == LOADING || set[i].used < old->used))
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

static Slot *loading;

static void load_one(void)
{
	Slot *s = loading;
	const bool ok = load(s);
	if (ok && s->art == ART_COVER)
		s->picture.tone = g_average(&s->picture.image, s->picture.strip);
	s->state = ok ? READY : MISSING;
}

int art_step(int ms)
{
	if (!loading) {
		loading = waiting();
		if (!loading)
			return ART_NONE;
		loading->state = LOADING;
	}
	if (!sys_work(load_one, ms))
		return ART_NONE;
	const Slot *s = loading;
	loading = NULL;
	return s->state == READY ? 1 << s->art : ART_NONE;
}

void art_forget(void)
{
	while (loading) // a que está no meio termina antes
		art_step(1000);
	for (int i = 0; i < SLOTS; i++) {
		image_free(&slots[i].picture.image);
		slots[i].state = EMPTY;
		slots[i].used = 0;
	}
}

void art_folders(void)
{
	char path[200];
	for (int i = 0; i < ARTS; i++) {
		snprintf(path, sizeof path, "%s/NossaDash/cache/%c", sys_root, letters_of[i]);
		mkdir(path, 0777);
	}
}

void art_clean(void)
{
	char folder[200], path[500];
	art_forget();
	for (int i = 0; i <= ARTS; i++) {
		if (i < ARTS)
			snprintf(folder, sizeof folder, "%s/NossaDash/cache/%c", sys_root, letters_of[i]);
		else // onde as versões antigas guardavam
			snprintf(folder, sizeof folder, "%s/NossaDash/cache", sys_root);
		// apagar durante a leitura pode pular arquivos: repete até a pasta ficar vazia
		for (bool some = true; some;) {
			some = false;
			DIR *d = opendir(folder);
			struct dirent *e;
			while (d && (e = readdir(d))) {
				const char *dot = strrchr(e->d_name, '.');
				if (!dot || strcasecmp(dot, ".img"))
					continue;
				snprintf(path, sizeof path, "%s/%.255s", folder, e->d_name);
				some = !remove(path) || some;
			}
			if (d)
				closedir(d);
		}
	}
}

static bool set_one(const char *raw, const char *file, int w, int h)
{
	Picture p = { 0 };
	char full[300];
	if (!file)
		return !remove(raw);
	whole_path(full, sizeof full, file);
	const bool ok = w == SCREEN_W ? back_load(full, &p) : picture_load(full, w, h, &p);
	if (ok)
		raw_write(raw, &p);
	image_free(&p.image);
	return ok;
}

bool art_set(Art art, const char *key, const char *file)
{
	char raw[200];
	art_forget();
	raw_name(raw, sizeof raw, art, key, true);
	const bool ok = set_one(raw, file, kinds[art].w, kinds[art].h) || !file;
	if (ok && art == ART_COVER) {
		own_back(raw, sizeof raw, key);
		set_one(raw, file, kinds[ART_BACK].w, kinds[ART_BACK].h);
	}
	return ok;
}

bool art_shot(const char *key, const char *path, uint16_t *top, uint16_t *low)
{
	char file[300];
	int w, h;
	art_forget(); // o print inteiro precisa da memória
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
