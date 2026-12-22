// Perfis do Xbox: quais existem nas unidades, quem entrou e a troca. Incluído por main.c.

enum { MAX_PROFILES = 12, FACE_MAX = 0x4000 };

typedef struct {
	uint64_t xuid;
	char name[40], key[24]; // key: nome da foto na lista de imagens
	uint8_t *face;          // PNG de 64x64 guardado no próprio perfil
	size_t face_size;
	bool hidden;            // não aparece na tela de perfis
} Profile;

static Profile profiles[MAX_PROFILES];
static int profile_count;
static uint64_t hidden_profiles[MAX_PROFILES];
static int hidden_profile_count;
static bool ask_profile;
static volatile bool profiles_ready; // a procura terminou

static bool profile_hidden(uint64_t xuid)
{
	for (int i = 0; i < hidden_profile_count; i++)
		if (hidden_profiles[i] == xuid)
			return true;
	return false;
}

static void toggle_profile(int n)
{
	Profile *p = &profiles[n];
	p->hidden = !p->hidden;
	if (p->hidden && hidden_profile_count < MAX_PROFILES) {
		hidden_profiles[hidden_profile_count++] = p->xuid;
		return;
	}
	for (int i = 0; i < hidden_profile_count; i++)
		if (hidden_profiles[i] == p->xuid)
			hidden_profiles[i--] = hidden_profiles[--hidden_profile_count];
}

// UTF-16 do Xbox para UTF-8, só o que a fonte da dash tem
static void wide_text(char *out, size_t size, const uint8_t *in, int max)
{
	size_t n = 0;
	for (int i = 0; i < max && n + 3 < size; i++) {
		const unsigned c = (unsigned)in[i * 2] << 8 | in[i * 2 + 1];
		if (!c)
			break;
		if (c < 0x80) {
			out[n++] = c >= 0x20 ? (char)c : ' ';
		} else if (c < 0x100) {
			out[n++] = (char)(0xC0 | c >> 6);
			out[n++] = (char)(0x80 | (c & 0x3F));
		} else {
			out[n++] = '?';
		}
	}
	out[n] = 0;
}

// O Xbox tranca o arquivo do perfil que está em uso. A cópia do começo dele, guardada da última vez, dá o nome e a foto.
#define FACES "game:\\perfis"

static bool same_file(const char *path, const uint8_t *data, size_t size)
{
	uint8_t *old = malloc(size + 1);
	FILE *f = old ? fopen(path, "rb") : NULL;
	const bool same = f && fread(old, 1, size + 1, f) == size && !memcmp(old, data, size);
	if (f)
		fclose(f);
	free(old);
	return same;
}

static size_t read_profile(const char *path, uint64_t xuid, uint8_t *head, size_t size)
{
	char copy[64];
	snprintf(copy, sizeof copy, FACES "\\%08X%08X.bin", (unsigned)(xuid >> 32), (unsigned)xuid);
	errno = 0;
	FILE *f = fopen(path, "rb");
	const bool locked = !f && errno != ENOENT && errno != ENOTDIR;
	if (!f && locked)
		f = fopen(copy, "rb");
	size_t n = 0;
	if (f) {
		n = fread(head, 1, size, f);
		fclose(f);
	}
	if (n > 0x171A && !locked && !same_file(copy, head, n)) {
		mkdir(FACES, 0777);
		f = fopen(copy, "wb");
		if (f) {
			const bool whole = fwrite(head, 1, n, f) == n;
			if (fclose(f) != 0 || !whole)
				remove(copy);
		}
	}
	// trancado e sem cópia: o nome vem de quem está com ele, sem a foto
	for (uint32_t user = 0; user < 4 && locked && n <= 0x171A; user++) {
		USER_SIGNIN_INFO info = { 0 };
		if (!XamUserGetSigninState(user) || XamUserGetSigninInfo(user, 2, &info) != ERROR_SUCCESS || info.xuid != xuid)
			continue;
		memset(head, 0, size);
		memcpy(head, "CON ", 4);
		for (int i = 0; i < 15 && info.name[i]; i++)
			head[0x412 + i * 2] = (uint8_t)info.name[i];
		return size;
	}
	return n;
}

static void add_profile(const char *path, uint64_t xuid)
{
	for (int i = 0; i < profile_count; i++)
		if (profiles[i].xuid == xuid)
			return;
	enum { HEAD = 0x171A + FACE_MAX };
	uint8_t *head = malloc(HEAD);
	const size_t n = head ? read_profile(path, xuid, head, HEAD) : 0;
	if (n > 0x171A && !memcmp(head, "CON ", 4) && profile_count < MAX_PROFILES) {
		Profile *p = &profiles[profile_count];
		*p = (Profile){ .xuid = xuid, .hidden = profile_hidden(xuid) };
		wide_text(p->name, sizeof p->name, head + 0x411, 32);
		if (!p->name[0])
			snprintf(p->name, sizeof p->name, "Perfil %d", profile_count + 1);
		snprintf(p->key, sizeof p->key, "@%08X%08X", (unsigned)(xuid >> 32), (unsigned)xuid);
		const size_t size = (size_t)head[0x1712] << 24 | (size_t)head[0x1713] << 16 | (size_t)head[0x1714] << 8 | head[0x1715];
		if (size > 8 && size <= n - 0x171A && !memcmp(head + 0x171A, "\x89PNG", 4) && (p->face = malloc(size)) != NULL) {
			memcpy(p->face, head + 0x171A, size);
			p->face_size = size;
		}
		profile_count++;
	}
	free(head);
}

// Content\E0000...\FFFE07D1\00010000\E0000...: a lista só cresce, porque as fotos ficam em uso na tela.
static void scan_profiles(void)
{
	const uint32_t here = probe_drives(1);
	for (int d = 0; d < DRIVES; d++) {
		char path[128];
		if (!(here >> d & 1))
			continue;
		snprintf(path, sizeof path, "%s\\Content", drives[d].name);
		DIR *dir = opendir(path);
		if (!dir)
			continue;
		struct dirent *e;
		while (!work_closing() && (e = readdir(dir)) != NULL) {
			char *end;
			if ((e->d_name[0] != 'E' && e->d_name[0] != 'e') || strlen(e->d_name) != 16)
				continue;
			const uint64_t xuid = strtoull(e->d_name, &end, 16);
			if (*end)
				continue;
			snprintf(path, sizeof path, "%s\\Content\\%.16s\\FFFE07D1\\00010000\\%.16s", drives[d].name, e->d_name, e->d_name);
			add_profile(path, xuid);
		}
		closedir(dir);
	}
	xsdk_log_write("perfis: %d", profile_count);
}

// ---- quem entrou ----

static uint64_t signed_xuid; // 0 = ninguém
static char signed_name[20];

static void refresh_signed(void)
{
	USER_SIGNIN_INFO info = { 0 };
	const bool in = XamUserGetSigninState(0) != 0 && XamUserGetSigninInfo(0, 2, &info) == ERROR_SUCCESS;
	const uint64_t now = in ? info.xuid : 0;
	if (now != signed_xuid)
		xsdk_log_write("perfis: entrou %08X%08X '%.15s'", (unsigned)(now >> 32), (unsigned)now, info.name);
	signed_xuid = now;
	snprintf(signed_name, sizeof signed_name, "%.15s", in ? info.name : "");
}

static const Profile *signed_profile(void)
{
	for (int i = 0; signed_xuid && i < profile_count; i++)
		if (profiles[i].xuid == signed_xuid)
			return &profiles[i];
	return NULL;
}

// true se o console foi ligado agora, e não se a dash voltou de um jogo. O relógio que conta desde a energia zera a cada
// ligada; a hora em que ele começou identifica a ligada.
static bool just_turned_on(void)
{
	struct timespec up;
	clock_gettime(CLOCK_MONOTONIC, &up);
	const long long since = (long long)time(NULL) - up.tv_sec;
	long long old_since = 0, old_up = 0;
	FILE *f = fopen("game:\\ligada.txt", "rb");
	const bool known = f && fscanf(f, "%lld %lld", &old_since, &old_up) == 2;
	if (f)
		fclose(f);
	f = fopen("game:\\ligada.txt", "wb");
	if (f) {
		fprintf(f, "%lld %lld\n", since, (long long)up.tv_sec);
		fclose(f);
	}
	const long long apart = since > old_since ? since - old_since : old_since - since;
	xsdk_log_write("perfis: ligado ha %d s", (int)up.tv_sec);
	return !known || up.tv_sec < old_up || apart > 90;
}

// ---- entrar e sair ----

enum { LOGON_ADD = 0x425, LOGON_REMOVE = 0x8 }; // 0x425: sem Live, sem aviso na tela, como a dash da Microsoft
enum { SIGN_IDLE, SIGN_OUT, SIGN_IN };
static int sign_step;
static uint64_t sign_target;
static uint32_t sign_frames;
static bool sign_failed, sign_stuck;
static XAM_OVERLAPPED sign_call;
static uint64_t sign_list[4]; // o XAM lê enquanto trabalha

static bool xam_function(uint32_t ordinal, void **out)
{
	HANDLE module = 0;
	*out = NULL;
	return XexGetModuleHandle("xam.xex", &module) == 0 && module && NT_SUCCESS(XexGetProcedureAddress(module, ordinal, out)) && *out;
}

static bool sign_send(int step, uint64_t xuid)
{
	uint32_t (*logon)(const uint64_t *, uint32_t, XAM_OVERLAPPED *);
	if (sign_stuck || !xam_function(0x20B, (void **)&logon))
		return false;
	memset(sign_list, 0, sizeof sign_list);
	sign_list[0] = xuid;
	xsdk_xam_prepare(&sign_call);
	const uint32_t r = xsdk_xam_returned(&sign_call, logon(sign_list, step == SIGN_IN ? LOGON_ADD : LOGON_REMOVE, &sign_call));
	xsdk_log_write("perfis: %s -> 0x%08X", step == SIGN_IN ? "entrar" : "sair", (unsigned)r);
	sign_frames = 0;
	sign_step = step;
	return r == ERROR_IO_PENDING || r == ERROR_SUCCESS;
}

// Perfil com senha entra pela tela do Xbox, que pergunta a senha.
static bool profile_locked(uint64_t xuid)
{
	static uint32_t account[0x200 / 4];
	uint32_t (*find_account)(uint64_t, void *, uint32_t *), device = 0;
	if (!xam_function(0x235, (void **)&find_account))
		return true;
	memset(account, 0, sizeof account);
	return find_account(xuid, account, &device) != ERROR_SUCCESS || (account[0] & 0x10000000);
}

// xuid 0: só sair. Devolve false se quem cuida do resto é a tela do Xbox.
static bool sign_start(uint64_t xuid)
{
	sign_failed = false;
	refresh_signed();
	if (sign_step != SIGN_IDLE || xuid == signed_xuid)
		return true;
	if (xuid && profile_locked(xuid)) {
		XamShowSigninUI(1, 0);
		return false;
	}
	sign_target = xuid;
	if (!sign_send(signed_xuid ? SIGN_OUT : SIGN_IN, signed_xuid ? signed_xuid : xuid)) {
		sign_step = SIGN_IDLE;
		sign_failed = true;
	}
	return true;
}

// Uma vez por quadro. Devolve true quando a troca acabou, bem ou mal.
static bool sign_frame(void)
{
	static uint32_t frames;
	if (sign_step == SIGN_IDLE) {
		if (frames++ % 60 == 0)
			refresh_signed();
		return false;
	}
	if (++sign_frames % 6)
		return false;
	refresh_signed();
	const bool ended = !sign_call.event || xsdk_xam_wait(&sign_call, 0, NULL) != ERROR_IO_INCOMPLETE;
	const bool there = ended && signed_xuid == (sign_step == SIGN_IN ? sign_target : 0);
	if (!there && sign_frames < 900) // quinze segundos
		return false;
	sign_stuck = !ended;
	if (there && sign_step == SIGN_OUT && sign_target) {
		if (sign_send(SIGN_IN, sign_target))
			return false;
	} else if (there) {
		sign_step = SIGN_IDLE;
		return true;
	}
	xsdk_log_write("perfis: a troca nao terminou, estado 0x%08X", (unsigned)sign_call.extended_error);
	sign_step = SIGN_IDLE;
	sign_failed = true;
	return true;
}
