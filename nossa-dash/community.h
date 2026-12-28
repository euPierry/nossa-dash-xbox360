// Lista da comunidade: servidores, grupos e onde jogar online. Vem do comunidade.txt deste repositório no GitHub,
// para mudar sem lançar versão nova; sem internet, vale a última cópia baixada ou a que veio no zip.
#ifndef COMMUNITY_H
#define COMMUNITY_H

#include <stdbool.h>

enum { COMMUNITY_MAX = 48 };

typedef struct {
	char name[64], kind[32], about[256], site[96], discord[96], games[128];
} CommunityEntry;

typedef struct {
	char host[96], lobby[48];
	int port;
} CommunityChat;

void community_load(void);   // lê a cópia guardada e começa a baixar a nova; pode chamar de novo para atualizar
bool community_busy(void);   // baixando
bool community_fresh(void);  // a lista que está aí veio da internet agora
int community_entries(const CommunityEntry **list);
const CommunityChat *community_chat(void);
bool community_changed(void); // a lista mudou desde a última pergunta

#endif
