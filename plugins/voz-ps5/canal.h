// Memória que a dash e o plugin voz-ps5 dividem: 16 bits, um canal, 16 kHz. Este arquivo é MIT, como o resto da dash.
#ifndef VOZ_PS5_CANAL_H
#define VOZ_PS5_CANAL_H

#include <stdint.h>

enum {
	CANAL_RING = 4096, // potência de dois
	CANAL_VERSION = 1,
	CANAL_SEM_CONTROLE = 0,
	CANAL_PRONTO,   // há um controle; o som só liga quando a dash pede
	CANAL_MIC,      // o microfone está chegando
	CANAL_MIC_FONE, // e o fone está tocando
	CANAL_FALHOU,   // desistiu até tirarem o cabo
};

#define CANAL_MARK { 0x4E6F7373u, 0x61446173u, 0x68566F7Au, 0x50533531u }

// As posições contam sempre para a frente. Quem grava só mexe no "to"; quem lê só mexe no "from".
typedef struct {
	uint32_t mark[4];
	uint32_t version;
	volatile uint32_t beat; // a dash soma um enquanto a voz está aberta; parou, o plugin solta o som do controle
	volatile uint32_t state;
	volatile uint32_t mic_to, mic_from;
	volatile uint32_t ear_to, ear_from;
	int16_t mic[CANAL_RING];
	int16_t ear[CANAL_RING];
} Canal;

#endif
