// A dash no lugar do menu HOME: abre, pausa e fecha jogos, atende o botão HOME, dorme e desliga.
// Tudo roda na thread da tela, chamado a cada quadro. Com um jogo na frente, a dash para aqui e só espera os avisos do sistema.
#include "caminho.h"
#include "porte.h"
#include "sistema_switch.h"
#include "../nossa-dash/system.h"
#include "../nossa-dash/work.h"

#include <stdlib.h>
#include <switch.h>

// avisos do sistema que a libnx não lista (switchbrew.org, Applet Manager)
enum { MSG_HOME = 20, MSG_POWER = 22, MSG_SLEEP_HOT = 27, MSG_SLEEP_BATTERY = 28, MSG_AUTO_SLEEP = 29, MSG_TV_OFF = 32, MSG_NO_CARD = 33, MSG_LAUNCH = 34 };
// pedidos dos outros programas do sistema, como o menu que aparece ao segurar HOME
enum { ASK_MAGIC = 0x534D4153, ASK_HOME = 2, ASK_SLEEP = 3, ASK_OFF = 5, ASK_RESTART = 6 };

#define TRIES "game:\\partidas.txt"
#define SECOND 1000000000ull

static AppletApplication game;
static bool playing; // há um jogo aberto, na frente ou em pausa
static bool away;    // o jogo está na frente
static bool wants_home, wants_next, to_start;
static u64 game_id;

bool casa_ativa(void) { return appletGetAppletType() == AppletType_SystemApplet; }

static void note(const char *what, Result r)
{
	if (R_FAILED(r))
		xsdk_log_write("casa: %s deu %x", what, r);
}

bool porte_inicio(void)
{
	const bool r = to_start;
	to_start = false;
	return r;
}

// Os primeiros avisos ficam no registro: é por eles que se sabe se um botão chegou até aqui.
static void heard(const char *from, u32 what)
{
	static int written;
	if (written < 200) {
		written++;
		xsdk_log_write("casa: %s %u", from, (unsigned)what);
	}
}

// ---- avisos ----

static void hear(void)
{
	AppletStorage storage;
	while (R_SUCCEEDED(appletPopFromGeneralChannel(&storage))) {
		u32 head[4] = { 0 };
		const bool ok = R_SUCCEEDED(appletStorageRead(&storage, 0, head, sizeof head)) && head[0] == ASK_MAGIC;
		appletStorageClose(&storage);
		if (!ok)
			continue;
		heard("pedido", head[2]);
		if (head[2] == ASK_HOME)
			wants_home = true;
		else if (head[2] == ASK_SLEEP)
			note("dormir", appletStartSleepSequence(true));
		else if (head[2] == ASK_OFF)
			note("desligar", appletStartShutdownSequence());
		else if (head[2] == ASK_RESTART)
			note("reiniciar", appletStartRebootSequence());
	}
	u32 message;
	while (R_SUCCEEDED(appletGetMessage(&message))) {
		heard("aviso", message);
		switch (message) {
		case MSG_HOME:
			wants_home = true;
			break;
		case MSG_POWER:
		case MSG_SLEEP_HOT:
		case MSG_SLEEP_BATTERY:
		case MSG_AUTO_SLEEP:
		case MSG_TV_OFF:
			note("dormir", appletStartSleepSequence(true));
			break;
		case MSG_NO_CARD:
			// a dash vive no cartão: sem ele não há o que mostrar
			note("desligar", appletStartShutdownSequence());
			break;
		case MSG_LAUNCH:
			wants_next = true;
			break;
		default:
			appletProcessMessage(message); // modo portátil ou TV e o resto que a libnx já sabe tratar
		}
	}
}

static void come_back(void)
{
	away = false;
	note("voltar para a dash", appletRequestToGetForeground());
}

static void go_to_game(void)
{
	const Result r = appletApplicationRequestForApplicationToGetForeground(&game);
	note("voltar para o jogo", r);
	away = R_SUCCEEDED(r);
}

static void game_over(void)
{
	const AppletApplicationExitReason reason = appletApplicationGetExitReason(&game);
	appletApplicationClose(&game);
	playing = false;
	xsdk_log_write("casa: %016llX fechou, motivo %d", (unsigned long long)game_id, (int)reason);
	if (reason == AppletApplicationExitReason_Unexpected)
		porte_avisa("O jogo fechou por causa de um erro");
	if (away)
		come_back();
}

static void close_game(void)
{
	if (!playing)
		return;
	appletApplicationTerminateAllLibraryApplets(&game);
	note("fechar o jogo", appletApplicationRequestExit(&game));
	if (R_FAILED(eventWait(&game.StateChangedEvent, 15 * SECOND)))
		note("forçar o fim do jogo", appletApplicationTerminate(&game));
	game_over();
}

// ---- abrir ----

// Uma janela do sistema (perfis, homebrew): a dash espera ela fechar. HOME fecha.
static void run_window(AppletHolder *window)
{
	Result r = appletHolderStart(window);
	note("abrir a janela", r);
	bool closing = false;
	while (R_SUCCEEDED(r) && !appletHolderCheckFinished(window)) {
		hear();
		if ((wants_home || wants_next) && !closing) {
			closing = true;
			appletHolderRequestExitOrTerminate(window, 5 * SECOND);
		}
		wants_home = false;
		svcSleepThread(20000000);
	}
	if (R_SUCCEEDED(r))
		appletHolderJoin(window);
}

// O jogo precisa receber quem vai jogar. Com um perfil só, é ele; com mais, a pessoa escolhe. false: desistiu.
static bool choose_user(u64 id, AccountUid *user)
{
	AccountUid users[ACC_USER_LIST_SIZE];
	s32 count = 0;
	Result r = accountInitialize(AccountServiceType_System);
	if (R_SUCCEEDED(r))
		r = accountListAllUsers(users, ACC_USER_LIST_SIZE, &count);
	note("perfis", r);
	bool ok = false;
	if (R_SUCCEEDED(r) && count == 1) {
		*user = users[0];
		ok = true;
	} else if (R_SUCCEEDED(r)) {
		PselUserSelectionSettings settings = { 0 };
		r = pselShowUserSelectorForLauncher(user, &settings, id);
		note("escolher o perfil", r);
		ok = R_SUCCEEDED(r) && accountUidIsValid(user);
	}
	accountExit();
	// o que foi apertado com a janela aberta não vale mais
	hear();
	wants_home = false;
	return ok;
}

// O menu original cria o espaço dos saves antes de abrir um jogo; sem isso o jogo fecha com erro.
static void ensure_save(u64 id, u64 owner, const AccountUid *user, FsSaveDataType type, u64 size, u64 journal)
{
	if (!size)
		return;
	const FsSaveDataSpaceId space = type == FsSaveDataType_Temporary ? FsSaveDataSpaceId_Temporary : FsSaveDataSpaceId_User;
	FsSaveDataAttribute which = { .application_id = id, .save_data_type = (u8)type, .save_data_rank = FsSaveDataRank_Primary };
	if (user)
		which.uid = *user;
	FsFileSystem there;
	if (R_SUCCEEDED(fsOpenSaveDataFileSystem(&there, space, &which))) {
		fsFsClose(&there);
		return;
	}
	const FsSaveDataCreationInfo how = {
		.save_data_size = (s64)size, .journal_size = (s64)journal, .available_size = 0x4000, .owner_id = owner, .save_data_space_id = (u8)space };
	const bool picture = type != FsSaveDataType_Bcat;
	const FsSaveDataMetaInfo meta = { .size = picture ? 0x40060 : 0, .type = picture ? FsSaveDataMetaType_Thumbnail : FsSaveDataMetaType_None };
	const Result r = fsCreateSaveDataFileSystem(&which, &how, &meta);
	xsdk_log_write("casa: criar save tipo %d deu %x", (int)type, r);
}

static bool start(AppletApplication *next, u64 id)
{
	appletUnlockForeground();
	const Result r = appletApplicationStart(next);
	xsdk_log_write("casa: abrir %016llX deu %x", (unsigned long long)id, r);
	if (R_FAILED(r)) {
		appletApplicationClose(next);
		return false;
	}
	game = *next;
	game_id = id;
	playing = true;
	go_to_game();
	return true;
}

static bool push_user(AppletApplication *next, const AccountUid *user)
{
	struct {
		u32 magic;
		u8 chosen, pad[3];
		AccountUid user;
		u8 rest[0x70];
	} who = { .magic = 0xC79497CA, .chosen = 1, .user = *user };
	_Static_assert(sizeof who == 0x88, "tamanho que o jogo espera");
	AppletStorage storage;
	Result r = appletCreateStorage(&storage, sizeof who);
	if (R_FAILED(r))
		return false;
	r = appletStorageWrite(&storage, 0, &who, sizeof who);
	if (R_SUCCEEDED(r))
		r = appletApplicationPushLaunchParameter(next, AppletLaunchParameterKind_PreselectedUser, &storage);
	else
		appletStorageClose(&storage);
	note("passar o perfil", r);
	return R_SUCCEEDED(r);
}

void casa_jogo(u64 id)
{
	static u64 asked;
	static u64 asked_at;
	if (playing && id == game_id) {
		go_to_game();
		return;
	}
	const u64 now = armTicksToNs(armGetSystemTick());
	if (playing && (asked != id || now - asked_at > 8 * SECOND)) {
		asked = id;
		asked_at = now;
		porte_avisa("Outro jogo está em pausa. Aperte A de novo para fechar ele e abrir este");
		return;
	}
	asked = 0;
	NsApplicationControlData *data = malloc(sizeof *data);
	u64 size = 0;
	if (!data || R_FAILED(nsGetApplicationControlData(NsApplicationControlSource_Storage, id, data, sizeof *data, &size)) || size < sizeof data->nacp) {
		free(data);
		porte_avisa("Não consegui ler este jogo. Se for cartucho, veja se ele está no console");
		return;
	}
	const NacpStruct *n = &data->nacp;
	AccountUid user = { 0 };
	const bool needs_user = n->startup_user_account != 0;
	if (needs_user && !choose_user(id, &user)) {
		free(data);
		return;
	}
	close_game();
	note("preparar o jogo", nsTouchApplication(id));
	if (needs_user)
		ensure_save(id, n->save_data_owner_id, &user, FsSaveDataType_Account, n->user_account_save_data_size, n->user_account_save_data_journal_size);
	ensure_save(id, n->save_data_owner_id, NULL, FsSaveDataType_Device, n->device_save_data_size, n->device_save_data_journal_size);
	ensure_save(id, n->save_data_owner_id, NULL, FsSaveDataType_Temporary, n->temporary_storage_size, 0);
	ensure_save(id, n->save_data_owner_id, NULL, FsSaveDataType_Cache, n->cache_storage_size, n->cache_storage_journal_size);
	ensure_save(id, 0x010000000000000C, NULL, FsSaveDataType_Bcat, n->bcat_delivery_cache_storage_size, 0x200000);
	free(data);
	AppletApplication next;
	const Result r = appletCreateApplication(&next, id);
	note("criar o jogo", r);
	if (R_FAILED(r) || (needs_user && !push_user(&next, &user))) {
		if (R_SUCCEEDED(r))
			appletApplicationClose(&next);
		porte_avisa("Este jogo não abriu");
		return;
	}
	if (!start(&next, id))
		porte_avisa("Este jogo não abriu");
}

// O homebrew entra pelo álbum, que o Atmosphère troca pelo menu de homebrew. De lá a pessoa escolhe o programa.
void casa_homebrew(void)
{
	AppletHolder window;
	Result r = appletCreateLibraryApplet(&window, AppletId_LibraryAppletPhotoViewer, LibAppletMode_AllForeground);
	if (R_SUCCEEDED(r)) {
		LibAppletArgs args;
		libappletArgsCreate(&args, 0x10000);
		const u8 all = AlbumLaArg_ShowAllAlbumFilesForHomeMenu;
		r = libappletArgsPush(&args, &window);
		if (R_SUCCEEDED(r))
			r = libappletPushInData(&window, &all, sizeof all);
		if (R_SUCCEEDED(r))
			run_window(&window);
		appletHolderClose(&window);
	}
	note("homebrew", r);
	if (R_FAILED(r))
		porte_avisa("O menu de homebrew não abriu");
}

// Um programa pediu para abrir outro.
static void launch_asked(void)
{
	wants_next = false;
	AppletApplication next;
	const Result r = appletPopLaunchRequestedApplication(&next);
	note("pedido para abrir outro", r);
	if (R_FAILED(r))
		return;
	u64 id = 0;
	appletApplicationGetApplicationId(&next, &id);
	close_game();
	start(&next, id);
}

static void pump(void)
{
	hear();
	if (playing && appletApplicationCheckFinished(&game))
		game_over();
	if (wants_next)
		launch_asked();
	if (wants_home) {
		wants_home = false;
		if (playing && away) {
			come_back();
			porte_avisa("Jogo em pausa. Aperte HOME para voltar a ele");
		} else if (playing) {
			go_to_game();
		} else {
			to_start = true;
		}
	}
}

// ---- cada quadro ----

void casa_quadro(void)
{
	static int frames;
	if (frames < 300 && ++frames == 300) // uns cinco segundos na tela: a partida deu certo
		remove(TRIES);
	pump();
	if (!away)
		return;
	// com o jogo na frente a dash não mexe no cartão nem gasta o processador
	work_quiet(3000);
	while (away) {
		svcSleepThread(30000000);
		pump();
	}
	work_resume();
}

bool casa_energia(bool restart)
{
	close_game();
	const Result r = restart ? appletStartRebootSequence() : appletStartShutdownSequence();
	note(restart ? "reiniciar" : "desligar", r);
	return R_SUCCEEDED(r);
}

// ---- partida ----

// Se a dash não chegar a ficar na tela em três partidas seguidas, ou se a pessoa segurar L, o menu original volta.
void casa_partida(PadState *pad)
{
	note("regras de descanso", appletLoadAndApplyIdlePolicySettings());
	int tries = 0;
	FILE *f = fopen(TRIES, "r");
	if (f) {
		if (fscanf(f, "%d", &tries) != 1)
			tries = 0;
		fclose(f);
	}
	bool leave = tries >= 3;
	for (int i = 0; i < 40 && !leave; i++) {
		padUpdate(pad);
		leave = padGetButtons(pad) & HidNpadButton_L;
		svcSleepThread(25000000);
	}
	if (leave) {
		xsdk_log_write("casa: volta ao menu original, %d partidas sem sucesso", tries);
		remove(TRIES);
		system_set_autoboot(false);
		if (!system_autoboot()) {
			if (R_FAILED(appletStartRebootSequence()))
				spsmShutdown(true);
			svcSleepThread(30 * SECOND);
		}
	}
	f = fopen(TRIES, "w");
	if (f) {
		fprintf(f, "%d\n", tries + 1);
		fclose(f);
	}
	note("vir para a frente", appletRequestToGetForeground());
}
