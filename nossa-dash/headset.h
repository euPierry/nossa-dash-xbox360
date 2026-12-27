// Microfone do headset e som da voz, no fone ou na TV, com as chamadas do console. Tudo em 16 kHz, um canal.
#ifndef HEADSET_H
#define HEADSET_H

#include <stdbool.h>
#include <stdint.h>

#include "sound.h"

void headset_open(void);
void headset_close(void); // espera o console largar o microfone
bool headset_present(void);
bool headset_read(int16_t pcm[SOUND_FRAME]); // um quadro, se já há; chamar a cada poucos milissegundos

// fill é chamada numa thread própria sempre que falta som.
bool speaker_open(void (*fill)(int16_t *pcm, int n));
void speaker_close(void);

#endif
