// Telas iniciais no estilo de outros consoles. Só o arranjo e as cores; incluído por screens.inc.

enum { SHORTCUTS = 5 };
static const char *const shortcut_names[SHORTCUTS] = { "Biblioteca", "Arquivos", "Rede", "Configurações", "Energia" };
static const UiIcon shortcut_icons[SHORTCUTS] = { ICON_GRID, ICON_FOLDER, ICON_WIFI, ICON_GEAR, ICON_POWER };

static void clock_text(float right, float y, UiFont font)
{
	const time_t now = time(NULL);
	const struct tm *t = localtime(&now);
	if (!t)
		return;
	char clock[16];
	strftime(clock, sizeof clock, "%H:%M", t);
	ui_text(right - ui_width(font, clock), y, font, WHITE, 0, clock);
}

static void centered(float x, float y, UiFont font, uint32_t colour, const char *s)
{
	ui_text(x - ui_width(font, s) / 2, y, font, colour, 0, s);
}

// fileira de capas: a escolhida em x0, a anterior sempre aparecendo à esquerda
static void tile_row(int selected, int row, float x0, float y, float w, float h, float small_y, float focus_w, float focus_h, float gap, float slide)
{
	float x = x0 + slide * (w + gap) / 198;
	if (selected > 0)
		capsule(shown[selected - 1], x - w - gap, small_y, w, h, false);
	for (int i = selected; i < shown_count && x < 1280; i++) {
		const bool chosen = i == selected;
		capsule(shown[i], x, chosen ? y : small_y, chosen ? focus_w : w, chosen ? focus_h : h, chosen && row == 0);
		x += (chosen ? focus_w : w) + gap;
	}
}

// medidas tiradas de fotos da tela inicial do Switch (tema escuro)
static void draw_switch(int selected, int row, int card, float slide)
{
	const uint32_t cyan = themes[theme].ring;
	static const uint32_t colours[SHORTCUTS] = { 0xFFFF4B55, 0xFFFF9F1C, 0xFF3D7BFF, 0xFFFFFFFF, 0xFFFFFFFF };
	ui_circle(90, 63, 64, WHITE);
	ui_circle(90, 63, 58, 0xFFE60012);
	centered(90, 50, UI_NAME, WHITE, "P");
	clock_text(1096, 52, UI_NAME);
	ui_icon(ICON_WIFI, 1118, 51, 28, WHITE);
	ui_rect(1166, 56, 32, 17, WHITE);
	ui_rect(1198, 61, 4, 7, WHITE);
	if (!shown_count)
		empty_text(260);
	if (shown_count && row == 0)
		ui_text(114, 150, UI_NAME, cyan, 900, items[shown[selected]].name);
	tile_row(selected, row, 114, 190, 266, 266, 190, 266, 266, 6, slide);
	for (int i = 0; i < SHORTCUTS; i++) {
		const float cx = 640 + (i - 2) * 108, cy = 545;
		const bool lit = row == 1 && card == i;
		if (lit)
			ui_circle(cx, cy, 100, cyan);
		ui_circle(cx, cy, 90, 0xFF4A4A4A);
		ui_icon(shortcut_icons[i], cx - 19, cy - 19, 38, colours[i]);
		if (lit)
			centered(cx, 604, UI_BODY, cyan, shortcut_names[i]);
	}
	ui_rect(31, 647, 1218, 1, 0xC0FFFFFF);
	// os dois controles no canto
	ui_round(60, 667, 16, 34, 8, WHITE, WHITE);
	ui_round(80, 667, 16, 34, 8, WHITE, WHITE);
}

// Series X|S: destaque grande, jogos menores alinhados por baixo e uma linha de blocos
static void draw_xbox(int selected, int row, int card, float slide)
{
	ui_gradient(0, 0, 1280, 720, 0xFF1B2523, BG);
	ui_glow(-420, 80, 1100, 900, 0x30607A72);
	ui_glow(300, -300, 1200, 600, 0x20708A80);
	ui_circle(94, 62, 36, 0xFF107C10);
	centered(94, 50, UI_BOLD, WHITE, "P");
	ui_text(122, 40, UI_BOLD, WHITE, 0, "Jogador");
	ui_text(122, 66, UI_SMALL, 0xFFC8CCCA, 0, "Nossa Dash");
	clock_text(1228, 50, UI_BODY);
	ui_icon(ICON_WIFI, 1140, 49, 22, WHITE);
	if (!shown_count)
		empty_text(220);
	tile_row(selected, row, 70, 173, 134, 134, 292, 253, 253, 10, slide);
	if (shown_count)
		ui_text(357, 250, UI_NAME, WHITE, 800, items[shown[selected]].name);
	for (int i = 0; i < SHORTCUTS; i++) {
		const float x = 70 + i * 230, y = 462;
		const bool lit = row == 1 && card == i;
		if (lit)
			ui_round(x - 4, y - 4, 226, 151, 4, WHITE, WHITE);
		ui_round(x, y, 218, 143, 4, 0xFF2D3533, 0xFF1A201E);
		ui_icon(shortcut_icons[i], x + 16, y + 68, 32, WHITE);
		ui_text(x + 16, y + 110, UI_BOLD, WHITE, 190, i == 0 ? "Meus jogos e apps" : shortcut_names[i]);
	}
}

// PS4: faixa de ícones em cima, quadrados, barra "Iniciar" e o painel embaixo
static void draw_ps4(int selected, int row, int card, float slide)
{
	ui_gradient(0, 0, 1280, 720, 0xFF3A6FC8, 0xFF0A2466);
	ui_glow(-300, 300, 1400, 460, 0x505FB4FF);
	ui_glow(300, 400, 1300, 380, 0x40A0DCFF);
	for (int i = 0; i < SHORTCUTS; i++) {
		const float cx = 96 + i * 76, cy = 66;
		const bool lit = row == 1 && card == i;
		if (lit) {
			ui_circle(cx, cy, 58, 0x60FFFFFF);
			centered(cx, 100, UI_SMALL, WHITE, shortcut_names[i]);
		}
		ui_icon(shortcut_icons[i], cx - 15, cy - 15, 30, WHITE);
	}
	clock_text(1214, 52, UI_NAME);
	if (!shown_count)
		empty_text(260);
	if (selected == 0) {
		ui_rect(72, 152, 148, 148, 0x50A8CCFF);
		ui_icon(ICON_GRID, 118, 198, 56, WHITE);
	}
	tile_row(selected, row, 226, 128, 148, 148, 152, 240, 240, 4, slide);
	if (shown_count) {
		ui_rect(222, 372, 248, 44, row == 0 ? 0xF0FFFFFF : 0x60FFFFFF);
		centered(346, 382, UI_NAME, 0xFF0A2A60, "Iniciar");
		ui_text(482, 312, UI_NAME, WHITE, 700, items[shown[selected]].name);
		ui_rect(222, 418, 248, 108, 0x70041030);
		ui_text(240, 428, UI_BODY, WHITE, 0, "Visão geral");
		ui_text(240, 460, UI_BODY, 0xB0FFFFFF, 0, "Atividade recente");
		ui_text(240, 492, UI_BODY, 0xB0FFFFFF, 0, "Itens relacionados");
		const Cover *art = banner_get(items[shown[selected]].path);
		ui_rect(482, 372, 400, 220, 0x40FFFFFF);
		if (art)
			banner_fill(art, 482, 372, 400, 220, 0, WHITE);
		ui_text(500, 546, UI_BODY, WHITE, 370, items[shown[selected]].path);
		ui_icon(items[shown[selected]].game ? ICON_STAR : ICON_GRID, 646, 440, 72, 0x90FFFFFF);
	}
}

// PS5: ícones pequenos no topo, arte ao fundo, nome grande e "Jogar"
static void draw_ps5(int selected, int row, int card, float slide)
{
	const int tint = shown_count ? shown[selected] % 6 : 2;
	ui_gradient(0, 0, 1280, 720, art_low[tint], 0xFF05070C);
	ui_glow(300, -200, 1300, 900, (art_top[tint] & 0x00FFFFFF) | 0x90000000);
	const Cover *back = shown_count ? banner_get(items[shown[selected]].path) : NULL;
	if (back)
		banner_fill(back, 0, 0, 1280, 720, 0, 0xFFD0D0D0);
	ui_gradient(0, 0, 1280, 200, 0xA0000000, 0x00000000);
	ui_gradient(0, 360, 1280, 360, 0x00000000, 0xF0000000);
	ui_text(61, 26, UI_NAME, WHITE, 0, "Jogos");
	ui_text(192, 26, UI_NAME, 0x80FFFFFF, 0, "Mídia");
	for (int i = 0; i < SHORTCUTS; i++) {
		const float cx = 842 + i * 62, cy = 41;
		const bool lit = row == 1 && card == i;
		if (lit) {
			ui_circle(cx, cy, 44, WHITE);
			centered(cx, 70, UI_SMALL, WHITE, shortcut_names[i]);
		}
		ui_icon(shortcut_icons[i], cx - 12, cy - 12, 24, lit ? INK : WHITE);
	}
	clock_text(1220, 28, UI_NAME);
	if (!shown_count)
		empty_text(240);
	if (selected == 0) {
		ui_round(35, 82, 72, 72, 12, 0x60FFFFFF, 0x30FFFFFF);
		ui_icon(ICON_HOME, 55, 102, 32, WHITE);
	}
	tile_row(selected, row, 115, 82, 72, 72, 82, 112, 112, 6, slide);
	if (shown_count) {
		const char *name = items[shown[selected]].name;
		ui_text(238, 166, UI_BODY, WHITE, 800, name);
		ui_text(116, 418, UI_TITLE, WHITE, 800, name);
		ui_text(116, 492, UI_BODY, 0xC0FFFFFF, 800, !strncmp(items[shown[selected]].path, "dvd:", 4) ? "Jogo no leitor de disco" : items[shown[selected]].game ? "Jogo instalado no HD" : "Programa instalado no HD");
		const uint32_t button = row == 0 ? WHITE : 0x50FFFFFF;
		ui_round(116, 556, 220, 46, 20, button, button);
		centered(226, 567, UI_BOLD, row == 0 ? INK : WHITE, "Jogar");
		ui_circle(370, 579, 46, 0x50FFFFFF);
		centered(370, 567, UI_BOLD, WHITE, "…");
		ui_round(116, 628, 320, 100, 12, 0xA0101318, 0xA0101318);
		ui_icon(ICON_STAR, 134, 646, 22, YELLOW);
		char line[48];
		snprintf(line, sizeof line, "%d favoritos", fav_count);
		ui_text(166, 646, UI_BODY, WHITE, 0, line);
		ui_round(450, 628, 320, 100, 12, 0xA0101318, 0xA0101318);
		ui_icon(ICON_FOLDER, 468, 646, 22, WHITE);
		snprintf(line, sizeof line, "%d na biblioteca", count);
		ui_text(500, 646, UI_BODY, WHITE, 0, line);
	}
}

// rodapé de cada console: poucos botões, no canto de costume
static void console_hints(void)
{
	const int style = themes[theme].style;
	const float width = hint_width("START", "OPÇÕES") + 28 + hint_width("A", "INICIAR");
	float x = style == STYLE_PS4 ? 40 : 1240 - width;
	x = hint(x, "START", "OPÇÕES");
	hint(x, "A", "INICIAR");
}
