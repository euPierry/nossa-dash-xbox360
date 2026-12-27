#include "sound.h"

#include <math.h>
#include <string.h>

static int clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

// ---- IMA ADPCM ----

static const int16_t ima_steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
	73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
	876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
	6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const int8_t ima_moves[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static int ima_next(int code, int *value, int *index)
{
	const int step = ima_steps[*index];
	int change = step >> 3;
	if (code & 4)
		change += step;
	if (code & 2)
		change += step >> 1;
	if (code & 1)
		change += step >> 2;
	*value = clamp(*value + (code & 8 ? -change : change), -32768, 32767);
	*index = clamp(*index + ima_moves[code & 7], 0, 88);
	return *value;
}

void sound_pack(SoundPacker *s, const int16_t pcm[SOUND_FRAME], uint8_t out[SOUND_PACKED])
{
	int value = pcm[0], index = clamp(s->index, 0, 88);
	out[0] = (uint8_t)((uint16_t)value >> 8);
	out[1] = (uint8_t)value;
	out[2] = (uint8_t)index;
	for (int i = 0; i < SOUND_FRAME; i++) {
		int gap = pcm[i] - value, step = ima_steps[index], code = 0;
		if (gap < 0) {
			code = 8;
			gap = -gap;
		}
		for (int bit = 4; bit; bit >>= 1, step >>= 1)
			if (gap >= step) {
				code |= bit;
				gap -= step;
			}
		ima_next(code, &value, &index);
		uint8_t *to = &out[3 + i / 2];
		*to = i & 1 ? (uint8_t)(*to | code << 4) : (uint8_t)code;
	}
	s->index = index;
}

void sound_unpack(const uint8_t in[SOUND_PACKED], int16_t pcm[SOUND_FRAME])
{
	int value = (int16_t)(in[0] << 8 | in[1]), index = clamp(in[2], 0, 88);
	for (int i = 0; i < SOUND_FRAME; i++)
		pcm[i] = (int16_t)ima_next(i & 1 ? in[3 + i / 2] >> 4 : in[3 + i / 2] & 15, &value, &index);
}

// ---- G.726 de 32 kbit/s (recomendação ITU-T G.726; em 16 kHz dá 64 kbit/s) ----

void sound_g726_init(SoundG726 *s)
{
	memset(s, 0, sizeof *s);
	s->yl = 34816;
	s->yu = 544;
	s->sr[0] = s->sr[1] = 32;
	for (int i = 0; i < 6; i++)
		s->dq[i] = 32;
}

// quantos bits o número ocupa
static int bits(int v)
{
	int n = 0;
	while (n < 15 && v >= 1 << n)
		n++;
	return n;
}

// Conta em ponto flutuante de 11 bits: srn já vem nesse formato.
static int g726_times(int an, int srn)
{
	const int magnitude = an > 0 ? an : -an & 0x1FFF, exponent = bits(magnitude) - 6;
	const int mantissa = !magnitude ? 32 : exponent >= 0 ? magnitude >> exponent : magnitude << -exponent;
	const int e = exponent + (srn >> 6 & 15) - 13, m = (mantissa * (srn & 63) + 0x30) >> 4;
	const int r = e >= 0 ? m << e & 0x7FFF : m >> -e;
	return (an ^ srn) < 0 ? -r : r;
}

static int g726_float(int v)
{
	const int magnitude = v < 0 ? -v : v;
	if (!magnitude)
		return 32;
	const int e = bits(magnitude);
	return (e << 6) + (magnitude << 6 >> e) - (v < 0 ? 0x400 : 0);
}

int16_t sound_g726(SoundG726 *s, int code)
{
	static const int16_t levels[16] = { -2048, 4, 135, 213, 273, 323, 373, 425, 425, 373, 323, 273, 213, 135, 4, -2048 };
	static const int16_t scales[16] = { -12, 18, 41, 64, 112, 198, 355, 1122, 1122, 355, 198, 112, 64, 41, 18, -12 };
	static const int16_t speeds[16] = { 0, 0, 0, 0x200, 0x200, 0x200, 0x600, 0xE00, 0xE00, 0x600, 0x200, 0x200, 0x200, 0, 0, 0 };
	code &= 15;

	// previsão
	int zero = 0;
	for (int i = 0; i < 6; i++)
		zero += g726_times(s->b[i] >> 2, s->dq[i]);
	const int sez = zero >> 1;
	const int se = (zero + g726_times(s->a[1] >> 2, s->sr[1]) + g726_times(s->a[0] >> 2, s->sr[0])) >> 1;

	// tamanho do passo
	int y = s->yu;
	if (s->ap < 256) {
		y = s->yl >> 6;
		const int gap = s->yu - y, al = s->ap >> 2;
		y += gap > 0 ? gap * al >> 6 : gap < 0 ? (gap * al + 63) >> 6 : 0;
	}

	// diferença
	const bool negative = code & 8;
	const int log = levels[code] + (y >> 2);
	int magnitude = 0;
	if (log >= 0)
		magnitude = (128 + (log & 127)) << 7 >> (14 - (log >> 7 & 15));
	const int dq = negative ? -magnitude : magnitude;
	const int sr = se + (negative ? -(magnitude & 0x3FFF) : magnitude);
	const int around = sr - se + sez;

	// adaptação
	const int whole = s->yl >> 15, part = s->yl >> 10 & 31;
	const int limit = whole > 9 ? 31 << 10 : (32 + part) << whole;
	const bool jump = s->td && magnitude > (limit + (limit >> 1)) >> 1;
	s->yu = clamp(y + ((scales[code] * 32 - y) >> 5), 544, 5120);
	s->yl += s->yu + (-s->yl >> 6);
	const int pk = around < 0;
	int a2 = 0;
	if (jump) {
		memset(s->a, 0, sizeof s->a);
		memset(s->b, 0, sizeof s->b);
	} else {
		const bool changed = pk ^ s->pk[0];
		a2 = s->a[1] - (s->a[1] >> 7);
		if (around) {
			const int f = changed ? s->a[0] : -s->a[0];
			a2 += f < -8191 ? -0x100 : f > 8191 ? 0xFF : f >> 5;
			a2 = clamp(a2 + (pk ^ s->pk[1] ? -0x80 : 0x80), -12288, 12288);
		}
		s->a[1] = a2;
		s->a[0] -= s->a[0] >> 8;
		if (around)
			s->a[0] += changed ? -192 : 192;
		s->a[0] = clamp(s->a[0], a2 - 15360, 15360 - a2);
		for (int i = 0; i < 6; i++) {
			s->b[i] -= s->b[i] >> 8;
			if (magnitude)
				s->b[i] += negative == (s->dq[i] < 0) ? 128 : -128;
		}
	}
	memmove(&s->dq[1], &s->dq[0], 5 * sizeof s->dq[0]);
	s->dq[0] = magnitude ? g726_float(dq) : negative ? 32 - 0x400 : 32;
	s->sr[1] = s->sr[0];
	s->sr[0] = g726_float(sr);
	s->pk[1] = s->pk[0];
	s->pk[0] = pk;
	s->td = !jump && a2 < -11776;
	s->dms += (speeds[code] - s->dms) >> 5;
	s->dml += ((speeds[code] << 2) - s->dml) >> 7;
	const int drift = (s->dms << 2) - s->dml;
	if (jump)
		s->ap = 256;
	else if (y < 1536 || s->td || (drift < 0 ? -drift : drift) >= s->dml >> 3)
		s->ap += (0x200 - s->ap) >> 4;
	else
		s->ap += -s->ap >> 4;
	return (int16_t)clamp(sr * 4, -32768, 32767);
}

int16_t sound_mulaw(uint8_t code)
{
	code = (uint8_t)~code;
	const int v = ((((code & 15) << 3) + 132) << (code >> 4 & 7)) - 132;
	return (int16_t)(code & 128 ? -v : v);
}

// ---- headset ----

void sound_headset_init(SoundHeadset *h)
{
	memset(h, 0, sizeof *h);
	sound_g726_init(&h->g726[0]);
	sound_g726_init(&h->g726[1]);
}

enum { JUDGE = 150 }; // 3 s com som bastam; depois o formato fica

void sound_headset_known(SoundHeadset *h, int format)
{
	h->best = format;
	h->judged = JUDGE;
}

// Semelhança entre amostras próximas: alta em voz, perto de 0 em chiado. Compara de duas em duas, porque o mu-law aberto de
// 8 para 16 kHz tem vizinhas parecidas até quando é chiado.
static float likeness(const int16_t *pcm, int n, float *power)
{
	float same = 0, all = 1;
	for (int i = 3; i < n; i += 2) {
		same += (float)pcm[i] * pcm[i - 2];
		all += (float)pcm[i] * pcm[i];
	}
	*power = all / (n / 2);
	return same / all;
}

int sound_headset(SoundHeadset *h, const uint8_t in[SOUND_FRAME / 2], int16_t pcm[SOUND_FRAME])
{
	const bool judging = h->judged < JUDGE;
	int16_t open[HEADSET_FORMATS][SOUND_FRAME];
	for (int f = 0; f < HEADSET_FORMATS; f++) {
		if (!judging && f != h->best)
			continue;
		if (f == HEADSET_OPEN) {
			for (int i = 0; i < SOUND_FRAME / 4; i++) {
				const int16_t v = (int16_t)(in[i * 2] | in[i * 2 + 1] << 8);
				open[f][i * 2] = (int16_t)((h->last[f] + v) / 2);
				open[f][i * 2 + 1] = h->last[f] = v;
			}
			continue;
		}
		for (int i = 0; i < SOUND_FRAME / 2; i++) {
			int16_t *to = &open[f][i * 2];
			if (f == HEADSET_MULAW) {
				const int16_t v = sound_mulaw(in[i]);
				to[0] = (int16_t)((h->last[f] + v) / 2);
				to[1] = h->last[f] = v;
			} else {
				const bool high = f == HEADSET_G726_HIGH;
				to[0] = sound_g726(&h->g726[f], high ? in[i] >> 4 : in[i]);
				to[1] = sound_g726(&h->g726[f], high ? in[i] : in[i] >> 4);
			}
		}
	}
	if (judging) {
		float power[HEADSET_FORMATS], like[HEADSET_FORMATS];
		bool loud = true;
		for (int f = 0; f < HEADSET_FORMATS; f++) {
			like[f] = likeness(open[f], f == HEADSET_OPEN ? SOUND_FRAME / 2 : SOUND_FRAME, &power[f]);
			loud = loud && power[f] > 100 * 100;
		}
		// em silêncio todos parecem iguais: só compara quadros com som
		if (loud) {
			h->judged++;
			for (int f = 0; f < HEADSET_FORMATS; f++)
				h->score[f] += like[f];
			// o G.726 se adapta e alisa qualquer coisa, até mu-law; já os outros dois, errados, são chiado puro
			const int plain = h->score[HEADSET_OPEN] > h->score[HEADSET_MULAW] ? HEADSET_OPEN : HEADSET_MULAW;
			h->best = h->score[plain] > h->judged * 0.5f ? plain
				: h->score[HEADSET_G726_HIGH] > h->score[HEADSET_G726_LOW] ? HEADSET_G726_HIGH : HEADSET_G726_LOW;
		}
	}
	const int n = h->best == HEADSET_OPEN ? SOUND_FRAME / 2 : SOUND_FRAME;
	memcpy(pcm, open[h->best], (size_t)n * sizeof *pcm);
	return n;
}

// ---- detector de fala ----

bool sound_gate(SoundGate *g, const int16_t pcm[SOUND_FRAME])
{
	enum { HOLD = 20 }; // 400 ms
	int64_t sum = 0;
	int32_t middle = 0;
	for (int i = 0; i < SOUND_FRAME; i++)
		middle += pcm[i];
	middle /= SOUND_FRAME; // alguns microfones têm um desvio constante
	for (int i = 0; i < SOUND_FRAME; i++)
		sum += (int64_t)(pcm[i] - middle) * (pcm[i] - middle);
	const float level = sqrtf((float)sum / SOUND_FRAME);
	// o ruído de fundo desce logo e sobe devagar
	if (!g->floor || level < g->floor)
		g->floor = level + 1;
	else
		g->floor += (level - g->floor) * 0.002f;
	const float needed = g->floor * 3 > 200 ? g->floor * 3 : 200;
	if (level > (needed < 1500 ? needed : 1500))
		g->hold = HOLD;
	else if (g->hold)
		g->hold--;
	return g->hold > 0;
}

// ---- fila ----

enum { START = SOUND_FRAME * 3, FULL = SOUND_FRAME * 15, TRIM = SOUND_FRAME * 5, GAP = 3 };

static void queue_add(SoundQueue *q, const int16_t *pcm)
{
	for (int i = 0; i < SOUND_FRAME; i++)
		q->ring[q->to++ % SOUND_RING] = pcm[i];
	if (q->to - q->from > FULL) // atrasou demais: pula para perto do agora
		q->from = q->to - TRIM;
}

void sound_queue_push(SoundQueue *q, uint16_t number, const int16_t pcm[SOUND_FRAME])
{
	const int gap = (int16_t)(number - q->next);
	if (q->started && gap < 0 && gap > -100)
		return; // chegou tarde
	if (q->started && gap <= GAP)
		for (int k = 0; k < gap; k++) { // perdeu poucos: repete o último, cada vez mais baixo
			for (int i = 0; i < SOUND_FRAME; i++)
				q->last[i] = (int16_t)(q->last[i] / 2);
			queue_add(q, q->last);
		}
	queue_add(q, pcm);
	memcpy(q->last, pcm, sizeof q->last);
	q->next = (uint16_t)(number + 1);
	q->started = true;
}

void sound_queue_mix(SoundQueue *q, int32_t *mix, int n)
{
	const int have = (int)(q->to - q->from);
	if (!q->playing) {
		// espera juntar 60 ms; uma fala mais curta que isso sai assim mesmo, depois de 100 ms
		q->waited = have ? q->waited + n : 0;
		if (have < START && q->waited < SOUND_FRAME * 5)
			return;
		if (!have)
			return;
		q->playing = true;
		q->waited = 0;
	}
	const int take = have < n ? have : n;
	for (int i = 0; i < take; i++)
		mix[i] += q->ring[q->from++ % SOUND_RING];
	if (take < n)
		q->playing = false;
}

void sound_rise(SoundRise *r, const int16_t *in, int n, float *out)
{
	for (int i = 0; i < n; i++) {
		const float a = r->before / 32768.0f, b = in[i] / 32768.0f;
		*out++ = a + (b - a) / 3;
		*out++ = a + (b - a) * 2 / 3;
		*out++ = b;
		r->before = in[i];
	}
}
