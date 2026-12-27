#include "voice.h"

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "headset.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/gcm.h"
#include "sound.h"
#include "work.h"
#include "xsdk/log.h"
#include "xsdk/net.h"

// Servidores públicos de STUN: dizem com que endereço este console aparece na internet. Nenhum som passa por eles.
#ifndef VOICE_STUN
#define VOICE_STUN { "stun.cloudflare.com", "3478" }, { "stun.l.google.com", "19302" }
#endif
static const char *const stun_hosts[2][2] = { VOICE_STUN };

enum {
	ID = 8, KEY = 16, TAG = 16,
	HEAD = 4 + ID + 4, // "NDV1", quem manda, número do pacote
	MAX_PLAIN = 256,
	MAX_PACKET = HEAD + MAX_PLAIN + TAG,
	STUN_MS = 4000,
	HELLO_MS = 500,     // também mantém aberta a passagem no roteador
	QUIET_MS = 6000,    // sem ouvir alguém por isso: a ligação caiu
	OFFER_MS = 3000,    // entre duas ofertas para a mesma pessoa
	RETRY_MS = 15000,   // não ligou: oferece de novo
	LOST_ROOM_MS = 20000,
	STACK_BYTES = 256 * 1024,
};
enum { P_HELLO = 1, P_SOUND, P_BYE };

typedef struct sockaddr_in Address;

typedef struct {
	bool used, keyed;
	char nick[CHAT_NICK];
	uint8_t id[ID], key[KEY];
	mbedtls_gcm_context gcm;
	Address tries[2]; // na internet e na rede de casa
	int try_count;
	Address at; // de onde chegou o último pacote verdadeiro
	bool reached, hears_me, muted;
	int64_t heard, offered, spoke;
	uint32_t newest;
	uint64_t seen; // os 64 números antes de newest
	SoundQueue queue;
} Peer;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int state = VOICE_OFF;
static volatile bool wanted, running, muted, strict, headset;
static int64_t my_speech; // com o lock
static char room[CHAT_NAME], error_text[96];
static Peer *peers; // VOICE_PEERS, só enquanto a voz está ligada

// só da thread da voz
static int sock = -1;
static uint8_t my_id[ID], my_key[KEY];
static mbedtls_gcm_context my_gcm;
static uint32_t my_number;
static Address mine_public, mine_home;

static int64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool same(const Address *a, const Address *b)
{
	return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

// ---- endereços e números em texto ----

static void address_text(const Address *a, char out[24])
{
	const uint32_t ip = ntohl(a->sin_addr.s_addr);
	snprintf(out, 24, "%u.%u.%u.%u:%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255),
		(unsigned)(ip & 255), (unsigned)ntohs(a->sin_port));
}

static bool address_read(const char *text, Address *a)
{
	unsigned p[5];
	char rest;
	if (sscanf(text, "%3u.%3u.%3u.%3u:%5u%c", &p[0], &p[1], &p[2], &p[3], &p[4], &rest) != 5)
		return false;
	for (int i = 0; i < 4; i++)
		if (p[i] > 255)
			return false;
	if (p[4] > 65535)
		return false;
	*a = (Address){ .sin_family = AF_INET, .sin_port = htons((uint16_t)p[4]),
		.sin_addr = { htonl(p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]) } };
	return true;
}

static bool is_home(uint32_t ip)
{
	ip = ntohl(ip);
	return ip >> 24 == 10 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8;
}

// serve como destino: tem porta e não é a própria máquina, um grupo ou o endereço vazio
static bool is_usable(const Address *a)
{
	const uint32_t first = ntohl(a->sin_addr.s_addr) >> 24;
	return a->sin_port && first && first != 127 && first < 224;
}

static void hex_write(const uint8_t *in, int n, char *out)
{
	for (int i = 0; i < n; i++)
		snprintf(out + i * 2, 3, "%02x", in[i]);
}

static bool hex_read(const char *in, uint8_t *out, int n)
{
	if ((int)strlen(in) != n * 2)
		return false;
	for (int i = 0; i < n; i++) {
		unsigned v;
		if (strspn(in + i * 2, "0123456789abcdef") < 2 || sscanf(in + i * 2, "%2x", &v) != 1)
			return false;
		out[i] = (uint8_t)v;
	}
	return true;
}

// ---- pessoas (com o lock) ----

static Peer *peer_of(const char *nick)
{
	for (int i = 0; i < VOICE_PEERS; i++)
		if (peers[i].used && !strcasecmp(peers[i].nick, nick))
			return &peers[i];
	return NULL;
}

static void peer_drop(Peer *p)
{
	if (p->keyed)
		mbedtls_gcm_free(&p->gcm);
	memset(p, 0, sizeof *p);
}

static Peer *peer_add(const char *nick)
{
	Peer *p = peer_of(nick);
	for (int i = 0; i < VOICE_PEERS && !p; i++)
		if (!peers[i].used) {
			p = &peers[i];
			p->used = true;
			p->offered = -OFFER_MS;
			snprintf(p->nick, sizeof p->nick, "%s", nick);
		}
	return p;
}

// ---- pacotes ----

static void put32(uint8_t *to, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		to[i] = (uint8_t)(v >> (24 - i * 8));
}

static uint32_t get32(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }

// Cifra uma vez só: todos têm a minha senha. O número nunca se repete com a mesma senha.
static int seal(const uint8_t *plain, int n, uint8_t out[MAX_PACKET])
{
	memcpy(out, "NDV1", 4);
	memcpy(out + 4, my_id, ID);
	put32(out + 4 + ID, ++my_number);
	if (mbedtls_gcm_crypt_and_tag(&my_gcm, MBEDTLS_GCM_ENCRYPT, (size_t)n, out + 4, ID + 4, out, HEAD, plain, out + HEAD, TAG,
			out + HEAD + n))
		return 0;
	return HEAD + n + TAG;
}

static void send_to(const Address *a, const uint8_t *data, int n)
{
	sendto(sock, data, (size_t)n, 0, (const struct sockaddr *)a, sizeof *a);
}

// Um pacote repetido ou velho demais não entra.
static bool fresh(Peer *p, uint32_t number)
{
	if (number > p->newest) {
		const uint32_t jump = number - p->newest;
		p->seen = jump > 63 ? 0 : p->seen << jump;
		if (p->newest && jump <= 64)
			p->seen |= 1ull << (jump - 1);
		p->newest = number;
		return true;
	}
	const uint32_t back = p->newest - number;
	if (!back || back > 64 || p->seen >> (back - 1) & 1)
		return false;
	p->seen |= 1ull << (back - 1);
	return true;
}

static void got_packet(const uint8_t *in, int n, const Address *from)
{
	if (n < HEAD + 1 + TAG || n > MAX_PACKET || memcmp(in, "NDV1", 4))
		return;
	Peer *p = NULL;
	for (int i = 0; i < VOICE_PEERS && !p; i++)
		if (peers[i].keyed && !memcmp(peers[i].id, in + 4, ID))
			p = &peers[i];
	if (!p)
		return;
	uint8_t plain[MAX_PLAIN];
	const int size = n - HEAD - TAG;
	if (mbedtls_gcm_auth_decrypt(&p->gcm, (size_t)size, in + 4, ID + 4, in, HEAD, in + HEAD + size, TAG, in + HEAD, plain)
		|| !fresh(p, get32(in + 4 + ID)))
		return;
	const int64_t now = now_ms();
	if (!p->reached || (!same(&p->at, from) && get32(in + 4 + ID) == p->newest)) {
		p->at = *from;
		if (!p->reached)
			xsdk_log_write("voz: ligado com %s", p->nick);
		p->reached = true;
	}
	p->heard = now;
	if (plain[0] == P_HELLO && size >= 3) {
		p->muted = plain[1] & 1;
		p->hears_me = false;
		for (int i = 0; i < plain[2] && 3 + (i + 1) * 4 <= size; i++)
			if (!memcmp(plain + 3 + i * 4, my_id, 4))
				p->hears_me = true;
	} else if (plain[0] == P_SOUND && size == 3 + SOUND_PACKED) {
		int16_t pcm[SOUND_FRAME];
		sound_unpack(plain + 3, pcm);
		sound_queue_push(&p->queue, (uint16_t)(plain[1] << 8 | plain[2]), pcm);
		p->spoke = now;
	} else if (plain[0] == P_BYE) {
		peer_drop(p);
	}
}

static void send_hello(int64_t now)
{
	uint8_t plain[3 + VOICE_PEERS * 4] = { P_HELLO, muted || !headset, 0 }, packet[MAX_PACKET];
	pthread_mutex_lock(&lock);
	for (int i = 0; i < VOICE_PEERS; i++) {
		if (peers[i].reached && now - peers[i].heard > QUIET_MS) {
			xsdk_log_write("voz: caiu a ligacao com %s", peers[i].nick);
			peers[i].reached = peers[i].hears_me = false;
		}
		if (peers[i].reached)
			memcpy(plain + 3 + plain[2]++ * 4, peers[i].id, 4);
	}
	const int n = seal(plain, 3 + plain[2] * 4, packet);
	for (int i = 0; i < VOICE_PEERS && n; i++) {
		if (!peers[i].keyed)
			continue;
		// ainda sem ligação: os dois lados batem na porta um do outro até os roteadores deixarem passar
		if (peers[i].reached)
			send_to(&peers[i].at, packet, n);
		else
			for (int k = 0; k < peers[i].try_count; k++)
				send_to(&peers[i].tries[k], packet, n);
	}
	pthread_mutex_unlock(&lock);
}

static void send_all(const uint8_t *plain, int size)
{
	uint8_t packet[MAX_PACKET];
	const int n = seal(plain, size, packet);
	pthread_mutex_lock(&lock);
	for (int i = 0; i < VOICE_PEERS && n; i++)
		if (peers[i].reached)
			send_to(&peers[i].at, packet, n);
	pthread_mutex_unlock(&lock);
}

// ---- endereço na internet (STUN, RFC 8489) ----

static bool stun_answer(const uint8_t *in, int n, const uint8_t ask[20], Address *out)
{
	if (n < 20 || in[0] != 1 || in[1] != 1 || memcmp(in + 4, ask + 4, 16))
		return false;
	for (int at = 20; at + 4 <= n;) {
		const int type = in[at] << 8 | in[at + 1], size = in[at + 2] << 8 | in[at + 3];
		if (at + 4 + size > n)
			return false;
		if (type == 0x0020 && size >= 8 && in[at + 5] == 1) { // XOR-MAPPED-ADDRESS, IPv4
			*out = (Address){ .sin_family = AF_INET, .sin_port = htons((uint16_t)((in[at + 6] << 8 | in[at + 7]) ^ 0x2112)),
				.sin_addr = { htonl(get32(in + at + 8) ^ 0x2112A442) } };
			return true;
		}
		at += 4 + (size + 3) / 4 * 4;
	}
	return false;
}

static bool going(void) { return wanted && !work_closing(); }

static void find_address(mbedtls_ctr_drbg_context *drbg)
{
	Address to[2], got[2];
	bool known[2] = { false, false }, answered[2] = { false, false };
	uint8_t ask[2][20] = { { 0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42 }, { 0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42 } };
	for (int i = 0; i < 2 && going(); i++) {
		mbedtls_ctr_drbg_random(drbg, ask[i] + 8, 12);
		const struct addrinfo want = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM };
		struct addrinfo *list = NULL;
		if (getaddrinfo(stun_hosts[i][0], stun_hosts[i][1], &want, &list) == 0 && list) {
			memcpy(&to[i], list->ai_addr, sizeof to[i]);
			known[i] = true;
		}
		if (list)
			freeaddrinfo(list);
	}
	const int64_t began = now_ms();
	int64_t sent = began - HELLO_MS;
	while (going() && now_ms() - began < STUN_MS && ((known[0] && !answered[0]) || (known[1] && !answered[1]))) {
		// com uma resposta, a outra só serve para o aviso: não espera muito por ela
		if ((answered[0] || answered[1]) && now_ms() - began > STUN_MS / 3)
			break;
		if (now_ms() - sent >= HELLO_MS) {
			sent = now_ms();
			for (int i = 0; i < 2; i++)
				if (known[i] && !answered[i])
					send_to(&to[i], ask[i], sizeof ask[i]);
		}
		struct pollfd wait = { .fd = sock, .events = POLLIN };
		if (poll(&wait, 1, 50) <= 0)
			continue;
		uint8_t in[512];
		const int n = (int)recvfrom(sock, in, sizeof in, 0, NULL, NULL);
		for (int i = 0; i < 2; i++)
			if (stun_answer(in, n, ask[i], &got[i]))
				answered[i] = true;
	}
	if (answered[0] || answered[1])
		mine_public = got[answered[0] ? 0 : 1];
	strict = answered[0] && answered[1] && !same(&got[0], &got[1]);
	xsdk_log_write("voz: endereco na internet: %s%s", answered[0] || answered[1] ? "achado" : "sem resposta",
		strict ? ", porta muda a cada destino" : "");
}

// ---- combinar pelo chat ----

// "?" na sala: entrei na voz. "O" e "A", só para uma pessoa: meus endereços e minha senha, pedindo (O) ou não (A) os dela.
static void offer(const char *nick, char kind)
{
	char text[200], out[24], home[24], id[ID * 2 + 1], key[KEY * 2 + 1];
	address_text(&mine_public, out);
	address_text(&mine_home, home);
	hex_write(my_id, ID, id);
	hex_write(my_key, KEY, key);
	snprintf(text, sizeof text, "%c %s %s %s %s %s", kind, room, out, home, id, key);
	chat_voice(nick, text);
}

static bool inside(const char *who)
{
	static char people[96][CHAT_NICK];
	const int n = chat_people(room, people, 96);
	for (int i = 0; i < n; i++)
		if (!strcasecmp(people[i], who))
			return true;
	return false;
}

static bool may_offer(Peer *p, int64_t now)
{
	if (now - p->offered < OFFER_MS)
		return false;
	p->offered = now;
	return true;
}

static void got_signal(const ChatVoice *s)
{
	const int64_t now = now_ms();
	// só gente da mesma sala, e ninguém bloqueado, recebe o meu endereço
	if (!strcasecmp(s->from, chat_nick()) || chat_is_blocked(s->from) || !inside(s->from))
		return;
	if (s->text[0] == '?') {
		if (strcasecmp(s->room, room))
			return;
		pthread_mutex_lock(&lock);
		Peer *p = peer_add(s->from);
		const bool answer = p && may_offer(p, now);
		if (p && !answer) // acabou de receber uma e voltou: logo ganha outra, pela manutenção
			p->offered = now - RETRY_MS + OFFER_MS;
		if (p)
			p->reached = p->hears_me = false;
		pthread_mutex_unlock(&lock);
		if (answer)
			offer(s->from, 'O');
		return;
	}
	char kind, where[CHAT_NAME], out[24], home[24], id_text[ID * 2 + 1], key_text[KEY * 2 + 1];
	uint8_t id[ID], key[KEY];
	Address a, b;
	if (sscanf(s->text, "%c %47s %23s %23s %16s %32s", &kind, where, out, home, id_text, key_text) != 6
		|| (kind != 'O' && kind != 'A') || strcasecmp(where, room) || !address_read(out, &a) || !address_read(home, &b)
		|| !hex_read(id_text, id, ID) || !hex_read(key_text, key, KEY))
		return;
	bool answer = false;
	pthread_mutex_lock(&lock);
	Peer *p = NULL;
	for (int i = 0; i < VOICE_PEERS; i++)
		if (peers[i].keyed && !memcmp(peers[i].id, id, ID))
			p = &peers[i];
	if (p && memcmp(p->key, key, KEY)) { // o número de outra pessoa, sem a senha dela
		pthread_mutex_unlock(&lock);
		return;
	}
	if (p) {
		// a mesma pessoa, talvez com outro apelido depois de uma queda do chat
		if (strcasecmp(p->nick, s->from) && peer_of(s->from))
			peer_drop(peer_of(s->from));
		snprintf(p->nick, sizeof p->nick, "%s", s->from);
	} else if ((p = peer_add(s->from)) != NULL) {
		// saiu e voltou: começa de novo
		const int64_t offered = p->offered;
		peer_drop(p);
		p->used = p->keyed = true;
		p->offered = offered;
		snprintf(p->nick, sizeof p->nick, "%s", s->from);
		memcpy(p->id, id, ID);
		memcpy(p->key, key, KEY);
		mbedtls_gcm_init(&p->gcm);
		if (mbedtls_gcm_setkey(&p->gcm, MBEDTLS_CIPHER_ID_AES, key, KEY * 8)) {
			peer_drop(p);
			p = NULL;
		}
	}
	if (p) {
		p->try_count = 0;
		if (is_usable(&a) && !is_home(a.sin_addr.s_addr))
			p->tries[p->try_count++] = a;
		// a rede de casa só interessa a quem sai para a internet pelo mesmo endereço
		if (is_usable(&b) && is_home(b.sin_addr.s_addr)
			&& (a.sin_addr.s_addr == mine_public.sin_addr.s_addr || !a.sin_port || !mine_public.sin_port))
			p->tries[p->try_count++] = b;
		answer = kind == 'O' && may_offer(p, now);
	}
	pthread_mutex_unlock(&lock);
	if (answer)
		offer(s->from, 'A');
}

// Uma vez por segundo: quem saiu da sala sai da voz, e quem não ligou recebe outra oferta.
static void upkeep(int64_t now)
{
	char again[VOICE_PEERS][CHAT_NICK], nicks[VOICE_PEERS][CHAT_NICK];
	bool gone[VOICE_PEERS] = { false };
	int count = 0;
	pthread_mutex_lock(&lock);
	for (int i = 0; i < VOICE_PEERS; i++)
		memcpy(nicks[i], peers[i].nick, CHAT_NICK);
	pthread_mutex_unlock(&lock);
	if (chat_state() == CHAT_ON && inside(chat_nick()))
		for (int i = 0; i < VOICE_PEERS; i++)
			gone[i] = nicks[i][0] && (!inside(nicks[i]) || chat_is_blocked(nicks[i]));
	pthread_mutex_lock(&lock);
	for (int i = 0; i < VOICE_PEERS; i++) {
		if (gone[i] && !strcasecmp(nicks[i], peers[i].nick))
			peer_drop(&peers[i]);
		else if (peers[i].used && !(peers[i].reached && peers[i].hears_me) && now - peers[i].offered > RETRY_MS) {
			peers[i].offered = now;
			memcpy(again[count++], peers[i].nick, CHAT_NICK);
		}
	}
	pthread_mutex_unlock(&lock);
	for (int i = 0; i < count; i++)
		offer(again[i], 'O');
}

// ---- som ----

static void fill(int16_t *pcm, int n)
{
	int32_t mix[512] = { 0 };
	n = n < 512 ? n : 512;
	pthread_mutex_lock(&lock);
	for (int i = 0; i < VOICE_PEERS; i++)
		if (peers[i].used)
			sound_queue_mix(&peers[i].queue, mix, n);
	pthread_mutex_unlock(&lock);
	for (int i = 0; i < n; i++)
		pcm[i] = (int16_t)(mix[i] < -32768 ? -32768 : mix[i] > 32767 ? 32767 : mix[i]);
}

static void send_sound(const int16_t pcm[SOUND_FRAME], SoundPacker *packer, uint16_t *number)
{
	uint8_t plain[3 + SOUND_PACKED] = { P_SOUND, (uint8_t)(*number >> 8), (uint8_t)*number };
	(*number)++;
	sound_pack(packer, pcm, plain + 3);
	send_all(plain, sizeof plain);
}

static void talk(void)
{
	SoundPacker packer = { 0 };
	SoundGate gate = { 0 };
	int16_t pcm[SOUND_FRAME], before[SOUND_FRAME] = { 0 };
	bool open = false;
	uint16_t number = 0;
	int64_t hello = 0, second = 0, in_room = now_ms();
	char announced[CHAT_NICK] = "";
	while (going()) {
		struct pollfd wait = { .fd = sock, .events = POLLIN };
		// 5 ms: o microfone entrega um quadro a cada 20
		if (poll(&wait, 1, 5) > 0)
			for (int i = 0; i < 32; i++) {
				uint8_t in[MAX_PACKET + 1];
				Address from;
				socklen_t length = sizeof from;
				const int n = (int)recvfrom(sock, in, sizeof in, 0, (struct sockaddr *)&from, &length);
				if (n <= 0)
					break;
				pthread_mutex_lock(&lock);
				got_packet(in, n, &from);
				pthread_mutex_unlock(&lock);
			}
		for (int i = 0; i < 4 && headset_read(pcm); i++) {
			const bool speech = sound_gate(&gate, pcm) && !muted;
			if (speech && !open) // o começo da palavra costuma estar no quadro anterior
				send_sound(before, &packer, &number);
			open = speech;
			if (speech) {
				send_sound(pcm, &packer, &number);
				pthread_mutex_lock(&lock);
				my_speech = now_ms();
				pthread_mutex_unlock(&lock);
			}
			memcpy(before, pcm, sizeof before);
		}
		headset = headset_present();

		const int64_t now = now_ms();
		ChatVoice signal;
		while (chat_take_voice(&signal))
			got_signal(&signal);
		if (now - hello >= HELLO_MS) {
			hello = now;
			send_hello(now);
		}
		if (now - second >= 1000) {
			second = now;
			if (chat_state() == CHAT_ON && inside(chat_nick())) {
				in_room = now;
				// na entrada, e de novo se o chat caiu e voltou com outro apelido
				if (strcasecmp(announced, chat_nick())) {
					snprintf(announced, sizeof announced, "%s", chat_nick());
					chat_voice(room, "?");
				}
			} else if (now - in_room > LOST_ROOM_MS) {
				pthread_mutex_lock(&lock);
				snprintf(error_text, sizeof error_text, "Você saiu da sala");
				pthread_mutex_unlock(&lock);
				break;
			}
			upkeep(now);
		}
	}
	const uint8_t bye = P_BYE;
	send_all(&bye, 1);
}

static bool open_socket(void)
{
	sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock < 0)
		return false;
	Address any = { .sin_family = AF_INET };
	socklen_t length = sizeof any;
	// nunca espera num pacote: quem espera é o poll
	if (fcntl(sock, F_SETFL, O_NONBLOCK) < 0 || bind(sock, (const struct sockaddr *)&any, sizeof any) || getsockname(sock, (struct sockaddr *)&any, &length))
		return false;
	mine_public = mine_home = (Address){ .sin_family = AF_INET };
	if (xsdk_net_address(&mine_home.sin_addr) == 0)
		mine_home.sin_port = any.sin_port;
	return true;
}

static void *work(void *unused)
{
	(void)unused;
	WORK_SCOPE(ok);
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context drbg;
	mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_init(&drbg);
	mbedtls_gcm_init(&my_gcm);
	my_number = 0;
	const char *wrong = NULL;
	if (!ok) {
		wrong = "A dash está saindo";
	} else if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)"nossa-voz", 9)
		|| mbedtls_ctr_drbg_random(&drbg, my_id, ID) || mbedtls_ctr_drbg_random(&drbg, my_key, KEY)
		|| mbedtls_gcm_setkey(&my_gcm, MBEDTLS_CIPHER_ID_AES, my_key, KEY * 8)) {
		wrong = "Não deu para preparar a voz";
	} else if (!open_socket()) {
		wrong = "Sem rede para a voz";
	} else {
		find_address(&drbg);
		if (!mine_public.sin_port && !mine_home.sin_port)
			wrong = "Sem rede para a voz";
	}
	if (!wrong && going()) {
		if (speaker_open(fill)) {
			headset_open();
			state = VOICE_ON;
			talk();
			headset_close();
			speaker_close();
		} else {
			wrong = "O som do console não abriu";
		}
	}
	if (sock >= 0)
		close(sock);
	sock = -1;
	mbedtls_gcm_free(&my_gcm);
	mbedtls_ctr_drbg_free(&drbg);
	mbedtls_entropy_free(&entropy);
	chat_listen_voice(false);
	pthread_mutex_lock(&lock);
	if (wrong)
		snprintf(error_text, sizeof error_text, "%s", wrong);
	for (int i = 0; i < VOICE_PEERS; i++)
		peer_drop(&peers[i]);
	free(peers);
	peers = NULL;
	room[0] = 0;
	headset = false;
	state = wanted && error_text[0] ? VOICE_FAILED : VOICE_OFF;
	wanted = running = false;
	pthread_mutex_unlock(&lock);
	return NULL;
}

// ---- para a tela ----

void voice_join(const char *name)
{
	pthread_mutex_lock(&lock);
	if (running || !(peers = calloc(VOICE_PEERS, sizeof *peers))) {
		pthread_mutex_unlock(&lock);
		return;
	}
	snprintf(room, sizeof room, "%s", name);
	error_text[0] = 0;
	muted = strict = headset = false;
	my_speech = -QUIET_MS;
	wanted = running = true;
	state = VOICE_STARTING;
	chat_listen_voice(true);
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, NULL) == 0) {
		pthread_detach(thread);
	} else {
		chat_listen_voice(false);
		free(peers);
		peers = NULL;
		room[0] = 0;
		wanted = running = false;
		state = VOICE_FAILED;
		snprintf(error_text, sizeof error_text, "Faltou memória para a voz");
	}
	pthread_attr_destroy(&attr);
	pthread_mutex_unlock(&lock);
}

void voice_leave(void) { wanted = false; }
int voice_state(void) { return state; }
const char *voice_error(void) { return error_text; }
const char *voice_room(void) { return wanted ? room : ""; }
bool voice_headset(void) { return headset; }
bool voice_strict(void) { return strict; }
bool voice_muted(void) { return muted; }
void voice_mute(bool on) { muted = on; }

bool voice_speaking(void)
{
	pthread_mutex_lock(&lock);
	const bool on = running && now_ms() - my_speech < 300;
	pthread_mutex_unlock(&lock);
	return on;
}

int voice_people(VoicePerson *out, int max)
{
	int n = 0;
	const int64_t now = now_ms();
	pthread_mutex_lock(&lock);
	for (int i = 0; peers && i < VOICE_PEERS && n < max; i++) {
		const Peer *p = &peers[i];
		if (!p->used || !p->keyed)
			continue;
		out[n] = (VoicePerson){ .linked = p->reached && p->hears_me, .speaking = now - p->spoke < 300, .muted = p->muted };
		snprintf(out[n++].nick, CHAT_NICK, "%s", p->nick);
	}
	pthread_mutex_unlock(&lock);
	return n;
}
