// Abrir um .nds feito em casa: lê os dois programas, põe o driver do cartão no lugar e salta para eles.
#include "abrir.h"

#include <fat.h>
#include <nds.h>
#include <nds/arm9/dldi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "pulo.h"

extern const uint8_t volta_code_end_mark[];

typedef struct {
	uint32_t at9, entry9, ram9, size9, at7, entry7, ram7, size7;
} Programs; // no cabeçalho, a partir de 0x20

enum { HEADER = 0x160 };

static uint8_t *driver; // sem as mudanças que ele faz em si mesmo enquanto roda
static uint32_t driver_from, driver_bytes;
static char own_path[256];

static uint32_t up(uint32_t v, uint32_t by) { return (v + by - 1) & ~(by - 1); }

void abrir_guardar_driver(void)
{
	const DLDI_INTERFACE *d = io_dldi_data;
	if (d->driverSize < 9 || d->driverSize > 15 || !d->ioInterface.features)
		return;
	driver_bytes = 1u << d->driverSize;
	driver_from = (uint32_t)d->dldiStart;
	driver = malloc(driver_bytes);
	if (driver)
		memcpy(driver, d, driver_bytes);
}

void abrir_proprio(const char *path) { snprintf(own_path, sizeof own_path, "%s", path); }

static struct __bootstub *stub(void) { return (struct __bootstub *)VOLTA_AT; }

bool abrir_menu(void)
{
	// a volta da própria dash não conta: ela só abriria a dash de novo
	return !isDSiMode() && stub()->bootsig == BOOTSIG && (uint32_t)stub()->arm9reboot != VOLTA_AT + up(sizeof(Volta), 16);
}

// corrige um endereço de dentro do driver para onde ele vai rodar
static void fix(uint32_t *a, uint32_t from, uint32_t end, uint32_t by)
{
	if (*a >= from && *a < end)
		*a += by;
}

// põe uma cópia do driver em `at`, pronta para rodar no endereço `to`
static void put_driver(uint8_t *at, uint32_t to)
{
	const uint8_t had = ((DLDI_INTERFACE *)at)->allocatedSize, room = had ? had : driver[0x0D];
	memcpy(at, driver, driver_bytes);
	DLDI_INTERFACE *d = (DLDI_INTERFACE *)at;
	d->allocatedSize = room;
	const uint32_t from = driver_from, by = to - from, space = from + (1u << d->driverSize);
	uint32_t end = (uint32_t)d->dldiEnd;
	if ((uint32_t)d->bssStart >= from && (uint32_t)d->bssEnd > end && (uint32_t)d->bssEnd <= space)
		end = (uint32_t)d->bssEnd;
	const uint32_t all[3][2] = { { (uint32_t)d->dldiStart, (uint32_t)d->dldiEnd }, { (uint32_t)d->interworkStart, (uint32_t)d->interworkEnd },
		{ (uint32_t)d->gotStart, (uint32_t)d->gotEnd } };
	const uint32_t bss = (uint32_t)d->bssStart, bss_end = (uint32_t)d->bssEnd;
	uint32_t *p = (uint32_t *)&d->dldiStart;
	for (int i = 0; i < 8; i++)
		p[i] += by;
	p = (uint32_t *)&d->ioInterface.startup;
	for (int i = 0; i < 6; i++)
		p[i] += by;
	const int flags[3] = { FIX_ALL, FIX_GLUE, FIX_GOT };
	for (int k = 0; k < 3; k++) {
		if (!(d->fixSectionsFlags & flags[k]))
			continue;
		for (uint32_t a = all[k][0]; a >= from && a + 4 <= from + driver_bytes && a < all[k][1]; a += 4) {
			// o cabeçalho já foi corrigido acima
			if (a - from >= 0x40 && a - from < 0x80)
				continue;
			fix((uint32_t *)(at + (a - from)), from, k == 2 ? space : end, by);
		}
	}
	if (d->fixSectionsFlags & FIX_BSS && bss >= from && bss_end <= from + driver_bytes && bss_end > bss)
		memset(at + (bss - from), 0, bss_end - bss);
}

// acha o lugar do driver no programa; ram: onde o programa vai rodar
static void patch(uint8_t *program, uint32_t bytes, uint32_t ram)
{
	static const uint8_t magic[12] = { 0xED ^ 0xFF, 0xA5 ^ 0xFF, 0x8D ^ 0xFF, 0xBF ^ 0xFF, ' ' ^ 0xFF, 'C' ^ 0xFF, 'h' ^ 0xFF, 'i' ^ 0xFF, 's' ^ 0xFF, 'h' ^ 0xFF, 'm' ^ 0xFF, 0xFF };
	if (!driver)
		return;
	for (uint32_t i = 0; i + 0x80 <= bytes; i += 4) {
		// guardada ao contrário, para esta cópia não ser confundida com um driver
		int k = 0;
		while (k < 12 && program[i + k] == (magic[k] ^ 0xFF))
			k++;
		if (k < 12)
			continue;
		const DLDI_INTERFACE *d = (const DLDI_INTERFACE *)(program + i);
		if (d->allocatedSize < 9 || 1u << d->allocatedSize < driver_bytes || i + driver_bytes > bytes)
			return; // não cabe: o programa roda, mas sem cartão
		uint32_t to = (uint32_t)d->dldiStart;
		if (!to)
			to = (uint32_t)d->ioInterface.startup - 0x80;
		if (to < 0x02000000 || to >= 0x04000000)
			to = ram + i;
		put_driver(program + i, to);
		return;
	}
}

// ---- onde a dash está no cartão, setor por setor ----

static uint32_t le(const uint8_t *p, int n)
{
	uint32_t v = 0;
	while (n--)
		v = v << 8 | p[n];
	return v;
}

static int find_extents(const char *path, uint32_t bytes, Extent *to)
{
	struct stat st;
	const DISC_INTERFACE *card = dldiGetInternal();
	static ALIGN(32) uint8_t s[512];
	if (stat(path, &st) || !st.st_ino || !card->readSectors(0, 1, s))
		return 0;
	uint32_t base = 0;
	if (memcmp(s + 0x36, "FAT", 3) && memcmp(s + 0x52, "FAT32", 5)) {
		base = le(s + 0x1BE + 8, 4);
		if (!base || !card->readSectors(base, 1, s))
			return 0;
	}
	const uint32_t per = s[0x0D], reserved = le(s + 0x0E, 2), fats = s[0x10], roots = le(s + 0x11, 2);
	const bool big = !le(s + 0x16, 2);
	const uint32_t fat_size = big ? le(s + 0x24, 4) : le(s + 0x16, 2), data = base + reserved + fats * fat_size + (roots * 32 + 511) / 512;
	const uint32_t all = le(s + 0x13, 2) ? le(s + 0x13, 2) : le(s + 0x20, 4);
	if (le(s + 0x0B, 2) != 512 || !per || (!big && (all - (data - base)) / per < 4085)) // FAT12 não
		return 0;
	uint32_t cluster = (uint32_t)st.st_ino, left = (bytes + 511) / 512, had = 0;
	int n = 0;
	while (left) {
		const uint32_t sector = data + (cluster - 2) * per, count = left < per ? left : per;
		if (cluster < 2 || cluster >= (big ? 0x0FFFFFF7u : 0xFFF7u))
			return 0;
		if (n && to[n - 1].sector + to[n - 1].count == sector)
			to[n - 1].count += count;
		else if (n < EXTENTS)
			to[n++] = (Extent){ sector, count };
		else
			return 0;
		left -= count;
		const uint32_t at = cluster * (big ? 4 : 2), where = base + reserved + at / 512;
		if (where != had && !card->readSectors(had = where, 1, s))
			return 0;
		cluster = big ? le(s + at % 512, 4) & 0x0FFFFFFF : le(s + at % 512, 2);
	}
	return n;
}

static bool main_ram(uint32_t a) { return a >= 0x02000000 && a < 0x03000000; }

// monta o salto; `at` é onde o cabeçalho, os programas e o argumento estão
static bool plan(Jump *j, const Programs *p, uint32_t header, uint32_t nine, uint32_t seven, uint32_t args, uint32_t args_bytes, uint32_t argv)
{
	const uint32_t to_args = up(p->ram9 + p->size9, 4), n9 = up(p->size9, 4), n7 = up(p->size7, 4);
	*j = (Jump){ .entry9 = p->entry9, .entry7 = p->entry7 };
	j->moves[0] = (Move){ nine, p->ram9, n9 };
	j->moves[1] = (Move){ header, 0x02FFFE00, HEADER };
	j->moves[2] = (Move){ args, to_args, args_bytes };
	j->moves[3] = (Move){ argv, 0x02FFFE70, 28 };
	// a memória que só o ARM7 enxerga fica para ele; na principal, por último, para não passar por cima do que falta copiar
	*(main_ram(p->ram7) ? &j->moves[4] : &j->seven) = (Move){ seven, p->ram7, n7 };
	return main_ram(p->ram9) && nine >= p->ram9 && p->ram9 + n9 <= 0x02FF0000 && n9 && n7;
}

static void make_args(const char *path, uint32_t to, char *args, uint32_t *bytes, uint32_t argv[7])
{
	const uint32_t n = strlen(path) + 1;
	memset(args, 0, 260);
	memcpy(args, path, n);
	*bytes = up(n, 4);
	memset(argv, 0, 28);
	argv[0] = ARGV_MAGIC;
	argv[1] = up(to, 4);
	argv[2] = n;
}

// Deixa a volta no fim da memória. Sem ela, os programas desligam o console ao terminar.
static void leave_return(void)
{
	uint8_t head[0x200];
	Volta v = { 0 };
	FILE *f = own_path[0] ? fopen(own_path, "rb") : NULL;
	if (!f || isDSiMode() || !driver) {
		if (f)
			fclose(f);
		return;
	}
	const bool read = fread(head, 1, sizeof head, f) == sizeof head;
	fclose(f);
	Programs p;
	memcpy(&p, head + 0x20, sizeof p);
	const uint32_t bytes = up(p.at7 + p.size7, 512), code = VOLTA_AT + up(sizeof(Volta), 16);
	v.load = 0x02200000;
	if (!read || p.at7 < p.at9 || bytes > VOLTA_AT - 0x8000 - v.load || !(v.extents = find_extents(own_path, bytes, v.extent)))
		return;
	// código, salto, os dois pedaços, argumentos e o driver, um depois do outro
	const uint32_t code_bytes = up((uint32_t)volta_code_end_mark - (uint32_t)&volta_code, 4), jump_bytes = (uint32_t)pular_end - (uint32_t)&pular;
	const uint32_t b9 = (uint32_t)pulo_arm9_end - (uint32_t)pulo_arm9, b7 = (uint32_t)pulo_arm7_end - (uint32_t)pulo_arm7;
	const uint32_t jump = code + code_bytes, at9 = jump + jump_bytes, at7 = at9 + b9, args = at7 + b7, argv = args + 260, dldi = up(argv + 28, 64);
	if (dldi + driver_bytes > VOLTA_LIMIT)
		return;
	char text[260];
	uint32_t text_bytes, text_argv[7];
	make_args(own_path, p.ram9 + p.size9, text, &text_bytes, text_argv);
	if (!plan(&v.jump, &p, v.load, v.load + p.at9, v.load + p.at7, args, text_bytes, argv))
		return;
	v.jump.stub9 = (const uint32_t *)at9;
	v.jump.stub7 = (const uint32_t *)at7;
	v.jump.stub9_bytes = b9;
	v.jump.stub7_bytes = b7;
	v.magic = BOOTSIG;
	v.arm9 = code;
	v.arm7 = jump;
	v.dldi = dldi;
	memset((void *)VOLTA_AT, 0, VOLTA_LIMIT - VOLTA_AT);
	memcpy((void *)VOLTA_AT, &v, sizeof v);
	memcpy((void *)code, (const void *)&volta_code, code_bytes);
	memcpy((void *)jump, (const void *)&pular, jump_bytes);
	memcpy((void *)at9, pulo_arm9, b9);
	memcpy((void *)at7, pulo_arm7, b7);
	memcpy((void *)args, text, sizeof text);
	memcpy((void *)argv, text_argv, sizeof text_argv);
	put_driver((uint8_t *)dldi, dldi);
}

const char *abrir(const char *path)
{
	uint8_t head[0x200];
	Programs p;
	FILE *f = fopen(path, "rb");
	if (!f)
		return "O arquivo não está mais no cartão.";
	if (fread(head, 1, sizeof head, f) != sizeof head) {
		fclose(f);
		return "O arquivo está incompleto.";
	}
	memcpy(&p, head + 0x20, sizeof p);
	const uint32_t n9 = up(p.size9, 4), n7 = up(p.size7, 4);
	if (!main_ram(p.ram9) || p.ram9 & 3 || p.ram7 & 3 || !p.size9 || !p.size7 || p.size9 > 0x1000000 || p.size7 > 0x100000) {
		fclose(f);
		return "Este arquivo não é um programa de DS.";
	}
	uint8_t *all = memalign(32, n9 + n7 + HEADER + 300);
	if (!all) {
		fclose(f);
		return "Este programa é grande demais para abrir daqui.";
	}
	uint8_t *seven = all + n9, *header = seven + n7, *args = header + HEADER, *argv = args + 260;
	const bool ok = !fseek(f, (long)p.at9, SEEK_SET) && fread(all, 1, p.size9, f) == p.size9 && !fseek(f, (long)p.at7, SEEK_SET) &&
		fread(seven, 1, p.size7, f) == p.size7;
	fclose(f);
	if (!ok) {
		free(all);
		return "O cartão não conseguiu ler o arquivo inteiro.";
	}
	uint32_t args_bytes, words[7];
	memcpy(header, head, HEADER);
	make_args(path, p.ram9 + p.size9, (char *)args, &args_bytes, words);
	memcpy(argv, words, sizeof words);
	Jump j;
	if (!plan(&j, &p, (uint32_t)header, (uint32_t)all, (uint32_t)seven, (uint32_t)args, args_bytes, (uint32_t)argv)) {
		free(all);
		return "Este programa usa a memória de um jeito que a dash não sabe abrir.";
	}
	j.stub9 = pulo_arm9;
	j.stub7 = pulo_arm7;
	j.stub9_bytes = (uint32_t)pulo_arm9_end - (uint32_t)pulo_arm9;
	j.stub7_bytes = (uint32_t)pulo_arm7_end - (uint32_t)pulo_arm7;
	patch(all, n9, p.ram9);
	leave_return();
	REG_IME = 0;
	DC_FlushAll();
	pular(&j);
}
