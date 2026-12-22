#include "transfer.h"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "covers.h"
#include "pipe.h"
#include "work.h"
#include "xsdk/log.h"

enum { MAX_ENTRIES = 4096 };

typedef struct {
	char path[200];
	uint64_t size;
} Source;

static volatile bool busy, cancelled, changed;
static volatile uint64_t done, total;
// só o que foi copiado agora: arquivos que já estavam no HD não contam na velocidade
static volatile uint64_t copied;
static char status[160] = "";

static void say(const char *format, const char *what)
{
	snprintf(status, sizeof status, format, what);
	xsdk_log_write("transfer: %s", status);
}

// cria as pastas até o arquivo
static void make_parents(const char *path)
{
	char folder[320];
	snprintf(folder, sizeof folder, "%s", path);
	for (char *p = strchr(folder + 5, '\\'); p; p = strchr(p + 1, '\\')) {
		*p = 0;
		mkdir(folder, 0777);
		*p = '\\';
	}
}

static uint64_t size_of(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 ? (uint64_t)st.st_size : 0;
}

// ---- disco ----

// Anota os arquivos de uma pasta do disco, relativos à raiz.
static int walk_disc(const char *rel, Source *list, int n, int depth)
{
	char folder[320];
	snprintf(folder, sizeof folder, "dvd:\\%s", rel);
	DIR *dir = depth < 8 ? opendir(folder) : NULL;
	if (!dir)
		return n;
	struct dirent *e;
	while (n < MAX_ENTRIES && !cancelled && (e = readdir(dir)) != NULL) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcasecmp(e->d_name, "$SystemUpdate"))
			continue;
		char child[200], full[320];
		if (snprintf(child, sizeof child, "%s%s%s", rel, rel[0] ? "\\" : "", e->d_name) >= (int)sizeof child)
			continue;
		snprintf(full, sizeof full, "dvd:\\%s", child);
		struct stat st;
		if (stat(full, &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode)) {
			n = walk_disc(child, list, n, depth + 1);
		} else {
			snprintf(list[n].path, sizeof list[n].path, "%s", child);
			list[n++].size = (uint64_t)st.st_size;
		}
	}
	closedir(dir);
	return n;
}

static int from_disc(void *context, uint8_t *to, size_t room)
{
	return read(*(int *)context, to, room);
}

static bool to_drive(void *context, const uint8_t *from, size_t size)
{
	if (write(*(int *)context, from, size) != (int)size)
		return false;
	done += size;
	copied += size;
	return true;
}

static bool copy_file(const char *from, const char *to, uint64_t size)
{
	if (size && size_of(to) == size) {
		done += size;
		return true;
	}
	// open/read/write direto: o stdio quebraria cada bloco em pedaços pequenos
	int in = open(from, O_RDONLY);
	if (in < 0)
		return false;
	make_parents(to);
	int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	bool ok = out >= 0 && pipe_copy(from_disc, &in, to_drive, &out, &cancelled);
	close(in);
	if (out >= 0 && close(out) != 0)
		ok = false;
	return ok && !cancelled;
}

// xam.xex ordinal 429 (xkelib: XamLoaderSetSpindleSpeed). Sem pedir, o leitor fica no modo
// silencioso, uns 1,6 MB/s; 4 é o máximo e 1 o normal (medidas do projeto omni360).
// As listas divergem entre um e dois argumentos: o valor vai nos dois registradores.
void XamLoaderSetSpindleSpeed(int speed, int again);

static void run_disc(void)
{
	say("Lendo o disco...%s", "");
	const uint32_t id = title_id("dvd:\\default.xex");
	Source *list = malloc(MAX_ENTRIES * sizeof *list);
	const int n = list ? walk_disc("", list, 0, 0) : 0;
	int main_xex = -1;
	for (int i = 0; i < n; i++) {
		total += list[i].size;
		if (!strcasecmp(list[i].path, "default.xex"))
			main_xex = i;
	}
	if (main_xex < 0) {
		say("Não achei um jogo de Xbox 360 no leitor.%s", "");
		free(list);
		return;
	}
	char name[32];
	snprintf(name, sizeof name, "Disco %08X", (unsigned)id);
	bool ok = true;
	// default.xex por último, como no download
	for (int k = 0; k <= n && ok && !cancelled; k++) {
		const int i = k == n ? main_xex : k;
		if (k < n && i == main_xex)
			continue;
		char from[320], to[320];
		snprintf(from, sizeof from, "dvd:\\%s", list[i].path);
		snprintf(to, sizeof to, "hdd:\\Games\\%s\\%s", name, list[i].path);
		say("Copiando %s", list[i].path);
		ok = copy_file(from, to, list[i].size);
		changed = true;
	}
	free(list);
	say(cancelled ? "Parado. Copiar de novo continua: %s" : ok ? "Disco copiado: %s" : "Falhou (disco ou HD cheio): %s", name);
}

// ---- trabalho ----

static void *work(void *unused)
{
	(void)unused;
	if (work_begin()) {
		XamLoaderSetSpindleSpeed(4, 4);
		run_disc();
		XamLoaderSetSpindleSpeed(1, 1);
		work_end();
	}
	__sync_synchronize();
	busy = false;
	return NULL;
}

void transfer_disc(void)
{
	if (busy)
		return;
	done = total = copied = 0;
	cancelled = false;
	status[0] = 0;
	busy = true;
	pthread_t thread;
	if (pthread_create(&thread, NULL, work, NULL) == 0)
		pthread_detach(thread);
	else
		busy = false;
}

void transfer_cancel(void) { cancelled = true; }
bool transfer_busy(void) { return busy; }
const char *transfer_status(void) { return status; }
float transfer_progress(void) { return total ? (float)((double)done / (double)total) : -1; }

bool transfer_speed(float *mb_per_second, int *minutes_left)
{
	static struct timespec since;
	static uint64_t before;
	static float speed = -1;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (!busy || copied < before || !since.tv_sec) {
		since = now;
		before = copied;
		speed = -1;
		return false;
	}
	const double seconds = (double)(now.tv_sec - since.tv_sec) + (now.tv_nsec - since.tv_nsec) / 1e9;
	if (seconds >= 5) {
		speed = (float)((double)(copied - before) / 1e6 / seconds);
		since = now;
		before = copied;
	}
	if (speed < 0 || done > total)
		return false;
	*mb_per_second = speed;
	*minutes_left = speed > 0.01f ? (int)((double)(total - done) / 1e6 / speed / 60) + 1 : -1;
	return true;
}

bool transfer_changed(void)
{
	if (busy || !changed)
		return false;
	changed = false;
	return true;
}
