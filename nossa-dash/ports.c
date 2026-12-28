#include "ports.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "package.h"
#include "system.h"
#include "update.h"
#include "work.h"
#include "xsdk/log.h"

#define PLACE "https://raw.githubusercontent.com/euPierry/nossa-dash-xbox360/main/loja/"
#define SAVED "game:\\loja\\ports.txt"
// Ensaio: uma linha com outro endereço do GitHub, terminado em /, para testar uma lista antes de publicar.
#define TRIAL "game:\\loja-teste.txt"
#define DISK "hdd:\\"

enum { MAX_TEXT = 256 * 1024, MAX_ART = 512 * 1024, STACK_BYTES = 256 * 1024 };

// a lista que vem com a dash: vale até a primeira baixada, e sem internet
static const char built_in[] = {
#embed "../loja/ports.txt"
	, 0
};

typedef struct {
	Port ports[PORTS_MAX];
	int count, number;
} List;

// now: o que a tela usa, trocado só na thread dela. next: o que a outra thread montou, enquanto swap estiver ligado.
static List now, *next;
static volatile bool swap, watched, look_wanted, looked;
enum { HAS_COVER = 1, HAS_BANNER = 2 };
static volatile uint8_t states[PORTS_MAX], arts[PORTS_MAX], old[PORTS_MAX], by_hand[PORTS_MAX];
static volatile uint8_t wants[PORTS_MAX]; // a arte que a tela pediu e não tinha: só essas são baixadas
static volatile float disk_free = -1, disk_total;
static char working[16]; // id do que está baixando
static int working_tries;

// A fila guarda o id, porque a lista pode mudar de ordem enquanto ela anda. Só a thread da tela mexe nela.
typedef struct {
	char id[16];
	bool leaving; // é para remover
	int tries;    // quantas vezes já falhou pela internet
} Waiting;
static Waiting queue[PORTS_MAX];
static int queue_count, queue_pause;
enum { TRIES = 3, RETRY_FRAMES = 600 };

// ---- a lista ----

static bool good_id(const char *s)
{
	return s[0] && strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789-") == strlen(s);
}

// A lista vem da internet: só entra item que baixa do GitHub e instala nas pastas de jogos.
static bool good(const Port *p)
{
	static const char *const places[] = { "Games\\", "Apps\\", "Content\\0000000000000000\\" };
	const char *own = NULL;
	for (int i = 0; i < 3; i++)
		if (!strncasecmp(p->folder, places[i], strlen(places[i])))
			own = p->folder + strlen(places[i]);
	return good_id(p->id) && p->name[0] && own && own[0] && own[0] != '.' && !strpbrk(own, "\\/:") && strcasecmp(own, "NossaDash") && strcasecmp(own, "FFFE07D1")
		&& p->program[0] && !strstr(p->program, "..") && !strpbrk(p->program, "/:") && !strncmp(p->url, "https://github.com/", 19)
		&& strlen(p->sha256) == 64 && p->size && p->open_size && !p->needs[0] == !p->check[0] && !strstr(p->check, "..");
}

static void field(Port *p, const char *key, const char *value)
{
	const struct {
		const char *key;
		char *to;
		size_t room;
	} texts[] = { { "nome", p->name, sizeof p->name }, { "frase", p->phrase, sizeof p->phrase }, { "precisa", p->needs, sizeof p->needs },
		{ "grupo", p->group, sizeof p->group }, { "falta", p->lacks, sizeof p->lacks }, { "dica", p->tip, sizeof p->tip }, { "arquivo", p->check, sizeof p->check },
		{ "autor", p->author, sizeof p->author }, { "licenca", p->licence, sizeof p->licence }, { "versao", p->version, sizeof p->version },
		{ "pasta", p->folder, sizeof p->folder }, { "programa", p->program, sizeof p->program }, { "gravar", p->file, sizeof p->file },
		{ "criar", p->make, sizeof p->make }, { "dentro", p->inside, sizeof p->inside }, { "endereco", p->url, sizeof p->url }, { "sha256", p->sha256, sizeof p->sha256 } };
	for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++)
		if (!strcmp(key, texts[i].key)) {
			snprintf(texts[i].to, texts[i].room, "%s", value);
			return;
		}
	if (!strcmp(key, "tamanho"))
		p->size = (uint32_t)strtoul(value, NULL, 10);
	else if (!strcmp(key, "aberto"))
		p->open_size = (uint32_t)strtoul(value, NULL, 10);
	else if (!strcmp(key, "arte"))
		p->art = atoi(value);
	else if (!strcmp(key, "tipo"))
		p->kind = !strcmp(value, "emulador") ? PORT_EMULATOR : !strcmp(value, "programa") ? PORT_APP : PORT_GAME;
}

// Muda o texto. Campo que esta versão não conhece é ignorado.
static bool parse(char *text, List *l)
{
	memset(l, 0, sizeof *l);
	Port *p = NULL;
	char *save = NULL;
	bool full = false;
	for (char *line = strtok_r(text, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save)) {
		line += strspn(line, " \t");
		if (!line[0] || line[0] == '#')
			continue;
		if (line[0] == '[') {
			if (p && good(p))
				l->count++;
			full = l->count == PORTS_MAX;
			if (full)
				break;
			p = &l->ports[l->count];
			memset(p, 0, sizeof *p);
			line[strcspn(line, "]")] = 0;
			snprintf(p->id, sizeof p->id, "%s", line + 1);
			continue;
		}
		char *value = strchr(line, '=');
		if (!value)
			continue;
		line[strcspn(line, " \t=")] = 0;
		value++;
		value += strspn(value, " \t");
		size_t n = strlen(value);
		while (n && (value[n - 1] == ' ' || value[n - 1] == '\t'))
			value[--n] = 0;
		if (p)
			field(p, line, value);
		else if (!strcmp(line, "lista"))
			l->number = atoi(value);
	}
	if (p && !full && good(p))
		l->count++;
	return l->count > 0;
}

static char *read_text(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *text = f ? malloc(MAX_TEXT + 1) : NULL;
	if (text)
		text[fread(text, 1, MAX_TEXT, f)] = 0;
	if (f)
		fclose(f);
	return text;
}

static bool save_file(const char *path, const void *data, size_t size)
{
	char part[128];
	snprintf(part, sizeof part, "%s.novo", path);
	FILE *f = fopen(part, "wb");
	bool ok = f && fwrite(data, 1, size, f) == size;
	ok = f && fclose(f) == 0 && ok;
	// o nome certo só aparece com o arquivo inteiro
	remove(path);
	ok = ok && rename(part, path) == 0;
	if (!ok)
		remove(part);
	return ok;
}

static void load_saved(void)
{
	List *kept = malloc(sizeof *kept);
	char *text = malloc(sizeof built_in);
	if (text) {
		memcpy(text, built_in, sizeof built_in);
		parse(text, &now);
	}
	free(text);
	text = read_text(SAVED);
	// uma dash nova pode trazer uma lista mais nova que a guardada
	if (kept && text && parse(text, kept) && kept->number > now.number)
		now = *kept;
	free(text);
	free(kept);
}

// O endereço da lista e das artes; true se é o de ensaio.
static bool find_place(char place[200])
{
	snprintf(place, 200, "%s", PLACE);
	FILE *f = fopen(TRIAL, "rb");
	if (!f)
		return false;
	const bool any = fgets(place, 200, f) != NULL;
	fclose(f);
	place[strcspn(place, "\r\n")] = 0;
	if (!any)
		snprintf(place, 200, "%s", PLACE);
	return any;
}

static bool fetch_list(void)
{
	char place[200], address[256];
	const bool trial = find_place(place);
	snprintf(address, sizeof address, "%sports.txt", place);
	char *text = malloc(MAX_TEXT + 1);
	const int n = text ? update_get(address, (uint8_t *)text, MAX_TEXT) : -1;
	if (n > 0) {
		text[n] = 0;
		char *copy = strdup(text);
		List *fresh = malloc(sizeof *fresh);
		if (copy && fresh && parse(copy, fresh) && (fresh->number > now.number || trial)) {
			mkdir("game:\\loja", 0777);
			if (!trial)
				save_file(SAVED, text, (size_t)n);
			next = fresh;
			fresh = NULL;
			__sync_synchronize();
			swap = true;
		}
		free(fresh);
		free(copy);
	}
	free(text);
	xsdk_log_write("loja: lista %s", n > 0 ? "baixada" : "nao veio, fica a de antes");
	return n > 0;
}

// ---- artes ----

// A pasta leva o número da arte: quando ela muda na lista, a antiga deixa de valer.
static void art_path(const Port *p, const char *file, char *out, size_t size)
{
	snprintf(out, size, "game:\\loja\\%s-%d\\%s", p->id, p->art, file);
}

static bool here(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

static uint8_t look_art(const Port *p)
{
	char path[96];
	art_path(p, "cover.jpg", path, sizeof path);
	const uint8_t cover = here(path) ? HAS_COVER : 0;
	art_path(p, "banner.jpg", path, sizeof path);
	return cover | (here(path) ? HAS_BANNER : 0);
}

static bool fetch_art(const Port *p, bool banner)
{
	char place[200], address[256], path[96];
	find_place(place);
	mkdir("game:\\loja", 0777);
	snprintf(path, sizeof path, "game:\\loja\\%s-%d", p->id, p->art);
	mkdir(path, 0777);
	art_path(p, banner ? "banner.jpg" : "cover.jpg", path, sizeof path);
	snprintf(address, sizeof address, "%sartes/%s%s.jpg", place, p->id, banner ? "" : "_capa");
	uint8_t *data = malloc(MAX_ART);
	const int n = data ? update_get(address, data, MAX_ART) : -1;
	const bool ok = n > 0 && save_file(path, data, (size_t)n);
	free(data);
	return ok;
}

// ---- o que está no console ----

static void full_folder(const Port *p, char *out, size_t size) { snprintf(out, size, DISK "%s", p->folder); }

// Os arquivos da pessoa já estão no lugar? A instalação pode ter posto algo na mesma pasta: isso não conta.
static bool has_own_files(const Port *p, const char *folder)
{
	char names[sizeof p->check], path[256], *save = NULL;
	snprintf(names, sizeof names, "%s", p->check);
	for (char *name = strtok_r(names, "|", &save); name; name = strtok_r(NULL, "|", &save)) {
		// roms\*: qualquer arquivo na pasta; *.iso: qualquer um com esse fim
		char *star = strchr(name, '*');
		if (!star) {
			snprintf(path, sizeof path, "%s\\%s", folder, name);
			if (here(path))
				return true;
			continue;
		}
		const char *ending = star + 1;
		*star = 0;
		snprintf(path, sizeof path, "%s\\%s", folder, name);
		path[strlen(path) - 1] = 0; // sem a \ do fim
		DIR *dir = opendir(path);
		struct dirent *e;
		bool found = false;
		while (dir && !found && (e = readdir(dir)) != NULL) {
			char inside[320];
			snprintf(inside, sizeof inside, "%s%s", name, e->d_name);
			const size_t n = strlen(e->d_name), m = strlen(ending);
			found = e->d_name[0] != '.' && n >= m && !strcasecmp(e->d_name + n - m, ending) && !package_owns(folder, inside);
		}
		if (dir)
			closedir(dir);
		if (found)
			return true;
	}
	return !p->check[0];
}

static void look_at(int i)
{
	const Port *p = &now.ports[i];
	char folder[128], path[256], version[24];
	full_folder(p, folder, sizeof folder);
	const int installed = package_look(folder, version, sizeof version);
	snprintf(path, sizeof path, "%s\\%s", folder, p->program);
	const bool program = here(path);
	states[i] = installed == PACKAGE_BROKEN ? PORT_BROKEN : !program ? PORT_NEW : has_own_files(p, folder) ? PORT_DONE : PORT_LACKS;
	old[i] = installed == PACKAGE_HERE && program && strcmp(version, p->version) != 0;
	by_hand[i] = installed == PACKAGE_NONE && program;
}

static void look_space(void)
{
	float free_gb, total_gb;
	if (system_space(DISK, &free_gb, &total_gb)) {
		disk_total = total_gb;
		disk_free = free_gb;
	}
}

static void look(void)
{
	// o que acabou de instalar ou sair vem primeiro: a tela está esperando por ele
	const int first = port_working();
	if (first >= 0)
		look_at(first);
	for (int i = 0; i < now.count && !work_closing() && !swap; i++) {
		look_at(i);
		if (arts[i] != (HAS_COVER | HAS_BANNER))
			arts[i] = look_art(&now.ports[i]);
	}
	look_space();
	__sync_synchronize();
	looked = true;
}

// A próxima arte pedida pela tela: a imagem larga do item escolhido vem antes das capas em volta dele.
static int next_art(uint8_t tried[PORTS_MAX], uint8_t *which)
{
	for (*which = HAS_BANNER; *which; *which >>= 1)
		for (int i = 0; i < now.count; i++)
			if (wants[i] & ~(arts[i] | tried[i]) & *which)
				return i;
	return -1;
}

// Uma thread só, que dorme enquanto a loja está fechada. now não muda enquanto ela trabalha: a troca espera swap,
// e com swap ligado ela não mexe em nada.
static void *work(void *unused)
{
	(void)unused;
	bool listed = false;
	uint8_t tried[PORTS_MAX] = { 0 };
	int turn = 0;
	bool was = false;
	for (;;) {
		nanosleep(&(struct timespec){ .tv_nsec = 100000000 }, NULL);
		const bool seen = watched;
		if (seen && !was)
			memset(tried, 0, sizeof tried); // abriu a loja de novo: tenta outra vez o que não veio
		if (seen != was)
			turn = 0;
		was = seen;
		uint8_t which;
		if (swap || (!seen && !look_wanted && next_art(tried, &which) < 0))
			continue;
		WORK_SCOPE(ok);
		if (!ok)
			continue;
		if (look_wanted || !looked) {
			look_wanted = false;
			look();
			continue;
		}
		// a pessoa pode estar copiando um arquivo pelo FTP agora mesmo: olha uns poucos por vez, sem parar
		for (int k = 0; k < 6 && seen && now.count; k++, turn++)
			look_at(turn % now.count);
		if (seen && turn % 120 < 6)
			look_space();
		if (!listed && seen) {
			// uma vez por vez que a dash abre
			listed = true;
			fetch_list();
			memset(tried, 0, sizeof tried);
			continue;
		}
		const int i = next_art(tried, &which);
		if (i >= 0) {
			tried[i] |= which;
			if (fetch_art(&now.ports[i], which == HAS_BANNER))
				arts[i] |= which;
		}
		// só o que estiver na tela agora volta a pedir
		memset((void *)wants, 0, sizeof wants);
	}
	return NULL;
}

// ---- para a tela ----

static bool start(void)
{
	static bool started;
	if (started)
		return false;
	started = look_wanted = true;
	load_saved();
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, NULL) == 0)
		pthread_detach(thread);
	pthread_attr_destroy(&attr);
	return true;
}

void ports_start(void) { start(); }

static void next_in_queue(void);

bool ports_frame(bool seen)
{
	watched = seen;
	if (seen && start())
		return true;
	if (!swap || package_busy()) {
		next_in_queue();
		return false;
	}
	now = *next;
	free(next);
	next = NULL;
	memset((void *)states, 0, sizeof states);
	memset((void *)arts, 0, sizeof arts);
	memset((void *)old, 0, sizeof old);
	memset((void *)wants, 0, sizeof wants);
	memset((void *)by_hand, 0, sizeof by_hand);
	look_wanted = true;
	__sync_synchronize();
	swap = false;
	return true;
}

void ports_look(void) { look_wanted = true; }
bool ports_looked(void) { return looked; }
int ports_count(void) { return now.count; }
const Port *port_at(int i) { return &now.ports[i]; }
int port_state(int i) { return states[i]; }
bool port_old(int i) { return old[i]; }
bool port_by_hand(int i) { return by_hand[i]; }

bool port_has_art(int i, bool banner)
{
	const uint8_t which = banner ? HAS_BANNER : HAS_COVER;
	if (!(arts[i] & which))
		wants[i] |= which;
	return arts[i] & which;
}

void port_art(int i, char *out, size_t size) { art_path(&now.ports[i], "loja.xex", out, size); }
void port_program(int i, char *out, size_t size) { snprintf(out, size, DISK "%s\\%s", now.ports[i].folder, now.ports[i].program); }

static void install_now(int i)
{
	const Port *p = &now.ports[i];
	Package job = { .size = p->size, .open_size = p->open_size };
	snprintf(job.url, sizeof job.url, "%s", p->url);
	snprintf(job.sha256, sizeof job.sha256, "%s", p->sha256);
	snprintf(job.title, sizeof job.title, "%s", p->name);
	snprintf(job.version, sizeof job.version, "%s", p->version);
	full_folder(p, job.folder, sizeof job.folder);
	snprintf(job.file, sizeof job.file, "%s", p->file);
	snprintf(job.make, sizeof job.make, "%s", p->make);
	snprintf(job.inside, sizeof job.inside, "%s", p->inside);
	// com as artes na pasta, a biblioteca mostra a capa e o fundo
	if (look_art(p) == (HAS_COVER | HAS_BANNER) && strncasecmp(p->folder, "Content", 7))
		for (int k = 0; k < 2; k++) {
			snprintf(job.extra[k].to, sizeof job.extra[k].to, "%s", k ? "banner.jpg" : "cover.jpg");
			art_path(p, job.extra[k].to, job.extra[k].from, sizeof job.extra[k].from);
		}
	snprintf(working, sizeof working, "%s", p->id);
	package_install(&job);
}

static void remove_now(int i)
{
	char folder[128];
	full_folder(&now.ports[i], folder, sizeof folder);
	snprintf(working, sizeof working, "%s", now.ports[i].id);
	package_remove(folder);
}

static void take_from_queue(int at)
{
	memmove(queue + at, queue + at + 1, (size_t)(--queue_count - at) * sizeof *queue);
}

static void put_in_queue(int at, const char *id, bool leaving, int tries)
{
	if (queue_count == PORTS_MAX)
		return;
	memmove(queue + at + 1, queue + at, (size_t)(queue_count++ - at) * sizeof *queue);
	queue[at] = (Waiting){ .leaving = leaving, .tries = tries };
	snprintf(queue[at].id, sizeof queue[at].id, "%s", id);
}

static void next_in_queue(void)
{
	if (queue_pause > 0)
		queue_pause--;
	if (!queue_count || package_state() != PACKAGE_IDLE || (queue_pause && !queue[0].leaving))
		return;
	const Waiting first = queue[0];
	take_from_queue(0);
	for (int i = 0; i < now.count; i++)
		if (!strcmp(now.ports[i].id, first.id)) {
			working_tries = first.tries;
			if (first.leaving)
				remove_now(i);
			else
				install_now(i);
			return;
		}
}

int port_place(int i)
{
	for (int k = 0; k < queue_count; k++)
		if (!strcmp(queue[k].id, now.ports[i].id))
			return k + 1;
	return 0;
}

bool port_leaving(int i) { return port_place(i) && queue[port_place(i) - 1].leaving; }
int ports_waiting(void) { return queue_count; }

void port_unqueue(int i)
{
	if (port_place(i))
		take_from_queue(port_place(i) - 1);
}

bool port_install(int i)
{
	if (port_working() == i || port_place(i))
		return false;
	put_in_queue(queue_count, now.ports[i].id, false, 0);
	next_in_queue();
	return !port_place(i);
}

bool port_remove(int i)
{
	if (port_working() == i || port_place(i))
		return false;
	int at = 0;
	while (at < queue_count && queue[at].leaving)
		at++;
	put_in_queue(at, now.ports[i].id, true, 0);
	next_in_queue();
	return !port_place(i);
}

bool ports_retry(void)
{
	const int i = port_working();
	// sozinho e na primeira vez, é melhor dizer logo que falhou
	if (i < 0 || !package_try_again() || working_tries + 1 >= TRIES || (!queue_count && !working_tries))
		return false;
	put_in_queue(queue_count, working, false, working_tries + 1);
	queue_pause = RETRY_FRAMES;
	return true;
}

int port_working(void)
{
	for (int i = 0; i < now.count && package_state() != PACKAGE_IDLE; i++)
		if (!strcmp(now.ports[i].id, working))
			return i;
	return -1;
}

bool ports_space(float *free_gb, float *total_gb)
{
	*free_gb = disk_free;
	*total_gb = disk_total;
	return disk_free >= 0 && disk_total > 0;
}
