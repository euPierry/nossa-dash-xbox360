// Voz nas salas e na party, direto entre os consoles: sem servidor no meio e só com a dash aberta.
// O chat serve apenas para os consoles trocarem endereço e senha; o som vai por UDP, cifrado, de um para o outro.
// Quem está na voz vê o endereço de internet dos outros, por isso só entra quem escolhe entrar.
#ifndef VOICE_H
#define VOICE_H

#include <stdbool.h>

#include "chat.h"

enum { VOICE_OFF, VOICE_STARTING, VOICE_ON, VOICE_FAILED };
enum { VOICE_PEERS = 7 }; // fora você

typedef struct {
	char nick[CHAT_NICK];
	bool linked;   // os dois consoles se ouvem
	bool speaking, muted;
} VoicePerson;

void voice_join(const char *room);
void voice_leave(void);
int voice_state(void);
const char *voice_error(void);
const char *voice_room(void); // "" fora da voz
bool voice_headset(void);     // há um microfone ligado
bool voice_strict(void);      // esta internet troca de porta a cada destino: alguns podem não conectar
bool voice_muted(void);
void voice_mute(bool on);
bool voice_speaking(void);    // você
int voice_people(VoicePerson *out, int max);

#endif
