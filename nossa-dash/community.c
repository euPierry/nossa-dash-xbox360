#include "community.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "update.h"
#include "work.h"
#include "xsdk/log.h"

#define ADDRESS "https://raw.githubusercontent.com/euPierry/nossa-dash-xbox360/main/comunidade.txt"
#define SAVED "game:\\comunidade.txt"

enum { MAX_BYTES = 64 * 1024, STACK_BYTES = 256 * 1024 };

typedef struct {
	CommunityEntry entries[COMMUNITY_MAX];
	int count;
	CommunityChat chat;
} List;

// now: o que a tela usa, mexido só na thread da tela. next: o que a thread de download montou.
static List now, next;
static volatile bool busy, ready, fresh, fresh_next;
static bool read_once;

static void defaults(List *l)
{
	memset(l, 0, sizeof *l);
	snprintf(l->chat.host, sizeof l->chat.host, "irc.libera.chat");
	snprintf(l->chat.lobby, sizeof l->chat.lobby, "#nossadash");
	l->chat.port = 6697;
}

// Formato: blocos que começam com [servidor] ou [chat], uma linha "chave valor" por campo, # para comentário.
static bool parse(char *text, List *l)
{
	defaults(l);
	CommunityEntry *e = NULL;
	bool in_chat = false, any = false;
	for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
		line[strcspn(line, "\r")] = 0;
		line += strspn(line, " \t");
		if (!line[0] || line[0] == '#')
			continue;
		if (line[0] == '[') {
			any = true;
			in_chat = !strncasecmp(line, "[chat]", 6);
			e = !in_chat && l->count < COMMUNITY_MAX ? &l->entries[l->count++] : NULL;
			if (e)
				memset(e, 0, sizeof *e);
			continue;
		}
		const size_t key_bytes = strcspn(line, " \t");
		char *value = line + key_bytes;
		value += strspn(value, " \t");
		line[key_bytes] = 0;
		if (in_chat) {
			if (!strcasecmp(line, "rede"))
				snprintf(l->chat.host, sizeof l->chat.host, "%s", value);
			else if (!strcasecmp(line, "porta") && atoi(value) > 0 && atoi(value) < 65536)
				l->chat.port = atoi(value);
			else if (!strcasecmp(line, "canal") && value[0] == '#' && !strpbrk(value, " ,"))
				snprintf(l->chat.lobby, sizeof l->chat.lobby, "%s", value);
		} else if (e) {
			char *to = !strcasecmp(line, "nome") ? e->name
				: !strcasecmp(line, "tipo")		  ? e->kind
				: !strcasecmp(line, "descricao")  ? e->about
				: !strcasecmp(line, "site")		  ? e->site
				: !strcasecmp(line, "discord")	  ? e->discord
				: !strcasecmp(line, "jogos")	  ? e->games
												  : NULL;
			const size_t room = to == e->name ? sizeof e->name : to == e->kind ? sizeof e->kind : to == e->about ? sizeof e->about
				: to == e->games ? sizeof e->games : sizeof e->site;
			if (to)
				snprintf(to, room, "%s", value);
		}
	}
	// bloco sem nome não aparece
	int kept = 0;
	for (int i = 0; i < l->count; i++)
		if (l->entries[i].name[0])
			l->entries[kept++] = l->entries[i];
	l->count = kept;
	return any;
}

static char *read_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	char *text = malloc(MAX_BYTES + 1);
	const size_t n = text ? fread(text, 1, MAX_BYTES, f) : 0;
	fclose(f);
	if (text)
		text[n] = 0;
	*size = n;
	return text;
}

static void *work(void *unused)
{
	(void)unused;
	WORK_SCOPE(ok);
	char *text = ok ? malloc(MAX_BYTES + 1) : NULL;
	const int n = text ? update_get(ADDRESS, (uint8_t *)text, MAX_BYTES) : -1;
	if (n > 0) {
		text[n] = 0;
		char *copy = malloc((size_t)n + 1);
		if (copy) {
			memcpy(copy, text, (size_t)n + 1);
			if (parse(copy, &next)) {
				FILE *f = fopen(SAVED, "wb");
				if (f) {
					fwrite(text, 1, (size_t)n, f);
					fclose(f);
				}
				fresh_next = true;
				__sync_synchronize();
				ready = true;
			}
			free(copy);
		}
	} else {
		xsdk_log_write("comunidade: nao deu para baixar a lista");
	}
	free(text);
	__sync_synchronize();
	busy = false;
	return NULL;
}

void community_load(void)
{
	if (!read_once) {
		read_once = true;
		defaults(&now);
		size_t size;
		char *text = read_file(SAVED, &size);
		if (text) {
			parse(text, &now);
			free(text);
		}
	}
	if (busy || ready)
		return;
	busy = true;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, NULL) == 0)
		pthread_detach(thread);
	else
		busy = false;
	pthread_attr_destroy(&attr);
}

bool community_changed(void)
{
	if (!ready)
		return false;
	__sync_synchronize();
	now = next;
	fresh = fresh_next;
	ready = false;
	return true;
}

bool community_busy(void) { return busy; }
bool community_fresh(void) { return fresh; }

int community_entries(const CommunityEntry **list)
{
	*list = now.entries;
	return now.count;
}

const CommunityChat *community_chat(void) { return &now.chat; }
