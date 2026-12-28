// Temas da comunidade: só dados (um estilo de base, sete cores e um papel de parede), nunca código. A lista vem de
// temas/lista.txt deste repositório no GitHub; o que a pessoa instala fica em game:\temas.
#ifndef LOOKS_H
#define LOOKS_H

#include <stdbool.h>
#include <stdint.h>

enum { LOOKS_MAX = 24, LOOK_COLOURS = 7 };

typedef struct {
	char name[96];  // endereço no repositório, a partir de temas/
	char hash[65];  // SHA-256; vazio quando o tema não tem esta imagem
	uint32_t size;
} LookFile;

typedef struct {
	char id[32], name[40], author[40], about[128];
	int base;                       // número do estilo
	uint32_t colours[LOOK_COLOURS]; // fundo, texto, texto fraco, cartão, linha, destaque, painel
	LookFile paper, preview;
} Look;

enum { LOOK_NOTHING, LOOK_INSTALLED, LOOK_FAILED };

// names: o nome de cada estilo de base no arquivo, na ordem dos números. Lê o que está no HD; chamar uma vez, antes das outras.
void looks_open(const char *const *names, int count);
void looks_refresh(void); // baixa a lista e as prévias que faltam, em segundo plano
bool looks_busy(void);    // baixando a lista
bool looks_failed(void);  // a última tentativa de baixar a lista não deu certo

// a lista do GitHub e os que estão no HD; os ponteiros valem até o próximo looks_frame, looks_remove ou looks_open
int looks_listed(const Look **list);
int looks_installed(const Look **list);
const Look *looks_find(const char *id); // entre os instalados; NULL se não está

void looks_install(const Look *l);      // em segundo plano; um de cada vez
const char *looks_installing(void);     // o id do que está chegando, ou ""
const char *looks_error(void);
void looks_remove(const char *id);

// Uma vez por quadro, na thread da tela: LOOK_INSTALLED ou LOOK_FAILED quando uma instalação termina.
int looks_frame(void);

// Nome para dar a banner_get, ou "" se a imagem não existe.
const char *looks_paper(const Look *l);
const char *looks_preview(const Look *l);

#endif
