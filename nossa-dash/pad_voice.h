// Voz pelo controle de PS5 no Bluetooth: o plugin voz-bt entrega e leva os pacotes, e aqui eles são abertos e fechados.
#ifndef PAD_VOICE_H
#define PAD_VOICE_H

#include <stdbool.h>
#include <stdint.h>

#include "sound.h"

void pad_voice_look(void); // procura o plugin e o controle; chamar uma vez por segundo com a voz aberta
bool pad_voice_on(void);   // o microfone do controle está chegando
bool pad_voice_read(int16_t pcm[SOUND_FRAME]); // enquanto alguém chama isto, o plugin mantém o microfone ligado
bool pad_voice_play(const int16_t *pcm, int n); // 16 kHz; falso se o som não está saindo no controle
void pad_voice_close(void);

#endif
