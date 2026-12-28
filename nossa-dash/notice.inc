// Aviso de versão nova: a dash procura sozinha, pergunta por cima da tela, baixa e abre de novo. Incluído por main.c.
// Num jogo ele não aparece: a dash não fica aberta por trás.

// Guarda a versão deixada para depois. Vale até o Xbox ser ligado de novo ou sair outra versão.
#define LATER_FILE "game:\\atualizar-depois.txt"

enum { NOTICE_OFF, NOTICE_ASK, NOTICE_WAIT, NOTICE_FAILED };
enum { FIRST_LOOK_S = 5, LOOK_AGAIN_S = 30 * 60, LOOK_RETRY_S = 5 * 60 };

static int notice;
static bool notice_later; // foco em "Agora não"
static bool notice_asked; // foi a pessoa que mandou procurar: mostra mesmo a versão deixada para depois
static bool notice_again; // "Tentar de novo": achou, instala sem perguntar
static char notice_skip[16];
static int notice_frames, calm_frames;
static time_t notice_look; // quando procurar de novo

static time_t notice_clock(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec;
}

static void notice_start(bool turned_on)
{
	notice_look = notice_clock() + FIRST_LOOK_S;
	if (turned_on) {
		remove(LATER_FILE);
		return;
	}
	FILE *f = fopen(LATER_FILE, "rb");
	if (!f)
		return;
	if (fscanf(f, "%15s", notice_skip) != 1)
		notice_skip[0] = 0;
	fclose(f);
}

static void notice_open(int step)
{
	notice = step;
	notice_later = false;
	notice_frames = 0;
}

static void notice_postpone(void)
{
	notice = NOTICE_OFF;
	snprintf(notice_skip, sizeof notice_skip, "%s", update_version());
	FILE *f = fopen(LATER_FILE, "wb");
	if (f) {
		fputs(notice_skip, f);
		fclose(f);
	}
	toast("Quando quiser: Configurações > Sobre");
}

static void notice_install(void)
{
	update_install();
	notice_open(NOTICE_WAIT);
}

// A pessoa mandou procurar, em Configurações > Sobre.
static void notice_check(void)
{
	notice_asked = true;
	update_check(VERSION);
}

// Copiando um disco ou recebendo jogos pelo FTP: abrir de novo cortaria no meio.
static bool notice_busy(void)
{
	FtpProgress p;
	return transfer_busy() || ftp_progress(&p);
}

// Uma vez por quadro, antes dos botões.
static void notice_frame(uint16_t pressed)
{
	const int state = update_state();
	calm_frames = pressed ? 0 : calm_frames + 1;
	notice_frames++;
	if (notice == NOTICE_WAIT) {
		if (state == UPDATE_FAILED) {
			notice_again = false;
			notice_open(NOTICE_FAILED);
		} else if (state == UPDATE_FOUND && notice_again) {
			notice_again = false;
			update_install();
		} else if (state == UPDATE_FOUND) {
			notice_postpone(); // cancelou
		} else if (state == UPDATE_IDLE || state == UPDATE_NONE) {
			notice = notice_again = false;
		}
		return;
	}
	if (notice || setup)
		return;
	if (state == UPDATE_FOUND) {
		// só com a tela parada e sem nada aberto por cima, para não pegar um A que era para outra coisa
		const bool wanted = notice_asked || strcmp(update_version(), notice_skip);
		if (wanted && calm_frames > (notice_asked ? 0 : 45) && view < MENU && view != WHO && sign_step == SIGN_IDLE && !notice_busy()) {
			notice_asked = false;
			notice_open(NOTICE_ASK);
		}
		return;
	}
	if (state == UPDATE_NONE || state == UPDATE_FAILED)
		notice_asked = false;
	if (state != UPDATE_CHECKING && notice_clock() >= notice_look) {
		const bool up = online(NULL);
		if (up)
			update_watch(VERSION);
		notice_look = notice_clock() + (up && state == UPDATE_NONE ? LOOK_AGAIN_S : up ? LOOK_RETRY_S : FIRST_LOOK_S);
	}
}

static void input_notice(uint16_t pressed, int dx)
{
	if (notice == NOTICE_WAIT) {
		if ((pressed & INPUT_GAMEPAD_B) && update_progress() < 1)
			update_cancel();
		return;
	}
	// quem já ia apertar A em outra coisa quando o aviso apareceu
	if (notice_frames < 30)
		return;
	if (dx)
		notice_later = dx > 0;
	if ((pressed & INPUT_GAMEPAD_B) || ((pressed & INPUT_GAMEPAD_A) && notice_later)) {
		if (notice == NOTICE_ASK)
			notice_postpone();
		notice = NOTICE_OFF;
	} else if (!(pressed & INPUT_GAMEPAD_A)) {
		return;
	} else if (notice_busy()) {
		toast("Espere a cópia dos jogos acabar para atualizar");
	} else if (notice == NOTICE_ASK) {
		notice_install();
	} else {
		notice_again = true;
		update_check(VERSION);
		notice_open(NOTICE_WAIT);
	}
}

static void notice_button(float x, float y, float w, const char *text, bool lit)
{
	const float radius = STYLE == STYLE_XBOX ? 8 : STYLE == STYLE_TAHOE || STYLE == STYLE_PS5 ? 27 : STYLE == STYLE_SWITCH ? 10 : 4;
	const uint32_t back = lit ? ACCENT : fade(TEXT, 0.10f);
	ui_round(x, y, w, 54, radius, back, back);
	if (lit && STYLE != STYLE_TAHOE)
		ui_ring(x, y, w, 54, radius, 3, 3, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
	centered(x + w / 2, y + 17, lit ? UI_BOLD : UI_BODY, lit ? WHITE : TEXT, w - 24, text);
}

static void draw_notice(void)
{
	if (!notice)
		return;
	const float open = notice_frames < 12 ? notice_frames / 12.0f : 1;
	const float w = 640, h = 340, x = 640 - w / 2, y = 360 - h / 2 + (1 - open) * 20, pad = 40;
	ui_rect(0, 0, 1280, 720, fade(STYLE == STYLE_TAHOE ? 0x70042548 : 0xB0000000, open));
	if (STYLE == STYLE_TAHOE) {
		ui_glass(x, y, w, h, 30);
		ui_round(x, y, w, h, 30, 0x90FFFFFF, 0x90FFFFFF);
	} else {
		// o SteamOS e o Catálogo têm cantos quase retos
		const float radius = STYLE == STYLE_PS5 || STYLE == STYLE_SWITCH ? 28 : STYLE == STYLE_XBOX ? 10 : 6;
		ui_shadow(x, y + 10, w, h, radius, 60, 0xD0000000);
		ui_round(x, y, w, h, radius, PANEL, PANEL);
	}
	const bool failed = notice == NOTICE_FAILED, waiting = notice == NOTICE_WAIT;
	ui_round(x + pad, y + 36, 60, 60, 16, failed ? RED : ACCENT, failed ? RED : ACCENT);
	ui_icon(failed ? ICON_CLOSE : ICON_DOWNLOAD, x + pad + 14, y + 50, 32, WHITE);
	char line[96];
	const float left = x + pad + 80, room = w - 2 * pad - 80;
	ui_text(left, y + 38, UI_HEAD, TEXT, room, failed ? "A atualização não terminou" : waiting ? "Atualizando a dash" : "Tem atualização nova");
	snprintf(line, sizeof line, failed ? "Você continua na " VERSION : "Nossa Dash %s  •  você está na " VERSION, update_version());
	ui_text(left, y + 70, UI_BODY, DIM, room, line);
	if (!waiting) {
		paragraph(x + pad, y + 124, UI_BODY, TEXT, w - 2 * pad, 26, failed ? update_error()
			: "A dash baixa, instala e abre de novo sozinha. Seus jogos, favoritos e ajustes continuam como estão.", false);
		const float each = (w - 2 * pad - 20) / 2;
		notice_button(x + pad, y + h - 94, each, failed ? "Tentar de novo" : "Atualizar", !notice_later);
		notice_button(x + pad + each + 20, y + h - 94, each, failed ? "Fechar" : "Agora não", notice_later);
		return;
	}
	const int state = update_state();
	const bool loading = state == UPDATE_LOADING;
	const float at = loading ? update_progress() : state == UPDATE_READY ? 1 : 0, full = w - 2 * pad;
	const char *step = update_cancelling() ? "Cancelando..." : state == UPDATE_READY ? "Abrindo a versão nova..." : !loading ? "Procurando..."
		: at < 1 ? "Baixando" : "Conferindo e instalando";
	ui_text(x + pad, y + 134, UI_BOLD, TEXT, 0, step);
	snprintf(line, sizeof line, "%d%%", (int)(at * 100));
	right_text(x + w - pad, y + 134, UI_BOLD, TEXT, line);
	ui_round(x + pad, y + 170, full, 12, 6, fade(TEXT, 0.15f), fade(TEXT, 0.15f));
	ui_round(x + pad, y + 170, 12 + (full - 12) * at, 12, 6, ACCENT, ACCENT);
	ui_text(x + pad, y + 206, UI_BODY, DIM, full, "Não desligue o Xbox. A dash abre de novo no fim.");
	if (loading && at < 1 && !update_cancelling())
		notice_button(x + pad, y + h - 84, full, "B  Cancelar", false);
}
