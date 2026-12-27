// SPDX-License-Identifier: GPL-3.0-or-later
//
// Microfone e som do controle de PS5 (DualSense) por Bluetooth, para a voz da dash.
//
// Quem cuida do adaptador Bluetooth é o AnyLink 360, que só lê os botões. Este plugin entra no meio da conversa dele com o
// driver USB do console: troca, na memória do AnyLink, o endereço da chamada UsbdQueueAsyncTransfer por uma função daqui.
// Nada muda no arquivo dele nem no kernel; reiniciou, saiu. Com isso ele:
//   - aprende por onde o AnyLink fala com o controle, lendo o que ele manda;
//   - pega os pacotes do microfone, que o AnyLink leria como botões, e os esconde dele;
//   - manda ao controle os pacotes de som que a dash prepara.
//
// O formato dos relatórios do controle vem do DS5Dongle (https://github.com/awalol/DS5Dongle, MIT, Copyright (c) 2026
// awalol), que faz o microfone e o som funcionarem por Bluetooth. A conversa com o driver USB segue o AmpJack
// (https://github.com/Roasted-Codes/AmpJack, xbox360/usbd.h, GPL-3.0): por isso este plugin é GPL-3.0 (LICENSE nesta pasta).
//
// NÃO FOI TESTADO NUM CONSOLE.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "canal-bt.h"
#include "xsdk/kernel.h"
#include "xsdk/plugin.h"

// Um plugin não tem a biblioteca do C, e o compilador chama estas duas por conta própria.
void *memset(void *to, int value, size_t bytes)
{
	for (uint8_t *p = to; bytes; bytes--)
		*p++ = (uint8_t)value;
	return to;
}

void *memcpy(void *restrict to, const void *restrict from, size_t bytes)
{
	const uint8_t *q = from;
	for (uint8_t *p = to; bytes; bytes--)
		*p++ = *q++;
	return to;
}

#define FOLDER "\\Device\\Harddisk0\\Partition1\\NossaDash\\"

enum {
	KERNEL = 17559,
	TIMER_DPC = 0x801721D0, // o DPC do driver USB: de lá sai o processador dele

	IN_BYTES = 512,     // quanto o AnyLink pede de cada vez ao adaptador
	EVENT_MAX = 64,
	REPORT_STATE = 78,  // 0x31: volumes e por onde o som entra e sai
	REPORT_MIC = 142,   // 0x32: liga e desliga o microfone
	REPORT_SOUND = 398, // 0x36: um quadro de som
	PIECE = 300,        // o menor adaptador aceita 310 bytes por pacote: o som vai em dois
	SENDS = 6,
	AHEAD = 1,          // pacotes nossos ainda com o adaptador quando sai o próximo: a fila dele é a mesma do AnyLink

	PERIOD = 532000,    // 10,667 ms no relógio de 49,875 MHz
	MS = 49875,
	QUIET_MS = 1000,    // sem a dash pedir
	MIC_AGAIN_MS = 500,
	MIC_LOST_MS = 400,
	STUCK_MS = 1000,
	EAR_START = 4,      // quadros guardados antes de começar: a voz chega de 20 em 20 ms
	EAR_LATE = 10,
	EAR_LOST_MS = 500,
};

typedef struct Transfer {
	uint32_t endpoint;
	void *done;
	uint32_t saved;
	uint32_t link;
	uint8_t flags, state, controller, index;
	void *buffer;
	uint32_t length;
} Transfer;

typedef struct Dpc {
	uint16_t type;
	uint8_t inserted, processor;
	void *next, *back;
	void (*run)(struct Dpc *, void *, void *, void *);
	void *context, *a, *b;
} Dpc;

typedef int32_t (*Done)(Transfer *, int32_t);

_Static_assert(offsetof(Transfer, buffer) == 0x14 && sizeof(Transfer) == 0x1C, "formato do kernel 17559");

static void (*dpc_init)(Dpc *, void *, void *);
static uint32_t (*dpc_insert)(Dpc *, void *, void *);
static void (*queue_transfer)(void *node, Transfer *);

#ifndef SIMULATION
// O nível de interrupção do processador (o kernel lê o mesmo byte): 2 ou mais é um DPC.
static inline int level(void)
{
	uint32_t v;
	__asm__ volatile("lbz %0, 0x18(13)" : "=r"(v));
	return (int)v;
}

static inline uint32_t ticks(void)
{
	uint32_t v;
	__asm__ volatile("mftb %0" : "=r"(v));
	return v;
}
#endif

// ---- estado: fora "link", que nasce onde o AnyLink manda o pacote, tudo roda no DPC do driver USB, um de cada vez ----

static CanalBt canal = { .mark = BT_MARK, .version = BT_VERSION };
static uint8_t processor;

typedef struct {
	volatile bool on;
	void *node;
	uint32_t out;          // por onde sai o que vai ao controle
	uint16_t handle, cid;  // a ligação e o canal dos relatórios
	uint16_t first;        // as marcas do primeiro pedaço, iguais às do AnyLink
} Link;
static Link link;

static Done in_done, event_done;
static bool in_armed;    // o AnyLink está ouvindo o adaptador: enquanto está, o adaptador existe
static bool event_ready; // já se sabe onde começa um evento
static int event_left, event_asked;
static int outstanding;  // pacotes nossos que o adaptador ainda não disse que mandou
static uint32_t moved_at; // quando essa conta mudou

typedef struct {
	Transfer t;
	volatile bool busy;
} Send;
static Send sends[SENDS];
static uint8_t send_buffer[SENDS][512] __attribute__((aligned(4096))); // nenhum passa de uma página
static uint8_t report[1 + REPORT_SOUND];

typedef struct {
	Dpc dpc;
	volatile uint32_t busy;
} Later;
static Later later[8];
static Dpc tick_dpc;

static uint32_t beat, beat_at, mic_at, mic_asked, next_sound, sound_at;
static bool wanted, prepared, mic_told, playing, sounding;
static uint8_t sequence, counter;
static uint32_t mic_frames, sound_frames, sent_bad;

// O DPC não pode gravar arquivo: deixa recado, e a thread anota.
typedef struct {
	const char *what;
	uint32_t a, b;
} Note;
static Note notes[64];
static volatile uint32_t note_to, note_from;

static void note(const char *what, uint32_t a, uint32_t b)
{
	if (note_to - note_from >= 64)
		return;
	notes[note_to % 64] = (Note){ what, a, b };
	__sync_synchronize();
	note_to++;
}

static uint32_t since(uint32_t then) { return ticks() - then; }
static int u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void put16(uint8_t *p, int v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

// O CRC que o controle confere conta também o 0xA2 que vai na frente do relatório.
static uint32_t check(const uint8_t *p, int n)
{
	static const uint32_t half[16] = {
		0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
		0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
	};
	uint32_t c = 0xFFFFFFFFu;
	for (int i = 0; i < n; i++) {
		c ^= p[i];
		c = c >> 4 ^ half[c & 15];
		c = c >> 4 ^ half[c & 15];
	}
	return ~c;
}

static void lose(const char *why, uint32_t a)
{
	if (!link.on)
		return;
	link.on = false;
	note(why, a, 0);
	outstanding = 0;
	prepared = mic_told = playing = sounding = false;
	canal.state = BT_SEM_CONTROLE;
	canal.jack = 0;
}

// ---- o que o AnyLink manda ----

// Um relatório 0x31 inteiro, com o CRC certo: só um controle de PS5 recebe isso. Pode rodar na thread do AnyLink.
static void learn(void *node, const Transfer *t)
{
	const uint8_t *b = t->buffer;
	const int n = 1 + REPORT_STATE; // com o 0xA2
	if (t->length != (uint32_t)n + 8 || !b || b[8] != 0xA2 || b[9] != 0x31 || u16(b + 2) != n + 4 || u16(b + 4) != n)
		return;
	const int handle = u16(b) & 0x0FFF, cid = u16(b + 6);
	if (link.on && (link.handle != handle || (link.cid == cid && link.node == node))) // um controle por vez
		return;
	const uint32_t sum = check(b + 8, n - 4);
	const uint8_t *end = b + 8 + n - 4;
	if ((sum & 0xFF) != end[0] || (sum >> 8 & 0xFF) != end[1] || (sum >> 16 & 0xFF) != end[2] || sum >> 24 != end[3])
		return;
	link.on = false;
	__sync_synchronize();
	link.node = node;
	link.out = t->saved;
	link.handle = (uint16_t)handle;
	link.cid = (uint16_t)cid;
	link.first = (uint16_t)(u16(b) & 0xF000);
	in_armed = event_ready = false; // vale a partir do próximo pedido dele
	__sync_synchronize();
	link.on = true;
	note("controle de PS5 no Bluetooth (ligacao, canal)", (uint32_t)handle, (uint32_t)cid);
}

// ---- o que o adaptador entrega ----

static void take_mic(const uint8_t *opus)
{
	mic_at = ticks();
	if (!mic_frames++)
		note("primeiro pacote do microfone", (uint32_t)opus[0] << 24 | (uint32_t)opus[1] << 16 | (uint32_t)opus[2] << 8 | opus[3], 0);
	const uint32_t to = canal.mic_to;
	if (!wanted || to - canal.mic_from >= BT_MIC_RING)
		return;
	__builtin_memcpy(canal.mic[to % BT_MIC_RING], opus, BT_MIC_BYTES);
	__sync_synchronize();
	canal.mic_to = to + 1;
}

static int32_t on_in(Transfer *t, int32_t status)
{
	const Done done = in_done;
	uint8_t *b = t->buffer;
	in_armed = false;
	if (status) // tirado da porta, ou um erro: se ele ainda existir, o próximo pacote do AnyLink ensina de novo
		lose("o adaptador parou", (uint32_t)status);
	const uint32_t n = t->length;
	if (!status && link.on && n >= 12 && n <= IN_BYTES && (u16(b) & 0x0FFF) == link.handle && (u16(b) & 0x3000) != 0x1000 &&
		u16(b + 2) + 4 <= (int)n && b[8] == 0xA1 && b[9] == 0x31) {
		const int length = u16(b + 4);
		if ((b[10] & 2) && length >= 4 + BT_MIC_BYTES && n >= 12 + BT_MIC_BYTES) {
			take_mic(b + 12);
			// O AnyLink leria o som como botões. Vazio, ele só pede o próximo.
			b[2] = b[3] = 0;
			t->length = 0;
		} else if (length > 56) {
			const uint32_t jack = b[8 + 56] & 1;
			if (jack != canal.jack) {
				canal.jack = jack;
				note(jack ? "fone ligado no controle" : "sem fone no controle", 0, 0);
			}
		}
	}
	return done ? done(t, status) : 0;
}

// O adaptador diz quantos pacotes saíram, sem dizer de quem eram. Tira os nossos da conta do AnyLink.
static void take_event(uint8_t *b, int n)
{
	if (n >= 7 && b[0] == 0x13)
		for (int i = 0; i < b[2] && 7 + i * 4 <= n; i++) {
			uint8_t *const count = b + 5 + i * 4;
			if ((u16(b + 3 + i * 4) & 0x0FFF) != link.handle)
				continue;
			const int ours = u16(count) < outstanding ? u16(count) : outstanding;
			outstanding -= ours;
			moved_at = ticks();
			put16(count, u16(count) - ours);
		}
	else if (n >= 6 && b[0] == 0x05 && !b[2] && (u16(b + 3) & 0x0FFF) == link.handle)
		lose("o controle desligou (motivo)", b[5]);
}

static int32_t on_event(Transfer *t, int32_t status)
{
	const Done done = event_done;
	const int n = (int)t->length;
	if (status || n > EVENT_MAX) {
		event_ready = false;
	} else if (link.on && n > 0) {
		uint8_t *b = t->buffer;
		const bool whole = n >= 7 && b[0] == 0x13 && b[1] == 1 + 4 * b[2] && n == 2 + b[1];
		if (!event_ready && !whole) {
			event_ready = n < event_asked; // um pedaço curto fecha um evento: o próximo começa do zero
			event_left = 0;
		} else if (event_left > 0) {
			event_left -= n;
		} else if (n >= 2) {
			event_ready = true;
			event_left = 2 + b[1] - n;
			take_event(b, n);
		}
	}
	return done ? done(t, status) : 0;
}

// ---- no lugar da chamada do kernel ----

static void run_later(Dpc *dpc, void *context, void *node, void *t)
{
	(void)dpc;
	queue_transfer(node, t);
	__sync_synchronize();
	((Later *)context)->busy = 0;
}

static bool empty(const uint8_t *b, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++)
		if (b[i])
			return false;
	return true;
}

static void on_queue(void *node, Transfer *t)
{
	if (t->buffer && t->length) {
		learn(node, t);
		if (link.on && node == link.node) {
			if (t->length == IN_BYTES && t->endpoint != link.out) {
				if (t->done != (void *)on_in)
					in_done = (Done)t->done;
				t->done = (void *)on_in;
				in_armed = true;
			} else if (t->length >= 16 && t->length <= EVENT_MAX && !(t->length & 15) && t->endpoint != link.out &&
				t->done != (void *)on_event && empty(t->buffer, t->length)) { // ele limpa o lugar antes de ouvir
				event_done = (Done)t->done;
				event_asked = (int)t->length;
				t->done = (void *)on_event;
			}
		}
	}
	// O driver USB não tem trava. O AnyLink chama da thread dele; com o nosso som saindo ao mesmo tempo, as duas filas se
	// atropelariam. O que não vem do DPC passa a ir por um.
	if (link.on && node == link.node && level() < 2)
		for (int i = 0; i < 8; i++)
			if (__sync_bool_compare_and_swap(&later[i].busy, 0, 1)) {
				if (dpc_insert(&later[i].dpc, node, t))
					return;
				later[i].busy = 0;
				break;
			}
	queue_transfer(node, t);
}

// ---- o que vai ao controle ----

static int32_t on_sent(Transfer *t, int32_t status)
{
	Send *s = (Send *)t;
	s->busy = false;
	if (status) {
		sent_bad++;
		if (outstanding)
			outstanding--; // este o adaptador nem recebeu
	}
	return 0;
}

static Send *free_send(int skip)
{
	for (int i = 0; i < SENDS; i++)
		if (!sends[i].busy && !skip--)
			return &sends[i];
	return NULL;
}

// report[0] é o 0xA2. Todos os pedaços entram na fila de uma vez: nada do AnyLink pode cair no meio.
static bool send_report(int bytes)
{
	const int total = 1 + bytes + 4, pieces = (total + PIECE - 1) / PIECE;
	if (!link.on || !in_armed || !free_send(pieces - 1))
		return false;
	report[0] = 0xA2;
	report[2] = (uint8_t)(sequence++ << 4);
	const uint32_t sum = check(report, 1 + bytes - 4);
	for (int i = 0; i < 4; i++)
		report[1 + bytes - 4 + i] = (uint8_t)(sum >> 8 * i);
	int done = 0;
	for (int k = 0; k < pieces; k++) {
		Send *s = free_send(0);
		uint8_t *b = send_buffer[s - sends];
		const int n = total - done < PIECE ? total - done : PIECE;
		put16(b, link.handle | (k ? 0x1000 : link.first));
		put16(b + 2, n);
		if (!k) {
			put16(b + 4, 1 + bytes);
			put16(b + 6, link.cid);
			__builtin_memcpy(b + 8, report, (size_t)(n - 4));
		} else {
			__builtin_memcpy(b + 4, report + done - 4, (size_t)n);
		}
		done += n;
		__builtin_memset(&s->t, 0, sizeof s->t);
		s->t.endpoint = s->t.saved = link.out;
		s->t.done = (void *)on_sent;
		s->t.flags = 1;
		s->t.buffer = b;
		s->t.length = (uint32_t)n + 4;
		s->busy = true;
		if (!outstanding++)
			moved_at = ticks();
		__sync_synchronize();
		queue_transfer(link.node, &s->t);
	}
	return true;
}

static void start_report(int id)
{
	__builtin_memset(report, 0, sizeof report);
	report[1] = (uint8_t)id;
}

// Só os volumes e os caminhos do som; as luzes e a vibração continuam com o AnyLink.
static bool send_state(void)
{
	start_report(0x31);
	uint8_t *const s = report + 4;
	report[3] = 0x10;
	s[0] = 0xF0; // valem os volumes do fone, do alto-falante e do microfone, e o caminho
	s[1] = 0x02; // vale o mudo
	s[4] = 0x60;
	s[5] = 0x64;
	s[6] = 0x40;
	s[7] = 0x0C; // microfone automático (o do fone, se houver), sem eco e sem ruído
	return send_report(REPORT_STATE);
}

static bool send_mic(bool on)
{
	start_report(0x32);
	report[3] = 0x91;
	report[4] = 1;
	report[5] = on ? 0x03 : 0x02;
	return send_report(REPORT_MIC);
}

static bool send_sound(const uint8_t *opus)
{
	start_report(0x36);
	uint8_t *const r = report + 1;
	r[2] = 0x91;
	r[3] = 7;
	r[4] = 0xFF;
	for (int i = 5; i < 10; i++)
		r[i] = 64;
	r[10] = counter++;
	r[11] = 0x92; // a vibração, parada: o controle espera por ela
	r[12] = 64;
	r[77] = canal.jack ? 0x96 : 0x93; // fone, ou o alto-falante do controle
	r[78] = BT_EAR_BYTES;
	__builtin_memcpy(r + 79, opus, BT_EAR_BYTES);
	return send_report(REPORT_SOUND);
}

static void on_tick(Dpc *dpc, void *context, void *a, void *b)
{
	(void)dpc, (void)context, (void)a, (void)b;
	if (canal.beat != beat) {
		beat = canal.beat;
		beat_at = ticks();
		if (!wanted) {
			canal.ear_from = canal.ear_to;
			mic_at = ticks() - MIC_LOST_MS * MS;
			mic_asked = ticks() - MIC_AGAIN_MS * MS;
		}
		wanted = true;
	} else if (wanted && since(beat_at) > QUIET_MS * MS) {
		wanted = false;
	}
	// Sem ver as confirmações do adaptador, as nossas estragariam a conta do AnyLink.
	if (!link.on || !event_ready)
		return;
	if (outstanding && since(moved_at) > STUCK_MS * MS) { // uma confirmação se perdeu
		note("o adaptador nao confirmou (pacotes)", (uint32_t)outstanding, 0);
		outstanding = 0;
	}
	if (!wanted) {
		playing = sounding = prepared = false;
		canal.state = BT_PRONTO;
		if (mic_told && outstanding <= AHEAD && send_mic(false)) {
			mic_told = false;
			note("som do controle desligado (microfone, som)", mic_frames, sound_frames);
			note("pacotes que nao sairam", sent_bad, 0);
			mic_frames = sound_frames = sent_bad = 0;
		}
		return;
	}
	const bool hearing = mic_frames && since(mic_at) < MIC_LOST_MS * MS;
	canal.state = !hearing ? BT_PRONTO : sounding ? BT_MIC_FONE : BT_MIC;
	mic_told |= hearing;
	if (sounding && since(sound_at) > EAR_LOST_MS * MS)
		sounding = false;
	if (outstanding > AHEAD)
		return;
	if (!prepared) {
		prepared = send_state();
		return;
	}
	if (!hearing && since(mic_asked) >= MIC_AGAIN_MS * MS) {
		if (send_mic(true)) {
			mic_told = true;
			mic_asked = ticks();
		}
		return;
	}
	const uint32_t to = canal.ear_to;
	__sync_synchronize();
	if (to - canal.ear_from > EAR_LATE)
		canal.ear_from = to - EAR_START;
	const uint32_t ready = to - canal.ear_from;
	if (!playing) {
		if (!hearing || ready < EAR_START)
			return;
		playing = true;
		next_sound = ticks();
	}
	if ((int32_t)since(next_sound) < 0)
		return;
	if (!ready) { // a dash parou de mandar: junta de novo antes de voltar
		playing = false;
		return;
	}
	if (send_sound(canal.ear[canal.ear_from % BT_EAR_RING])) {
		sound_frames++;
		sounding = true;
		sound_at = ticks();
		__sync_synchronize();
		canal.ear_from++;
		next_sound += PERIOD;
		if ((int32_t)since(next_sound) > 4 * PERIOD)
			next_sound = ticks();
	}
}

// ---- thread ----

static uint32_t peek(uint32_t at) { return MmIsAddressValid((const void *)(uintptr_t)at) ? *(const volatile uint32_t *)(uintptr_t)at : 0; }

static uint32_t call[3]; // UsbdOpenDefaultEndpoint, UsbdOpenEndpoint e UsbdQueueAsyncTransfer: o AnyLink guarda as três seguidas
static uint32_t patched[4];
static int patches;

// Procura na memória do AnyLink onde ele guarda a chamada. Vale para qualquer versão que guarde as três juntas.
static void enter_anylink(void)
{
	HANDLE module = 0;
	if (patches || XexGetModuleHandle("AnyLink360.xex", &module) != 0 || !module)
		return;
	const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)(uintptr_t)module;
	const uint32_t end = e->image_base + e->image_size;
	for (uint32_t page = e->image_base; page < end; page += 0x1000) {
		if (!MmIsAddressValid((const void *)(uintptr_t)page))
			continue;
		for (uint32_t at = page; at < page + 0x1000; at += 4) {
			const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)at;
			if (*p != call[2] || at < e->image_base + 8 || !MmIsAddressValid((const void *)(uintptr_t)(at - 8)) ||
				p[-1] != call[1] || p[-2] != call[0] || patches == 4)
				continue;
			patched[patches++] = at;
		}
	}
	for (int i = 0; i < patches; i++) {
		*(volatile uint32_t *)(uintptr_t)patched[i] = (uint32_t)(uintptr_t)on_queue;
		xsdk_plugin_log("dentro do AnyLink em %08X", (unsigned)patched[i]);
	}
}

void plugin_main(HANDLE module)
{
	(void)module;
	xsdk_plugin_log_open(FOLDER "voz-bt.log");
	if (XboxKrnlVersion->build != KERNEL) {
		xsdk_plugin_log("kernel %u: so conheco o %u", (unsigned)XboxKrnlVersion->build, (unsigned)KERNEL);
		return;
	}
	static const uint16_t numbers[5] = { 0x6F, 0x7B, 746, 747, 748 };
	void *found[5];
	HANDLE kernel;
	if (XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0)
		return;
	for (int i = 0; i < 5; i++) {
		found[i] = NULL;
		if (!NT_SUCCESS(XexGetProcedureAddress(kernel, numbers[i], &found[i])) || !found[i]) {
			xsdk_plugin_log("falta a chamada %u do kernel", (unsigned)numbers[i]);
			return;
		}
	}
	if (peek(TIMER_DPC) >> 16 != 0x0013) {
		xsdk_plugin_log("o kernel nao e o esperado: nada feito");
		return;
	}
	*(void **)&dpc_init = found[0];
	*(void **)&dpc_insert = found[1];
	*(void **)&queue_transfer = found[4];
	for (int i = 0; i < 3; i++)
		call[i] = (uint32_t)(uintptr_t)found[2 + i];
	processor = (uint8_t)(peek(TIMER_DPC) & 0xFF);
	dpc_init(&tick_dpc, (void *)on_tick, NULL);
	tick_dpc.processor = processor;
	for (int i = 0; i < 8; i++) {
		dpc_init(&later[i].dpc, (void *)run_later, &later[i]);
		later[i].dpc.processor = processor;
	}

	uint32_t state = 0, turns = 0;
	for (;;) { // sair descarregaria o plugin com o AnyLink ainda apontando para ele
		const int64_t wait = -(int64_t)(wanted ? 2 : 20) * 10000;
		(void)KeDelayExecutionThread(0, 0, &wait);
		if (!patches && !(turns++ % 50))
			enter_anylink();
		dpc_insert(&tick_dpc, NULL, NULL);
		while (note_from != note_to) {
			__sync_synchronize();
			const Note n = notes[note_from % 64];
			__sync_synchronize();
			note_from++;
			xsdk_plugin_log("%s: 0x%08X 0x%08X", n.what, (unsigned)n.a, (unsigned)n.b);
		}
		if (canal.state != state) {
			state = canal.state;
			xsdk_plugin_log("estado %u", (unsigned)state);
		}
	}
}
