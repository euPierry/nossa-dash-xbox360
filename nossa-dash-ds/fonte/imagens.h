// Capas, fundos e prints: lidos do cartão, reduzidos uma vez e guardados prontos em NossaDash/cache.
#pragma once
#include "gfx.h"

typedef struct {
	Image image;
	bool strip;    // é uma caixa de DS, com a faixa branca da esquerda
	uint32_t tone; // das capas: a cor que mais representa
} Picture;

typedef enum { ART_COVER, ART_BACK, ART_SHOT_TOP, ART_SHOT_LOW, ART_FILE, ART_TILE, ARTS } Art; // ART_FILE: qualquer imagem do cartão; ART_TILE: a mesma, pequena

// A imagem do jogo, ou NULL enquanto não foi lida ou se não existe. key: o código do jogo; path: o caminho da ROM.
const Picture *art_get(Art art, const char *key, const char *path);
enum { ART_NONE = 0 };
int art_step(int ms);   // trabalha na fila por uns milésimos; devolve 1 << Art quando uma imagem fica pronta
void art_folders(void); // cria as pastas da cache
void art_forget(void);  // joga tudo fora da memória (não do cartão)
void art_clean(void);   // apaga as reduzidas do cartão, para ler de novo
bool art_set(Art art, const char *key, const char *file); // troca a capa ou o fundo; NULL volta ao original
bool art_shot(const char *key, const char *path, uint16_t *top, uint16_t *low); // o print inteiro, nas duas telas

// As capas que já vêm prontas, todas num arquivo só: NossaDash/sistema/capas.dat, feito por ferramentas/gerar_capas.py.
// Onde se pede um caminho do cartão, "@12" é a capa número 12, e "@12p" a miniatura dela.
int ready_count(void);                                          // 0 se o arquivo não está no cartão
const char *ready_name(int n);
int ready_find(const char *words, uint16_t *found, int most);   // as que têm todas as palavras no nome; "" acha todas
bool picture_load(const char *file, int max_w, int max_h, Picture *out);
