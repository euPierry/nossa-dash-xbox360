// Memória que a dash e o plugin voz-bt dividem. O som passa como o controle manda e recebe, em pacotes Opus: quem abre e
// fecha os pacotes é a dash, porque um plugin não pode usar ponto flutuante. Este arquivo é MIT, como o resto da dash.
#ifndef VOZ_BT_CANAL_H
#define VOZ_BT_CANAL_H

#include <stdint.h>

enum {
	BT_VERSION = 1,
	BT_MIC_BYTES = 71,  // 10 ms, um canal
	BT_EAR_BYTES = 200, // 10 ms, dois canais; o controle gasta um a cada 10,67 ms
	BT_MIC_RING = 32,   // potências de dois
	BT_EAR_RING = 16,
	BT_SEM_CONTROLE = 0,
	BT_PRONTO,   // achou o controle; o som só liga quando a dash pede
	BT_MIC,      // o microfone está chegando
	BT_MIC_FONE, // e o som está indo para o controle
};

#define BT_MARK { 0x4E6F7373u, 0x61446173u, 0x68566F7Au, 0x42543031u }

// As posições contam sempre para a frente. Quem grava só mexe no "to"; quem lê só mexe no "from".
typedef struct {
	uint32_t mark[4];
	uint32_t version;
	volatile uint32_t beat; // a dash soma um enquanto a voz está aberta; parou, o plugin desliga o microfone
	volatile uint32_t state;
	volatile uint32_t jack; // há um fone ligado no controle
	volatile uint32_t mic_to, mic_from;
	volatile uint32_t ear_to, ear_from;
	uint8_t mic[BT_MIC_RING][72];
	uint8_t ear[BT_EAR_RING][BT_EAR_BYTES];
} CanalBt;

#endif
