#include "headset.h"

#include <pthread.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "../plugins/voz-ps5/canal.h"
#include "pad_voice.h"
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
	EARS = 4,          // pacotes de 10 ms na fila do fone
	EAR_SAMPLES = 80,
	EAR_RING = 2048,
	EAR_LATE = 800,    // 100 ms guardados: atrasou, pula
	EAR_ALIVE_MS = 500,
};

// Estáticos: o console pode ainda escrever aqui enquanto o microfone fecha.
static uint8_t buffers[PACKETS][ROOM_BYTES] __attribute__((aligned(128)));
static VoicePacket packets[PACKETS] __attribute__((aligned(128)));
static void *voice;
static int turn; // o pacote mais antigo na fila
static int64_t looked_ms;
static bool told;
static SoundHeadset opener;
static int16_t half[SOUND_FRAME]; // no som aberto, cada pacote traz só meio quadro
static int have;

// O AnyLink 360 mostra o headset ligado num controle de Xbox One ou Series por cabo como se fosse um de Xbox 360, e também toca
// no fone o que recebe daqui: 16 bits, 8 kHz, o byte baixo primeiro (src/ampjack/xbox360/voice_360.c dele). Com outros headsets
// não se sabe em que formato mandar, e a voz fica na TV.
static uint8_t ear_buffers[EARS][EAR_SAMPLES * 2] __attribute__((aligned(128)));
static VoicePacket ears[EARS] __attribute__((aligned(128)));
static bool ear_sent[EARS], ear_told;
static volatile bool ear_on;
static volatile uint32_t ear_ms; // quando o fone tocou o último pacote
static int16_t ear_ring[EAR_RING];
static volatile uint32_t ear_from, ear_to; // contam sempre para a frente; a thread do som escreve, a da rede lê

// O controle de PS5 por cabo não aparece como headset: a voz dele vem do plugin voz-ps5, por uma memória dividida.
static Canal *canal;
static volatile bool canal_on;
static uint32_t canal_state;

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
	ear_on = false;
	if (voice)
		XamVoiceClose(voice);
	voice = NULL;
}

// As marcas que o AnyLink põe nos controles dele; os sem fio do próprio console vão de 0x10000000 a 0x10000003.
static bool from_anylink(const void *found)
{
	const uintptr_t at = (uintptr_t)found;
	if (at < 0x81000000u || at >= 0x82000000u || at & 3) // fora da memória do sistema não é o que se espera
		return false;
	const uint32_t mark = *(const volatile uint32_t *)at;
	return mark >= 0x10000005u && mark <= 0x1000000Bu;
}

// Passa ao fone o que a thread do som deixou guardado.
static void feed_ear(void)
{
	for (int i = 0; i < EARS; i++) {
		VoicePacket *p = &ears[i];
		if (ear_sent[i]) {
			if (p->status == STATUS_PENDING)
				continue;
			ear_sent[i] = false;
			if (!p->status) {
				ear_ms = (uint32_t)now_ms();
				if (!ear_told)
					xsdk_log_write("voz: o fone do controle esta tocando");
				ear_told = true;
			}
		}
		uint32_t from = ear_from;
		const uint32_t to = ear_to;
		__sync_synchronize();
		if (to - from > EAR_LATE)
			from = to - EAR_LATE / 2;
		if (to - from < EAR_SAMPLES) {
			ear_from = from;
			return;
		}
		for (int k = 0; k < EAR_SAMPLES; k++) {
			const uint16_t v = (uint16_t)ear_ring[from++ % EAR_RING];
			ear_buffers[i][k * 2] = (uint8_t)v;
			ear_buffers[i][k * 2 + 1] = (uint8_t)(v >> 8);
		}
		ear_from = from;
		memset(p, 0, sizeof *p);
		p->buffer = ear_buffers[i];
		p->size = sizeof ear_buffers[i];
		const uint32_t r = XamVoiceSubmitPacket(voice, 0, p);
		if (r) {
			xsdk_log_write("voz: o fone recusou o som: 0x%08X", (unsigned)r);
			ear_on = false; // volta para a TV
			return;
		}
		ear_sent[i] = true;
	}
}

// Acha a memória do plugin, se ele estiver carregado, pela marca.
static void look_canal(void)
{
	static const uint32_t mark[4] = CANAL_MARK;
	HANDLE module = 0;
	if (canal || XexGetModuleHandle("voz-ps5.xex", &module) != 0 || !module)
		return;
	const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)module;
	const uint32_t end = e->image_base + e->image_size;
	for (uint32_t at = e->image_base; at + sizeof(Canal) <= end; at += 4) {
		if (!(at & 0xFFF) && !MmIsAddressValid((const void *)(uintptr_t)at)) {
			at += 0x1000 - 4;
			continue;
		}
		Canal *c = (Canal *)(uintptr_t)at;
		if (c->mark[0] == mark[0] && c->mark[1] == mark[1] && c->mark[2] == mark[2] && c->mark[3] == mark[3] &&
			c->version == CANAL_VERSION) {
			canal = c;
			xsdk_log_write("voz: plugin do controle de PS5 em %08X", (unsigned)at);
			return;
		}
	}
}

// Um quadro do microfone do controle de PS5. Enquanto alguém chama isto, o plugin mantém o som do controle ligado.
static bool read_canal(int16_t pcm[SOUND_FRAME])
{
	if (!canal)
		return false;
	canal->beat++;
	const uint32_t state = canal->state;
	if (state != canal_state) {
		canal_state = state;
		xsdk_log_write("voz: controle de PS5: estado %u", (unsigned)state);
	}
	const bool on = state == CANAL_MIC || state == CANAL_MIC_FONE;
	if (on && !canal_on)
		canal->mic_from = canal->mic_to; // nada de voz velha
	canal_on = on;
	uint32_t from = canal->mic_from;
	const uint32_t to = canal->mic_to;
	__sync_synchronize();
	if (to - from > SOUND_FRAME * 8) // atrasou: pula
		from = to - SOUND_FRAME * 2;
	const bool ready = on && to - from >= SOUND_FRAME;
	for (int i = 0; ready && i < SOUND_FRAME; i++)
		pcm[i] = canal->mic[from++ % CANAL_RING];
	__sync_synchronize();
	canal->mic_from = from;
	return ready;
}

// O headset pode estar em qualquer um dos quatro controles.
static void look(void)
{
	for (uint32_t user = 0; user < 4; user++) {
		void *found = NULL;
		if (XamVoiceCreate(user, PACKETS + EARS, &found) || !found)
			continue;
		if (!XamVoiceHeadsetPresent(found)) {
			XamVoiceClose(found);
			continue;
		}
		voice = found;
		turn = 0;
		told = false;
		sound_headset_init(&opener);
		have = 0;
		const bool anylink = from_anylink(found);
		xsdk_log_write("voz: headset no controle %u%s", (unsigned)user + 1, anylink ? ", pelo AnyLink" : "");
		if (anylink)
			sound_headset_known(&opener, HEADSET_OPEN);
		memset(ear_sent, 0, sizeof ear_sent);
		ear_told = false;
		ear_ms = (uint32_t)now_ms() - EAR_ALIVE_MS;
		ear_from = ear_to;
		for (int i = 0; i < PACKETS; i++)
			if (!submit(i)) {
				drop();
				return;
			}
		ear_on = anylink;
		canal_on = false; // o headset de verdade vale mais
		pad_voice_close();
		return;
	}
	look_canal();
	if (!canal_on)
		pad_voice_look();
}

void headset_open(void) { looked_ms = -LOOK_MS; }
void headset_close(void)
{
	drop();
	canal_on = false; // sem os pedidos, o plugin solta o controle em um segundo
	pad_voice_close();
}
bool headset_present(void) { return voice != NULL || canal_on || pad_voice_on(); }

// Lê um pacote. Devolve se havia um; *ready diz se completou um quadro.
static bool read_packet(int16_t pcm[SOUND_FRAME], bool *ready)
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
	if (bytes == OPEN_BYTES) {
		memcpy(pcm, b, OPEN_BYTES);
		*ready = true;
	} else if (bytes == PACKED_BYTES) {
		const int before = opener.judged;
		int16_t open[SOUND_FRAME];
		const int n = sound_headset(&opener, b, open);
		if (have + n > SOUND_FRAME) // o formato mudou no meio de um quadro
			have = 0;
		memcpy(half + have, open, (size_t)n * sizeof *open);
		have += n;
		if (have == SOUND_FRAME) {
			memcpy(pcm, half, sizeof half);
			have = 0;
			*ready = true;
		}
		if (opener.judged != before && opener.judged == 150)
			xsdk_log_write("voz: formato do microfone %d (notas %d %d %d %d)", opener.best, (int)opener.score[0],
				(int)opener.score[1], (int)opener.score[2], (int)opener.score[3]);
	}
	if (!submit(turn))
		drop();
	turn = (turn + 1) % PACKETS;
	return true;
}

bool headset_read(int16_t pcm[SOUND_FRAME])
{
	if (ear_on)
		feed_ear();
	bool ready = false;
	while (!ready && read_packet(pcm, &ready))
		;
	return ready || (!voice && (read_canal(pcm) || (!canal_on && pad_voice_read(pcm))));
}

// ---- som na TV, ou no fone do controle ----

static void (*filler)(int16_t *, int);
static volatile bool speaking;
static pthread_t speaker;

// De 16 para 8 kHz. Verdadeiro se o fone está mesmo tocando: aí a TV fica quieta, para o microfone não devolver a voz.
static bool to_ear(const int16_t *pcm, int n)
{
	if (canal_on && canal->state == CANAL_MIC_FONE) {
		uint32_t to = canal->ear_to;
		for (int i = 0; i < n && to - canal->ear_from < CANAL_RING; i++)
			canal->ear[to++ % CANAL_RING] = pcm[i];
		__sync_synchronize();
		canal->ear_to = to;
		return true;
	}
	if (!ear_on)
		return pad_voice_play(pcm, n);
	uint32_t to = ear_to;
	for (int i = 0; i + 1 < n && to - ear_from < EAR_RING; i += 2)
		ear_ring[to++ % EAR_RING] = (int16_t)((pcm[i] + pcm[i + 1]) / 2);
	__sync_synchronize();
	ear_to = to;
	return (int32_t)((uint32_t)now_ms() - ear_ms) < EAR_ALIVE_MS; // com sinal: a outra thread pode marcar um instante depois
}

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
			if (to_ear(pcm, BLOCK))
				memset(pcm, 0, sizeof pcm);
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
	pthread_attr_setstacksize(&attr, 256 * 1024); // o Opus usa a pilha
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
