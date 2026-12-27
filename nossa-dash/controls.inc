// Configurações > Controles e Bluetooth: conversa com o plugin AnyLink 360 pelas funções que ele exporta (interfaces 3.1.4 e 5.0:
// a nova só acrescenta campos no fim).
#pragma pack(push, 4)
typedef struct {
	char name[64];
	char mac[18];
	uint8_t address[6];
	uint32_t class_of_device;
	int8_t rssi;
	uint8_t audio, saved, connected, kind; // kind: 1 áudio, 2 controle, 3 teclado, 4 mouse
} LinkDevice;

typedef struct {
	uint32_t magic, version, size;
	uint8_t dongle, ready, scanning, capture;
	uint16_t vendor, product;
	uint8_t audio_flags[8];
	char adapter[64];
	char hci[24];
	char adapter_mac[20];
	uint32_t state;
	char connected_name[64];
	char connected_mac[20];
	char last_mac[20];
	uint32_t audio_counters[6];
	uint16_t levels[2];
	uint32_t captured[2];
	uint8_t hfp[2];
	uint16_t mic;
	uint32_t usb_status;
	char error[128];
	uint32_t count;
	LinkDevice devices[16];
	uint8_t newer[1024]; // o plugin escreve a estrutura inteira dele, sem perguntar quanto cabe
} LinkStatus;
#pragma pack(pop)
_Static_assert(sizeof(LinkDevice) == 100 && offsetof(LinkStatus, newer) == 2020, "layout da interface do AnyLink");


static LinkStatus link_status;
static const char *link_note = "Carregando o AnyLink...";
static uint32_t (*link_get)(LinkStatus *);
static uint32_t (*link_scan)(void);
static uint32_t (*link_stop_scan)(void);
static uint32_t (*link_connect)(const char *);
static uint32_t (*link_disconnect)(void);
static uint32_t (*link_forget)(const char *);

static bool link_attach(void)
{
	if (link_get)
		return true;
	HANDLE module = 0;
	void *p[6] = { 0 };
	static const uint32_t ordinals[6] = { 2, 3, 4, 5, 6, 12 };
	if (XexGetModuleHandle("AnyLink360.xex", &module) != 0 || !module) {
		link_note = "O plugin AnyLink 360 não está carregado.";
		return false;
	}
	for (int i = 0; i < 6; i++)
		if (!NT_SUCCESS(XexGetProcedureAddress(module, ordinals[i], &p[i])) || !p[i])
			return false;
	link_get = (uint32_t (*)(LinkStatus *))p[0];
	link_scan = (uint32_t (*)(void))p[1];
	link_stop_scan = (uint32_t (*)(void))p[2];
	link_connect = (uint32_t (*)(const char *))p[3];
	link_disconnect = (uint32_t (*)(void))p[4];
	link_forget = (uint32_t (*)(const char *))p[5];
	return true;
}

static void link_refresh(void)
{
	static uint32_t frames;
	if (frames++ % 30)
		return;
	if (!link_attach()) {
		link_status.count = 0;
		return;
	}
	if (!link_get(&link_status) || link_status.magic != 0x414C3336u || (link_status.version != 0x00030104u && link_status.version != 0x00050000u)
		|| link_status.size < offsetof(LinkStatus, newer) || link_status.size > sizeof link_status) {
		memset(&link_status, 0, sizeof link_status);
		link_note = "O AnyLink não respondeu (versão diferente ou ainda iniciando).";
		return;
	}
	link_note = "";
	static uint32_t seen = ~0u;
	const uint32_t state = link_status.count << 8 | link_status.scanning;
	if (state != seen) {
		seen = state;
		xsdk_log_write("controles: AnyLink %08X, procurando %u, aparelhos %u, erro '%.127s'", (unsigned)link_status.version,
			(unsigned)link_status.scanning, (unsigned)link_status.count, link_status.error);
	}
	if (link_status.count > 16)
		link_status.count = 16;
}

static void link_leave(void)
{
	if (link_get && link_status.scanning)
		link_stop_scan();
}

