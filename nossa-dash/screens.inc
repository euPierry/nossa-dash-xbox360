// Telas, no estilo SteamOS. Incluído por main.c.

// os três primeiros seguem o SteamOS e temas do CSS Loader; os outros, o arranjo de cada console
enum { STYLE_STEAM, STYLE_XBOX, STYLE_SWITCH, STYLE_PS4, STYLE_PS5 };

typedef struct {
	const char *name;
	uint32_t bg, panel, card, ring;
	int radius;
	bool hero;
	int style;
} Theme;

enum { THEMES = 7 };
static const Theme themes[THEMES] = {
	{ "SteamOS", 0xFF0E141B, 0xFF171D25, 0xFF23262E, 0xFFFFFFFF, 4, true, STYLE_STEAM },
	{ "Round", 0xFF16202B, 0xFF1C2735, 0xFF2A3544, 0xFFFFFFFF, 20, true, STYLE_STEAM },
	{ "Obsidian", 0xFF000000, 0xFF0B0B0B, 0xFF181818, 0xFFFFFFFF, 4, false, STYLE_STEAM },
	{ "Xbox Series", 0xFF0B0F0C, 0xFF161A17, 0xFF2B2F2C, 0xFFFFFFFF, 4, false, STYLE_XBOX },
	{ "Switch", 0xFF2D2D2D, 0xFF3A3A3A, 0xFF484848, 0xFF00C3E3, 4, false, STYLE_SWITCH },
	{ "PS4", 0xFF03173F, 0xFF082A63, 0xFF0E3A80, 0xFFFFFFFF, 4, true, STYLE_PS4 },
	{ "PS5", 0xFF05070C, 0xFF12151C, 0xFF20242E, 0xFFFFFFFF, 12, true, STYLE_PS5 },
};

#define BG (themes[theme].bg)
#define PANEL (themes[theme].panel)
#define PANEL2 (themes[theme].card)
#define RADIUS (themes[theme].radius)
#define WHITE 0xFFFFFFFF
#define TEXT 0xFFDCDEDF
#define DIM 0xFF8B929A
#define ACCENT 0xFF1A9FFF
#define YELLOW 0xFFF5C542
#define GREEN 0xFF5FB34A
#define BLUE 0xFF3A8EE0
#define RED 0xFFE0453A
#define INK 0xFF0E141B

static const uint32_t art_top[] = { 0xFFD9582F, 0xFF2FA9C9, 0xFF5E86B8, 0xFF5E9B3C, 0xFF7D6AD0, 0xFFC24A7A };
static const uint32_t art_low[] = { 0xFF2A0F0A, 0xFF171042, 0xFF0D1B2A, 0xFF0B1C0D, 0xFF120F32, 0xFF2A0C19 };

// botão branco com letra escura e o texto em maiúsculas, como no rodapé do SteamOS
static float button_width(const char *button)
{
	const float w = ui_width(UI_SMALL, button) + 16;
	return w < 26 ? 26 : w;
}

static float hint_width(const char *button, const char *text)
{
	return button_width(button) + 10 + ui_width(UI_SMALL, text);
}

static float hint(float x, const char *button, const char *text)
{
	const float w = button_width(button);
	ui_round(x, 683, w, 26, 12, WHITE, WHITE);
	ui_text(x + (w - ui_width(UI_SMALL, button)) / 2, 687, UI_SMALL, 0xFF000000, 0, button);
	x += w + 10;
	return x + ui_text(x, 687, UI_SMALL, TEXT, 0, text) + 28;
}

static void footer(void)
{
	if (themes[theme].style == STYLE_STEAM)
		ui_rect(0, 672, 1280, 48, 0xFF000000);
}

// rede, relógio e avatar no canto
static void status_bar(void)
{
	struct in_addr address;
	const time_t now = time(NULL);
	const struct tm *t = localtime(&now);
	ui_round(1212, 14, 40, 40, 4, 0xFF2FA9C9, 0xFF3A2A78);
	ui_icon(ICON_GRID, 1222, 24, 20, WHITE);
	float x = 1190;
	if (t) {
		char clock[16];
		strftime(clock, sizeof clock, "%H:%M", t);
		x -= ui_width(UI_NAME, clock);
		ui_text(x, 20, UI_NAME, WHITE, 0, clock);
	}
	ui_icon(ICON_WIFI, x - 50, 21, 26, xsdk_net_address(&address) == 0 ? WHITE : 0x60FFFFFF);
}

// capa sem arte: cor do item e o nome no meio
// banner preenchendo a área, cortando o que sobrar
static void banner_fill(const Cover *b, float x, float y, float w, float h, int radius, uint32_t tint)
{
	const float shape = w / h, art = (float)b->width / b->height;
	const float pw = shape < art ? shape / art : 1, ph = shape > art ? art / shape : 1;
	ui_image(&b->texture, x, y, w, h, (1 - pw) / 2, (1 - ph) / 2, (1 + pw) / 2, (1 + ph) / 2, radius, tint);
}

static void capsule(int n, float x, float y, float w, float h, bool focus)
{
	const int c = n % 6;
	if (focus) {
		ui_shadow(x, y + 12, w, h, 0xD0000000);
		ui_round(x - 4, y - 4, w + 8, h + 8, RADIUS, themes[theme].ring, themes[theme].ring);
	}
	// capsula larga usa o banner, com o nome embaixo
	const Cover *wide = w / h > 1.3f ? banner_get(items[n].path) : NULL;
	if (wide) {
		banner_fill(wide, x, y, w, h, RADIUS, WHITE);
		ui_gradient(x + RADIUS, y + h - 90, w - 2 * RADIUS, 90 - RADIUS, 0x00000000, 0xC0000000);
		ui_text(x + 20, y + h - 48, UI_TITLE, WHITE, w - 80, items[n].name);
		if (find(favs, fav_count, items[n].path) >= 0)
			ui_icon(ICON_STAR, x + w - 34, y + 14, 20, YELLOW);
		return;
	}
	const Cover *cover = cover_get(items[n].path);
	if (cover) {
		const float shape = w / h, art = (float)cover->width / cover->height;
		if (shape > 1.3f) {
			// capa larga: a arte escurecida de fundo e inteira no meio
			const float part = art / shape;
			ui_image(&cover->texture, x, y, w, h, 0, (1 - part) * 0.4f, 1, (1 - part) * 0.4f + part, RADIUS, 0xFF606060);
			ui_shadow(x + (w - h * art) / 2, y + 10, h * art, h - 20, 0x90000000);
			ui_image(&cover->texture, x + (w - h * art) / 2, y, h * art, h, 0, 0, 1, 1, 0, WHITE);
		} else if (shape > art) {
			const float part = art / shape;
			ui_image(&cover->texture, x, y, w, h, 0, (1 - part) * 0.5f, 1, (1 - part) * 0.5f + part, RADIUS, WHITE);
		} else {
			const float part = shape / art;
			ui_image(&cover->texture, x, y, w, h, (1 - part) / 2, 0, (1 + part) / 2, 1, RADIUS, WHITE);
		}
		if (find(favs, fav_count, items[n].path) >= 0)
			ui_icon(ICON_STAR, x + w - 34, y + 14, 20, YELLOW);
		return;
	}
	ui_round(x, y, w, h, RADIUS, art_top[c], art_low[c]);
	ui_glow(x + w * 0.2f, y, w * 0.8f, h * 0.7f, 0x38FFFFFF);
	const UiFont font = w > 300 ? UI_TITLE : UI_NAME;
	const float tw = ui_width(font, items[n].name);
	ui_text(tw < w - 16 ? x + (w - tw) / 2 : x + 8, y + h / 2 - 16, font, WHITE, w - 16, items[n].name);
	const char *kind = items[n].game ? "XBOX 360" : "HOMEBREW";
	if (w >= 140)
		ui_text(x + (w - ui_width(UI_SMALL, kind)) / 2, y + h - 32, UI_SMALL, 0x90FFFFFF, 0, kind);
	if (find(favs, fav_count, items[n].path) >= 0)
		ui_icon(ICON_STAR, x + w - 34, y + 14, 20, YELLOW);
}

static const char *const tab_labels[TABS] = { "JOGOS", "PROGRAMAS", "FAVORITOS", "RECENTES", "TUDO" };

// abas em pílula, no centro
static void tab_bar(float y, int tab)
{
	float total = 0;
	for (int i = 0; i < TABS; i++)
		total += ui_width(UI_BOLD, tab_labels[i]) + 48;
	float x = (1280 - total) / 2;
	ui_text(x - 40, y + 11, UI_SMALL, DIM, 0, "LB");
	for (int i = 0; i < TABS; i++) {
		const float w = ui_width(UI_BOLD, tab_labels[i]) + 48;
		if (i == tab)
			ui_round(x, y, w, 40, 20, 0x38FFFFFF, 0x38FFFFFF);
		ui_text(x + 24, y + 9, UI_BOLD, i == tab ? WHITE : TEXT, 0, tab_labels[i]);
		x += w;
	}
	ui_text(x + 20, y + 11, UI_SMALL, DIM, 0, "RB");
}

static void empty_text(float y)
{
	ui_text(32, y, UI_TITLE, WHITE, 0, "Nada por aqui");
	ui_text(32, y + 46, UI_BODY, DIM, 0, "Jogos: pastas com default.xex dentro de Hdd1\\Games. Depois aperte Y.");
}

static void library_hints(void)
{
	footer();
	hint(32, "START", "MENU");
	float x = 1248 - hint_width("A", "ABRIR") - hint_width("X", "FAVORITO") - hint_width("Y", "ATUALIZAR") -
		hint_width("B", "OCULTAR") - 3 * 28;
	x = hint(x, "A", "ABRIR");
	x = hint(x, "X", "FAVORITO");
	x = hint(x, "Y", "ATUALIZAR");
	hint(x, "B", "OCULTAR");
}

// nome do item e a linha em maiúsculas embaixo
static void caption(int which, float y)
{
	ui_text(32, y, UI_NAME, WHITE, 800, items[which].name);
	// triângulo de "jogar" em fatias
	for (int i = 0; i < 12; i++)
		ui_rect(34, y + 38 + i, 11 - (i > 5 ? i - 5.5f : 5.5f - i) * 2, 1, GREEN);
	char line[300];
	snprintf(line, sizeof line, "%s  •  %s", items[which].game ? "JOGO" : "PROGRAMA", items[which].path);
	ui_text(54, y + 35, UI_SMALL, DIM, 800, line);
	if (hide_armed)
		ui_text(900, y + 35, UI_SMALL, YELLOW, 0, "Aperte B de novo para ocultar");
}

#include "consoles.inc"

static int shortcut_count(void)
{
	return themes[theme].style == STYLE_STEAM ? CARDS : SHORTCUTS;
}

static void draw_home(int tab, int selected, int row, int card, float slide)
{
	if (themes[theme].style != STYLE_STEAM) {
		if (themes[theme].style == STYLE_XBOX)
			draw_xbox(selected, row, card, slide);
		else if (themes[theme].style == STYLE_SWITCH)
			draw_switch(selected, row, card, slide);
		else if (themes[theme].style == STYLE_PS4)
			draw_ps4(selected, row, card, slide);
		else
			draw_ps5(selected, row, card, slide);
		if (hide_armed)
			ui_text(900, 640, UI_SMALL, YELLOW, 0, "Aperte B de novo para ocultar");
		console_hints();
		return;
	}
	const Theme *look = &themes[theme];
	const int which = shown_count ? shown[selected] : -1;
	const int tint = which >= 0 ? which % 6 : 2;
	// fundo com a cor do item escolhido
	if (look->hero) {
		ui_gradient(0, 0, 1280, 480, art_low[tint], BG);
		ui_glow(200, -360, 1300, 800, (art_top[tint] & 0x00FFFFFF) | 0x70000000);
		const Cover *back = which >= 0 ? banner_get(items[which].path) : NULL;
		if (back)
			banner_fill(back, 0, 0, 1280, 480, 0, 0xFF707070);
		ui_gradient(0, 240, 1280, 240, BG & 0x00FFFFFF, BG);
	}
	status_bar();

	const float top = 124;
	ui_text(32, 72, UI_TITLE, WHITE, 0, tab == 3 ? "Jogos recentes" : "Biblioteca");
	if (!shown_count)
		empty_text(top + 60);
	float x = 32 + slide;
	if (selected > 0 && slide > 1)
		capsule(shown[selected - 1], x - 196, top + 6, 180, 270, false);
	for (int i = selected; i < shown_count && x < 1280; i++) {
		const float w = i == selected ? 590 : 180;
		const bool lit = i == selected && row == 0;
		capsule(shown[i], x, i == selected ? top : top + 6, w, i == selected ? 282 : 270, lit);
		x += w + 18;
	}
	if (shown_count)
		caption(which, 420);
	tab_bar(496, tab);

	static const char *const titles[CARDS] = { "Arquivos", "Configurações", "Biblioteca" };
	static const char *const kinds[CARDS] = { "ARMAZENAMENTO", "SISTEMA", "ATALHO" };
	static const char *const subs[CARDS] = { "HD e pendrive", "Temas, boot e mais", "Todos os jogos" };
	static const UiIcon icons[CARDS] = { ICON_FOLDER, ICON_GEAR, ICON_GRID };
	static const uint32_t kind_colour[CARDS] = { 0xFFB5B58B, 0xFF1A9FFF, 0xFF66AACC };
	for (int i = 0; i < CARDS; i++) {
		const float cx = 32 + i * 412, cy = 578;
		const bool lit = row == 1 && card == i;
		ui_text(cx, 550, UI_BOLD, kind_colour[i], 0, kinds[i]);
		if (lit) {
			ui_shadow(cx, cy + 6, 392, 82, 0xB0000000);
			ui_round(cx - 3, cy - 3, 398, 88, RADIUS, WHITE, WHITE);
		}
		ui_round(cx, cy, 392, 82, RADIUS, PANEL2, PANEL);
		ui_round(cx + 11, cy + 11, 60, 60, 8, art_top[i * 2], art_low[i * 2]);
		ui_icon(icons[i], cx + 26, cy + 26, 30, WHITE);
		ui_text(cx + 86, cy + 18, UI_BOLD, WHITE, 290, titles[i]);
		ui_text(cx + 86, cy + 46, UI_SMALL, DIM, 290, subs[i]);
	}
	library_hints();
}

enum { COLUMNS = 7 };

static void draw_library(int tab, int selected)
{
	const bool console = themes[theme].style != STYLE_STEAM;
	const float tile_h = console ? 160 : 236, step_y = console ? 176 : 252;
	const int rows = console ? 4 : 3;
	if (themes[theme].style == STYLE_PS4)
		ui_gradient(0, 0, 1280, 720, 0xFF2C5CB4, 0xFF0A2466);
	if (console)
		ui_text(32, 22, UI_NAME, WHITE, 0, "Biblioteca");
	status_bar();
	tab_bar(66, tab);
	if (!shown_count)
		empty_text(200);
	// duas linhas e um pedaço da próxima
	const int first = selected / COLUMNS > rows - 2 ? selected / COLUMNS - (rows - 2) : 0;
	for (int i = first * COLUMNS; i < shown_count && i < (first + rows - (console ? 1 : 0)) * COLUMNS; i++) {
		const float x = 32 + (i % COLUMNS) * 176, y = 132 + (i / COLUMNS - first) * step_y;
		if (i != selected)
			capsule(shown[i], x, y, 160, tile_h, false);
	}
	if (shown_count) {
		const float x = 32 + (selected % COLUMNS) * 176, y = 132 + (selected / COLUMNS - first) * step_y;
		capsule(shown[selected], x - 6, y - 8, 172, tile_h + 16, true);
		if (hide_armed)
			ui_text(900, 640, UI_SMALL, YELLOW, 0, "Aperte B de novo para ocultar");
	}
	if (console)
		console_hints();
	else
		library_hints();
}

enum { HOME, FILES, INFO, MENU, SETTINGS, POWER, NET, LIBRARY, DISC };

static int menu_sel;
static bool autoboot;
static const char *message = "";
static int confirm = -1;

static const char *const menu_items[] = { "Início", "Biblioteca", "Copiar disco", "Arquivos", "Rede e Wi-Fi", "Configurações", "Informações", "XeXMenu", "Energia" };
static const UiIcon menu_icons[] = { ICON_HOME, ICON_GRID, ICON_FOLDER, ICON_FOLDER, ICON_WIFI, ICON_GEAR, ICON_INFO, ICON_FOLDER, ICON_POWER };
static const char *const power_items[] = { "Desligar", "Reiniciar", "Cancelar" };
enum { MENU_ITEMS = 9, POWER_ITEMS = 3, SETTINGS_ITEMS = 8 };

// Menu de cada sistema: SteamOS e Xbox à esquerda, PS4 à esquerda em azul, PS5 à direita, Switch no centro.
static void draw_panel(const char *title, const char *const *names, const UiIcon *icons, int n, float slide)
{
	const int style = themes[theme].style;
	const float w = style == STYLE_SWITCH ? 560 : style == STYLE_XBOX ? 400 : 360;
	float x = -slide, y0 = 120;
	if (style == STYLE_SWITCH) {
		x = 360;
		y0 = 140;
	} else if (style == STYLE_PS5) {
		x = 920 + slide;
	}
	ui_rect(0, 0, 1280, 720, 0xA0000000);
	if (style == STYLE_SWITCH) {
		ui_shadow(x, 40, w, 600, 0xD0000000);
		ui_round(x, 40, w, 600, 8, PANEL, PANEL);
		centered(640, 70, UI_TITLE, WHITE, title);
		ui_rect(x + 30, 120, w - 60, 1, 0x80FFFFFF);
	} else {
		ui_shadow(x - 10, 0, w + 20, 720, 0xD0000000);
		ui_rect(x, 0, w, 720, style == STYLE_PS4 ? 0xF0123A86 : style == STYLE_PS5 ? 0xF010131A : PANEL);
		ui_text(x + 36, 46, UI_TITLE, WHITE, 0, title);
		if (style == STYLE_XBOX)
			ui_rect(x + 36, 94, 60, 4, 0xFF107C10);
	}
	for (int i = 0; i < n; i++) {
		const float y = y0 + i * 58;
		const bool lit = i == menu_sel;
		uint32_t colour = lit ? WHITE : 0xFFB8BCBF;
		if (lit && style == STYLE_STEAM) {
			ui_rect(x, y, w, 52, WHITE);
			colour = INK;
		} else if (lit && style == STYLE_XBOX) {
			ui_round(x + 12, y, w - 24, 52, 4, WHITE, WHITE);
			ui_round(x + 15, y + 3, w - 30, 46, 4, 0xFF107C10, 0xFF107C10);
		} else if (lit && style == STYLE_SWITCH) {
			ui_round(x + 24, y, w - 48, 52, 4, themes[theme].ring, themes[theme].ring);
			ui_round(x + 28, y + 4, w - 56, 44, 4, 0xFF2D2D2D, 0xFF2D2D2D);
			colour = themes[theme].ring;
		} else if (lit && style == STYLE_PS4) {
			ui_rect(x, y, w, 52, 0x50FFFFFF);
		} else if (lit) {
			ui_round(x + 16, y + 2, w - 32, 48, 20, WHITE, WHITE);
			colour = INK;
		}
		const float tx = x + (style == STYLE_SWITCH ? 48 : 36);
		if (icons)
			ui_icon(icons[i], tx, y + 14, 24, colour);
		ui_text(tx + (icons ? 42 : 0), y + 15, UI_BOLD, colour, w - 100, names[i]);
	}
	const char *note = confirm >= 0 ? "Aperte A de novo para confirmar" : message;
	if (note[0]) {
		const float nw = ui_width(UI_BODY, note) + 40;
		const float nx = style == STYLE_PS5 ? 900 - nw : style == STYLE_SWITCH ? 640 - nw / 2 : w + 30;
		ui_round(nx, 590, nw, 48, 8, 0xFF2A3040, 0xFF2A3040);
		ui_text(nx + 20, 603, UI_BODY, confirm >= 0 ? YELLOW : WHITE, 0, note);
	}
	ui_rect(0, 672, 1280, 48, style == STYLE_STEAM ? 0xFF000000 : 0xB0000000);
	float h = hint(32, "A", "ESCOLHER");
	hint(h, "B", "VOLTAR");
}

static void draw_settings(float slide)
{
	char boot[64], order[64], hide[64];
	snprintf(boot, sizeof boot, "Abrir ao ligar: %s", autoboot ? "Ligado" : "Desligado");
	snprintf(order, sizeof order, "Ordem: %s", reverse_order ? "Z-A" : "A-Z");
	snprintf(hide, sizeof hide, "Mostrar ocultos (%d)", hidden_count);
	char look[64];
	snprintf(look, sizeof look, "Tema: %s", themes[theme].name);
	char size[48];
	snprintf(size, sizeof size, "Tamanho da tela:  < %d%% >", screen_size);
	const char *const names[SETTINGS_ITEMS] = { boot, look, order, hide,
		download_covers ? "Baixar capas: Ligado" : "Baixar capas: Desligado",
		ftp_allowed ? "FTP: Ligado" : "FTP: Desligado",
		show_stats ? "Desempenho na tela: Ligado" : "Desempenho na tela: Desligado", size };
	draw_panel("Configurações", names, NULL, SETTINGS_ITEMS, slide);
}


// Primeira abertura: o usuário escolhe o estilo e o que quer ligar. O estilo aparece ao vivo atrás do painel.
enum { SETUP_ITEMS = 5 };

static void draw_setup(int sel, bool boot_on, const char *message)
{
	ui_rect(0, 0, 1280, 720, 0xB0000000);
	const float x = 340, y = 110, w = 600, h = 500;
	ui_round(x, y, w, h, 8, PANEL, PANEL);
	ui_text(x + 32, y + 26, UI_TITLE, WHITE, 0, "Bem-vindo à Nossa Dash");
	ui_text(x + 32, y + 72, UI_BODY, DIM, 0, "Escolha como quer a sua dash. Dá para mudar depois em Configurações.");
	char style[64], size[48];
	snprintf(style, sizeof style, "Estilo:  <  %s  >", themes[theme].name);
	snprintf(size, sizeof size, "Tamanho da tela:  <  %d%%  >", screen_size);
	const char *const names[SETUP_ITEMS] = { style,
		download_covers ? "Baixar capas dos jogos: Sim" : "Baixar capas dos jogos: Não",
		boot_on ? "Abrir a dash ao ligar o console: Sim" : "Abrir a dash ao ligar o console: Não",
		size, "Concluir" };
	for (int i = 0; i < SETUP_ITEMS; i++) {
		const float row = y + 120 + i * 58;
		const bool lit = i == sel;
		ui_round(x + 24, row, w - 48, 48, 4, lit ? 0xFF1A9FFF : PANEL2, lit ? 0xFF1A9FFF : PANEL2);
		ui_text(x + 44, row + 14, i == SETUP_ITEMS - 1 ? UI_BOLD : UI_BODY, WHITE, 0, names[i]);
	}
	ui_text(x + 32, y + h - 58, UI_BODY, YELLOW, 0, message);
	ui_text(x + 32, y + h - 30, UI_BODY, DIM, 0, "Cima/Baixo: escolher    Esq/Dir: mudar    A: confirmar");
}

static void page(const char *title)
{
	ui_gradient(0, 0, 1280, 260, themes[theme].hero ? 0xFF1B2A3D : BG, BG);
	ui_text(64, 44, UI_TITLE, WHITE, 0, title);
	status_bar();
}

// linha "nome ........ valor" num cartão
static void field(float y, const char *name, const char *value, uint32_t colour)
{
	ui_round(64, y, 760, 50, 4, PANEL2, PANEL2);
	ui_text(84, y + 14, UI_BODY, DIM, 0, name);
	ui_text(804 - ui_width(UI_BOLD, value), y + 14, UI_BOLD, colour, 0, value);
}

static void draw_net(void)
{
	char ip[32] = "-";
	struct in_addr address;
	const bool has = xsdk_net_address(&address) == 0;
	if (has)
		inet_ntop(AF_INET, &address, ip, sizeof ip);
	page("Rede e Wi-Fi");
	field(120, "Estado", has ? "Conectado" : "Sem conexão", has ? GREEN : RED);
	field(178, "Endereço IP", ip, WHITE);
	field(236, "FTP", ftp_on && ftp_allowed ? "porta 2121" : "desligado", WHITE);
	ui_text(64, 320, UI_BODY, DIM, 0, "Para escolher a rede Wi-Fi e a senha, use o painel do Xbox:");
	ui_text(64, 348, UI_BODY, TEXT, 0, "Configurações > Sistema > Configurações de rede");
	ui_text(64, 376, UI_BODY, DIM, 0, "A rede fica salva no console e vale para a Nossa Dash.");
	ui_text(64, 430, UI_BODY, YELLOW, 0, message);
	footer();
	float x = hint(32, "A", "ABRIR PAINEL DO XBOX");
	hint(x, "B", "VOLTAR");
}

static void draw_files(void)
{
	page("Arquivos");
	ui_text(64, 90, UI_SMALL, DIM, 1100, cwd[0] ? cwd : "Unidades");
	enum { VISIBLE = 15 };
	const int first = file_sel >= VISIBLE ? file_sel - VISIBLE + 1 : 0;
	for (int i = first; i < file_count && i < first + VISIBLE; i++) {
		const float y = 122 + (i - first) * 36;
		const bool lit = i == file_sel;
		if (lit)
			ui_round(64, y, 1152, 34, 4, WHITE, WHITE);
		const uint32_t colour = lit ? INK : TEXT;
		if (files[i].folder)
			ui_icon(ICON_FOLDER, 76, y + 8, 18, colour);
		ui_text(106, y + 7, UI_BODY, colour, 700, files[i].name);
		char full[330];
		snprintf(full, sizeof full, "%s%s", cwd, files[i].name);
		if (find(folders, folder_count, full) >= 0)
			ui_text(860, y + 8, UI_SMALL, lit ? ACCENT : YELLOW, 0, "PASTA DE JOGOS");
		char info[32];
		if (files[i].folder)
			snprintf(info, sizeof info, "pasta");
		else
			snprintf(info, sizeof info, "%ld KB", (files[i].size + 1023) / 1024);
		ui_text(1200 - ui_width(UI_SMALL, info), y + 8, UI_SMALL, lit ? INK : DIM, 0, info);
	}
	if (!file_count)
		ui_text(64, 134, UI_BODY, DIM, 0, "Vazio ou sem acesso.");
	footer();
	float x = hint(32, "A", "ENTRAR / ABRIR .XEX");
	x = hint(x, "X", "USAR COMO PASTA DE JOGOS");
	hint(x, "B", "VOLTAR");
}

static void draw_disc(void)
{
	page("Copiar disco");
	ui_text(64, 130, UI_BODY, TEXT, 0, "Coloque o seu jogo de Xbox 360 no leitor e aperte A.");
	ui_text(64, 164, UI_BODY, DIM, 0, "A cópia vai para Hdd1\\Games e aparece na biblioteca quando terminar.");
	const float p = transfer_progress();
	if (transfer_busy() && p >= 0) {
		ui_round(64, 590, 1152, 12, 6, PANEL2, PANEL2);
		ui_round(64, 590, 12 + 1140 * (p > 1 ? 1 : p), 12, 6, ACCENT, ACCENT);
		char percent[16];
		snprintf(percent, sizeof percent, "%d%%", (int)(p * 100));
		ui_text(1216 - ui_width(UI_BOLD, percent), 614, UI_BOLD, WHITE, 0, percent);
	}
	ui_text(64, 614, UI_BODY, TEXT, 1000, transfer_status());
	float speed;
	int minutes;
	if (transfer_speed(&speed, &minutes)) {
		char rate[80];
		if (minutes > 0)
			snprintf(rate, sizeof rate, "%.1f MB/s  -  faltam %d min", speed, minutes);
		else
			snprintf(rate, sizeof rate, "%.1f MB/s", speed);
		ui_text(64, 552, UI_TITLE, WHITE, 0, rate);
	}
	footer();
	float x = transfer_busy() ? hint(32, "X", "PARAR") : hint(32, "A", "COPIAR");
	hint(x, "B", transfer_busy() ? "VOLTAR (CONTINUA)" : "VOLTAR");
}

// Barra de desempenho, como a do SteamOS: atualiza uma vez por segundo.
static void draw_stats(void)
{
	static SystemStats stats;
	static struct timespec since;
	static int frames, fps;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	frames++;
	const double seconds = (double)(now.tv_sec - since.tv_sec) + (now.tv_nsec - since.tv_nsec) / 1e9;
	if (!since.tv_sec || seconds >= 1) {
		fps = since.tv_sec ? (int)(frames / seconds + 0.5) : 0;
		frames = 0;
		since = now;
		system_stats(&stats);
	}
	const char *const labels[] = { "FPS", "RAM", "HD LIVRE" };
	char values[3][32];
	snprintf(values[0], 32, "%d", fps);
	snprintf(values[1], 32, "%d / %d MB", stats.ram_used_mb, stats.ram_total_mb);
	if (stats.disk_free_gb >= 0)
		snprintf(values[2], 32, "%.1f GB", stats.disk_free_gb);
	else
		snprintf(values[2], 32, "-");
	float w = 12;
	for (int i = 0; i < 3; i++)
		w += ui_width(UI_SMALL, labels[i]) + ui_width(UI_SMALL, values[i]) + 30;
	ui_rect(0, 0, w, 28, 0xD0000000);
	float x = 12;
	for (int i = 0; i < 3; i++) {
		ui_text(x, 6, UI_SMALL, i ? ACCENT : GREEN, 0, labels[i]);
		x += ui_width(UI_SMALL, labels[i]) + 8;
		ui_text(x, 6, UI_SMALL, WHITE, 0, values[i]);
		x += ui_width(UI_SMALL, values[i]) + 22;
	}
}

// Barra no alto da tela com tudo o que está chegando pelo FTP. Sem o total, um trecho vai e volta.
static void draw_ftp(void)
{
	static unsigned frame;
	FtpProgress p;
	if (!ftp_progress(&p))
		return;
	frame++;
	const float x = 440, y = 8, w = 340;
	ui_round(x, y, w, 52, 12, 0xE8101418, 0xE8101418);
	char line[80], size[24];
	if (p.done_kb >= 1024 * 1024)
		snprintf(size, sizeof size, "%.2f GB", p.done_kb / (1024.0 * 1024.0));
	else
		snprintf(size, sizeof size, "%u MB", (unsigned)(p.done_kb / 1024));
	const int percent = p.total_kb ? (int)((uint64_t)p.done_kb * 100 / p.total_kb) : -1;
	if (percent >= 0)
		snprintf(line, sizeof line, "FTP  %d%%  -  %s  -  %.1f MB/s", percent > 100 ? 100 : percent, size,
			p.kb_per_second / 1024.0);
	else
		snprintf(line, sizeof line, "FTP  %s  -  %u arquivos  -  %.1f MB/s", size, (unsigned)p.files,
			p.kb_per_second / 1024.0);
	ui_text(x + 14, y + 8, UI_SMALL, WHITE, w - 28, line);
	ui_rect(x + 14, y + 36, w - 28, 6, 0x40FFFFFF);
	if (percent >= 0) {
		ui_rect(x + 14, y + 36, (w - 28) * (percent > 100 ? 100 : percent) / 100.0f, 6, ACCENT);
	} else {
		const int swing = (int)(frame % 160);
		ui_rect(x + 14 + (w - 28 - 70) * (swing < 80 ? swing : 160 - swing) / 80.0f, y + 36, 70, 6, ACCENT);
	}
}

static void draw_info(void)
{
	int games = 0;
	for (int i = 0; i < count; i++)
		games += items[i].game;
	char line[64];
	page("Informações");
	field(120, "Versão", "Nossa Dash 6.3", WHITE);
	snprintf(line, sizeof line, "%d", games);
	field(178, "Jogos", line, WHITE);
	snprintf(line, sizeof line, "%d", count - games);
	field(236, "Programas", line, WHITE);
	snprintf(line, sizeof line, "%d", fav_count);
	field(294, "Favoritos", line, WHITE);
	snprintf(line, sizeof line, "%d", hidden_count);
	field(352, "Itens ocultos", line, WHITE);
	ui_text(64, 426, UI_BODY, DIM, 0, "Suas pastas de jogos (adicione pela tela Arquivos):");
	for (int i = 0; i < folder_count && i < 7; i++)
		ui_text(64, 458 + i * 28, UI_BODY, WHITE, 1100, folders[i]);
	footer();
	float x = hint(32, "Y", "MOSTRAR OCULTOS");
	hint(x, "B", "VOLTAR");
}
