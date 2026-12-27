// O som da voz, sem nada do console: compressão, formatos do headset, detector de fala e a fila que emenda o que chega.
// Tudo em 16 kHz, um canal, em quadros de 20 ms.
#ifndef SOUND_H
#define SOUND_H

#include <stdbool.h>
#include <stdint.h>

enum { SOUND_FRAME = 320, SOUND_PACKED = 3 + SOUND_FRAME / 2, SOUND_RING = 8192 };

// ---- compressão: IMA ADPCM, 4 bits por amostra. Cada pacote começa do zero: um que se perde não estraga o seguinte ----

typedef struct {
	int index;
} SoundPacker;

void sound_pack(SoundPacker *s, const int16_t pcm[SOUND_FRAME], uint8_t out[SOUND_PACKED]);
void sound_unpack(const uint8_t in[SOUND_PACKED], int16_t pcm[SOUND_FRAME]);

// ---- o que o headset entrega: G.726 de 4 bits em 16 kHz, mu-law de 8 bits em 8 kHz, ou som aberto de
// 16 bits em 8 kHz (o byte baixo primeiro), que é o que o AnyLink 360 entrega ----

typedef struct {
	int yl, yu, dms, dml, ap, td;
	int a[2], b[6], pk[2], dq[6], sr[2];
} SoundG726;

enum { HEADSET_G726_LOW, HEADSET_G726_HIGH, HEADSET_MULAW, HEADSET_OPEN, HEADSET_FORMATS };

typedef struct {
	SoundG726 g726[2];
	int16_t last[HEADSET_FORMATS];
	float score[HEADSET_FORMATS]; // quanto o som aberto daquele jeito parece voz, e não chiado
	int judged;                   // quadros com som já comparados
	int best;
} SoundHeadset;

void sound_g726_init(SoundG726 *s);
int16_t sound_g726(SoundG726 *s, int code);
int16_t sound_mulaw(uint8_t code);
void sound_headset_init(SoundHeadset *h);
void sound_headset_known(SoundHeadset *h, int format); // já se sabe o formato: não precisa comparar
// Abre 160 bytes pelo formato que até aqui mais pareceu voz. Devolve as amostras: um quadro ou, no som aberto, meio.
int sound_headset(SoundHeadset *h, const uint8_t in[SOUND_FRAME / 2], int16_t pcm[SOUND_FRAME]);

// ---- detector de fala: só se manda som quando alguém fala ----

typedef struct {
	float floor;
	int hold; // quadros que ainda vão depois da última fala
} SoundGate;

bool sound_gate(SoundGate *g, const int16_t pcm[SOUND_FRAME]);

// ---- fila de quem fala: guarda um pouco para cobrir atraso da rede ----

typedef struct {
	int16_t ring[SOUND_RING];
	uint32_t from, to; // contam sempre para a frente
	int16_t last[SOUND_FRAME];
	uint16_t next;     // número do quadro esperado
	bool started, playing;
	int waited;
} SoundQueue;

void sound_queue_push(SoundQueue *q, uint16_t number, const int16_t pcm[SOUND_FRAME]);
void sound_queue_mix(SoundQueue *q, int32_t *mix, int n); // soma n amostras

// ---- de 16 para 48 kHz ----

typedef struct {
	int16_t before;
} SoundRise;

void sound_rise(SoundRise *r, const int16_t *in, int n, float *out); // out: 3 * n, de -1 a 1

#endif
