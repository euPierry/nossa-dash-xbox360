// Unidades: HD, até três pendrives, cartões de memória e a memória interna. Incluído por main.c.

typedef struct {
	const char *name, *device, *label, *where;
	bool link; // nome que a dash cria; os outros o xsdk já conhece
} Drive;

static const Drive drives[] = {
#ifdef NOSSA_SWITCH
	{ "hdd:", "", "Cartão SD", "No cartão SD", false },
	{ "nx:", "", "Switch", "No console", false },
#else
	{ "hdd:", "\\Device\\Harddisk0\\Partition1", "HD do Xbox", "No HD", false },
	{ "usb:", "\\Device\\Mass0", "Pendrive 1", "No pendrive", false },
	{ "usb1:", "\\Device\\Mass1", "Pendrive 2", "No pendrive", false },
	{ "usb2:", "\\Device\\Mass2", "Pendrive 3", "No pendrive", false },
	// pendrive formatado pelo próprio Xbox: os jogos ficam numa área à parte
	{ "xusb0:", "\\Device\\Mass0PartitionFile\\Storage", "Pendrive 1 (área do Xbox)", "No pendrive", true },
	{ "xusb1:", "\\Device\\Mass1PartitionFile\\Storage", "Pendrive 2 (área do Xbox)", "No pendrive", true },
	{ "xusb2:", "\\Device\\Mass2PartitionFile\\Storage", "Pendrive 3 (área do Xbox)", "No pendrive", true },
	{ "mu0:", "\\Device\\Mu0", "Cartão de memória 1", "No cartão de memória", false },
	{ "mu1:", "\\Device\\Mu1", "Cartão de memória 2", "No cartão de memória", false },
	{ "memu:", "\\Device\\BuiltInMuUsb\\Storage", "Memória interna", "Na memória interna", true },
	{ "mems:", "\\Device\\BuiltInMuSfc", "Memória interna", "Na memória interna", true },
	{ "memm:", "\\Device\\BuiltInMuMmc\\Storage", "Memória interna", "Na memória interna", true },
#endif
};
enum { DRIVES = sizeof drives / sizeof drives[0] };

static volatile uint32_t drives_here = 1; // um bit por unidade ligada na última procura
static float drive_free[DRIVES], drive_total[DRIVES];

// Dá o nome à unidade; se ele já existe, a chamada só recusa.
static void link_drive(int i)
{
	char name[32];
	const uint16_t n = (uint16_t)snprintf(name, sizeof name, "\\??\\%s", drives[i].name), d = (uint16_t)strlen(drives[i].device);
	const ANSI_STRING link = { n, (uint16_t)(n + 1), name }, target = { d, (uint16_t)(d + 1), drives[i].device };
	ObCreateSymbolicLink(&link, &target);
}

static int drive_of(const char *path)
{
	for (int i = 0; i < DRIVES; i++)
		if (!strncasecmp(path, drives[i].name, strlen(drives[i].name)))
			return i;
	return -1;
}

// Quais unidades abrem agora. known: as que não precisam ser olhadas de novo.
static uint32_t probe_drives(uint32_t known)
{
	uint32_t here = known;
	for (int i = 0; i < DRIVES; i++) {
		if (known >> i & 1 || !system_drive_opens(drives[i].name, drives[i].device))
			continue;
		if (drives[i].link)
			link_drive(i);
		here |= 1u << i;
	}
	return here;
}

static bool on_stick(const char *path)
{
	return !strncasecmp(path, "usb", 3) || !strncasecmp(path, "xusb", 4);
}

// O console numera os pendrives na ordem em que respondem, que muda de um dia para o outro. Para favoritos e afins,
// vale a mesma pasta em qualquer pendrive.
static bool same_path(const char *a, const char *b)
{
	if (!strcmp(a, b))
		return true;
	const char *x = strchr(a, ':'), *y = strchr(b, ':');
	return x && y && on_stick(a) && on_stick(b) && !strcasecmp(x, y);
}
