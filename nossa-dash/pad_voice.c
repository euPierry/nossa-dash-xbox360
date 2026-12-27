#include "pad_voice.h"

#include <stddef.h>

#include "../plugins/voz-bt/canal-bt.h"
#include "pad_codec.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"

_Static_assert(PAD_PACKET == BT_EAR_BYTES, "o pacote que sai é o que o plugin manda");

static CanalBt *canal;
static bool failed;
static volatile bool on, playing;
static uint32_t told;
static int16_t kept[SOUND_FRAME + PAD_MIC];
static int have;

static bool find(void)
{
	static const uint32_t mark[4] = BT_MARK;
	HANDLE module = 0;
	if (canal || failed)
		return canal != NULL;
	if (XexGetModuleHandle("voz-bt.xex", &module) != 0 || !module)
		return false;
	const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)(uintptr_t)module;
	const uint32_t end = e->image_base + e->image_size;
	for (uint32_t at = e->image_base; at + sizeof(CanalBt) <= end; at += 4) {
		if (!(at & 0xFFF) && !MmIsAddressValid((const void *)(uintptr_t)at)) {
			at += 0x1000 - 4;
			continue;
		}
		CanalBt *c = (CanalBt *)(uintptr_t)at;
		if (c->mark[0] != mark[0] || c->mark[1] != mark[1] || c->mark[2] != mark[2] || c->mark[3] != mark[3] || c->version != BT_VERSION)
			continue;
		failed = !pad_codec_open();
		xsdk_log_write("voz: plugin do Bluetooth em %08X%s", (unsigned)at, failed ? ", mas faltou memoria" : "");
		if (!failed)
			canal = c;
		return canal != NULL;
	}
	return false;
}

void pad_voice_look(void)
{
	if (!find() || canal->state != BT_SEM_CONTROLE)
		return;
	// O plugin só acha o controle quando o AnyLink manda algo a ele. Uma vibração de força zero basta, e ninguém sente.
	static const INPUT_VIBRATION still = { 0 };
	for (uint32_t user = 0; user < 4; user++)
		(void)XamInputSetState(user, 0, &still);
}

bool pad_voice_on(void) { return on; }

bool pad_voice_read(int16_t pcm[SOUND_FRAME])
{
	if (!canal)
		return false;
	canal->beat++;
	const uint32_t state = canal->state;
	if (state != told) {
		told = state;
		xsdk_log_write("voz: controle de PS5 no Bluetooth: estado %u, fone %u", (unsigned)state, (unsigned)canal->jack);
	}
	const bool hearing = state == BT_MIC || state == BT_MIC_FONE;
	if (hearing && !on) { // nada de voz velha
		canal->mic_from = canal->mic_to;
		have = 0;
	}
	on = hearing;
	uint32_t from = canal->mic_from;
	const uint32_t to = canal->mic_to;
	__sync_synchronize();
	if (to - from > BT_MIC_RING / 2) // atrasou: pula
		from = to - 4;
	while (on && have < SOUND_FRAME && from != to)
		have += pad_codec_mic(canal->mic[from++ % BT_MIC_RING], BT_MIC_BYTES, kept + have);
	__sync_synchronize();
	canal->mic_from = from;
	if (!on || have < SOUND_FRAME)
		return false;
	for (int i = 0; i < SOUND_FRAME; i++)
		pcm[i] = kept[i];
	have -= SOUND_FRAME;
	for (int i = 0; i < have; i++)
		kept[i] = kept[SOUND_FRAME + i];
	return true;
}

static void push(const uint8_t packet[PAD_PACKET])
{
	const uint32_t to = canal->ear_to;
	if (to - canal->ear_from >= BT_EAR_RING)
		return;
	uint8_t *slot = canal->ear[to % BT_EAR_RING];
	for (int i = 0; i < PAD_PACKET; i++)
		slot[i] = packet[i];
	__sync_synchronize();
	canal->ear_to = to + 1;
}

bool pad_voice_play(const int16_t *pcm, int n)
{
	if (!on) {
		playing = false;
		return false;
	}
	if (!playing)
		pad_codec_reset();
	playing = true;
	pad_codec_ear(pcm, n, push);
	return canal->state == BT_MIC_FONE;
}

void pad_voice_close(void) { on = false; } // sem os pedidos, o plugin desliga o microfone em um segundo
