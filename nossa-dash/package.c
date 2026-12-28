#include "package.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "mbedtls/sha256.h"
#include "miniz/miniz_tinfl.h"
#include "system.h"
#include "update.h"
#include "work.h"
#include "xsdk/log.h"

#define NOTE "instalado.txt"

// 42 letras por nome e 250 por caminho são os limites do HD do Xbox (FATX)
enum { MAX_NAME = 42, MAX_PATH_BYTES = 250, MAX_ENTRIES = 4096, MAX_LIST = 1024 * 1024, BLOCK = 256 * 1024, STACK_BYTES = 256 * 1024,
	ROOM_LEFT = 16 * 1024 * 1024 };

static volatile int state = PACKAGE_IDLE;
static volatile bool stop;
static bool left_over;
static volatile uint32_t done, total;
static char error_text[128];
static bool by_network; // o que falhou foi a internet: tentar de novo pode resolver
static Package job;

static int fail(const char *why)
{
	snprintf(error_text, sizeof error_text, "%s", why);
	xsdk_log_write("pacote: %s", why);
	return PACKAGE_FAILED;
}

static bool leaving(void) { return stop || work_closing(); }

// ---- arquivos ----

static bool join(char out[256], const char *folder, const char *name)
{
	return snprintf(out, 256, "%s\\%s", folder, name) <= MAX_PATH_BYTES;
}

static char made[256]; // a última pasta criada nesta instalação: os arquivos vêm em grupos da mesma pasta

// cria as pastas que faltarem até o último \ do caminho
static void make_parents(const char *path)
{
	char folder[256];
	snprintf(folder, sizeof folder, "%s", path);
	char *end = strrchr(folder, '\\'), *p = strchr(folder, '\\');
	if (!end)
		return;
	*end = 0;
	if (!strcmp(folder, made))
		return;
	snprintf(made, sizeof made, "%s", folder);
	*end = '\\';
	for (p = strchr(p + 1, '\\'); p; p = strchr(p + 1, '\\')) {
		*p = 0;
		struct stat st;
		if (stat(folder, &st) != 0)
			mkdir(folder, 0777);
		*p = '\\';
	}
}

// Gravação em blocos grandes, com open e write: o stdio quebraria cada bloco em pedaços pequenos.
typedef struct {
	int file;
	uint8_t *data;
	size_t have;
	bool ok;
} Out;

static bool out_open(Out *o, const char *path)
{
	o->have = 0;
	o->data = malloc(BLOCK);
	o->file = o->data ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666) : -1;
	return o->ok = o->file >= 0;
}

static void out_flush(Out *o)
{
	if (o->ok && o->have)
		o->ok = write(o->file, o->data, o->have) == (int)o->have;
	o->have = 0;
}

static bool out_put(Out *o, const uint8_t *from, size_t size)
{
	while (o->ok && size) {
		const size_t part = size < BLOCK - o->have ? size : BLOCK - o->have;
		memcpy(o->data + o->have, from, part);
		o->have += part;
		from += part;
		size -= part;
		if (o->have == BLOCK)
			out_flush(o);
	}
	return o->ok;
}

static bool out_close(Out *o)
{
	if (o->file >= 0) {
		out_flush(o);
		o->ok = fsync(o->file) == 0 && o->ok;
		o->ok = close(o->file) == 0 && o->ok;
	}
	free(o->data);
	o->data = NULL;
	o->file = -1;
	return o->ok;
}

// ---- caderno: o que foi instalado ----

// "versao X", "pronto" quando terminou, "nome X", e uma linha "arquivo nome" ou "pasta nome" para cada coisa posta.
static char *read_note(const char *folder)
{
	char path[256];
	FILE *f = join(path, folder, NOTE) ? fopen(path, "rb") : NULL;
	if (!f)
		return NULL;
	char *text = malloc(MAX_LIST + 1);
	const size_t n = text ? fread(text, 1, MAX_LIST, f) : 0;
	fclose(f);
	if (text)
		text[n] = 0;
	return text;
}

// A próxima linha do texto, sem o fim; NULL quando acaba. Muda o texto.
static char *next_line(char **at)
{
	char *line = *at;
	if (!line || !*line)
		return NULL;
	const size_t n = strcspn(line, "\r\n");
	*at = line + n + strspn(line + n, "\r\n");
	line[n] = 0;
	return line;
}

static const char *after(const char *line, const char *word)
{
	const size_t n = strlen(word);
	return !strncmp(line, word, n) && line[n] == ' ' ? line + n + 1 : NULL;
}

// Um nome do zip ou do caderno que fica mesmo dentro da pasta e que o HD aceita.
static bool good_name(const char *name)
{
	if (!*name || strlen(name) >= 200)
		return false;
	for (const char *part = name;;) {
		const size_t n = strcspn(part, "\\");
		if (!n || n > MAX_NAME || part[n - 1] == '.' || part[n - 1] == ' ' || (part[0] == '.' && (n == 1 || (n == 2 && part[1] == '.'))))
			return false;
		for (size_t i = 0; i < n; i++)
			if ((unsigned char)part[i] < 32 || strchr("/:*?\"<>|", part[i]))
				return false;
		if (!part[n])
			return true;
		part += n + 1;
	}
}

int package_look(const char *folder, char *version, size_t size)
{
	if (size)
		version[0] = 0;
	char path[256], line[256];
	FILE *f = join(path, folder, NOTE) ? fopen(path, "rb") : NULL;
	if (!f)
		return PACKAGE_NONE;
	bool ready = false;
	// as duas primeiras linhas bastam
	for (int i = 0; i < 2 && fgets(line, sizeof line, f); i++) {
		line[strcspn(line, "\r\n")] = 0;
		const char *v = after(line, "versao");
		if (v && size)
			snprintf(version, size, "%s", v);
		ready |= !strcmp(line, "pronto");
	}
	fclose(f);
	return ready ? PACKAGE_HERE : PACKAGE_BROKEN;
}

bool package_title(const char *folder, char *out, size_t size)
{
	char path[256], line[256];
	FILE *f = join(path, folder, NOTE) ? fopen(path, "rb") : NULL;
	bool found = false;
	for (int i = 0; f && i < 3 && !found && fgets(line, sizeof line, f); i++) {
		line[strcspn(line, "\r\n")] = 0;
		const char *title = after(line, "nome");
		found = title && title[0];
		if (found)
			snprintf(out, size, "%s", title);
	}
	if (f)
		fclose(f);
	return found;
}

bool package_owns(const char *folder, const char *name)
{
	char *text = read_note(folder), *at = text, *line;
	bool found = false;
	while (!found && (line = next_line(&at)) != NULL) {
		const char *file = after(line, "arquivo");
		found = file && !strcasecmp(file, name);
	}
	free(text);
	return found;
}

static bool folder_empty(const char *path)
{
	DIR *dir = opendir(path);
	if (!dir)
		return true;
	bool empty = true;
	struct dirent *e;
	while (empty && (e = readdir(dir)) != NULL)
		empty = !strcmp(e->d_name, ".") || !strcmp(e->d_name, "..");
	closedir(dir);
	return empty;
}

// Apaga a pasta e as de cima dela, até folder, enquanto estiverem vazias.
static void drop_empty(const char *folder, char *path)
{
	const size_t base = strlen(folder);
	while (strlen(path) > base && folder_empty(path) && rmdir(path) == 0)
		*strrchr(path, '\\') = 0;
}

// Tira o que foi instalado e as pastas que ficarem vazias. left: sobrou algo da pessoa. false se algo não saiu.
static bool take_out(const char *folder, bool *left)
{
	char path[256];
	bool ok = true;
	char *text = read_note(folder), *at = text, *line;
	// primeiro os arquivos; as pastas só saem vazias, e numa pasta com algo da pessoa ninguém mexe
	while ((line = next_line(&at)) != NULL) {
		const char *file = after(line, "arquivo");
		if (file && good_name(file) && join(path, folder, file) && remove(path) != 0 && errno != ENOENT)
			ok = false;
	}
	free(text);
	text = at = read_note(folder);
	while ((line = next_line(&at)) != NULL) {
		const char *file = after(line, "arquivo"), *sub = after(line, "pasta"), *name = file ? file : sub;
		if (!name || !good_name(name) || !join(path, folder, name))
			continue;
		char *slash = strrchr(path, '\\');
		if (file)
			*slash = 0;
		drop_empty(folder, path);
	}
	// o caderno sai por último: se algo falhou, dá para tentar de novo
	if (ok && text && join(path, folder, NOTE))
		remove(path);
	free(text);
	const bool empty = folder_empty(folder);
	if (empty)
		rmdir(folder);
	*left = !empty;
	xsdk_log_write("pacote: %s %s%s", folder, ok ? "removido" : "nao saiu inteiro", empty ? "" : ", ficou o que era da pessoa");
	return ok;
}

// ---- zip ----

typedef struct {
	char *name; // com \ e já sem a pasta de fora
	uint32_t size, packed, crc, at;
	uint16_t method;
	bool folder;
} Entry;

typedef struct {
	int file;
	uint32_t bytes;
	uint8_t *list;
	char *names;
	Entry *entries;
	int count;
	uint64_t open_size;
} Zip;

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static bool read_at(const Zip *z, uint32_t at, void *to, size_t size)
{
	if (lseek(z->file, (off_t)at, SEEK_SET) != (off_t)at)
		return false;
	for (size_t have = 0; have < size;) {
		const int n = (int)read(z->file, (uint8_t *)to + have, size - have);
		if (n <= 0)
			return false;
		have += (size_t)n;
	}
	return true;
}

static void zip_close(Zip *z)
{
	if (z->file >= 0)
		close(z->file);
	free(z->list);
	free(z->names);
	free(z->entries);
}

// Se tudo está dentro de uma pasta só, os nomes passam a contar de dentro dela.
static void strip_root(Zip *z)
{
	if (!z->count)
		return;
	const size_t n = strcspn(z->entries[0].name, "\\");
	for (int i = 0; i < z->count; i++) {
		const Entry *e = &z->entries[i];
		if (strncmp(e->name, z->entries[0].name, n) || (e->name[n] != '\\' && !(e->folder && !e->name[n])))
			return;
	}
	int kept = 0;
	for (int i = 0; i < z->count; i++) {
		Entry e = z->entries[i];
		e.name += n + (e.name[n] == '\\');
		if (*e.name)
			z->entries[kept++] = e;
	}
	z->count = kept;
}

// Fica só com o que está dentro da pasta: o resto do pacote é documento, versão para PC ou outra coisa que não se usa.
static bool keep_inside(Zip *z, const char *folder)
{
	const size_t n = strlen(folder);
	int kept = 0;
	z->open_size = 0;
	for (int i = 0; i < z->count; i++) {
		Entry e = z->entries[i];
		if (strncasecmp(e.name, folder, n) || e.name[n] != '\\')
			continue;
		e.name += n + 1;
		z->entries[kept++] = e;
		z->open_size += e.size;
	}
	z->count = kept;
	return kept > 0;
}

// Documento ou sobra de compilação com nome maior do que o HD do Xbox aceita: fica fora, sem recusar o pacote por isso.
static bool leave_out(const char *name)
{
	static const char *const endings[] = { ".txt", ".md", ".cache" };
	const char *last = strrchr(name, '\\'), *dot = strrchr(last ? last : name, '.');
	if (!dot || strlen(last ? last + 1 : name) <= MAX_NAME)
		return false;
	for (size_t i = 0; i < sizeof endings / sizeof *endings; i++)
		if (!strcasecmp(dot, endings[i]))
			return true;
	return false;
}

// Lê a lista do fim do zip e confere tudo antes de gravar qualquer coisa.
static bool zip_open(Zip *z, const char *path)
{
	*z = (Zip){ .file = open(path, O_RDONLY) };
	const off_t end = z->file < 0 ? -1 : lseek(z->file, 0, SEEK_END);
	if (end < 22 || end > 0x7FFFFFFF)
		return false;
	z->bytes = (uint32_t)end;
	enum { TAIL = 22 + 65535 };
	const uint32_t tail = z->bytes < TAIL ? z->bytes : TAIL;
	uint8_t *last = malloc(tail);
	if (!last || !read_at(z, z->bytes - tail, last, tail)) {
		free(last);
		return false;
	}
	int64_t mark = (int64_t)tail - 22;
	while (mark >= 0 && !(le32(last + mark) == 0x06054B50 && (uint32_t)mark + 22 + le16(last + mark + 20) <= tail))
		mark--;
	uint32_t count = 0, size = 0, at = 0;
	if (mark >= 0) {
		count = le16(last + mark + 10);
		size = le32(last + mark + 12);
		at = le32(last + mark + 16);
	}
	free(last);
	if (!count || count > MAX_ENTRIES || !size || size > MAX_LIST || at > z->bytes || size > z->bytes - at)
		return false;
	z->list = malloc(size);
	z->names = malloc(size + count);
	z->entries = calloc(count, sizeof *z->entries);
	if (!z->list || !z->names || !z->entries || !read_at(z, at, z->list, size))
		return false;
	char *text = z->names;
	for (uint32_t i = 0, p = 0; i < count; i++) {
		const uint8_t *h = z->list + p;
		if (size - p < 46 || le32(h) != 0x02014B50)
			return false;
		const uint32_t name = le16(h + 28), whole = 46 + name + le16(h + 30) + le16(h + 32);
		if (whole > size - p || !name)
			return false;
		Entry *e = &z->entries[z->count];
		*e = (Entry){ .name = text, .method = le16(h + 10), .crc = le32(h + 16), .packed = le32(h + 20), .size = le32(h + 24), .at = le32(h + 42) };
		for (uint32_t k = 0; k < name; k++)
			text[k] = h[46 + k] == '/' ? '\\' : (char)h[46 + k];
		text[name] = 0;
		if (strlen(text) != name)
			return false;
		if (text[name - 1] == '\\') {
			text[name - 1] = 0;
			e->folder = true;
		}
		text += name + 1;
		p += whole;
		if (!e->folder && leave_out(e->name))
			continue;
		// senha, zip64 e outras compressões ficam de fora
		if (!good_name(e->name) || le16(h + 8) & 1 || e->size > 0x7FFFFFFF || e->at >= z->bytes || (e->method != 0 && e->method != 8)
			|| (e->method == 0 && e->packed != e->size))
			return false;
		z->open_size += e->size;
		z->count++;
	}
	strip_root(z);
	return z->count > 0;
}

static uint32_t crc_more(uint32_t crc, const uint8_t *p, size_t n)
{
	static uint32_t table[256];
	if (!table[1])
		for (uint32_t i = 256; i-- > 0;) {
			uint32_t c = i;
			for (int k = 0; k < 8; k++)
				c = c & 1 ? 0xEDB88320 ^ c >> 1 : c >> 1;
			table[i] = c;
		}
	crc = ~crc;
	while (n--)
		crc = table[(crc ^ *p++) & 255] ^ crc >> 8;
	return ~crc;
}

enum { OPEN_BAD, OPEN_NO_ROOM, OPEN_LEFT, OPEN_DONE };

static int extract(const Zip *z, const Entry *e, const char *path)
{
	uint8_t head[30];
	if (!read_at(z, e->at, head, sizeof head) || le32(head) != 0x04034B50)
		return OPEN_BAD;
	const uint64_t from = (uint64_t)e->at + 30 + le16(head + 26) + le16(head + 28);
	if (from + e->packed > z->bytes)
		return OPEN_BAD;
	enum { IN = 128 * 1024 };
	uint8_t *in = malloc(IN), *window = malloc(TINFL_LZ_DICT_SIZE);
	tinfl_decompressor *inflate = malloc(sizeof *inflate);
	Out out;
	int result = OPEN_NO_ROOM;
	uint32_t crc = 0, left = e->packed, written = 0, at = (uint32_t)from;
	size_t have = 0, used = 0, place = 0;
	bool finished = false;
	if (!out_open(&out, path) || !in || !window || !inflate)
		goto end;
	tinfl_init(inflate);
	while (!finished) {
		if (leaving()) {
			result = OPEN_LEFT;
			goto end;
		}
		if (used == have && left) {
			have = left < IN ? left : IN;
			used = 0;
			if (!read_at(z, at, in, have)) {
				result = OPEN_BAD;
				goto end;
			}
			at += (uint32_t)have;
			left -= (uint32_t)have;
		}
		const uint8_t *got = in;
		size_t made = have;
		if (e->method == 0) {
			used = have;
			finished = !left;
			if (!e->size)
				made = 0;
		} else {
			size_t take = have - used;
			made = TINFL_LZ_DICT_SIZE - place;
			const tinfl_status s = tinfl_decompress(inflate, in + used, &take, window, window + place, &made, left ? TINFL_FLAG_HAS_MORE_INPUT : 0);
			used += take;
			got = window + place;
			place = (place + made) & (TINFL_LZ_DICT_SIZE - 1);
			finished = s == TINFL_STATUS_DONE;
			if (s < 0 || (s == TINFL_STATUS_NEEDS_MORE_INPUT && !left)) {
				result = OPEN_BAD;
				goto end;
			}
		}
		// nunca mais do que o zip prometeu: o espaço foi conferido por esse número
		if (made > e->size - written) {
			result = OPEN_BAD;
			goto end;
		}
		crc = crc_more(crc, got, made);
		written += (uint32_t)made;
		done += (uint32_t)made;
		if (!out_put(&out, got, made))
			goto end;
	}
	result = written == e->size && crc == e->crc ? OPEN_DONE : OPEN_BAD;
end:
	if (!out_close(&out) && result == OPEN_DONE)
		result = OPEN_NO_ROOM;
	free(in);
	free(window);
	free(inflate);
	return result;
}

// ---- instalar ----

typedef struct {
	Out out;
	mbedtls_sha256_context hash;
} Load;

static bool take_bytes(void *context, const uint8_t *from, size_t size)
{
	Load *l = context;
	mbedtls_sha256_update(&l->hash, from, size);
	done += (uint32_t)size;
	return out_put(&l->out, from, size);
}

static int download(const char *path)
{
	Load l = { 0 };
	uint8_t hash[32];
	char text[65];
	const bool opened = out_open(&l.out, path);
	mbedtls_sha256_init(&l.hash);
	mbedtls_sha256_starts(&l.hash, 0);
	const int n = opened ? update_stream(job.url, job.size, take_bytes, &l, &stop) : 0;
	const bool wrote = l.out.ok;
	const bool saved = out_close(&l.out);
	mbedtls_sha256_finish(&l.hash, hash);
	mbedtls_sha256_free(&l.hash);
	for (int i = 0; i < 32; i++)
		snprintf(text + i * 2, 3, "%02x", hash[i]);
	if (leaving())
		return PACKAGE_CANCELLED;
	if (!opened || !wrote || (n >= 0 && !saved))
		return fail("Não consegui gravar no HD. Veja se há espaço livre.");
	by_network = true;
	if (n < 0)
		return fail(update_why(n));
	if (n != (int)job.size || strcasecmp(text, job.sha256))
		return fail("O arquivo chegou diferente do conferido. Nada foi instalado, tente de novo.");
	by_network = false;
	return PACKAGE_READY;
}

static bool is_program(const char *name)
{
	const size_t n = strlen(name);
	return n > 4 && !strcasecmp(name + n - 4, ".xex");
}

static bool copy(const char *from, const char *to)
{
	FILE *f = fopen(from, "rb");
	if (!f)
		return false;
	Out out;
	uint8_t part[4096];
	size_t n;
	if (out_open(&out, to))
		while ((n = fread(part, 1, sizeof part, f)) > 0 && out_put(&out, part, n))
			;
	fclose(f);
	if (out_close(&out))
		return true;
	remove(to);
	return false;
}

static bool here(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

// Escreve o caderno. extras: quais dos arquivos de fora foram copiados para a pasta.
static bool write_note(const Zip *z, bool ready, const bool extras[2])
{
	char path[256];
	FILE *f = join(path, job.folder, NOTE) ? fopen(path, "wb") : NULL;
	if (!f)
		return false;
	fprintf(f, "versao %s\n%s\nnome %s\n", job.version, ready ? "pronto" : "instalando", job.title);
	if (!z)
		fprintf(f, "arquivo %s\n", job.file);
	for (int i = 0; z && i < z->count; i++)
		fprintf(f, "%s %s\n", z->entries[i].folder ? "pasta" : "arquivo", z->entries[i].name);
	for (int i = 0; i < 2; i++)
		if (extras[i])
			fprintf(f, "arquivo %s\n", job.extra[i].to);
	char names[sizeof job.make], *save = NULL;
	snprintf(names, sizeof names, "%s", job.make);
	for (char *name = strtok_r(names, "|", &save); name; name = strtok_r(NULL, "|", &save))
		fprintf(f, "pasta %s\n", name);
	const bool ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
	return fclose(f) == 0 && ok;
}

// O que a versão anterior pôs e a nova não tem mais.
static void drop_old(char *old)
{
	char *at = old, *line, path[256];
	while ((line = next_line(&at)) != NULL) {
		const char *file = after(line, "arquivo");
		if (file && good_name(file) && !package_owns(job.folder, file) && join(path, job.folder, file))
			remove(path);
	}
}

static int install(const char *temp)
{
	Zip zip = { .file = -1 };
	const size_t n = strlen(job.url);
	const bool zipped = n > 4 && !strcasecmp(job.url + n - 4, ".zip");
	const Zip *z = zipped ? &zip : NULL;
	char path[256];
	bool extras[2] = { false, false };
	int result = PACKAGE_FAILED;
	char *old = NULL;
	if (zipped && (!zip_open(&zip, temp) || (job.inside[0] && !keep_inside(&zip, job.inside)))) {
		fail("Não consegui abrir este pacote. Nada foi instalado.");
		goto end;
	}
	for (int i = 0; z && i < z->count; i++)
		if (!join(path, job.folder, z->entries[i].name)) {
			fail("Um nome do pacote é longo demais para o HD do Xbox. Nada foi instalado.");
			goto end;
		}
	char root[16];
	float free_gb, total_gb;
	snprintf(root, sizeof root, "%.*s\\", (int)strcspn(job.folder, "\\"), job.folder);
	if (z && system_space(root, &free_gb, &total_gb) && free_gb * 1e9 < (double)z->open_size + ROOM_LEFT) {
		fail("Falta espaço no HD para abrir este pacote.");
		goto end;
	}
	total = z ? (uint32_t)z->open_size : 1;
	done = 0;
	__sync_synchronize();
	state = PACKAGE_OPENING;

	made[0] = 0;
	old = read_note(job.folder);
	const bool fresh = old == NULL;
	if (join(path, job.folder, NOTE))
		make_parents(path);
	for (int i = 0; i < 2; i++)
		extras[i] = job.extra[i].from[0] && join(path, job.folder, job.extra[i].to) && (!here(path) || package_owns(job.folder, job.extra[i].to))
			&& here(job.extra[i].from);
	for (int i = 0; z && i < z->count; i++)
		for (int k = 0; k < 2; k++)
			extras[k] &= strcasecmp(z->entries[i].name, job.extra[k].to) != 0;
	// o caderno vem antes dos arquivos: se a luz cair no meio, dá para saber o que tirar
	bool wrote = write_note(z, false, extras);
	int opened = OPEN_DONE;
	// os programas por último: enquanto faltarem, a dash não põe a pasta na lista
	for (int pass = 0; pass < 2 && wrote && opened == OPEN_DONE; pass++)
		for (int i = 0; z && i < z->count && opened == OPEN_DONE; i++) {
			const Entry *e = &z->entries[i];
			join(path, job.folder, e->name);
			if (e->folder) {
				if (!pass) {
					make_parents(path);
					mkdir(path, 0777);
				}
			} else if (is_program(e->name) == (pass == 1)) {
				make_parents(path);
				opened = extract(z, e, path);
			}
		}
	if (wrote && !z) {
		join(path, job.folder, job.file);
		remove(path);
		wrote = rename(temp, path) == 0;
	}
	char names[sizeof job.make], *save = NULL;
	snprintf(names, sizeof names, "%s", job.make);
	for (char *name = strtok_r(names, "|", &save); name && wrote; name = strtok_r(NULL, "|", &save))
		if (join(path, job.folder, name))
			mkdir(path, 0777);
	// sem a capa o programa funciona do mesmo jeito
	for (int i = 0; i < 2 && wrote && opened == OPEN_DONE; i++)
		if (extras[i] && join(path, job.folder, job.extra[i].to))
			extras[i] = copy(job.extra[i].from, path);
	if (wrote && opened == OPEN_DONE)
		wrote = write_note(z, true, extras);
	if (wrote && opened == OPEN_DONE) {
		if (old)
			drop_old(old);
		result = PACKAGE_READY;
		goto end;
	}
	// ao sair da dash não há tempo de limpar: fica anotado como instalação pela metade
	if (fresh && !work_closing())
		take_out(job.folder, &(bool){ false });
	if (opened == OPEN_LEFT)
		result = PACKAGE_CANCELLED;
	else
		fail(opened == OPEN_BAD ? "O pacote tem um defeito. Tente baixar de novo." : "Não consegui gravar no HD. Veja se há espaço livre.");
end:
	free(old);
	zip_close(&zip);
	return result;
}

static int run(void)
{
	char root[16], temp[32];
	const int drive = (int)strcspn(job.folder, "\\");
	if (drive < 2 || drive > 12 || job.folder[drive - 1] != ':' || !good_name(job.folder + drive + 1) || strlen(job.sha256) != 64 || !job.size)
		return fail("A lista da loja veio com um erro neste item.");
	const size_t n = strlen(job.url);
	if ((n < 4 || strcasecmp(job.url + n - 4, ".zip")) && !good_name(job.file))
		return fail("A lista da loja veio com um erro neste item.");
	snprintf(root, sizeof root, "%.*s\\", drive, job.folder);
	snprintf(temp, sizeof temp, "%sbaixando.tmp", root);
	remove(temp);
	float free_gb, total_gb;
	if (!system_space(root, &free_gb, &total_gb))
		return fail("Não achei o HD do Xbox.");
	if (free_gb * 1e9 < (double)job.size + job.open_size + ROOM_LEFT)
		return fail("Falta espaço livre no HD para este item.");
	int result = download(temp);
	if (result == PACKAGE_READY)
		result = install(temp);
	remove(temp);
	return result;
}

static void *work(void *removing)
{
	WORK_SCOPE(ok);
	int result = PACKAGE_IDLE;
	if (ok && removing)
		result = take_out(job.folder, &left_over) ? PACKAGE_REMOVED : fail("Alguns arquivos não saíram. Tente de novo.");
	else if (ok)
		result = run();
	xsdk_log_write("pacote: %s terminou em %d", job.folder, result);
	__sync_synchronize();
	state = result;
	return NULL;
}

static void start(bool removing)
{
	by_network = false;
	done = 0;
	total = job.size;
	stop = false;
	state = removing ? PACKAGE_REMOVING : PACKAGE_LOADING;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, removing ? (void *)1 : NULL) == 0)
		pthread_detach(thread);
	else
		state = fail("Faltou memória. Reinicie o Xbox e tente de novo.");
	pthread_attr_destroy(&attr);
}

bool package_install(const Package *package)
{
	if (package_busy())
		return false;
	job = *package;
	start(false);
	return true;
}

bool package_remove(const char *folder)
{
	if (package_busy())
		return false;
	job = (Package){ 0 };
	snprintf(job.folder, sizeof job.folder, "%s", folder);
	start(true);
	return true;
}

bool package_left_over(void) { return left_over; }

void package_cancel(void) { stop = true; }
int package_state(void) { return state; }
bool package_busy(void) { return state == PACKAGE_LOADING || state == PACKAGE_OPENING || state == PACKAGE_REMOVING; }
const char *package_error(void) { return error_text; }
bool package_try_again(void) { return state == PACKAGE_FAILED && by_network; }

float package_progress(void)
{
	const float part = total ? (float)done / (float)total : 0;
	// baixar é quase todo o tempo; abrir fica com o fim da barra
	return state == PACKAGE_LOADING ? part * 0.85f : state == PACKAGE_OPENING ? 0.85f + part * 0.15f : state == PACKAGE_READY ? 1 : 0;
}

void package_seen(void)
{
	if (!package_busy())
		state = PACKAGE_IDLE;
}
