#include "looks.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "covers.h"
#include "mbedtls/sha256.h"
#include "update.h"
#include "work.h"
#include "xsdk/log.h"

#define PLACE "https://raw.githubusercontent.com/euPierry/nossa-dash-xbox360/main/temas/"
#define TRUSTED "https://raw.githubusercontent.com/euPierry/nossa-dash-xbox360/"
// Ensaio: uma linha com a pasta temas/ de outra branch deste repositório, terminada em /, para testar antes de publicar.
#define TRIAL "game:\\temas-teste.txt"
#define FOLDER "game:\\temas"
#define LISTED FOLDER "\\lista.txt" // a última lista baixada, para a loja abrir sem internet
#define MINE FOLDER "\\meus.txt"    // os instalados, no mesmo formato

enum { MAX_TEXT = 64 * 1024, MAX_IMAGE = 1024 * 1024, STACK_BYTES = 256 * 1024 };

typedef struct {
	Look all[LOOKS_MAX];
	int count;
} Shelf;

static char place_url[160] = PLACE; // só muda em looks_open, antes de existir outra thread
static const char *const *base_names;
static int base_count;
// listed e mine só mudam na thread da tela; next é o que a thread da lista montou
static Shelf listed, next, mine;
static volatile bool list_busy, list_ready, list_failed, pictures_ready;
static Look wanted; // o que está sendo instalado
static volatile bool installing;
static volatile int finished;
static char error_text[96];

// ---- formato ----

static bool plain(const char *s, const char *also)
{
	if (!s[0])
		return false;
	for (; *s; s++)
		if (!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && !strchr(also, *s))
			return false;
	return true;
}

// "caminho tamanho sha256"; o que não tiver cara de arquivo do repositório fica de fora
static void parse_file(const char *value, LookFile *f)
{
	unsigned long size = 0;
	LookFile r = { 0 };
	if (sscanf(value, "%95s %lu %64s", r.name, &size, r.hash) != 3 || !plain(r.name, "-_./") || strstr(r.name, "..") || r.name[0] == '/'
		|| strlen(r.hash) != 64 || !plain(r.hash, "") || !size || size > MAX_IMAGE)
		return;
	r.size = (uint32_t)size;
	*f = r;
}

static bool parse_colours(const char *value, uint32_t *to)
{
	uint32_t c[LOOK_COLOURS];
	for (int i = 0; i < LOOK_COLOURS; i++) {
		char *end;
		c[i] = (uint32_t)strtoul(value, &end, 16);
		if (end - value != 8)
			return false;
		value = end + strspn(end, " ");
	}
	memcpy(to, c, sizeof c);
	return true;
}

// Um bloco terminou: entra se tem o que a dash precisa.
static void commit(const Look *l, bool coloured, Shelf *to)
{
	bool twice = false;
	for (int i = 0; i < to->count; i++)
		twice |= !strcmp(to->all[i].id, l->id);
	if (l->id[0] && l->name[0] && l->base >= 0 && coloured && !twice && to->count < LOOKS_MAX)
		to->all[to->count++] = *l;
}

// Blocos que começam com [tema], uma linha "chave valor" por campo, # para comentário.
static bool parse(char *text, Shelf *to)
{
	Look l = { .base = -1 };
	bool any = false, coloured = false;
	to->count = 0;
	for (char *line = text; line;) {
		char *end = strchr(line, '\n');
		if (end)
			*end = 0;
		line[strcspn(line, "\r")] = 0;
		if (!strncmp(line, "[tema]", 6)) {
			commit(&l, coloured, to);
			l = (Look){ .base = -1 };
			coloured = false;
			any = true;
		} else if (line[0] && line[0] != '#') {
			char *value = line + strcspn(line, " ");
			if (*value)
				*value++ = 0;
			if (!strcmp(line, "id") && plain(value, "-") && strlen(value) < sizeof l.id)
				snprintf(l.id, sizeof l.id, "%s", value);
			else if (!strcmp(line, "nome"))
				snprintf(l.name, sizeof l.name, "%s", value);
			else if (!strcmp(line, "autor"))
				snprintf(l.author, sizeof l.author, "%s", value);
			else if (!strcmp(line, "descricao"))
				snprintf(l.about, sizeof l.about, "%s", value);
			else if (!strcmp(line, "cores"))
				coloured = parse_colours(value, l.colours);
			else if (!strcmp(line, "papel"))
				parse_file(value, &l.paper);
			else if (!strcmp(line, "previa"))
				parse_file(value, &l.preview);
			else if (!strcmp(line, "base"))
				for (int i = 0; i < base_count; i++)
					if (!strcmp(value, base_names[i]))
						l.base = i;
		}
		line = end ? end + 1 : NULL;
	}
	commit(&l, coloured, to);
	return any;
}

static void write_file(FILE *f, const char *key, const LookFile *file)
{
	if (file->hash[0])
		fprintf(f, "%s %s %u %s\n", key, file->name, (unsigned)file->size, file->hash);
}

static bool save_mine(void)
{
	mkdir(FOLDER, 0777);
	FILE *f = fopen(MINE, "wb");
	if (!f)
		return false;
	for (int i = 0; i < mine.count; i++) {
		const Look *l = &mine.all[i];
		fprintf(f, "[tema]\nid %s\nnome %s\nautor %s\ndescricao %s\nbase %s\ncores", l->id, l->name, l->author, l->about, base_names[l->base]);
		for (int c = 0; c < LOOK_COLOURS; c++)
			fprintf(f, " %08X", (unsigned)l->colours[c]);
		fputc('\n', f);
		write_file(f, "papel", &l->paper);
		write_file(f, "previa", &l->preview);
	}
	return fclose(f) == 0;
}

static void read_shelf(const char *path, Shelf *to)
{
	FILE *f = fopen(path, "rb");
	char *text = f ? malloc(MAX_TEXT + 1) : NULL;
	if (text) {
		text[fread(text, 1, MAX_TEXT, f)] = 0;
		parse(text, to);
	}
	if (f)
		fclose(f);
	free(text);
}

// ---- imagens ----

// Cada imagem mora numa pasta com o começo do hash dela: a versão nova de um tema nunca usa a imagem da antiga.
// O nome é o de um jogo que não existe nessa pasta, e covers.c acha o banner.jpg ao lado dele.
static const char *picture_name(const LookFile *f, char out[64])
{
	out[0] = 0;
	if (f->hash[0])
		snprintf(out, 64, FOLDER "\\%.12s\\tema", f->hash);
	return out;
}

static void picture_file(const LookFile *f, char out[64])
{
	snprintf(out, 64, FOLDER "\\%.12s\\banner.jpg", f->hash);
}

static bool have_picture(const LookFile *f)
{
	char path[64];
	struct stat st;
	picture_file(f, path);
	return stat(path, &st) == 0 && (uint32_t)st.st_size == f->size;
}

// Baixa e confere; só grava o que tem o hash da lista. true também quando já estava no HD ou o tema não tem a imagem.
static bool fetch_picture(const LookFile *f)
{
	if (!f->hash[0] || have_picture(f))
		return true;
	char address[256], path[64], hash[65] = "";
	snprintf(address, sizeof address, "%s%s", place_url, f->name);
	uint8_t *data = malloc(f->size);
	const bool whole = data && update_get(address, data, f->size) == (int)f->size;
	if (whole) {
		uint8_t sum[32];
		mbedtls_sha256(data, f->size, sum, 0);
		for (int i = 0; i < 32; i++)
			snprintf(hash + i * 2, 3, "%02x", sum[i]);
	}
	bool ok = whole && !strcmp(hash, f->hash);
	if (ok) {
		picture_file(f, path);
		mkdir(FOLDER, 0777);
		*strrchr(path, '\\') = 0;
		mkdir(path, 0777);
		picture_file(f, path);
		FILE *out = fopen(path, "wb");
		ok = out && fwrite(data, 1, f->size, out) == f->size;
		ok = out && fclose(out) == 0 && ok;
		if (out && !ok)
			remove(path);
	} else {
		xsdk_log_write("temas: %s %s", f->name, whole ? "veio com defeito" : "nao baixou");
	}
	free(data);
	return ok;
}

// Uma por vez: a lista e a instalação podem querer a mesma prévia, e as duas gravariam o mesmo arquivo.
static bool get_picture(const LookFile *f)
{
	static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&one);
	const bool ok = fetch_picture(f);
	pthread_mutex_unlock(&one);
	return ok;
}

static bool uses(const Shelf *s, const LookFile *f)
{
	for (int i = 0; i < s->count; i++)
		if (!strcmp(s->all[i].paper.hash, f->hash) || !strcmp(s->all[i].preview.hash, f->hash))
			return true;
	return false;
}

// Apaga a imagem, a não ser que outro tema instalado ou, sendo a prévia, a loja ainda a mostre.
static void drop_picture(const LookFile *f, bool shown)
{
	char path[64], name[64];
	if (!f->hash[0] || uses(&mine, f) || (shown && uses(&listed, f)))
		return;
	cover_forget(picture_name(f, name));
	picture_file(f, path);
	remove(path);
	*strrchr(path, '\\') = 0;
	rmdir(path);
}

// ---- segundo plano ----

static bool start(void *(*work)(void *))
{
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	const bool ok = pthread_create(&thread, &attr, work, NULL) == 0;
	if (ok)
		pthread_detach(thread);
	pthread_attr_destroy(&attr);
	return ok;
}

static void *list_work(void *unused)
{
	(void)unused;
	static Shelf found; // a lista que está em next pode já ter ido para a tela quando as prévias chegam
	WORK_SCOPE(ok);
	char address[192];
	snprintf(address, sizeof address, "%slista.txt", place_url);
	char *text = ok ? malloc(MAX_TEXT + 1) : NULL, *copy = text ? malloc(MAX_TEXT + 1) : NULL;
	const int n = copy ? update_get(address, (uint8_t *)text, MAX_TEXT) : -1;
	bool good = false;
	if (n > 0) {
		text[n] = 0;
		memcpy(copy, text, (size_t)n + 1);
		good = parse(copy, &found);
	}
	if (good) {
		mkdir(FOLDER, 0777);
		FILE *f = fopen(LISTED, "wb");
		if (f) {
			fwrite(text, 1, (size_t)n, f);
			fclose(f);
		}
		next = found;
		__sync_synchronize();
		list_ready = true;
	}
	free(copy);
	free(text);
	list_failed = !good;
	for (int i = 0; good && i < found.count && !work_closing(); i++) {
		const bool had = !found.all[i].preview.hash[0] || have_picture(&found.all[i].preview);
		if (!had && get_picture(&found.all[i].preview))
			pictures_ready = true;
	}
	__sync_synchronize();
	list_busy = false;
	return NULL;
}

static void *install_work(void *unused)
{
	(void)unused;
	WORK_SCOPE(ok);
	const bool good = ok && get_picture(&wanted.paper) && get_picture(&wanted.preview);
	__sync_synchronize();
	finished = good ? LOOK_INSTALLED : LOOK_FAILED;
	return NULL;
}

// ---- para a tela ----

void looks_open(const char *const *names, int count)
{
	base_names = names;
	base_count = count;
	FILE *f = fopen(TRIAL, "rb");
	if (f) {
		char line[sizeof place_url] = "";
		if (fgets(line, sizeof line, f))
			line[strcspn(line, " \r\n")] = 0;
		const size_t n = strlen(line);
		if (!strncmp(line, TRUSTED, sizeof TRUSTED - 1) && line[n - 1] == '/') {
			memcpy(place_url, line, n + 1);
			xsdk_log_write("temas: ensaio com %s", place_url);
		}
		fclose(f);
	}
	read_shelf(LISTED, &listed);
	read_shelf(MINE, &mine);
}

void looks_refresh(void)
{
	if (list_busy || list_ready)
		return;
	list_busy = true;
	list_failed = false;
	if (!start(list_work)) {
		list_busy = false;
		list_failed = true;
	}
}

bool looks_busy(void) { return list_busy; }
bool looks_failed(void) { return list_failed; }

int looks_listed(const Look **list)
{
	*list = listed.all;
	return listed.count;
}

int looks_installed(const Look **list)
{
	*list = mine.all;
	return mine.count;
}

const Look *looks_find(const char *id)
{
	for (int i = 0; i < mine.count; i++)
		if (!strcmp(mine.all[i].id, id))
			return &mine.all[i];
	return NULL;
}

void looks_install(const Look *l)
{
	if (installing)
		return;
	wanted = *l;
	finished = LOOK_NOTHING;
	installing = true;
	if (!start(install_work))
		finished = LOOK_FAILED;
}

const char *looks_installing(void) { return installing ? wanted.id : ""; }
const char *looks_error(void) { return error_text; }

void looks_remove(const char *id)
{
	for (int i = 0; i < mine.count; i++) {
		if (strcmp(mine.all[i].id, id))
			continue;
		const Look gone = mine.all[i];
		memmove(&mine.all[i], &mine.all[i + 1], (size_t)(--mine.count - i) * sizeof gone);
		save_mine();
		drop_picture(&gone.paper, false);
		drop_picture(&gone.preview, true);
		return;
	}
}

// Põe entre os instalados, no lugar da versão antiga se já havia uma.
static bool place(const Look *l)
{
	static Shelf before; // grande para a pilha
	before = mine;
	int at = 0;
	while (at < mine.count && strcmp(mine.all[at].id, l->id))
		at++;
	if (at == LOOKS_MAX) {
		snprintf(error_text, sizeof error_text, "Remova um tema da comunidade para caber outro");
		return false;
	}
	const bool update = at < mine.count;
	mine.all[at] = *l;
	mine.count += !update;
	if (!save_mine()) {
		mine = before;
		snprintf(error_text, sizeof error_text, "Não consegui gravar no HD. Veja se há espaço");
		return false;
	}
	if (update) {
		drop_picture(&before.all[at].paper, false);
		drop_picture(&before.all[at].preview, true);
	}
	covers_retry();
	return true;
}

int looks_frame(void)
{
	if (list_ready) {
		__sync_synchronize();
		listed = next;
		list_ready = false;
	}
	if (pictures_ready) {
		pictures_ready = false;
		covers_retry();
	}
	if (!installing || !finished)
		return LOOK_NOTHING;
	int result = finished;
	__sync_synchronize();
	if (result == LOOK_INSTALLED && !place(&wanted)) {
		result = LOOK_FAILED;
	} else if (result == LOOK_FAILED) {
		snprintf(error_text, sizeof error_text, "Não deu para baixar o tema. Confira a internet");
	}
	installing = false;
	return result;
}

const char *looks_paper(const Look *l)
{
	static char name[64];
	return picture_name(&l->paper, name);
}

const char *looks_preview(const Look *l)
{
	static char name[64];
	return picture_name(&l->preview, name);
}
