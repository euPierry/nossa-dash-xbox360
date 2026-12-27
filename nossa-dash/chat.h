// Chat, salas, parties e amigos numa rede IRC pública, por TLS. Nada fica num servidor nosso.
// Uma thread cuida da conexão; a tela só copia o que precisa, uma vez por quadro.
#ifndef CHAT_H
#define CHAT_H

#include <stdbool.h>
#include <stdint.h>

enum { CHAT_OFF, CHAT_CONNECTING, CHAT_ON, CHAT_FAILED };
enum { CHAT_NAME = 48, CHAT_NICK = 24, CHAT_TEXT = 300, CHAT_TALKS = 12 };
enum { CHAT_SAID, CHAT_NOTE, CHAT_ME };

typedef struct {
	char room[CHAT_NAME]; // canal, ou o apelido de quem mandou a mensagem privada
	char from[CHAT_NICK];
	char text[CHAT_TEXT];
	uint8_t kind;  // CHAT_*
	bool mine;     // escrita aqui
} ChatLine;

typedef struct {
	char name[CHAT_NAME];
	char topic[96];
	int people;
} ChatRoom;

typedef struct {
	char nick[CHAT_NICK];
	bool online;
} ChatFriend;

typedef struct {
	char from[CHAT_NICK], room[CHAT_NAME], key[24];
} ChatInvite;

typedef struct {
	char nick[CHAT_NICK];
	int unread; // mensagens que chegaram e ainda não foram vistas
} ChatTalk;

// recado de um console para o outro sobre a voz (voice.c): vem pelo chat, mas não aparece nas mensagens
typedef struct {
	char from[CHAT_NICK], room[CHAT_NAME]; // room vazia: mandado só para mim
	char text[200];
} ChatVoice;

// host e porta da rede; nick: o nome do perfil (vira um apelido válido); lobby: o canal geral, que dá nome às salas
void chat_start(const char *host, int port, const char *nick, const char *lobby);
void chat_stop(void);
int chat_state(void);
const char *chat_error(void);
const char *chat_nick(void);
const char *chat_lobby(void);
uint32_t chat_version(void); // muda sempre que algo muda

void chat_join(const char *room, const char *key);
void chat_part(const char *room);
void chat_say(const char *target, const char *text);
void chat_topic(const char *room, const char *topic);
void chat_list_rooms(void);
void chat_party(const char *room, const char *key); // cria uma sala fechada, com senha
void chat_invite(const char *nick, const char *room, const char *key);

// para quem está na tela: as últimas max linhas de room (NULL: todas), a mais nova no fim
int chat_lines(const char *room, ChatLine *out, int max);
int chat_rooms(ChatRoom *out, int max);
int chat_people(const char *room, char (*out)[CHAT_NICK], int max);
int chat_joined(char (*out)[CHAT_NAME], int max);
bool chat_take_invite(ChatInvite *out);

// conversas privadas, na ordem em que começaram
int chat_talks(ChatTalk *out, int max);
void chat_seen(const char *nick);              // a conversa está na tela
bool chat_take_message(char out[CHAT_NICK]); // quem mandou a última mensagem privada, uma vez só

void chat_listen_voice(bool on); // fora da voz os recados são descartados
bool chat_take_voice(ChatVoice *out);
void chat_voice(const char *target, const char *text);

// amigos e bloqueados ficam em game:\amigos.txt e game:\bloqueados.txt
int chat_friends(ChatFriend *out, int max);
bool chat_is_friend(const char *nick);
void chat_friend(const char *nick, bool add);
bool chat_is_blocked(const char *nick);
void chat_block(const char *nick, bool block);

#endif
