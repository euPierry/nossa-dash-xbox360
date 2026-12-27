// SPDX-License-Identifier: GPL-3.0-or-later
//
// Microfone e fone do controle de PS5 (DualSense) por cabo, para a voz da dash.
//
// O AnyLink 360 cuida dos botões do controle (interface 3) e deixa o som de lado (interfaces 1 e 2). Este plugin pede ao
// console só a parte do som, e só a usa enquanto a dash está com a voz aberta. Não grava nada na flash; reiniciou, saiu.
//
// A conversa com o driver USB do console segue o que o AmpJack descobriu (https://github.com/Roasted-Codes/AmpJack,
// xbox360/usbd.h e xw_plugin.c, GPL-3.0): por isso este plugin também é GPL-3.0 (veja LICENSE nesta pasta).
//
// O SOM NÃO FOI TESTADO NUM CONSOLE. O DualSense é USB 2.0 rápido e cai no controlador EHCI; o AmpJack só conferiu o som
// pelo OHCI, dos aparelhos mais lentos. Por isso ele tem dois modos:
//   sem NossaDash\voz-ps5-ligar.txt: só copia para NossaDash\voz-ps5-usb.bin o trecho do kernel que cuida disso, e sai;
//   com o arquivo: passa a atender o controle, e anota cada passo em NossaDash\voz-ps5.log.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "canal.h"
#include "filtro.h"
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

#define FOLDER "\\Device\\Harddisk0\\Partition1\\NossaDash\\" // arquivos soltos: o FTP da dash não cria pastas aqui

enum {
	KERNEL = 17559,
	DRIVER_LIST = 0x801A8048,
	CONTROLLERS = 0x801A8230,
	TIMER_DPC = 0x801721D0,
	WIRELESS_DRIVER = 0x80172598,
	CODE_FROM = 0x800D5000,
	CODE_TO = 0x800E2000,

	ISOCH = 1,
	// No EHCI cada posição do pedido é um microquadro (1/8 de ms), e o endpoint tem lugar para 16 ms. O console conta o
	// resultado numa área da pilha com 48 posições: um pedido maior escreveria por cima do resto (lido no kernel 17559).
	BLOCKS = 3,
	FRAMES = 4, // ms por bloco
	SLOTS = 48,
	MIC_INTERFACE = 2,
	MIC_ENDPOINT = 0x82,
	MIC_BYTES = 196, // dois canais; 48 amostras, às vezes 49
	EAR_INTERFACE = 1,
	EAR_ENDPOINT = 0x01,
	EAR_ROOM = 392,
	EAR_BYTES = 384, // quatro canais: o fone são os dois primeiros; os outros dois são a vibração
	ONCE = 1,        // no OHCI é o intervalo; no EHCI, pacotes por microquadro (até 3), e não o bInterval

	TICK_MS = 10,
	QUIET_TICKS = 100, // 1 s sem a dash pedir: solta
	STUCK_TICKS = 50,
	SETTLE_TICKS = 150, // espera o AnyLink ligar os botões primeiro
	PROVE_BLOCKS = 120, // meio segundo de microfone bom antes de abrir o fone
	BAD_BLOCKS = 100,   // seguidos: desiste

	CANCELLED = (int32_t)0xC0000120,
	UNDERRUN = (int32_t)0xC0050003, // pacote curto: os dados valem
};

// ---- o que o driver USB do console espera (AmpJack, xbox360/usbd.h) ----

typedef struct Driver {
	struct Driver *next, *back;
	uint32_t flags;
	void (*add)(void *node);
	void (*remove)(void *node);
	uint32_t (*match)(const uint8_t *interface, const uint8_t *device, struct Driver *self);
	void (*after)(void *node, uint32_t one, void *context);
} Driver;

typedef struct {
	uint32_t endpoint;
	void *done;
	uint32_t saved;
	uint32_t link;
	uint8_t flags, state, controller, index;
	void *buffer;
	uint32_t length;
} Transfer;

typedef struct {
	Transfer t;
	uint8_t reserved[4];
	uint8_t type, request;
	uint16_t value, index, length; // com os bytes trocados
} Control;

typedef struct {
	uint32_t endpoint;
	void *done;
	uint32_t saved;
	uint32_t link;
	void *buffer;
	uint32_t length;
	uint8_t frames, reserved[3];
	uint16_t lengths[SLOTS];
} Isoch;

typedef struct Dpc {
	uint16_t type;
	uint8_t inserted, processor;
	void *next, *back;
	void (*run)(struct Dpc *, void *, void *, void *);
	void *context, *a, *b;
} Dpc;

_Static_assert(offsetof(Transfer, buffer) == 0x14 && offsetof(Control, type) == 0x20, "formato do kernel 17559");
_Static_assert(offsetof(Isoch, buffer) == 0x10 && offsetof(Isoch, frames) == 0x18, "formato do kernel 17559");

static void (*dpc_init)(Dpc *, void *, void *);
static uint32_t (*dpc_insert)(Dpc *, void *, void *);
static void (*add_done)(void *node, int32_t status);
static int32_t (*open_default)(void *node, Control *);
static int32_t (*open_endpoint)(void *node, int type, int address, int max_packet, int interval, void *transfer);
static void (*queue_transfer)(void *node, void *);
static void (*close_default)(void *node, void *);
static void (*close_endpoint)(void *node, void *);
static void (*remove_done)(void *node);
static void (*queue_isoch)(void *node, Isoch *, const uint16_t *);

// ---- estado: tudo daqui até "thread" roda no DPC do driver USB, um de cada vez ----

enum Step { NONE, SETTLE, ASK_CONFIG, SET_CONFIG, READY, MIC_ON, MIC, EAR_ON, BOTH, DRAIN, CLOSING, EAR_OFF, MIC_OFF, FAILED };

static Canal canal = { .mark = CANAL_MARK, .version = CANAL_VERSION };
static Driver driver;
static Dpc tick_dpc;

static void *node, *leaving;
static enum Step step;
static int ticks; // no passo atual
static bool control_open, control_busy;
static Control control;
static uint8_t answer[128] __attribute__((aligned(128)));

typedef struct {
	bool open, closing;
	int step; // posições do pedido por ms: 8 no USB rápido, 1 no lento
	Isoch block[BLOCKS];
	bool queued[BLOCKS];
	Transfer close;
} Pipe;

static Pipe mic, ear;
static Transfer control_close;
static bool control_closing;
static int good, bad;
static uint32_t beat;
static int quiet;
static bool failed;
static Down down;
static Up up;

// Cada bloco dentro de uma página só.
static uint8_t mic_buffer[BLOCKS][2048] __attribute__((aligned(4096)));
static uint8_t ear_buffer[BLOCKS][2048] __attribute__((aligned(4096)));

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

static void go(enum Step next)
{
	step = next;
	ticks = 0;
	canal.state = next == NONE || next == SETTLE || next == ASK_CONFIG || next == SET_CONFIG ? CANAL_SEM_CONTROLE
		: next == FAILED ? CANAL_FALHOU
		: next == MIC || next == EAR_ON ? CANAL_MIC
		: next == BOTH ? CANAL_MIC_FONE : CANAL_PRONTO;
}

static uint16_t swap(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

static bool wanted(void) { return !failed && quiet < QUIET_TICKS; }

static int waiting(const Pipe *p)
{
	int n = 0;
	for (int i = 0; i < BLOCKS; i++)
		n += p->queued[i];
	return n;
}

static void control_finished(int32_t status);
static void finish_leaving(void);

static int32_t on_control(Transfer *t, int32_t status)
{
	(void)t;
	control_busy = false;
	if (leaving)
		finish_leaving();
	else if (node)
		control_finished(status);
	return 0;
}

// Sem dados, o endereço tem de ser nulo: senão o driver do console espera por eles para sempre.
static void ask(uint8_t type, uint8_t request, uint16_t value, uint16_t index, uint16_t length)
{
	control.type = type;
	control.request = request;
	control.value = swap(value);
	control.index = swap(index);
	control.length = swap(length);
	control.t.buffer = length ? answer : NULL;
	control.t.length = length;
	control.t.flags = 1;
	control.t.done = (void *)on_control;
	control.t.saved = control.t.endpoint;
	control_busy = true;
	queue_transfer(node, &control);
}

static void set_interface(int interface, int alternate) { ask(0x01, 0x0B, (uint16_t)alternate, (uint16_t)interface, 0); }

static int32_t on_mic(Isoch *b, const int32_t *status, const uint16_t *length);
static int32_t on_ear(Isoch *b, const int32_t *status, const uint16_t *length);

static void send(Pipe *p, int i)
{
	Isoch *b = &p->block[i];
	const bool is_mic = p == &mic;
	const uint16_t each = is_mic ? MIC_BYTES : EAR_BYTES;
	b->buffer = is_mic ? mic_buffer[i] : ear_buffer[i];
	b->length = (uint32_t)each * FRAMES;
	b->frames = (uint8_t)(FRAMES * p->step);
	for (int k = 0; k < FRAMES * p->step; k++)
		b->lengths[k] = k % p->step ? 0 : each; // um pacote por ms; posição vazia não vai ao cabo nem anda no buffer
	b->done = is_mic ? (void *)on_mic : (void *)on_ear;
	b->saved = b->endpoint;
	b->link = 0;
	p->queued[i] = true;
	__sync_synchronize();
	queue_isoch(node, b, b->lengths);
}

static bool open_pipe(Pipe *p, int address, int room)
{
	const uint8_t *controller = *(const uint8_t *const *)(uintptr_t)(CONTROLLERS + (((const uint8_t *)node)[8] & 3) * 4);
	const bool slow = !controller || (controller[0x96] & 2) || (((const uint8_t *)node)[8] & 0x60) != 0x40; // OHCI ou aparelho lento
	__builtin_memset(p, 0, sizeof *p);
	p->step = slow ? 1 : 8;
	const int32_t status = open_endpoint(node, ISOCH, address, room, ONCE, &p->block[0]);
	note(slow ? "som aberto, USB lento (endereco, estado)" : "som aberto, USB rapido (endereco, estado)", (uint32_t)address,
		(uint32_t)status);
	if (status < 0)
		return false;
	for (int i = 1; i < BLOCKS; i++)
		p->block[i].endpoint = p->block[0].endpoint;
	p->open = true;
	return true;
}

static void give_up(const char *why, uint32_t a, uint32_t b)
{
	note(why, a, b);
	failed = true;
	go(mic.open || ear.open ? DRAIN : FAILED);
}

// Dois canais do controle, um só para a dash.
static void take_mic(const uint8_t *in, int bytes)
{
	uint32_t to = canal.mic_to;
	for (int k = 0; k + 4 <= bytes; k += 4) {
		const int32_t left = (int16_t)(in[k] | in[k + 1] << 8), right = (int16_t)(in[k + 2] | in[k + 3] << 8);
		int16_t v;
		if (down_push(&down, (int16_t)((left + right) / 2), &v) && to - canal.mic_from < CANAL_RING)
			canal.mic[to++ % CANAL_RING] = v;
	}
	__sync_synchronize();
	canal.mic_to = to;
}

static int32_t on_mic(Isoch *b, const int32_t *status, const uint16_t *length)
{
	const int i = (int)(b - mic.block);
	mic.queued[i] = false;
	if (!status || !length) {
		if (node && !leaving && !failed)
			give_up("o console nao disse como foi o pacote", (uint32_t)(uintptr_t)status, (uint32_t)(uintptr_t)length);
	} else {
		if (!good && !bad) {
			note("primeiro bloco do microfone (estados)", (uint32_t)status[0], (uint32_t)status[mic.step]);
			note("primeiro bloco do microfone (tamanhos)", length[0], length[mic.step]);
		}
		bool ok = false, cancelled = false;
		for (int k = 0; k < FRAMES; k++) {
			const int at = k * mic.step;
			cancelled |= status[at] == CANCELLED;
			if ((status[at] == 0 || status[at] == UNDERRUN) && length[at] && length[at] <= MIC_BYTES) {
				ok = true;
				take_mic(mic_buffer[i] + k * MIC_BYTES, length[at]);
			}
		}
		if (ok) {
			good++;
			bad = 0;
		} else if (!cancelled && ++bad == BAD_BLOCKS) {
			give_up("o microfone nao responde (estado, blocos bons)", (uint32_t)status[0], (uint32_t)good);
		}
		if (!cancelled && node && !leaving && (step == MIC || step == EAR_ON || step == BOTH))
			send(&mic, i);
	}
	if (leaving)
		finish_leaving();
	return 0;
}

static void fill_ear(int i)
{
	uint8_t *out = ear_buffer[i];
	uint32_t from = canal.ear_from;
	const uint32_t to = canal.ear_to;
	__sync_synchronize();
	if (to - from > 1600) // mais de 100 ms guardados: pula
		from = to - 800;
	__builtin_memset(out, 0, EAR_BYTES * FRAMES);
	for (int n = 0; n < 16 * FRAMES; n++) {
		int16_t high[3];
		up_push(&up, from != to ? canal.ear[from++ % CANAL_RING] : 0, high);
		for (int k = 0; k < 3; k++, out += 8) {
			out[0] = out[2] = (uint8_t)high[k];
			out[1] = out[3] = (uint8_t)((uint16_t)high[k] >> 8);
		}
	}
	canal.ear_from = from;
}

static int32_t on_ear(Isoch *b, const int32_t *status, const uint16_t *length)
{
	(void)length;
	static bool told;
	const int i = (int)(b - ear.block);
	ear.queued[i] = false;
	if (!told && status)
		note("primeiro bloco do fone (estados)", (uint32_t)status[0], (uint32_t)status[ear.step]);
	told = true;
	if (status && status[0] != CANCELLED && node && !leaving && step == BOTH) {
		fill_ear(i);
		send(&ear, i);
	}
	if (leaving)
		finish_leaving();
	return 0;
}

// ---- fechar ----

static int32_t on_close(Transfer *t, int32_t status)
{
	(void)status;
	if (t == &mic.close)
		mic.open = mic.closing = false;
	else if (t == &ear.close)
		ear.open = ear.closing = false;
	else if (t == &control_close)
		control_open = control_closing = false;
	if (leaving)
		finish_leaving();
	return 0;
}

static void close_pipe(void *from, Pipe *p)
{
	if (!p->open || p->closing)
		return;
	p->closing = true;
	__builtin_memset(&p->close, 0, sizeof p->close);
	p->close.saved = p->block[0].endpoint;
	p->close.done = (void *)on_close;
	close_endpoint(from, &p->close);
}

// Tiraram o cabo: só devolve o aparelho quando nada nosso está mais com o console. Fechar pode responder na hora.
static void finish_leaving(void)
{
	if (mic.open || ear.open || waiting(&mic) || waiting(&ear) || control_open || control_busy)
		return;
	void *const gone = leaving;
	if (!gone)
		return;
	leaving = NULL;
	node = NULL;
	failed = false;
	go(NONE);
	note("controle saiu", 0, 0);
	remove_done(gone);
}

// ---- o que o driver USB chama ----

static uint32_t on_match(const uint8_t *interface, const uint8_t *device, Driver *self)
{
	(void)self;
	if (node || !interface || !device || interface[1] != 4)
		return 0;
	const int vendor = device[8] | device[9] << 8, product = device[10] | device[11] << 8;
	if (vendor != 0x054C || (product != 0x0CE6 && product != 0x0DF2))
		return 0;
	return interface[5] == 1 && interface[6] == 2 && interface[3] == 0; // som, ainda desligado
}

static void on_add(void *added)
{
	add_done(added, 0);
	if (node) // o console ofereceu duas partes de uma vez: a primeira já basta
		return;
	node = added;
	__builtin_memset(&control, 0, sizeof control);
	__builtin_memset(&mic, 0, sizeof mic);
	__builtin_memset(&ear, 0, sizeof ear);
	control_busy = control_closing = failed = false;
	const int32_t status = open_default(added, &control);
	control_open = status >= 0;
	note("controle de PS5 no cabo (estado)", (uint32_t)status, 0);
	go(control_open ? SETTLE : FAILED);
}

static void on_remove(void *removed)
{
	if (removed != node || leaving) {
		remove_done(removed);
		return;
	}
	leaving = removed;
	close_pipe(removed, &mic);
	close_pipe(removed, &ear);
	if (leaving && control_open && !control_closing) {
		control_closing = true;
		__builtin_memset(&control_close, 0, sizeof control_close);
		control_close.saved = control.t.endpoint;
		control_close.done = (void *)on_close;
		close_default(removed, &control_close);
	}
	finish_leaving();
}

// ---- os passos ----

static void control_finished(int32_t status)
{
	switch (step) {
	case ASK_CONFIG:
		note("configuracao do controle (estado, valor)", (uint32_t)status, answer[0]);
		if (status >= 0 && answer[0] == 1) { // o AnyLink já ligou: repetir derrubaria os botões
			go(READY);
			return;
		}
		go(SET_CONFIG);
		ask(0x00, 0x09, 1, 0, 0);
		return;
	case SET_CONFIG:
		if (status < 0)
			give_up("o controle recusou a configuracao", (uint32_t)status, 0);
		else
			go(READY);
		return;
	case MIC_ON:
		if (status < 0 || !open_pipe(&mic, MIC_ENDPOINT, MIC_BYTES)) {
			give_up("o microfone nao abriu", (uint32_t)status, 0);
			return;
		}
		good = bad = 0;
		__builtin_memset(&down, 0, sizeof down);
		go(MIC);
		for (int i = 0; i < BLOCKS; i++)
			send(&mic, i);
		return;
	case EAR_ON:
		if (status < 0 || !open_pipe(&ear, EAR_ENDPOINT, EAR_ROOM)) {
			note("o fone nao abriu: segue so o microfone", (uint32_t)status, 0);
			go(MIC);
			good = -0x40000000; // não tenta de novo nesta conversa
			return;
		}
		__builtin_memset(&up, 0, sizeof up);
		canal.ear_from = canal.ear_to;
		go(BOTH);
		for (int i = 0; i < BLOCKS; i++) {
			fill_ear(i);
			send(&ear, i);
		}
		return;
	case EAR_OFF:
		go(MIC_OFF);
		set_interface(MIC_INTERFACE, 0);
		return;
	case MIC_OFF:
		note("som do controle solto", (uint32_t)status, 0);
		go(failed ? FAILED : READY);
		return;
	default:
		return;
	}
}

static void on_tick(Dpc *dpc, void *context, void *a, void *b)
{
	(void)dpc, (void)context, (void)a, (void)b;
	ticks++;
	if (canal.beat != beat) {
		beat = canal.beat;
		quiet = 0;
	} else if (quiet < QUIET_TICKS) {
		quiet++;
	}
	if (!node || leaving)
		return;
	switch (step) {
	case SETTLE:
		if (ticks >= SETTLE_TICKS) {
			go(ASK_CONFIG);
			ask(0x80, 0x08, 0, 0, 1);
		}
		break;
	case READY:
		if (wanted() && !control_busy) {
			go(MIC_ON);
			set_interface(MIC_INTERFACE, 1);
		}
		break;
	case MIC:
		if (!wanted()) {
			go(DRAIN);
		} else if (good >= PROVE_BLOCKS && !control_busy) {
			go(EAR_ON);
			set_interface(EAR_INTERFACE, 1);
		}
		break;
	case BOTH:
		if (!wanted())
			go(DRAIN);
		break;
	case DRAIN:
		// O console devolve sozinho o que falta, em até 12 ms. Se não devolver, fechar cancela.
		if ((!waiting(&mic) && !waiting(&ear)) || ticks == STUCK_TICKS) {
			go(CLOSING);
			close_pipe(node, &mic);
			close_pipe(node, &ear);
		}
		break;
	case CLOSING:
		if (!mic.open && !ear.open && !waiting(&mic) && !waiting(&ear) && !control_busy) {
			go(EAR_OFF);
			set_interface(EAR_INTERFACE, 0);
		} else if (ticks == STUCK_TICKS) {
			failed = true;
			note("o som nao fechou", (uint32_t)waiting(&mic), (uint32_t)waiting(&ear));
		}
		break;
	default:
		break;
	}
}

static void on_link(Dpc *dpc, void *context, void *a, void *b)
{
	(void)dpc, (void)context, (void)a, (void)b;
	Driver *const head = (Driver *)(uintptr_t)DRIVER_LIST;
	driver.next = head->next;
	driver.back = head;
	__sync_synchronize();
	head->next->back = &driver;
	head->next = &driver;
	note("esperando o controle: tire e ponha o cabo", 0, 0);
}

// ---- thread ----

static uint32_t peek(uint32_t at) { return MmIsAddressValid((const void *)(uintptr_t)at) ? *(const volatile uint32_t *)(uintptr_t)at : 0; }

static bool exists(const char *path)
{
	uint16_t n = 0;
	while (path[n])
		n++;
	const ANSI_STRING name = { n, (uint16_t)(n + 1), path };
	const OBJECT_ATTRIBUTES attributes = { .name = &name };
	FILE_NETWORK_OPEN_INFORMATION info;
	return NT_SUCCESS(NtQueryFullAttributesFile(&attributes, &info));
}

static void save_code(void)
{
	static const char path[] = FOLDER "voz-ps5-usb.bin";
	const ANSI_STRING name = { sizeof path - 1, sizeof path, path };
	const OBJECT_ATTRIBUTES attributes = { .name = &name };
	IO_STATUS_BLOCK io;
	HANDLE file;
	if (exists(path))
		return;
	NTSTATUS status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, NULL, FILE_ATTRIBUTE_NORMAL,
		FILE_SHARE_READ, FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
	if (NT_SUCCESS(status)) {
		static uint8_t page[4096];
		for (uint32_t at = CODE_FROM; NT_SUCCESS(status) && at < CODE_TO; at += sizeof page) {
			if (!MmIsAddressValid((const void *)(uintptr_t)at))
				break;
			__builtin_memcpy(page, (const void *)(uintptr_t)at, sizeof page);
			uint64_t offset = at - CODE_FROM;
			status = NtWriteFile(file, 0, NULL, NULL, &io, page, sizeof page, &offset);
		}
		(void)NtClose(file);
	}
	xsdk_plugin_log("trecho do kernel em voz-ps5-usb.bin: 0x%08X", (unsigned)status);
}

static bool find(HANDLE kernel, uint32_t ordinal, void *into)
{
	void *address = NULL;
	if (!NT_SUCCESS(XexGetProcedureAddress(kernel, ordinal, &address)) || !address) {
		xsdk_plugin_log("falta a chamada %u do kernel", (unsigned)ordinal);
		return false;
	}
	*(void **)into = address;
	return true;
}

void plugin_main(HANDLE module)
{
	(void)module;
	xsdk_plugin_log_open(FOLDER "voz-ps5.log");
	if (XboxKrnlVersion->build != KERNEL) {
		xsdk_plugin_log("kernel %u: so conheco o %u", (unsigned)XboxKrnlVersion->build, (unsigned)KERNEL);
		return;
	}
	if (!exists(FOLDER "voz-ps5-ligar.txt")) {
		save_code();
		return;
	}
	HANDLE kernel;
	if (XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0 || !find(kernel, 0x6F, &dpc_init) || !find(kernel, 0x7B, &dpc_insert) ||
		!find(kernel, 740, &add_done) || !find(kernel, 746, &open_default) || !find(kernel, 747, &open_endpoint) ||
		!find(kernel, 748, &queue_transfer) || !find(kernel, 749, &close_default) || !find(kernel, 750, &close_endpoint) ||
		!find(kernel, 751, &remove_done) || !find(kernel, 895, &queue_isoch))
		return;
	// O mesmo código que o AmpJack leu, ou nada feito.
	if (peek(0x800D6184) != 0x3D60801B || peek(0x800D618C) != 0x3BCB8048 || peek(WIRELESS_DRIVER + 0x0C) != 0x800F3400 ||
		peek(TIMER_DPC) >> 16 != 0x0013 || (uint32_t)(uintptr_t)queue_isoch != 0x800D82C0 || peek(0x800D82C0) != 0x89430008) {
		xsdk_plugin_log("o kernel nao e o esperado: nada feito");
		return;
	}
	driver.flags = peek(WIRELESS_DRIVER + 0x08);
	driver.add = on_add;
	driver.remove = on_remove;
	driver.match = on_match;

	// O driver USB não tem trava: tudo vai no processador dele, na vez dele.
	static Dpc link_dpc;
	dpc_init(&link_dpc, (void *)on_link, NULL);
	dpc_init(&tick_dpc, (void *)on_tick, NULL);
	link_dpc.processor = tick_dpc.processor = (uint8_t)(peek(TIMER_DPC) & 0xFF);
	dpc_insert(&link_dpc, NULL, NULL);

	uint32_t state = 0;
	for (;;) { // sair descarregaria o plugin com o console ainda apontando para ele
		const int64_t wait = -(int64_t)TICK_MS * 10000;
		(void)KeDelayExecutionThread(0, 0, &wait);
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
			xsdk_plugin_log("estado %u, blocos bons %d, ruins %d", (unsigned)state, good, bad);
		}
	}
}
