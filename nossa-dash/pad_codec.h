// Os pacotes de som do controle de PS5, sem nada do console: Opus, 10 ms cada. Do nosso lado é tudo 16 kHz, um canal.
#ifndef PAD_CODEC_H
#define PAD_CODEC_H

#include <stdbool.h>
#include <stdint.h>

enum { PAD_PACKET = 200, PAD_MIC = 160 };

bool pad_codec_open(void); // falso se faltar memória
void pad_codec_reset(void);
// Abre um pacote do microfone. Devolve as amostras (160), ou 0 se ele não presta.
int pad_codec_mic(const uint8_t *packet, int bytes, int16_t pcm[PAD_MIC]);
// Junta o som que chega e chama done a cada pacote pronto.
void pad_codec_ear(const int16_t *pcm, int n, void (*done)(const uint8_t packet[PAD_PACKET]));

#endif
