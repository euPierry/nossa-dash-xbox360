// O que a dash pede ao sistema do Switch: controle, jogos, abrir, desligar, registro, rede e threads.
#include "caminho.h"
#include "porte.h"
#include "sistema_switch.h"
#include "../nossa-dash/system.h"
#include "../nossa-dash/work.h"
// aqui são as funções de verdade
#undef nanosleep
#undef pthread_create
#undef pthread_detach

#include <netinet/in.h>
#include <pthread.h>
#include <stdlib.h>
#include <switch.h>
#include <time.h>

const char *const porte_raiz = "sdmc:";

// ---- registro ----

static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;

void xsdk_log_write(const char *format, ...)
{
	static bool started;
	pthread_mutex_lock(&log_lock);
	FILE *f = fopen("game:\\registro.txt", started ? "a" : "w");
	started = true;
	if (f) {
		va_list a;
		va_start(a, format);
		vfprintf(f, format, a);
		va_end(a);
		fputc('\n', f);
		fclose(f);
	}
	pthread_mutex_unlock(&log_lock);
}

// ---- threads ----
// Quem abre um .nro solta a memória da dash por baixo das threads: antes de sair, todas precisam ter terminado.

enum { MAX_THREADS = 16, STACK_BYTES = 512 * 1024 };
typedef struct {
	pthread_t thread;
	void *(*work)(void *);
	void *with;
	bool used;
	volatile bool over;
} Tarefa;
static Tarefa threads[MAX_THREADS];
static pthread_mutex_t threads_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile bool leaving;
static _Thread_local Tarefa *me;

static void *run(void *p)
{
	me = p;
	void *r = me->work(me->with);
	__sync_synchronize();
	me->over = true;
	return r;
}

int porte_pthread_create(pthread_t *out, const pthread_attr_t *attr, void *(*work)(void *), void *with)
{
	size_t stack = STACK_BYTES;
	if (attr)
		pthread_attr_getstacksize(attr, &stack);
	pthread_attr_t mine;
	pthread_attr_init(&mine);
	pthread_attr_setstacksize(&mine, stack < STACK_BYTES ? STACK_BYTES : stack);
	int r = -1;
	pthread_mutex_lock(&threads_lock);
	for (int i = 0; i < MAX_THREADS && r; i++) {
		Tarefa *t = &threads[i];
		if (t->used && t->over) {
			pthread_join(t->thread, NULL);
			t->used = false;
		}
		if (t->used)
			continue;
		*t = (Tarefa){ .work = work, .with = with, .used = true };
		r = pthread_create(&t->thread, &mine, run, t);
		*out = t->thread;
		if (r) {
			t->used = false;
			break;
		}
	}
	pthread_mutex_unlock(&threads_lock);
	pthread_attr_destroy(&mine);
	return r;
}

// Os laços sem fim da dash sempre passam por aqui: é onde terminam na hora de sair.
int porte_nanosleep(const struct timespec *wait, struct timespec *rest)
{
	if (leaving && me) {
		me->over = true;
		pthread_exit(NULL);
	}
	return nanosleep(wait, rest);
}

void porte_encerra(void)
{
	if (!work_quiet(8000)) {
		// uma tarefa presa: melhor fechar tudo do que soltar a memória com ela rodando
		xsdk_log_write("switch: tarefa presa ao sair");
		svcExitProcess();
	}
	leaving = true;
	for (int i = 0; i < MAX_THREADS; i++)
		if (threads[i].used)
			pthread_join(threads[i].thread, NULL);
}

void xsdk_thread_move(uint32_t core)
{
	// a tela fica no núcleo 0; os números são os das threads de hardware do Xbox
	const int to = core == 2 ? 2 : 1;
	svcSetThreadCoreMask(CUR_THREAD_HANDLE, to, 1u << to);
}

// ---- começo e fim ----

static PadState pads[4];

void userAppInit(void)
{
	mkdir("game:", 0777);
	mkdir("nx:", 0777);
	padConfigureInput(4, HidNpadStyleSet_NpadStandard);
	padInitializeDefault(&pads[0]);
	padInitialize(&pads[1], HidNpadIdType_No2);
	padInitialize(&pads[2], HidNpadIdType_No3);
	padInitialize(&pads[3], HidNpadIdType_No4);
	const Result games = nsInitialize(), net = nifmInitialize(NifmServiceType_User), power = spsmInitialize();
	const u32 v = hosversionGet();
	xsdk_log_write("switch: sistema %u.%u.%u%s, tipo %d, jogos %x, rede %x, energia %x", HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v),
		hosversionIsAtmosphere() ? " com Atmosphere" : "", (int)appletGetAppletType(), games, net, power);
}

void userAppExit(void)
{
	spsmExit();
	nifmExit();
	nsExit();
}

int xsdk_net_address(struct in_addr *address)
{
	u32 ip = 0;
	if (R_FAILED(nifmGetCurrentIpAddress(&ip)) || !ip)
		return -1;
	address->s_addr = ip;
	return 0;
}

void system_power(bool restart)
{
	work_quiet(8000);
	const Result r = spsmShutdown(restart);
	xsdk_log_write("switch: %s deu %x", restart ? "reiniciar" : "desligar", r);
	if (R_FAILED(r))
		work_resume();
}

uint32_t XamInputGetState(uint32_t user, uint32_t flags, INPUT_STATE *state)
{
	(void)flags;
	static const struct {
		u64 from;
		uint16_t to;
	} map[] = {
		{ HidNpadButton_A, INPUT_GAMEPAD_A }, { HidNpadButton_B, INPUT_GAMEPAD_B }, { HidNpadButton_X, INPUT_GAMEPAD_X }, { HidNpadButton_Y, INPUT_GAMEPAD_Y },
		{ HidNpadButton_L, INPUT_GAMEPAD_LEFT_SHOULDER }, { HidNpadButton_R, INPUT_GAMEPAD_RIGHT_SHOULDER },
		{ HidNpadButton_Plus, INPUT_GAMEPAD_START }, { HidNpadButton_Minus, INPUT_GAMEPAD_BACK },
		{ HidNpadButton_Up, INPUT_GAMEPAD_DPAD_UP }, { HidNpadButton_Down, INPUT_GAMEPAD_DPAD_DOWN },
		{ HidNpadButton_Left, INPUT_GAMEPAD_DPAD_LEFT }, { HidNpadButton_Right, INPUT_GAMEPAD_DPAD_RIGHT },
	};
	*state = (INPUT_STATE){ 0 };
	if (user >= 4)
		return ERROR_NOT_FOUND;
	PadState *pad = &pads[user];
	padUpdate(pad);
	if (!padIsConnected(pad))
		return ERROR_NOT_FOUND;
	const u64 now = padGetButtons(pad);
	for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
		if (now & map[i].from)
			state->gamepad.buttons |= map[i].to;
	const HidAnalogStickState stick = padGetStickPos(pad, 0);
	state->gamepad.thumb_lx = (int16_t)stick.x;
	state->gamepad.thumb_ly = (int16_t)stick.y;
	return ERROR_SUCCESS;
}

// ---- abrir ----

static void leave(void)
{
	xsdk_present_close();
	xsdk_gpu_close(); // encerra as threads também
	exit(0);
}

void xsdk_launch(const char *path, const void *data, uint32_t size)
{
	(void)data, (void)size;
	if (!strncmp(path, "nx:\\", 4)) {
		const u64 id = strtoull(path + 4, NULL, 16);
		const Result r = appletRequestLaunchApplication(id, NULL);
		xsdk_log_write("switch: abrir %016llX deu %x", (unsigned long long)id, r);
		// o pedido só vale quando o sistema manda a dash fechar
		for (int waited = 0; R_SUCCEEDED(r) && waited < 10000; waited += 20) {
			if (!appletMainLoop())
				leave();
			svcSleepThread(20000000);
		}
		return;
	}
	struct stat st;
	const char *dot = strrchr(path, '.');
	if (!dot || strcasecmp(dot, ".nro") || stat(path, &st) != 0 || !envHasNextLoad())
		return;
	const char *file = porte_caminho(path);
	char argv[620];
	snprintf(argv, sizeof argv, "\"%s\"", file);
	if (R_SUCCEEDED(envSetNextLoad(file, argv)))
		leave();
}

// ---- jogos ----

// Cabe em 63 bytes sem partir uma letra ao meio, e sem o que a lista guardada usa para separar.
static void clean_name(char out[64], const char *name)
{
	size_t n = 0;
	for (; name[n] && n < 63; n++)
		out[n] = name[n] == '|' || (unsigned char)name[n] < 32 ? ' ' : name[n];
	if (name[n])
		while (n && ((unsigned char)name[n] & 0xC0) == 0x80)
			n--;
	out[n] = 0;
}

static bool title_of(NacpStruct *nacp, char out[64])
{
	NacpLanguageEntry *entry = NULL;
	if (R_FAILED(nacpGetLanguageEntry(nacp, &entry)) || !entry || !entry->name[0])
		return false;
	char name[sizeof entry->name + 1];
	memcpy(name, entry->name, sizeof entry->name);
	name[sizeof entry->name] = 0;
	clean_name(out, name);
	return true;
}

static void save_icon(u64 id, const void *icon, size_t size)
{
	char path[64];
	struct stat st;
	snprintf(path, sizeof path, "nx:\\%016llX\\cover.jpg", (unsigned long long)id);
	if (!size || stat(path, &st) == 0) // a capa trocada pela pessoa fica
		return;
	path[20] = 0;
	mkdir(path, 0777);
	path[20] = '\\';
	FILE *f = fopen(path, "wb");
	if (!f)
		return;
	const bool ok = fwrite(icon, 1, size, f) == size;
	if (fclose(f) != 0 || !ok)
		remove(path);
}

static void installed(PorteAchou found)
{
	NsApplicationControlData *data = malloc(sizeof *data);
	NsApplicationRecord records[32];
	s32 got = 0;
	int seen = 0, unread = 0;
	for (s32 at = 0; data && !work_closing() && R_SUCCEEDED(nsListApplicationRecord(records, 32, at, &got)) && got > 0; at += got)
		for (s32 i = 0; i < got && !work_closing(); i++) {
			const u64 id = records[i].application_id;
			u64 size = 0;
			char name[64], path[40];
			seen++;
			if (R_FAILED(nsGetApplicationControlData(NsApplicationControlSource_CacheOnly, id, data, sizeof *data, &size)) &&
				R_FAILED(nsGetApplicationControlData(NsApplicationControlSource_Storage, id, data, sizeof *data, &size)))
				size = 0;
			if (size < sizeof data->nacp || !title_of(&data->nacp, name)) {
				// jogo apagado que ainda tem o save, ou cartucho que não está no console
				unread++;
				continue;
			}
			save_icon(id, data->icon, (size_t)size - sizeof data->nacp);
			snprintf(path, sizeof path, "nx:\\%016llX\\jogo", (unsigned long long)id);
			found(path, name, true);
		}
	free(data);
	xsdk_log_write("switch: %d jogos no console, %d sem dados", seen, unread);
}

static void program(PorteAchou found, const char *path)
{
	const char *file = strrchr(path, '\\') + 1, *dot = strrchr(file, '.');
	if (!dot || strcasecmp(dot, ".nro") || !strncasecmp(file, "nossa-dash", 10) || file[0] == '.')
		return;
	char name[64];
	clean_name(name, file);
	char *end = strrchr(name, '.');
	if (end)
		*end = 0;
	FILE *f = fopen(path, "rb");
	NacpStruct *nacp = malloc(sizeof *nacp);
	NroHeader header;
	NroAssetHeader assets;
	if (f && nacp && fseek(f, sizeof(NroStart), SEEK_SET) == 0 && fread(&header, sizeof header, 1, f) == 1 && header.magic == NROHEADER_MAGIC &&
		fseek(f, header.size, SEEK_SET) == 0 && fread(&assets, sizeof assets, 1, f) == 1 && assets.magic == NROASSETHEADER_MAGIC &&
		assets.nacp.size >= sizeof *nacp && fseek(f, (long)(header.size + assets.nacp.offset), SEEK_SET) == 0 && fread(nacp, sizeof *nacp, 1, f) == 1)
		title_of(nacp, name);
	free(nacp);
	if (f)
		fclose(f);
	found(path, name, false);
}

static void programs(PorteAchou found, const char *folder, bool deeper)
{
	DIR *d = opendir(folder);
	if (!d)
		return;
	for (struct dirent *e; !work_closing() && (e = readdir(d));) {
		char path[256];
		if (e->d_name[0] == '.' || snprintf(path, sizeof path, "%s\\%s", folder, e->d_name) >= (int)sizeof path)
			continue;
		if (e->d_type != DT_DIR)
			program(found, path);
		else if (deeper)
			programs(found, path, false);
	}
	closedir(d);
}

void porte_jogos(PorteAchou found)
{
	installed(found);
	programs(found, "hdd:\\switch", true);
}
