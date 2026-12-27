#include "pad_codec.h"

#include <math.h>
#include <string.h>

#include "opus.h"

enum {
	OUT = 480,  // amostras num pacote de 10 ms em 48 kHz
	UP = 45,    // o controle gasta cada pacote em 10,667 ms (512 amostras de 48 kHz): na prática, 45 mil por segundo
	DOWN = 16,  // de 16 mil para 45 mil: 45 / 16
	TAPS = 12,
};

static OpusDecoder *decoder;
static OpusEncoder *encoder;
static float table[UP][TAPS];

static int16_t past[TAPS]; // a mais nova por último
static int phase;
static int16_t frame[OUT * 2];
static int have;

static void make_table(void)
{
	const double pi = 3.14159265358979323846;
	for (int p = 0; p < UP; p++) {
		double sum = 0;
		for (int i = 0; i < TAPS; i++) {
			const double x = i - (TAPS / 2 - 1) - (double)p / UP; // distância, em amostras de 16 kHz
			const double w = 0.42 + 0.5 * cos(2 * pi * x / TAPS) + 0.08 * cos(4 * pi * x / TAPS);
			const double s = fabs(x) < 1e-9 ? 0.92 : sin(0.92 * pi * x) / (pi * x);
			table[p][i] = (float)(s * w);
			sum += s * w;
		}
		for (int i = 0; i < TAPS; i++)
			table[p][i] = (float)(table[p][i] / sum);
	}
}

bool pad_codec_open(void)
{
	int wrong = 0;
	if (!decoder)
		decoder = opus_decoder_create(16000, 1, &wrong);
	if (!encoder) {
		encoder = opus_encoder_create(48000, 2, OPUS_APPLICATION_RESTRICTED_LOWDELAY, &wrong);
		if (encoder) {
			opus_encoder_ctl(encoder, OPUS_SET_BITRATE(PAD_PACKET * 8 * 100));
			opus_encoder_ctl(encoder, OPUS_SET_VBR(0)); // o controle espera sempre 200 bytes
			opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(0));
			opus_encoder_ctl(encoder, OPUS_SET_BANDWIDTH(OPUS_BANDWIDTH_FULLBAND));
			make_table();
		}
	}
	return decoder && encoder;
}

void pad_codec_reset(void)
{
	if (encoder)
		opus_encoder_ctl(encoder, OPUS_RESET_STATE);
	memset(past, 0, sizeof past);
	phase = have = 0;
}

int pad_codec_mic(const uint8_t *packet, int bytes, int16_t pcm[PAD_MIC])
{
	const int n = decoder ? opus_decode(decoder, packet, bytes, pcm, PAD_MIC, 0) : 0;
	return n > 0 ? n : 0;
}

void pad_codec_ear(const int16_t *pcm, int n, void (*done)(const uint8_t packet[PAD_PACKET]))
{
	if (!encoder)
		return;
	for (int k = 0; k < n; k++) {
		memmove(past, past + 1, sizeof past - sizeof *past);
		past[TAPS - 1] = pcm[k];
		for (; phase < UP; phase += DOWN) {
			float v = 0;
			for (int i = 0; i < TAPS; i++)
				v += table[phase][i] * past[i];
			const int16_t s = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			frame[have * 2] = frame[have * 2 + 1] = s;
			if (++have < OUT)
				continue;
			have = 0;
			uint8_t packet[PAD_PACKET];
			if (opus_encode(encoder, frame, OUT, packet, PAD_PACKET) == PAD_PACKET)
				done(packet);
		}
		phase -= UP;
	}
}
