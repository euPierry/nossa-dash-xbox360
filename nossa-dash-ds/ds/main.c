// A Nossa Dash no Nintendo DS: telas, botões, caneta, cartão, bateria e brilho.
#include <fat.h>
#include <malloc.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include "../fonte/dash.h"
#include "../fonte/gfx.h"
#include "../fonte/sistema.h"
#include "abrir.h"

char sys_root[128];
bool sys_dsi;
static bool lite; // este console muda o brilho
static int light;

const struct tm *sys_clock(void)
{
	const time_t t = time(NULL);
	return gmtime(&t); // o relógio do DS já está na hora local
}

const char *sys_user(void)
{
	static char name[36];
	int n = 0;
	for (int i = 0; i < PersonalData->nameLen && i < 10; i++) {
		const unsigned c = (uint16_t)PersonalData->name[i];
		if (c < 0x80) {
			name[n++] = (char)c;
		} else if (c < 0x800) {
			name[n++] = (char)(0xC0 | c >> 6);
			name[n++] = (char)(0x80 | (c & 63));
		} else {
			name[n++] = (char)(0xE0 | c >> 12);
			name[n++] = (char)(0x80 | (c >> 6 & 63));
			name[n++] = (char)(0x80 | (c & 63));
		}
	}
	name[n] = 0;
	return name;
}

int sys_battery(bool *charging)
{
	// perguntar ao outro processador demora: uma vez a cada 10 segundos basta
	static uint32_t level;
	static time_t last = -100;
	const time_t now = time(NULL);
	if (now - last >= 10 || now < last) {
		level = getBatteryLevel();
		last = now;
	}
	*charging = isDSiMode() && level & BATTERY_CHARGER_CONNECTED;
	// o DS só sabe dizer se está boa ou acabando
	return (int)(level & BATTERY_LEVEL_MASK) * 100 / 15;
}

bool sys_card(uint32_t *free_mb, uint32_t *total_mb)
{
	static uint32_t left, all;
	static bool asked, ok;
	if (!asked) {
		struct statvfs st;
		asked = true;
		ok = !statvfs(fatGetDefaultDrive(), &st);
		if (ok) {
			const uint64_t block = st.f_frsize ? st.f_frsize : st.f_bsize;
			left = (uint32_t)(st.f_bfree * block >> 20);
			all = (uint32_t)(st.f_blocks * block >> 20);
		}
	}
	*free_mb = left;
	*total_mb = all;
	return ok;
}

void sys_memory(int *used_kb, int *total_kb)
{
	const struct mallinfo m = mallinfo();
	const int free_now = (int)(getHeapLimit() - getHeapEnd()) + (int)m.fordblks;
	*total_kb = (int)((uint32_t)getHeapLimit() - 0x02000000) / 1024;
	*used_kb = *total_kb - free_now / 1024;
}

int sys_light(int level)
{
	if (!lite)
		return -1;
	if (level >= 0) {
		light = level > 3 ? 3 : level;
		systemSetBacklightLevel((u32)light + 2);
	}
	return light;
}

bool sys_menu(void) { return abrir_menu() || isDSiMode(); }

void sys_power(bool restart)
{
	if (restart)
		exit(0);
	systemShutDown();
	while (1)
		swiWaitForVBlank();
}

const char *sys_launch(const char *path) { return abrir(path); }

uint32_t sys_ms(void) { return (uint32_t)(cpuGetTiming() / (BUS_CLOCK / 1000)); }

static uint16_t *vram_top[2];
static uint16_t *const vram_low = (uint16_t *)0x06200000;
static int shown;

void sys_present(void)
{
	DC_FlushRange(g_screen[TOP], SCREEN_W * SCREEN_H * 2);
	DC_FlushRange(g_screen[BOTTOM], SCREEN_W * SCREEN_H * 2);
	// a de cima tem dois quadros na memória de vídeo; a de baixo é copiada na frente do feixe
	shown ^= 1;
	dmaCopyWords(3, g_screen[TOP], vram_top[shown], SCREEN_W * SCREEN_H * 2);
	swiWaitForVBlank();
	bgSetMapBase(3, shown ? 8 : 0);
	dmaCopyWords(3, g_screen[BOTTOM], vram_low, SCREEN_W * SCREEN_H * 2);
}

// ---- cartucho de GBA ----

bool sys_gba(char name[16], uint32_t *bytes)
{
	if (isDSiMode())
		return false;
	sysSetCartOwner(BUS_OWNER_ARM9);
	const vu8 *const rom = (const vu8 *)0x08000000;
	// 0x96 fica sempre neste lugar, e a soma do cabeçalho tem que bater
	int sum = 0x19;
	for (int i = 0xA0; i < 0xBD; i++)
		sum += rom[i];
	if (rom[0xB2] != 0x96 || (uint8_t)-sum != rom[0xBD])
		return false;
	for (int i = 0; i < 12; i++) {
		const char c = (char)rom[0xA0 + i];
		name[i] = c >= 32 && c < 127 ? c : 0;
	}
	name[12] = 0;
	// depois do fim, o cartucho repete o começo, devolve o próprio endereço ou fica vazio
	const vu16 *const w = (const vu16 *)0x08000000;
	uint32_t size = 1 << 20;
	for (; size < 32 << 20; size *= 2) {
		bool echo = true, open = true;
		for (uint32_t i = 0; i < 64; i++) {
			const uint32_t at = size / 2 + i * 0x101;
			echo = echo && w[at] == w[i * 0x101];
			open = open && w[at] == (uint16_t)at;
		}
		bool empty = true;
		for (uint32_t i = 0; i < 4096 && empty; i++)
			empty = w[size / 2 + i * (size / 8192)] == w[size / 2];
		if (echo || open || empty)
			break;
	}
	*bytes = size;
	return true;
}

void sys_gba_read(uint32_t at, void *to, uint32_t bytes)
{
	const vu16 *from = (const vu16 *)(0x08000000 + at);
	uint16_t *p = to;
	for (uint32_t i = 0; i < bytes / 2; i++)
		p[i] = from[i];
}

static void stop(const char *a, const char *b)
{
	consoleDemoInit();
	printf("\n  Nossa Dash\n\n  %s\n  %s\n\n  START desliga.\n", a, b);
	while (1) {
		swiWaitForVBlank();
		scanKeys();
		if (keysDown() & KEY_START)
			systemShutDown();
	}
}

// Muitos menus de flashcard não dizem de onde o programa foi aberto: procura nos lugares de costume.
static void find_self(int argc, char **argv)
{
	static const char *const names[] = { "/nossa-dash.nds", "/BOOT.NDS", "/_nds/nossa-dash.nds", "/NossaDash/nossa-dash.nds", "/Programas/nossa-dash.nds" };
	struct stat st;
	char path[160];
	if (argc > 0 && argv[0] && strchr(argv[0], ':') && !stat(argv[0], &st)) {
		abrir_proprio(argv[0]);
		return;
	}
	for (int i = 0; i < 5; i++) {
		snprintf(path, sizeof path, "%s%s", sys_root, names[i]);
		if (!stat(path, &st)) {
			abrir_proprio(path);
			return;
		}
	}
}

// Um quadro cheio demora mais que um toque rápido: os botões são lidos 60 vezes por segundo e guardados até a dash olhar.
static volatile uint32_t taps, keys;
static touchPosition pen;

static void read_keys(void)
{
	scanKeys();
	keys = keysHeld();
	taps |= keysDown();
	if (keys & KEY_TOUCH)
		touchRead(&pen);
}

static uint32_t take_taps(void)
{
	const int was = enterCriticalSection();
	const uint32_t t = taps;
	taps = 0;
	leaveCriticalSection(was);
	return t;
}

int main(int argc, char **argv)
{
	defaultExceptionHandler();
	cpuStartTiming(0);
	reduceHeapSize(16 * 1024); // folga para a pilha
	abrir_guardar_driver();
	sys_dsi = isDSiMode();
	// o DS antigo só tem um brilho: qualquer pedido vira o máximo
	light = 2;
	lite = systemSetBacklightLevel(4) == 4;
	if (!fatInitDefault())
		stop("O cartao SD nao respondeu.", "Este flashcard aceita DLDI?");
	const char *drive = fatGetDefaultDrive();
	snprintf(sys_root, sizeof sys_root, "%.*s", (int)strcspn(drive, "/"), drive);
	find_self(argc, argv);

	videoSetMode(MODE_5_2D);
	videoSetModeSub(MODE_5_2D);
	vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
	vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	vram_top[0] = (uint16_t *)0x06000000;
	vram_top[1] = (uint16_t *)0x06020000;
	dmaFillWords(0x80008000, vram_top[0], 256 * 1024);
	dmaFillWords(0x80008000, vram_low, 128 * 1024);
	bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	lcdMainOnTop();

	if (!dash_open())
		stop("Faltou memoria para abrir.", "");
	scanKeys(); // o botão que abriu a dash não conta
	irqSet(IRQ_VBLANK, read_keys);
	irqEnable(IRQ_VBLANK);
	const uint32_t arrows = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
	uint32_t next = 0; // quando a seta segurada anda de novo
	while (1) {
		const uint32_t now = sys_ms(), down = take_taps(), held = keys;
		uint32_t pressed = down;
		if (down & arrows || !(held & arrows)) {
			next = now + 300;
		} else if ((int32_t)(now - next) >= 0) {
			pressed |= held & arrows;
			next = now + 80;
		}
		Input in = { .pressed = pressed & 0xFFF, .held = held & 0xFFF, .touching = ((held | down) & KEY_TOUCH) != 0, .tapped = (down & KEY_TOUCH) != 0, .x = pen.px, .y = pen.py };
		if (dash_frame(&in))
			sys_present();
		else
			swiWaitForVBlank();
	}
}
