#include "headset.h"

#include <pthread.h>
#include <string.h>
#include <time.h>

#include "xsdk/audio.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"

// ---- microfone ----

// O que se sabe destas chamadas vem do xenia-edge (src/xenia/kernel/xam/xam_voice.cc e kernel/voice_headset.cc), que as
// refaz para os jogos. Falta conferir num console de verdade: o primeiro pacote vai inteiro para o registro.
typedef struct {
	volatile uint32_t status; // STATUS_PENDING até o console terminar
	uint32_t transferred;
	void *buffer;
	uint32_t size; // na gravação, em bytes já comprimidos; o console pode devolver até quatro vezes isso
	uint32_t unknown;
	uint32_t format;
} VoicePacket;

_Static_assert(sizeof(VoicePacket) == 0x18, "o pacote de voz do console tem 24 bytes");

uint32_t XamVoiceCreate(uint32_t user_index, uint32_t max_packets, void **voice);
uint32_t XamVoiceHeadsetPresent(void *voice);
uint32_t XamVoiceSubmitPacket(void *voice, uint32_t record, VoicePacket *packet);
uint32_t XamVoiceClose(void *voice);

enum {
	PACKETS = 4,
	PACKED_BYTES = SOUND_FRAME / 2, // 20 ms, como os jogos pedem
	OPEN_BYTES = SOUND_FRAME * 2,
	ROOM_BYTES = 3200, // o maior pacote que o console aceita, já aberto
	LOOK_MS = 1000,    // de quanto em quanto procura um headset
};

// Estáticos: o console pode ainda escrever aqui enquanto o microfone fecha.
static uint8_t buffers[PACKETS][ROOM_BYTES] __attribute__((aligned(128)));
static VoicePacket packets[PACKETS] __attribute__((aligned(128)));
static void *voice;
static int turn; // o pacote mais antigo na fila
static int64_t looked_ms;
static bool told;
static SoundHeadset opener;

static int64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool submit(int i)
{
	VoicePacket *p = &packets[i];
	memset(p, 0, sizeof *p);
	p->buffer = buffers[i];
	p->size = PACKED_BYTES;
	const uint32_t r = XamVoiceSubmitPacket(voice, 1, p);
	if (r)
		xsdk_log_write("voz: o microfone recusou o pedido: 0x%08X", (unsigned)r);
	return !r;
}

static void drop(void)
{
	if (voice)
		XamVoiceClose(voice);
	voice = NULL;
}

// O headset pode estar em qualquer um dos quatro controles.
static void look(void)
{
	for (uint32_t user = 0; user < 4; user++) {
		void *found = NULL;
		if (XamVoiceCreate(user, PACKETS, &found) || !found)
			continue;
		if (!XamVoiceHeadsetPresent(found)) {
			XamVoiceClose(found);
			continue;
		}
		voice = found;
		turn = 0;
		told = false;
		sound_headset_init(&opener);
		xsdk_log_write("voz: headset no controle %u", (unsigned)user + 1);
		for (int i = 0; i < PACKETS; i++)
			if (!submit(i)) {
				drop();
				return;
			}
		return;
	}
}

void headset_open(void) { looked_ms = -LOOK_MS; }
void headset_close(void) { drop(); }
bool headset_present(void) { return voice != NULL; }

bool headset_read(int16_t pcm[SOUND_FRAME])
{
	if (!voice) {
		const int64_t now = now_ms();
		if (now - looked_ms < LOOK_MS)
			return false;
		looked_ms = now;
		look();
		return false;
	}
	VoicePacket *p = &packets[turn];
	const uint32_t status = p->status;
	if (status == STATUS_PENDING)
		return false;
	__sync_synchronize();
	const uint8_t *b = buffers[turn];
	const uint32_t bytes = p->transferred ? p->transferred : p->size;
	if (!told) {
		told = true;
		xsdk_log_write("voz: primeiro pacote: estado 0x%08X, %u bytes, tamanho %u, formato %u, "
			"%02X%02X%02X%02X %02X%02X%02X%02X", (unsigned)status, (unsigned)p->transferred, (unsigned)p->size,
			(unsigned)p->format, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
	}
	if (status) { // tiraram o headset
		xsdk_log_write("voz: o headset saiu: 0x%08X", (unsigned)status);
		drop();
		return false;
	}
	bool got = true;
	if (bytes == OPEN_BYTES) {
		memcpy(pcm, b, OPEN_BYTES);
	} else if (bytes == PACKED_BYTES) {
		const int before = opener.judged;
		sound_headset(&opener, b, pcm);
		if (opener.judged != before && opener.judged == 150)
			xsdk_log_write("voz: formato do microfone %d (notas %d %d %d)", opener.best, (int)opener.score[0],
				(int)opener.score[1], (int)opener.score[2]);
	} else {
		got = false;
	}
	if (!submit(turn))
		drop();
	turn = (turn + 1) % PACKETS;
	return got;
}

// ---- som na TV ----

static void (*filler)(int16_t *, int);
static volatile bool speaking;
static pthread_t speaker;

static void *feed(void *unused)
{
	(void)unused;
	enum { BLOCK = XSDK_AUDIO_FRAME_SAMPLES }; // em 16 kHz, dá três quadros do console em 48 kHz
	static int16_t pcm[BLOCK];
	static float high[BLOCK * 3];
	SoundRise rise = { 0 };
	int part = 3;
	while (speaking) {
		float *frame;
		const NTSTATUS status = xsdk_audio_next_frame(100, &frame);
		if (status == STATUS_IO_TIMEOUT)
			continue;
		if (!NT_SUCCESS(status))
			break;
		if (part == 3) {
			filler(pcm, BLOCK);
			sound_rise(&rise, pcm, BLOCK, high);
			part = 0;
		}
		memset(frame, 0, XSDK_AUDIO_FRAME_FLOATS * sizeof *frame);
		memcpy(frame + XSDK_AUDIO_FRONT_LEFT * BLOCK, high + part * BLOCK, BLOCK * sizeof *frame);
		memcpy(frame + XSDK_AUDIO_FRONT_RIGHT * BLOCK, high + part * BLOCK, BLOCK * sizeof *frame);
		part++;
		xsdk_audio_queue_frame();
	}
	return NULL;
}

bool speaker_open(void (*fill)(int16_t *, int))
{
	const NTSTATUS status = xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_DEFAULT);
	if (!NT_SUCCESS(status)) {
		xsdk_log_write("voz: sem saida de som: 0x%08X", (unsigned)status);
		return false;
	}
	filler = fill;
	speaking = true;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 64 * 1024);
	speaking = pthread_create(&speaker, &attr, feed, NULL) == 0;
	pthread_attr_destroy(&attr);
	if (!speaking)
		xsdk_audio_close();
	return speaking;
}

void speaker_close(void)
{
	if (!speaking)
		return;
	speaking = false;
	pthread_join(speaker, NULL);
	xsdk_audio_close();
}
