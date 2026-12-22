#include "system.h"

#include <sys/statvfs.h>

#include "xsdk/kernel.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "xsdk/log.h"

// xboxkrnl 0x29 (imports.txt)
extern void HalSendSMCMessage(const void *message, void *reply);

#define INI "hdd:\\launch.ini"
#define INI_NEW "hdd:\\launch.new"
#define INI_BACKUP "hdd:\\launch.ini.antes"
#define OURS "Hdd:\\NossaDash\\dash.xex"

static char ini[64 * 1024];

void system_power(bool restart)
{
	// mensagens do SMC: 82 01 desliga, 82 04 30 reinicia
	static uint8_t message[16] __attribute__((aligned(16)));
	memset(message, 0, sizeof message);
	message[0] = 0x82;
	message[1] = restart ? 0x04 : 0x01;
	message[2] = restart ? 0x30 : 0x00;
	HalSendSMCMessage(message, NULL);
}

static bool exists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f)
		fclose(f);
	return f != NULL;
}

static long read_ini(void)
{
	FILE *f = fopen(INI, "rb");
	if (!f)
		return -1;
	const size_t n = fread(ini, 1, sizeof ini - 1, f);
	const bool whole = feof(f);
	fclose(f);
	ini[n] = 0;
	return whole ? (long)n : -1;
}

// Se a linha for "chave = valor", devolve o valor.
static const char *value_of(const char *line, const char *key)
{
	const size_t n = strlen(key);
	if (strncasecmp(line, key, n))
		return NULL;
	line += n;
	while (*line == ' ' || *line == '\t')
		line++;
	if (*line != '=')
		return NULL;
	line++;
	while (*line == ' ' || *line == '\t')
		line++;
	return line;
}

bool system_autoboot(void)
{
	if (read_ini() < 0)
		return false;
	for (const char *line = ini; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
		const char *v = value_of(line, "Default");
		if (v)
			return !strncasecmp(v, OURS, strlen(OURS));
	}
	return false;
}

const char *system_set_autoboot(bool on)
{
	if (on && !exists("hdd:\\NossaDash\\dash.xex"))
		return "dash.xex não está em Hdd1\\NossaDash.";
	const long size = read_ini();
	if (size <= 0)
		return "Não consegui ler o launch.ini.";
	if (!exists(INI_BACKUP)) {
		FILE *b = fopen(INI_BACKUP, "wb");
		if (!b || fwrite(ini, 1, (size_t)size, b) != (size_t)size || fclose(b) != 0)
			return "Não consegui guardar a cópia: nada mudou.";
	}
	FILE *f = fopen(INI_NEW, "wb");
	if (!f)
		return "Não consegui gravar.";
	int changed = 0;
	bool ok = true;
	for (const char *line = ini; *line;) {
		const char *end = strchr(line, '\n');
		const size_t n = end ? (size_t)(end - line) + 1 : strlen(line);
		const char *eol = n >= 2 && line[n - 2] == '\r' ? "\r\n" : "\n";
		if (value_of(line, "Default")) {
			ok &= fprintf(f, "Default = %s%s", on ? OURS : "", eol) > 0;
			changed |= 1;
		} else {
			ok &= fwrite(line, 1, n, f) == n;
		}
		line += n;
	}
	ok &= fclose(f) == 0;
	// a saída de emergência é o RB, que o DashLaunch sempre manda pra tela da Microsoft
	if (!ok || changed != 1) {
		remove(INI_NEW);
		return "launch.ini diferente do esperado: nada mudou.";
	}
	if (remove(INI) != 0 || rename(INI_NEW, INI) != 0) {
		xsdk_log_write("dash: troca do launch.ini falhou");
		return "Falhou ao trocar o launch.ini. Há cópia em launch.ini.antes.";
	}
	return on ? "Ligado. Segure RB para ir à tela do Xbox." : "Desligado. A tela do Xbox volta a abrir primeiro.";
}

void system_log_memory(const char *when)
{
	MM_QUERY_STATISTICS_RESULT m = { .size = sizeof m };
	if (NT_SUCCESS(MmQueryStatistics(&m)))
		xsdk_log_write("memoria do sistema %s: livre %u KB, reserva %u KB, programas %u KB", when, (unsigned)m.system.available_pages * 4,
			(unsigned)m.system.pool_pages * 4, (unsigned)m.system.image_pages * 4);
}

uint32_t system_load_plugin(const char *path)
{
	typedef NTSTATUS (*load_image_fn)(const char *name, uint32_t flags, uint32_t version, HANDLE *module);
	HANDLE kernel;
	void *address;
	if (XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0 || !NT_SUCCESS(XexGetProcedureAddress(kernel, 0x199, &address)))
		return 0xFFFFFFFF;
	// XexLoadImage só aceita DLL de sistema com a thread marcada como do sistema (guia do xsdk, "Plugins").
	uint8_t *thread;
	__asm__ volatile("lwz %0,0x100(13)" : "=r"(thread));
	const uint8_t type = thread[0x73];
	thread[0x73] = 2;
	HANDLE module;
	const NTSTATUS status = ((load_image_fn)address)(path, 8, 0, &module);
	thread[0x73] = type;
	return (uint32_t)status;
}

bool system_space(const char *root, float *free_gb, float *total_gb)
{
	struct statvfs disk;
	if (statvfs(root, &disk) != 0)
		return false;
	*free_gb = (float)((double)disk.f_bavail * (double)disk.f_frsize / 1e9);
	*total_gb = (float)((double)disk.f_blocks * (double)disk.f_frsize / 1e9);
	return true;
}

bool system_drive_opens(const char *name, const char *device)
{
	(void)name;
	char path[80];
	const uint16_t n = (uint16_t)snprintf(path, sizeof path, "%s\\", device);
	const ANSI_STRING text = { n, (uint16_t)(n + 1), path };
	const OBJECT_ATTRIBUTES attributes = { 0, &text, 0x40 }; // sem diferenciar maiúsculas
	IO_STATUS_BLOCK io;
	HANDLE handle = 0;
	if (!NT_SUCCESS(NtCreateFile(&handle, GENERIC_READ | SYNCHRONIZE, &attributes, &io, NULL, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
			FILE_OPEN, FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT)))
		return false;
	NtClose(handle);
	return true;
}

void system_stats(SystemStats *stats)
{
	// temperaturas desligadas: ler o SMC a cada segundo é suspeito dos travamentos do console
	stats->cpu = stats->gpu = stats->board = 0;
	MM_QUERY_STATISTICS_RESULT memory = { .size = sizeof memory };
	stats->ram_used_mb = stats->ram_total_mb = 0;
	if (NT_SUCCESS(MmQueryStatistics(&memory))) {
		stats->ram_total_mb = (int)(memory.total_physical_pages / 256);
		stats->ram_used_mb = stats->ram_total_mb - (int)(memory.title.available_pages / 256);
	}
	if (!system_space("hdd:\\", &stats->disk_free_gb, &stats->disk_total_gb)) {
		stats->disk_free_gb = -1;
		stats->disk_total_gb = 0;
	}
}
