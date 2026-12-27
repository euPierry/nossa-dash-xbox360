// De 48 para 16 kHz e de volta, só com inteiros: o plugin roda onde o console não guarda ponto flutuante.
#ifndef VOZ_PS5_FILTRO_H
#define VOZ_PS5_FILTRO_H

#include <stdint.h>

enum { TAPS = 48 };

// Passa-baixa de 6,8 kHz em 48 kHz (seno cardinal com janela de Blackman); a soma dá 32768.
static const int16_t taps[TAPS / 2] = {
	0, 1, 1, -4, -15, -18, 5, 54, 87, 43, -94, -241,
	-235, 33, 454, 681, 349, -559, -1490, -1518, 71, 3162, 6651, 8966,
};

static inline int32_t tap(int i) { return taps[i < TAPS / 2 ? i : TAPS - 1 - i]; }

static inline int16_t clip(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

typedef struct {
	int16_t past[TAPS]; // em círculo
	int at, phase;
} Down;

// Recebe uma amostra de 48 kHz. Devolve 1 quando sai uma de 16 kHz.
static inline int down_push(Down *d, int16_t in, int16_t *out)
{
	d->past[d->at] = in;
	d->at = (d->at + 1) % TAPS;
	if (++d->phase < 3)
		return 0;
	d->phase = 0;
	int32_t sum = 1 << 14;
	for (int i = 0; i < TAPS; i++)
		sum += tap(i) * d->past[(d->at + i) % TAPS];
	*out = clip(sum >> 15);
	return 1;
}

typedef struct {
	int16_t past[TAPS / 3]; // a mais nova primeiro
} Up;

// De uma amostra de 16 kHz saem três de 48 kHz.
static inline void up_push(Up *u, int16_t in, int16_t out[3])
{
	for (int i = TAPS / 3 - 1; i > 0; i--)
		u->past[i] = u->past[i - 1];
	u->past[0] = in;
	for (int k = 0; k < 3; k++) {
		int32_t sum = 1 << 14;
		for (int i = 0; i < TAPS / 3; i++)
			sum += 3 * tap(i * 3 + k) * u->past[i];
		out[k] = clip(sum >> 15);
	}
}

#endif
