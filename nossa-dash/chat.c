#include "chat.h"

#include <ctype.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "mbedtls/net_sockets.h"
#include "tls.h"
#include "work.h"
#include "xsdk/log.h"

enum {
	LINES = 200,     // guardadas, de todas as salas juntas
	ROOMS = 64,      // da lista de salas
	JOINED = 6,      // salas abertas ao mesmo tempo, o geral incluído
	PEOPLE = 96,     // pessoas por sala
	FRIENDS = 48,
	BLOCKED = 64,
	VOICES = 16,     // recados da voz ainda não lidos
	OUT = 32,        // linhas esperando para sair
	OUT_BYTES = 512, // o IRC aceita 512 com o \r\n
	IN_BYTES = 8192,
	WAIT_MS = 250,       // leitura: devolve para mandar o que estiver na fila
	SPACING_MS = 700,    // entre duas linhas mandadas, para a rede não derrubar por excesso
	RETRY_S = 15,
	INSIST_S = 600, // sem rede depois de uma conexão que funcionou: quanto tempo insiste
	STACK_BYTES = 256 * 1024,
};

typedef struct {
	char name[CHAT_NAME];
	char people[PEOPLE][CHAT_NICK];
	int count;
	bool names_done; // a lista que chega com o 353 começa do zero
} Joined;

typedef struct {
	char room[CHAT_NAME], key[24];
} RoomKey;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int state = CHAT_OFF;
static volatile bool wanted;
static bool running; // a thread existe
static uint32_t version;
static char error_text[128];
static char host[96], lobby[CHAT_NAME], nick[CHAT_NICK], wanted_nick[CHAT_NICK];
static int port;

static ChatLine lines[LINES];
static int line_first, line_count;
static ChatRoom rooms[ROOMS], rooms_next[ROOMS];
static int room_count, room_next_count;
static Joined joined[JOINED];
static int joined_count;
static RoomKey keys[JOINED + 1]; // senhas das parties, para voltar depois de uma queda; +1 para a que ainda está entrando
static ChatFriend friends[FRIENDS];
static int friend_count;
static char blocked[BLOCKED][CHAT_NICK];
static int blocked_count;
static ChatInvite invite;
static bool has_invite;
static ChatVoice voices[VOICES];
static int voice_first, voice_count;
static bool voice_wanted;
static ChatTalk talks[CHAT_TALKS];
static int talk_count;
static char message_from[CHAT_NICK]; // mensagem privada que a tela ainda não avisou
static char out[OUT][OUT_BYTES];
static int out_first, out_count;
static bool lists_loaded;

static void changed(void) { version++; }

// ---- fila de saída ----

// Só com o lock. Tira \r e \n: uma mensagem nunca vira dois comandos. false: a fila está cheia e a linha não vai sair.
static bool send_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static bool send_line(const char *fmt, ...)
{
	if (out_count == OUT) {
		xsdk_log_write("chat: fila cheia, comando perdido");
		return false;
	}
	char *to = out[(out_first + out_count++) % OUT];
	va_list args;
	va_start(args, fmt);
	vsnprintf(to, OUT_BYTES - 2, fmt, args);
	va_end(args);
	for (char *c = to; *c; c++)
		if (*c == '\r' || *c == '\n')
			*c = ' ';
	return true;
}

// ---- guardar ----

static bool is_room(const char *target) { return target[0] == '#' || target[0] == '&'; }

static int find_talk(const char *who)
{
	for (int i = 0; i < talk_count; i++)
		if (!strcasecmp(talks[i].nick, who))
			return i;
	return -1;
}

static void talk_forget(int at)
{
	if (!strcasecmp(message_from, talks[at].nick))
		message_from[0] = 0;
	memmove(&talks[at], &talks[at + 1], (size_t)(--talk_count - at) * sizeof talks[0]);
}

static void talk_add(const char *who, bool mine)
{
	int at = find_talk(who);
	if (at < 0) {
		// cheio: sai a mais antiga já lida, ou a mais antiga de todas
		if (talk_count == CHAT_TALKS) {
			int old = 0;
			while (old < talk_count && talks[old].unread)
				old++;
			talk_forget(old < talk_count ? old : 0);
		}
		at = talk_count++;
		talks[at] = (ChatTalk){ .unread = 0 };
		snprintf(talks[at].nick, CHAT_NICK, "%s", who);
	}
	if (!mine) {
		talks[at].unread++;
		snprintf(message_from, sizeof message_from, "%s", who);
	}
}

static void add_line(const char *room, const char *from, const char *text, int kind, bool mine)
{
	ChatLine *l;
	if (line_count < LINES)
		l = &lines[(line_first + line_count++) % LINES];
	else {
		l = &lines[line_first];
		line_first = (line_first + 1) % LINES;
	}
	snprintf(l->room, sizeof l->room, "%s", room);
	snprintf(l->from, sizeof l->from, "%s", from);
	snprintf(l->text, sizeof l->text, "%s", text);
	l->kind = (uint8_t)kind;
	l->mine = mine;
	if (room[0] && !is_room(room) && kind != CHAT_NOTE)
		talk_add(room, mine);
	changed();
}

static Joined *joined_of(const char *room)
{
	for (int i = 0; i < joined_count; i++)
		if (!strcasecmp(joined[i].name, room))
			return &joined[i];
	return NULL;
}

static RoomKey *key_of(const char *room)
{
	for (int i = 0; i < JOINED + 1; i++)
		if (keys[i].room[0] && !strcasecmp(keys[i].room, room))
			return &keys[i];
	return NULL;
}

static void key_forget(const char *room)
{
	RoomKey *k = key_of(room);
	if (k)
		k->room[0] = 0;
}

static void key_keep(const char *room, const char *key)
{
	// já dentro da sala, o servidor ignora o JOIN: a senha de um convite velho não troca a que funcionou
	if (joined_of(room))
		return;
	RoomKey *k = key_of(room);
	for (int i = 0; i < JOINED + 1 && !k; i++)
		if (!keys[i].room[0])
			k = &keys[i];
	// sem vaga: sai a de uma sala em que não deu para entrar
	for (int i = 0; i < JOINED + 1 && !k; i++)
		if (!joined_of(keys[i].room))
			k = &keys[i];
	if (!k)
		return;
	snprintf(k->room, sizeof k->room, "%s", room);
	snprintf(k->key, sizeof k->key, "%s", key);
}

static void person_add(Joined *j, const char *who)
{
	for (int i = 0; i < j->count; i++)
		if (!strcasecmp(j->people[i], who))
			return;
	if (j->count < PEOPLE)
		snprintf(j->people[j->count++], CHAT_NICK, "%s", who);
}

static bool person_remove(Joined *j, const char *who)
{
	for (int i = 0; i < j->count; i++)
		if (!strcasecmp(j->people[i], who)) {
			memmove(&j->people[i], &j->people[i + 1], (size_t)(--j->count - i) * CHAT_NICK);
			return true;
		}
	return false;
}

static int find_nick(char (*list)[CHAT_NICK], int n, const char *who)
{
	for (int i = 0; i < n; i++)
		if (!strcasecmp(list[i], who))
			return i;
	return -1;
}

// ---- amigos e bloqueados ----

static void load_names(const char *path, char (*list)[CHAT_NICK], int max, int *n)
{
	*n = 0;
	FILE *f = fopen(path, "rb");
	if (!f)
		return;
	char line[64];
	while (*n < max && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n ")] = 0;
		if (line[0])
			snprintf(list[(*n)++], CHAT_NICK, "%s", line);
	}
	fclose(f);
}

static void save_names(const char *path, char (*list)[CHAT_NICK], int n)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return;
	for (int i = 0; i < n; i++)
		fprintf(f, "%s\n", list[i]);
	fclose(f);
}

static void load_lists(void)
{
	if (lists_loaded)
		return;
	lists_loaded = true;
	char names[FRIENDS][CHAT_NICK];
	int n;
	load_names("game:\\amigos.txt", names, FRIENDS, &n);
	friend_count = 0;
	for (int i = 0; i < n; i++) {
		friends[friend_count] = (ChatFriend){ .online = false };
		snprintf(friends[friend_count++].nick, CHAT_NICK, "%s", names[i]);
	}
	load_names("game:\\bloqueados.txt", blocked, BLOCKED, &blocked_count);
}

static void save_friends(void)
{
	char names[FRIENDS][CHAT_NICK];
	for (int i = 0; i < friend_count; i++)
		snprintf(names[i], CHAT_NICK, "%s", friends[i].nick);
	save_names("game:\\amigos.txt", names, friend_count);
}

static void set_online(const char *who, bool online)
{
	for (int i = 0; i < friend_count; i++)
		if (!strcasecmp(friends[i].nick, who))
			friends[i].online = online;
}

// Pede os avisos de todos os amigos em poucas linhas: uma por amigo enchia a fila e segurava o resto por meio minuto.
static void monitor_friends(void)
{
	char list[400];
	size_t n = 0;
	for (int i = 0; i < friend_count; i++) {
		if (n && n + 1 + strlen(friends[i].nick) >= sizeof list) {
			send_line("MONITOR + %s", list);
			n = 0;
		}
		n += (size_t)snprintf(list + n, sizeof list - n, "%s%s", n ? "," : "", friends[i].nick);
	}
	if (n)
		send_line("MONITOR + %s", list);
}

// ---- texto que chega ----

// Tira as cores e negritos do IRC (\x02, \x03NN,NN, \x0F, \x16, \x1D, \x1E, \x1F) e outros controles.
static void plain(char *s)
{
	char *to = s;
	for (const char *from = s; *from;) {
		const unsigned char c = (unsigned char)*from;
		if (c == 3) {
			from++;
			for (int i = 0; i < 2 && isdigit((unsigned char)*from); i++)
				from++;
			if (*from == ',' && isdigit((unsigned char)from[1])) {
				from++;
				for (int i = 0; i < 2 && isdigit((unsigned char)*from); i++)
					from++;
			}
		} else if (c < 32) {
			from++;
		} else {
			*to++ = *from++;
		}
	}
	*to = 0;
}

// "apelido!usuario@maquina" vira "apelido"
static void nick_of(const char *prefix, char out_nick[CHAT_NICK])
{
	const size_t n = strcspn(prefix, "!@");
	snprintf(out_nick, CHAT_NICK, "%.*s", (int)(n < CHAT_NICK ? n : CHAT_NICK - 1), prefix);
}

static bool is_me(const char *who) { return !strcasecmp(who, nick); }

static void got_message(const char *from, const char *target, char *text, bool notice)
{
	if (find_nick(blocked, blocked_count, from) >= 0)
		return;
	const char *room = is_room(target) ? target : from;
	const size_t n = strlen(text);
	if (text[0] == 1) { // CTCP
		if (n > 1 && text[n - 1] == 1)
			text[n - 1] = 0;
		text++;
		if (!strncmp(text, "ACTION ", 7)) {
			plain(text + 7);
			add_line(room, from, text + 7, CHAT_ME, false);
		} else if (!strncmp(text, "NDPARTY ", 8) && !is_room(target)) {
			ChatInvite in = { 0 };
			snprintf(in.from, sizeof in.from, "%s", from);
			if (sscanf(text + 8, "%47s %23s", in.room, in.key) >= 1 && is_room(in.room)) {
				invite = in;
				has_invite = true;
				changed();
			}
		} else if (!strncmp(text, "NDVOZ ", 6)) {
			if (voice_wanted && voice_count < VOICES) {
				ChatVoice *v = &voices[(voice_first + voice_count++) % VOICES];
				snprintf(v->from, sizeof v->from, "%s", from);
				snprintf(v->room, sizeof v->room, "%s", is_room(target) ? target : "");
				snprintf(v->text, sizeof v->text, "%s", text + 6);
			}
		} else if (!strncmp(text, "VERSION", 7) && !notice) {
			send_line("NOTICE %s :\001VERSION Nossa Dash (Xbox 360)\001", from);
		} else if (!strncmp(text, "PING", 4) && !notice) {
			send_line("NOTICE %s :\001%s\001", from, text);
		}
		return;
	}
	plain(text);
	// avisos do servidor e dos serviços vão para o geral, para não abrir uma conversa com cada robô
	if (notice && (!from[0] || strchr(from, '.') || !strcasecmp(from, "NickServ") || !strcasecmp(from, "ChanServ")))
		room = lobby;
	add_line(room, from, text, notice ? CHAT_NOTE : CHAT_SAID, false);
}

static void got_line(char *line)
{
	char prefix[128] = "", from[CHAT_NICK] = "";
	if (line[0] == ':') {
		const size_t n = strcspn(line, " ");
		snprintf(prefix, sizeof prefix, "%.*s", (int)(n < sizeof prefix ? n - 1 : sizeof prefix - 1), line + 1);
		nick_of(prefix, from);
		line += n;
		line += strspn(line, " ");
	}
	// comando e até 15 parâmetros; o último pode ter espaços (depois de " :")
	char *param[16];
	int count = 0;
	char *command = line;
	line += strcspn(line, " ");
	if (*line)
		*line++ = 0;
	while (*line && count < 16) {
		line += strspn(line, " ");
		if (*line == ':') {
			param[count++] = line + 1;
			break;
		}
		param[count++] = line;
		line += strcspn(line, " ");
		if (*line)
			*line++ = 0;
	}
	for (int i = count; i < 16; i++)
		param[i] = "";

	if (!strcmp(command, "PING")) {
		send_line("PONG :%s", param[0]);
	} else if (!strcmp(command, "001")) {
		snprintf(nick, sizeof nick, "%s", param[0]);
		state = CHAT_ON;
		error_text[0] = 0;
		send_line("JOIN %s", lobby);
		for (int i = 0; i < joined_count; i++) {
			if (!strcasecmp(joined[i].name, lobby))
				continue;
			const RoomKey *k = key_of(joined[i].name);
			if (k) {
				// se todos caíram, a party nasce de novo sem senha: fecha outra vez (quem não é operador só ouve um não)
				send_line("JOIN %s %s", k->room, k->key);
				send_line("MODE %s +sk %s", k->room, k->key);
			} else {
				send_line("JOIN %s", joined[i].name);
			}
		}
		joined_count = 0;
		monitor_friends();
		send_line("LIST %s*", lobby);
		changed();
	} else if (!strcmp(command, "433") || !strcmp(command, "432")) {
		// apelido em uso ou não aceito: tenta outro com número no fim
		if (state == CHAT_CONNECTING) {
			char base[16];
			snprintf(base, sizeof base, "%.12s", !strcmp(command, "432") ? "Jogador" : wanted_nick);
			snprintf(nick, sizeof nick, "%s%d", base, 10 + rand() % 990);
			send_line("NICK %s", nick);
		}
	} else if (!strcmp(command, "JOIN")) {
		const char *room = param[0];
		if (is_me(from)) {
			if (!joined_of(room) && joined_count < JOINED) {
				Joined *j = &joined[joined_count++];
				memset(j, 0, sizeof *j);
				snprintf(j->name, sizeof j->name, "%s", room);
			}
		} else if (joined_of(room)) {
			person_add(joined_of(room), from);
		}
		changed();
	} else if (!strcmp(command, "PART") || !strcmp(command, "KICK")) {
		const char *room = param[0], *who = !strcmp(command, "KICK") ? param[1] : from;
		Joined *j = joined_of(room);
		if (j && is_me(who)) {
			if (!strcmp(command, "KICK"))
				add_line(lobby, "", "Você foi tirado de uma sala", CHAT_NOTE, false);
			key_forget(room);
			*j = joined[--joined_count];
		} else if (j) {
			person_remove(j, who);
		}
		changed();
	} else if (!strcmp(command, "QUIT")) {
		for (int i = 0; i < joined_count; i++)
			person_remove(&joined[i], from);
		changed();
	} else if (!strcmp(command, "NICK")) {
		if (is_me(from))
			snprintf(nick, sizeof nick, "%s", param[0]);
		for (int i = 0; i < joined_count; i++)
			if (person_remove(&joined[i], from))
				person_add(&joined[i], param[0]);
		changed();
	} else if (!strcmp(command, "353")) {
		// "eu = #sala :@fulano +ciclano beltrano"
		Joined *j = joined_of(param[2]);
		if (j) {
			if (j->names_done) {
				j->count = 0;
				j->names_done = false;
			}
			for (char *who = strtok(param[3], " "); who; who = strtok(NULL, " ")) {
				who += strspn(who, "@+%&~");
				char clean[CHAT_NICK];
				nick_of(who, clean);
				if (clean[0])
					person_add(j, clean);
			}
		}
	} else if (!strcmp(command, "366")) {
		Joined *j = joined_of(param[1]);
		if (j)
			j->names_done = true;
		changed();
	} else if (!strcmp(command, "322")) {
		// "eu #sala 5 :assunto"
		const size_t base = strlen(lobby);
		if (room_next_count < ROOMS && !strncasecmp(param[1], lobby, base) && (!param[1][base] || param[1][base] == '-')) {
			ChatRoom *r = &rooms_next[room_next_count++];
			snprintf(r->name, sizeof r->name, "%s", param[1]);
			plain(param[3]);
			// o Libera põe "[+modos]" na frente do assunto
			const char *topic = param[3];
			if (topic[0] == '[' && strchr(topic, ']'))
				topic = strchr(topic, ']') + 1 + (strchr(topic, ']')[1] == ' ');
			snprintf(r->topic, sizeof r->topic, "%s", topic);
			r->people = atoi(param[2]);
		}
	} else if (!strcmp(command, "323")) {
		memcpy(rooms, rooms_next, sizeof rooms);
		room_count = room_next_count;
		room_next_count = 0;
		changed();
	} else if (!strcmp(command, "332")) {
		plain(param[2]);
		if (param[2][0]) {
			char note[CHAT_TEXT];
			snprintf(note, sizeof note, "Assunto: %s", param[2]);
			add_line(param[1], "", note, CHAT_NOTE, false);
		}
	} else if (!strcmp(command, "TOPIC")) {
		plain(param[1]);
		char note[CHAT_TEXT];
		snprintf(note, sizeof note, "%s mudou o assunto: %s", from, param[1]);
		add_line(param[0], "", note, CHAT_NOTE, false);
	} else if (!strcmp(command, "PRIVMSG") || !strcmp(command, "NOTICE")) {
		got_message(from, param[0], param[1], command[0] == 'N');
	} else if (!strcmp(command, "730") || !strcmp(command, "731")) {
		for (char *who = strtok(param[1], ","); who; who = strtok(NULL, ",")) {
			char clean[CHAT_NICK];
			nick_of(who, clean);
			set_online(clean, command[2] == '0');
		}
		changed();
	} else if (!strcmp(command, "401")) {
		if (!is_room(param[1]))
			add_line(param[1], "", "Não está no chat agora: a mensagem não chegou", CHAT_NOTE, false);
	} else if (!strcmp(command, "ERROR")) {
		snprintf(error_text, sizeof error_text, "A rede fechou a conexão: %.90s", param[0]);
	} else if (!strcmp(command, "471") || !strcmp(command, "473") || !strcmp(command, "474") || !strcmp(command, "475")
		|| !strcmp(command, "477") || !strcmp(command, "404")) {
		// não deu para entrar ou falar numa sala
		char note[CHAT_TEXT];
		const char *why = !strcmp(command, "471") ? "a sala está cheia"
			: !strcmp(command, "473")		  ? "a sala só aceita convidados"
			: !strcmp(command, "474")		  ? "você foi banido dela"
			: !strcmp(command, "475")		  ? "a senha não confere"
			: !strcmp(command, "477")		  ? "ela pede um apelido registrado"
											  : "ela não aceita mensagens suas agora";
		snprintf(note, sizeof note, "Não deu para usar %s: %s", param[1], why);
		add_line(lobby, "", note, CHAT_NOTE, false);
	} else if (!strcmp(command, "465") || !strcmp(command, "466")) {
		snprintf(error_text, sizeof error_text, "A rede não aceitou esta conexão");
	}
}

// ---- conexão ----

static void make_nick(const char *name, char to[CHAT_NICK])
{
	// letras, números e _ - ; começa com letra; até 15
	int n = 0;
	for (const unsigned char *c = (const unsigned char *)name; *c && n < 15; c++) {
		if (isalnum(*c) || *c == '_' || *c == '-')
			to[n++] = (char)*c;
		else if (*c == ' ' && n && to[n - 1] != '_')
			to[n++] = '_';
	}
	to[n] = 0;
	if (!n || !isalpha((unsigned char)to[0]))
		snprintf(to, CHAT_NICK, "Jogador%d", 100 + rand() % 900);
}

static bool flush(mbedtls_ssl_context *ssl, struct timespec *last)
{
	for (;;) {
		char line[OUT_BYTES];
		pthread_mutex_lock(&lock);
		if (!out_count) {
			pthread_mutex_unlock(&lock);
			return true;
		}
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		const long ms = (now.tv_sec - last->tv_sec) * 1000 + (now.tv_nsec - last->tv_nsec) / 1000000;
		if (ms < SPACING_MS) {
			pthread_mutex_unlock(&lock);
			return true;
		}
		snprintf(line, sizeof line, "%s\r\n", out[out_first]);
		out_first = (out_first + 1) % OUT;
		out_count--;
		pthread_mutex_unlock(&lock);
		*last = now;
		const size_t length = strlen(line);
		for (size_t sent = 0; sent < length;) {
			const int code = mbedtls_ssl_write(ssl, (const unsigned char *)line + sent, length - sent);
			if (tls_again(code))
				continue;
			if (code <= 0)
				return false;
			sent += (size_t)code;
		}
	}
}

// Uma conexão, do começo ao fim. Devolve quando cai ou quando mandam parar; false: nem chegou ao servidor.
static bool session(TlsBase *base, char *in)
{
	char port_text[8];
	snprintf(port_text, sizeof port_text, "%d", port);
	bool reached = false;
	mbedtls_net_context net;
	mbedtls_ssl_context ssl;
	mbedtls_net_init(&net);
	mbedtls_ssl_init(&ssl);
	int code = mbedtls_net_connect(&net, host, port_text, MBEDTLS_NET_PROTO_TCP);
	if (code) {
		snprintf(error_text, sizeof error_text, "Sem conexão com %s. Confira a rede.", host);
		goto end;
	}
	if (mbedtls_ssl_setup(&ssl, &base->conf) || mbedtls_ssl_set_hostname(&ssl, host))
		goto end;
	mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
	// cada leitura espera WAIT_MS; desiste em 20 s ou quando mandam parar
	const time_t began = time(NULL);
	do
		code = mbedtls_ssl_handshake(&ssl);
	while ((tls_again(code) || code == MBEDTLS_ERR_SSL_TIMEOUT) && wanted && !work_closing() && time(NULL) - began < 20);
	if (code) {
		xsdk_log_write("chat: %s: -0x%04X", host, (unsigned)-code);
		snprintf(error_text, sizeof error_text, code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
			? "A conexão com o chat não passou na conferência de segurança" : "Não deu para conectar ao chat");
		goto end;
	}
	reached = true;
	pthread_mutex_lock(&lock);
	out_count = 0;
	send_line("CAP REQ :multi-prefix");
	send_line("CAP END");
	send_line("NICK %s", nick);
	send_line("USER nossadash 0 * :Nossa Dash (Xbox 360)");
	pthread_mutex_unlock(&lock);

	struct timespec last = { 0 };
	size_t have = 0;
	time_t quiet_since = time(NULL);
	bool pinged = false;
	while (wanted && !work_closing()) {
		if (!flush(&ssl, &last))
			break;
		code = mbedtls_ssl_read(&ssl, (unsigned char *)in + have, IN_BYTES - 1 - have);
		if (code == MBEDTLS_ERR_SSL_TIMEOUT || tls_again(code)) {
			// sem nada há muito tempo: pergunta se a conexão ainda está viva
			const time_t now = time(NULL);
			if (now - quiet_since > 120 && !pinged) {
				pthread_mutex_lock(&lock);
				send_line("PING :nossadash");
				pthread_mutex_unlock(&lock);
				pinged = true;
			} else if (now - quiet_since > 240) {
				snprintf(error_text, sizeof error_text, "A conexão com o chat caiu");
				break;
			}
			continue;
		}
		if (code <= 0) {
			if (!error_text[0])
				snprintf(error_text, sizeof error_text, "A conexão com o chat caiu");
			break;
		}
		quiet_since = time(NULL);
		pinged = false;
		have += (size_t)code;
		in[have] = 0;
		char *start = in, *end;
		pthread_mutex_lock(&lock);
		while ((end = strstr(start, "\r\n")) != NULL || (end = strchr(start, '\n')) != NULL) {
			const bool crlf = end[0] == '\r';
			*end = 0;
			if (*start)
				got_line(start);
			start = end + (crlf ? 2 : 1);
		}
		pthread_mutex_unlock(&lock);
		have -= (size_t)(start - in);
		memmove(in, start, have);
		if (have >= IN_BYTES - 1) // uma linha que nunca acaba
			have = 0;
	}
	if (!wanted || work_closing()) {
		pthread_mutex_lock(&lock);
		out_count = 0;
		send_line("QUIT :Saiu da Nossa Dash");
		pthread_mutex_unlock(&lock);
		last = (struct timespec){ 0 };
		flush(&ssl, &last);
		mbedtls_ssl_close_notify(&ssl);
	}
end:
	mbedtls_ssl_free(&ssl);
	mbedtls_net_free(&net);
	return reached;
}

static void *work(void *unused)
{
	(void)unused;
	WORK_SCOPE(ok);
	TlsBase *base = calloc(1, sizeof *base);
	char *in = malloc(IN_BYTES);
	int tries = 0;
	time_t worked = 0; // quando caiu a última conexão que durou
	if (ok && base && in && tls_base_open(base, WAIT_MS)) {
		while (wanted && !work_closing()) {
			error_text[0] = 0;
			state = CHAT_CONNECTING;
			changed();
			const time_t began = time(NULL);
			const bool reached = session(base, in);
			if (!wanted || work_closing())
				break;
			// caiu depois de funcionar um tempo: tenta de novo sozinho, e sem rede insiste por INSIST_S, para não perder
			// as salas; caindo logo ou nunca tendo funcionado, desiste depois de três
			const time_t now = time(NULL);
			if (reached && now - began > 60) {
				tries = 0;
				worked = now;
			}
			if ((reached || !worked || now - worked > INSIST_S) && ++tries >= 3)
				break;
			state = CHAT_FAILED;
			changed();
			for (int i = 0; i < RETRY_S * 4 && wanted && !work_closing(); i++)
				nanosleep(&(struct timespec){ .tv_nsec = 250000000 }, NULL);
		}
	} else if (!error_text[0]) {
		snprintf(error_text, sizeof error_text, "Faltou memória para o chat");
	}
	if (base)
		tls_base_close(base);
	free(base);
	free(in);
	pthread_mutex_lock(&lock);
	state = wanted && error_text[0] ? CHAT_FAILED : CHAT_OFF;
	wanted = false;
	running = false;
	joined_count = 0;
	memset(keys, 0, sizeof keys);
	for (int i = 0; i < friend_count; i++)
		friends[i].online = false;
	changed();
	pthread_mutex_unlock(&lock);
	return NULL;
}

// ---- para a tela ----

void chat_start(const char *to_host, int to_port, const char *name, const char *room)
{
	pthread_mutex_lock(&lock);
	load_lists();
	if (running) {
		pthread_mutex_unlock(&lock);
		return;
	}
	srand((unsigned)time(NULL));
	snprintf(host, sizeof host, "%s", to_host);
	snprintf(lobby, sizeof lobby, "%s", room);
	port = to_port;
	make_nick(name, wanted_nick);
	snprintf(nick, sizeof nick, "%s", wanted_nick);
	wanted = true;
	running = true;
	state = CHAT_CONNECTING;
	error_text[0] = 0;
	changed();
	pthread_mutex_unlock(&lock);
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, NULL) == 0) {
		pthread_detach(thread);
	} else {
		pthread_mutex_lock(&lock);
		running = wanted = false;
		state = CHAT_FAILED;
		snprintf(error_text, sizeof error_text, "Faltou memória para o chat");
		pthread_mutex_unlock(&lock);
	}
	pthread_attr_destroy(&attr);
}

void chat_stop(void) { wanted = false; }
int chat_state(void) { return state; }
const char *chat_error(void) { return error_text; }
const char *chat_nick(void) { return nick; }
const char *chat_lobby(void) { return lobby; }
uint32_t chat_version(void) { return version; }

void chat_join(const char *room, const char *key)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON && is_room(room) && !strpbrk(room, " ,")) {
		if (key && key[0])
			key_keep(room, key);
		send_line(key && key[0] ? "JOIN %s %s" : "JOIN %s%s", room, key ? key : "");
	}
	pthread_mutex_unlock(&lock);
}

void chat_part(const char *room)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON && strcasecmp(room, lobby))
		send_line("PART %s", room);
	pthread_mutex_unlock(&lock);
}

void chat_say(const char *target, const char *text)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON && target[0] && text[0]) {
		if (send_line("PRIVMSG %s :%.400s", target, text))
			add_line(target, nick, text, CHAT_SAID, true);
		else
			add_line(target, "", "Mensagem não enviada: espere uns segundos e mande de novo", CHAT_NOTE, false);
	}
	pthread_mutex_unlock(&lock);
}

void chat_topic(const char *room, const char *topic)
{
	pthread_mutex_lock(&lock);
	// sala nova: o Libera cria com +s (secreta), que some do LIST; quem cria tira, numa sala que já existe não muda nada
	if (state == CHAT_ON) {
		send_line("MODE %s -s", room);
		send_line("TOPIC %s :%.300s", room, topic);
	}
	pthread_mutex_unlock(&lock);
}

void chat_list_rooms(void)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON)
		send_line("LIST %s*", lobby);
	pthread_mutex_unlock(&lock);
}

void chat_party(const char *room, const char *key)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON) {
		// quem cria fica como operador: fecha com senha e some da lista de salas
		key_keep(room, key);
		send_line("JOIN %s %s", room, key);
		send_line("MODE %s +sk %s", room, key);
		send_line("TOPIC %s :Party de %s", room, nick);
	}
	pthread_mutex_unlock(&lock);
}

void chat_invite(const char *who, const char *room, const char *key)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON) {
		send_line("PRIVMSG %s :\001NDPARTY %s %s\001", who, room, key);
		char note[CHAT_TEXT];
		snprintf(note, sizeof note, "Convite para a party mandado para %s", who);
		add_line(room, "", note, CHAT_NOTE, false);
	}
	pthread_mutex_unlock(&lock);
}

int chat_lines(const char *room, ChatLine *to, int max)
{
	int n = 0;
	pthread_mutex_lock(&lock);
	// de trás para a frente até encher, depois vira
	for (int i = line_count - 1; i >= 0 && n < max; i--) {
		const ChatLine *l = &lines[(line_first + i) % LINES];
		if (!room || !strcasecmp(l->room, room))
			to[n++] = *l;
	}
	pthread_mutex_unlock(&lock);
	for (int i = 0; i < n / 2; i++) {
		const ChatLine t = to[i];
		to[i] = to[n - 1 - i];
		to[n - 1 - i] = t;
	}
	return n;
}

int chat_rooms(ChatRoom *to, int max)
{
	pthread_mutex_lock(&lock);
	const int n = room_count < max ? room_count : max;
	memcpy(to, rooms, (size_t)n * sizeof *to);
	pthread_mutex_unlock(&lock);
	return n;
}

int chat_people(const char *room, char (*to)[CHAT_NICK], int max)
{
	int n = 0;
	pthread_mutex_lock(&lock);
	const Joined *j = joined_of(room);
	if (j)
		for (; n < j->count && n < max; n++)
			memcpy(to[n], j->people[n], CHAT_NICK);
	pthread_mutex_unlock(&lock);
	return n;
}

int chat_joined(char (*to)[CHAT_NAME], int max)
{
	pthread_mutex_lock(&lock);
	int n = 0;
	for (; n < joined_count && n < max; n++)
		memcpy(to[n], joined[n].name, CHAT_NAME);
	pthread_mutex_unlock(&lock);
	return n;
}

bool chat_take_invite(ChatInvite *to)
{
	pthread_mutex_lock(&lock);
	const bool had = has_invite;
	if (had)
		*to = invite;
	has_invite = false;
	pthread_mutex_unlock(&lock);
	return had;
}

void chat_listen_voice(bool on)
{
	pthread_mutex_lock(&lock);
	voice_wanted = on;
	voice_count = 0;
	pthread_mutex_unlock(&lock);
}

bool chat_take_voice(ChatVoice *to)
{
	pthread_mutex_lock(&lock);
	const bool had = voice_count > 0;
	if (had) {
		*to = voices[voice_first];
		voice_first = (voice_first + 1) % VOICES;
		voice_count--;
	}
	pthread_mutex_unlock(&lock);
	return had;
}

void chat_voice(const char *target, const char *text)
{
	pthread_mutex_lock(&lock);
	if (state == CHAT_ON)
		send_line("PRIVMSG %s :\001NDVOZ %s\001", target, text);
	pthread_mutex_unlock(&lock);
}

int chat_talks(ChatTalk *to, int max)
{
	pthread_mutex_lock(&lock);
	const int n = talk_count < max ? talk_count : max;
	memcpy(to, talks, (size_t)n * sizeof *to);
	pthread_mutex_unlock(&lock);
	return n;
}

void chat_seen(const char *who)
{
	pthread_mutex_lock(&lock);
	const int at = find_talk(who);
	if (at >= 0)
		talks[at].unread = 0;
	if (!strcasecmp(message_from, who))
		message_from[0] = 0;
	pthread_mutex_unlock(&lock);
}

bool chat_take_message(char to[CHAT_NICK])
{
	pthread_mutex_lock(&lock);
	const bool had = message_from[0];
	if (had)
		memcpy(to, message_from, CHAT_NICK);
	message_from[0] = 0;
	pthread_mutex_unlock(&lock);
	return had;
}

int chat_friends(ChatFriend *to, int max)
{
	pthread_mutex_lock(&lock);
	load_lists();
	const int n = friend_count < max ? friend_count : max;
	memcpy(to, friends, (size_t)n * sizeof *to);
	pthread_mutex_unlock(&lock);
	return n;
}

bool chat_is_friend(const char *who)
{
	pthread_mutex_lock(&lock);
	load_lists();
	bool found = false;
	for (int i = 0; i < friend_count && !found; i++)
		found = !strcasecmp(friends[i].nick, who);
	pthread_mutex_unlock(&lock);
	return found;
}

void chat_friend(const char *who, bool add)
{
	pthread_mutex_lock(&lock);
	load_lists();
	int at = -1;
	for (int i = 0; i < friend_count; i++)
		if (!strcasecmp(friends[i].nick, who))
			at = i;
	if (add && at < 0 && friend_count < FRIENDS && who[0]) {
		friends[friend_count] = (ChatFriend){ .online = false };
		snprintf(friends[friend_count++].nick, CHAT_NICK, "%s", who);
		if (state == CHAT_ON)
			send_line("MONITOR + %s", who);
	} else if (!add && at >= 0) {
		memmove(&friends[at], &friends[at + 1], (size_t)(--friend_count - at) * sizeof friends[0]);
		if (state == CHAT_ON)
			send_line("MONITOR - %s", who);
	}
	save_friends();
	changed();
	pthread_mutex_unlock(&lock);
}

bool chat_is_blocked(const char *who)
{
	pthread_mutex_lock(&lock);
	load_lists();
	const bool found = find_nick(blocked, blocked_count, who) >= 0;
	pthread_mutex_unlock(&lock);
	return found;
}

void chat_block(const char *who, bool block)
{
	pthread_mutex_lock(&lock);
	load_lists();
	const int at = find_nick(blocked, blocked_count, who);
	if (block && at < 0 && blocked_count < BLOCKED && who[0])
		snprintf(blocked[blocked_count++], CHAT_NICK, "%s", who);
	else if (!block && at >= 0)
		memmove(&blocked[at], &blocked[at + 1], (size_t)(--blocked_count - at) * CHAT_NICK);
	const int talk = find_talk(who);
	if (block && talk >= 0)
		talk_forget(talk);
	save_names("game:\\bloqueados.txt", blocked, blocked_count);
	changed();
	pthread_mutex_unlock(&lock);
}
