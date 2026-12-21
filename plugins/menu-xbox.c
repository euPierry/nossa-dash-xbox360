// Plugin do menu Xbox no jeito do Nova (Aurora): troca as telas do guia pelas nossas.
// 1. Na tabela de importações do xam (dados, não código), troca XexLoadImage pelo nosso, para saber quando o
//    hud.xex carrega.
// 2. Quando ele carrega, troca na tabela dele o XuiSceneCreate (xam 0x357) pelo nosso.
// 3. Na primeira tela do guia, carrega a nossa skin (NossaDash\sys\skin.xur) por cima da do sistema; e toda tela
//    que existir em NossaDash\sys é criada de lá em vez do hud.xex.
// Só age enquanto existir NossaDash\sys\pronto.txt. Nada é gravado na flash.
// As telas não vêm junto: as do sistema são da Microsoft. Sem a pasta sys o menu continua o original.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "xsdk/kernel.h"
#include "xsdk/plugin.h"

#define SYS "\\Device\\Harddisk0\\Partition1\\NossaDash\\sys\\"

typedef NTSTATUS (*load_image_fn)(const char *name, uint32_t flags, uint32_t version, HANDLE *module);
typedef int32_t (*scene_create_fn)(const uint16_t *base, const uint16_t *path, void *init, uint32_t *scene);
typedef int32_t (*load_visual_fn)(const uint16_t *path, const uint16_t *prefix);

static load_image_fn original_load;
static scene_create_fn original_scene;
static load_visual_fn load_visual;
static int logged;
volatile uint32_t counters[8]; // 0 cargas, 1 telas, 2 telas nossas, 3 skin hr, 4 stubs hud, 5 stubs xam

static uint32_t length(const char *s)
{
	uint32_t n = 0;
	while (s[n])
		n++;
	return n;
}

static bool exists(const char *path)
{
	const ANSI_STRING name = { (uint16_t)length(path), (uint16_t)(length(path) + 1), path };
	const OBJECT_ATTRIBUTES attributes = { .name = &name };
	FILE_NETWORK_OPEN_INFORMATION info;
	return NT_SUCCESS(NtQueryFullAttributesFile(&attributes, &info));
}

static bool enabled(void)
{
	return exists(SYS "pronto.txt");
}

static uint32_t le32(const volatile uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// Troca, nas seções de dados do módulo, todo endereço igual a from por to.
static int patch_imports(HANDLE handle, uint32_t from, uint32_t to)
{
	volatile uint8_t *image = (volatile uint8_t *)(uintptr_t)((const LDR_DATA_TABLE_ENTRY *)handle)->image_base;
	if (image[0] != 'M' || image[1] != 'Z')
		return -1;
	const uint32_t pe = le32(image + 0x3C);
	const uint32_t sections = (uint32_t)image[pe + 6] | (uint32_t)image[pe + 7] << 8;
	const uint32_t table = pe + 24 + ((uint32_t)image[pe + 20] | (uint32_t)image[pe + 21] << 8);
	int patched = 0;
	for (uint32_t s = 0; s < sections && s < 32; s++) {
		volatile uint8_t *h = image + table + s * 40;
		if (!(h[0] == '.' && ((h[1] == 'r' && h[2] == 'd') || (h[1] == 'i' && h[2] == 'd') || (h[1] == 'd' && h[2] == 'a'))))
			continue;
		volatile uint32_t *p = (volatile uint32_t *)(image + le32(h + 12));
		for (uint32_t i = 0; i < le32(h + 8) / 4; i++) {
			if (p[i] != from)
				continue;
			void *page = (void *)((uintptr_t)&p[i] & ~(uintptr_t)0xFFF);
			const uint32_t protect = MmQueryAddressProtect((uint32_t)(uintptr_t)&p[i]);
			MmSetAddressProtect(page, 0x1000, 0x04);
			p[i] = to;
			__asm__ volatile("dcbst 0,%0\n\tsync" : : "r"(&p[i]) : "memory");
			if (protect && protect != 0x04)
				MmSetAddressProtect(page, 0x1000, protect);
			patched++;
		}
	}
	return patched;
}

// Troca o stub (lis r11,ALTO; ori r11,r11,BAIXO; mtctr r11; bctr) que leva a "from" por um que leva a "to".
// No modo kernel o código aparece em claro; a página é aberta para escrita só durante a troca.
static int patch_stubs(HANDLE handle, uint32_t from, uint32_t to)
{
	const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)handle;
	volatile uint32_t *p = (volatile uint32_t *)(uintptr_t)e->image_base;
	// o stub resolvido é lis r11,ALTO; addi r11,r11,BAIXO (com sinal); mtctr r11; bctr
	const uint32_t hi = (to + 0x8000) >> 16, lo = to & 0xFFFF;
	int patched = 0;
	for (uint32_t i = 0; i + 4 <= e->image_size / 4; i++) {
		if ((p[i] >> 16) != 0x3D60 || (p[i + 1] >> 16) != 0x396B || p[i + 2] != 0x7D6903A6 || p[i + 3] != 0x4E800420)
			continue;
		const uint32_t target = ((p[i] & 0xFFFF) << 16) + (uint32_t)(int32_t)(int16_t)(p[i + 1] & 0xFFFF);
		// também retoma stubs que uma versão anterior deste plugin já tinha trocado
		if (target != from && !(target >= 0x91430000 && target < 0x91700000))
			continue;
		void *page = (void *)((uintptr_t)&p[i] & ~(uintptr_t)0xFFF);
		const uint32_t protect = MmQueryAddressProtect((uint32_t)(uintptr_t)&p[i]);
		MmSetAddressProtect(page, 0x2000, 0x40); // PAGE_EXECUTE_READWRITE
		p[i] = 0x3D600000 | hi;
		p[i + 1] = 0x396B0000 | lo;
		__asm__ volatile("dcbst 0,%0\n\tsync\n\ticbi 0,%0\n\tisync" : : "r"(&p[i]) : "memory");
		if (protect)
			MmSetAddressProtect(page, 0x2000, protect);
		patched += p[i] == (0x3D600000 | hi) && p[i + 1] == (0x396B0000 | lo);
	}
	return patched;
}

static void to_wide(const char *in, uint16_t *out)
{
	while ((*out++ = (uint8_t)*in++) != 0)
		;
}

static bool skin_loaded;
static int base_kind;

static int32_t hook_scene(const uint16_t *base, const uint16_t *path, void *init, uint32_t *scene)
{
	counters[1]++;
	if (!enabled() || !path)
		return original_scene(base, path, init, scene);
	if (!skin_loaded) {
		skin_loaded = true;
		static const char *const skins[] = { "file://NDH:/skin.xur",
			"file://\\Device\\Harddisk0\\Partition1\\NossaDash\\sys\\skin.xur", "file://Hdd1:\\NossaDash\\sys\\skin.xur" };
		for (int k = 0; k < 3 && exists(SYS "skin.xur"); k++) {
			uint16_t skin[96];
			to_wide(skins[k], skin);
			const int32_t hr = load_visual(skin, NULL);
			counters[3 + (k == 0 ? 0 : k + 3)] = (uint32_t)hr;
			xsdk_plugin_log("skin %s: 0x%08X", skins[k], (unsigned)hr);
			if (hr >= 0) {
				base_kind = k;
				break;
			}
		}
	}
	// nome da tela em ASCII, para ver se temos uma nossa
	char name[96];
	int n = 0;
	for (; path[n] && n < 95; n++)
		name[n] = path[n] < 128 ? (char)path[n] : '_';
	name[n] = 0;
	char file[160];
	const uint32_t base_len = length(SYS);
	for (uint32_t i = 0; i < base_len; i++)
		file[i] = SYS[i];
	for (int i = 0; i <= n; i++)
		file[base_len + i] = name[i];
	if (exists(file)) {
		char orig[96];
		int m = 0;
		for (; base && base[m] && m < 95; m++)
			orig[m] = base[m] < 128 ? (char)base[m] : '_';
		orig[m] = 0;
		xsdk_plugin_log("base original: %s", orig);
		// variantes: base de pasta (\ e /), ou caminho completo sem base
		static const char *const bases[] = {
			"file://\\Device\\Harddisk0\\Partition1\\NossaDash\\sys/",
			"file:///Device/Harddisk0/Partition1/NossaDash/sys/",
			"file://\\Device\\Harddisk0\\Partition1\\NossaDash\\sys\\",
			"file://\\Device\\Harddisk0\\Partition1\\NossaDash\\sys\\%s",
			"file:///Device/Harddisk0/Partition1/NossaDash/sys/%s" };
		for (int k = 0; k < 5; k++) {
			char text[200];
			int t = 0;
			for (const char *c = bases[k]; *c && t < 190; c++) {
				if (c[0] == '%' && c[1] == 's') {
					for (int i = 0; name[i] && t < 190; i++)
						text[t++] = name[i];
					c++;
				} else {
					text[t++] = *c;
				}
			}
			text[t] = 0;
			uint16_t wide[200];
			to_wide(text, wide);
			const int full = k >= 3;
			const int32_t hr = full ? original_scene(NULL, wide, init, scene) : original_scene(wide, path, init, scene);
			counters[2]++;
			xsdk_plugin_log("tela %s variante %d: 0x%08X", name, k, (unsigned)hr);
			if (hr >= 0)
				return hr;
		}
	} else if (logged++ < 80) {
		xsdk_plugin_log("tela %s: do sistema", name);
	}
	return original_scene(base, path, init, scene);
}

static void patch_hud(HANDLE hud)
{
	const int n = patch_stubs(hud, (uint32_t)(uintptr_t)original_scene, (uint32_t)(uintptr_t)hook_scene);
	counters[4] = (uint32_t)n;
	skin_loaded = false;
	xsdk_plugin_log("hud.xex: %d XuiSceneCreate trocados", n);
}

typedef NTSTATUS (*generic4_fn)(uint32_t a, uint32_t b, uint32_t c, uint32_t d);
static generic4_fn original_exec, original_mem, original_unload;

static NTSTATUS hook_exec(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	const NTSTATUS st = original_exec(a, b, c, d);
	if (logged++ < 80)
		xsdk_plugin_log("XexLoadExecutable %s: 0x%08X", a ? (const char *)(uintptr_t)a : "?", (unsigned)st);
	return st;
}

static NTSTATUS hook_mem(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	const NTSTATUS st = original_mem(a, b, c, d);
	if (logged++ < 80)
		xsdk_plugin_log("XexLoadImageFromMemory %08X %X %s: 0x%08X", (unsigned)a, (unsigned)b,
			c && MmIsAddressValid((const void *)(uintptr_t)c) ? (const char *)(uintptr_t)c : "?", (unsigned)st);
	return st;
}

static NTSTATUS hook_unload(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	if (logged++ < 80)
		xsdk_plugin_log("XexUnloadImage %08X", (unsigned)a);
	return original_unload(a, b, c, d);
}

static NTSTATUS hook_load(const char *name, uint32_t flags, uint32_t version, HANDLE *module)
{
	const NTSTATUS status = original_load(name, flags, version, module);
	counters[0]++;
	if (logged++ < 80)
		xsdk_plugin_log("carga %s flags %X: 0x%08X", name ? name : "?", (unsigned)flags, (unsigned)status);
	if (NT_SUCCESS(status) && name && module && *module) {
		const uint32_t len = length(name);
		if (len >= 7) {
			const char *end = name + len - 7;
			if ((end[0] | 32) == 'h' && (end[1] | 32) == 'u' && (end[2] | 32) == 'd' && end[3] == '.')
				patch_hud(*module);
		}
	}
	return status;
}

void plugin_main(HANDLE module)
{
	(void)module;
	xsdk_plugin_log_open("\\Device\\Harddisk0\\Partition1\\NossaDash\\menu-xbox.log");
	xsdk_plugin_log("menu-xbox iniciado");
	HANDLE kernel, xam;
	void *load = NULL, *scene = NULL, *visual = NULL;
	if (XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0 || XexGetModuleHandle("xam.xex", &xam) != 0 ||
		!NT_SUCCESS(XexGetProcedureAddress(kernel, 0x199, &load)) ||
		!NT_SUCCESS(XexGetProcedureAddress(xam, 0x357, &scene)) ||
		!NT_SUCCESS(XexGetProcedureAddress(xam, 0x80A, &visual))) {
		xsdk_plugin_log("faltou endereco: %08X %08X %08X", (unsigned)(uintptr_t)load, (unsigned)(uintptr_t)scene,
			(unsigned)(uintptr_t)visual);
		return;
	}
	original_load = (load_image_fn)load;
	original_scene = (scene_create_fn)scene;
	load_visual = (load_visual_fn)visual;
	xsdk_plugin_log("xam: %d XexLoadImage trocados",
		(int)(counters[5] = (uint32_t)patch_stubs(xam, (uint32_t)(uintptr_t)load, (uint32_t)(uintptr_t)hook_load)));
	void *a;
	if (0 && NT_SUCCESS(XexGetProcedureAddress(kernel, 0x198, &a))) {
		original_exec = (generic4_fn)a;
		xsdk_plugin_log("xam: %d XexLoadExecutable", patch_stubs(xam, (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)hook_exec));
	}
	if (0 && NT_SUCCESS(XexGetProcedureAddress(kernel, 0x19A, &a))) {
		original_mem = (generic4_fn)a;
		xsdk_plugin_log("xam: %d XexLoadImageFromMemory", patch_stubs(xam, (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)hook_mem));
	}
	if (0 && NT_SUCCESS(XexGetProcedureAddress(kernel, 0x1A1, &a))) {
		original_unload = (generic4_fn)a;
		xsdk_plugin_log("xam: %d XexUnloadImage", patch_stubs(xam, (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)hook_unload));
	}
	// além dos hooks, olha a cada 50 ms se o hud.xex apareceu ou sumiu
	uint32_t hud_base = 0;
	const int64_t wait = -500000;
	for (;;) {
		HANDLE hud = 0;
		const uint32_t now = XexGetModuleHandle("hud.xex", &hud) == 0 && hud ?
			((const LDR_DATA_TABLE_ENTRY *)hud)->image_base : 0;
		if (now != hud_base) {
			xsdk_plugin_log("hud.xex %s (%08X)", now ? "apareceu" : "sumiu", (unsigned)now);
			if (now)
				patch_hud(hud);
			hud_base = now;
		}
		KeDelayExecutionThread(0, 0, &wait);
	}
}
