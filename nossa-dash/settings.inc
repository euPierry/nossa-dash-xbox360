// Configurações em sete seções, menus laterais, arquivos, copiar disco, assistente e avisos. Incluído por main.c.

enum { HOME, LIBRARY, SETTINGS, FILES, DISC, WHO, COMMUNITY, DETAILS, SHOP, MENU, OPTIONS, POWER, EDIT, KEYS, PERSON }; // de MENU em diante, por cima de outra tela
enum { SEC_LOOK, SEC_LIBRARY, SEC_PROFILES, SEC_BOOT, SEC_NET, SEC_PADS, SEC_DISK, SEC_ABOUT, SECTIONS };
static const char *const section_names[SECTIONS] = { "Aparência", "Biblioteca", "Perfis", "Inicialização", "Rede e FTP", "Controles e Bluetooth",
	"Armazenamento", "Sobre" };
static const UiIcon section_icons[SECTIONS] = { ICON_PALETTE, ICON_GRID, ICON_USER, ICON_POWER, ICON_WIFI, ICON_BLUETOOTH, ICON_DATABASE, ICON_INFO };

enum { ROW_THEME, ROW_SWITCH, ROW_LINK, ROW_INFO, ROW_SLIDER, ROW_BAR };
enum { DO_NOTHING, DO_THEME, DO_SIZE, DO_STATS, DO_ORDER, DO_COVERS, DO_HIDDEN, DO_FOLDERS, DO_RESCAN, DO_BOOT, DO_MICROSOFT,
	DO_RESTART, DO_OFF, DO_XEXMENU, DO_SETUP, DO_FTP, DO_SCAN, DO_DEVICE, DO_FILES, DO_DISC, DO_ASK, DO_WHO, DO_PROFILE, DO_UPDATE, DO_CHAT, DO_SHOP };
enum { LOOK_ROW = 100 }; // em arg de ROW_THEME: daqui em diante, os temas da comunidade instalados

typedef struct {
	int kind, action, arg;
	UiIcon icon;
	char title[72], sub[128], value[48];
	bool on;
	float fill; // ROW_BAR: quanto está cheio, de 0 a 1
	float x, y, w, h;
} Row;

enum { MAX_ROWS = 48 };
static Row rows[MAX_ROWS];
static int row_count;
static int section, row_sel;
static bool in_rows;    // o foco está nas opções, não na lista de seções
static int confirm = -1; // ação esperando o segundo A
static bool autoboot;
static const char *message = "";

static Row *add_row(int kind, int action, UiIcon icon, const char *title, const char *sub, const char *value)
{
	Row *r = &rows[row_count < MAX_ROWS ? row_count++ : MAX_ROWS - 1];
	*r = (Row){ .kind = kind, .action = action, .icon = icon };
	snprintf(r->title, sizeof r->title, "%s", title);
	snprintf(r->sub, sizeof r->sub, "%s", confirm >= 0 && confirm == action ? "Aperte A de novo para confirmar" : sub);
	snprintf(r->value, sizeof r->value, "%s", value);
	return r;
}

static void add_switch(int action, UiIcon icon, const char *title, const char *sub, bool on)
{
	add_row(ROW_SWITCH, action, icon, title, sub, on ? "Ligado" : "Desligado")->on = on;
}

// A atualização inteira cabe numa linha: procurar, instalar e o andamento.
static void add_update_row(void)
{
	char title[64], percent[16];
	const int state = update_state();
	if (state == UPDATE_LOADING) {
		snprintf(title, sizeof title, "Baixando a %s", update_version());
		snprintf(percent, sizeof percent, "%d%%", (int)(100 * update_progress()));
		add_row(ROW_BAR, DO_UPDATE, ICON_DOWNLOAD, title, "Não desligue o Xbox", percent)->fill = update_progress();
		return;
	}
	if (state == UPDATE_FOUND)
		snprintf(title, sizeof title, "Instalar a versão %s", update_version());
	else
		snprintf(title, sizeof title, "Atualizar pela internet");
	add_row(ROW_LINK, DO_UPDATE, ICON_DOWNLOAD, title,
		state == UPDATE_CHECKING ? "Procurando..."
			: state == UPDATE_NONE ? "Você já tem a mais nova"
			: state == UPDATE_FOUND ? "A dash abre de novo no fim"
			: state == UPDATE_READY ? "Abrindo de novo..."
			: state == UPDATE_FAILED ? "Não deu certo"
									 : "Procurar no GitHub", "");
}

static void build_rows(void)
{
	char line[128], other[64];
	row_count = 0;
	if (section == SEC_LOOK) {
		for (int i = 0; i < THEMES; i++) {
			if (!owns(i))
				continue;
			Row *r = add_row(ROW_THEME, DO_THEME, ICON_PALETTE, themes[i].name, "", "");
			r->arg = i;
			r->on = i == theme && !skin[0];
		}
		const Look *mine;
		const int extra = looks_installed(&mine);
		for (int i = 0; i < extra; i++) {
			Row *r = add_row(ROW_THEME, DO_THEME, ICON_PALETTE, mine[i].name, "", "");
			r->arg = LOOK_ROW + i;
			r->on = !strcmp(mine[i].id, skin);
		}
		add_row(ROW_LINK, DO_SHOP, ICON_PALETTE, "Mais temas na Loja", "Outros estilos e os temas da comunidade", "");
		snprintf(line, sizeof line, "%d%%", screen_size);
		add_row(ROW_SLIDER, DO_SIZE, ICON_TV, "Tamanho da imagem", "Esquerda e direita, se a TV corta as bordas", line);
		add_switch(DO_STATS, ICON_ACTIVITY, "Desempenho na tela", "Quadros por segundo, memória e espaço", show_stats);
	} else if (section == SEC_LIBRARY) {
		add_row(ROW_LINK, DO_ORDER, ICON_SORT, "Ordem dos jogos", "", reverse_order ? "Z a A" : "A a Z");
		add_switch(DO_COVERS, ICON_DOWNLOAD, "Baixar capas e prints", "Busca as imagens de cada jogo na internet", download_covers);
		snprintf(line, sizeof line, hidden_count == 1 ? "1 item escondido" : "%d itens escondidos", hidden_count);
		add_row(ROW_LINK, DO_HIDDEN, hidden_count ? ICON_EYE : ICON_HIDE, "Mostrar itens ocultos", hidden_count ? line : "Nada escondido", "");
		snprintf(line, sizeof line, "%s%s", folder_count ? folders[0] : "Hdd1\\Games", folder_count > 1 ? " e outras" : "");
		add_row(ROW_LINK, DO_FOLDERS, ICON_FOLDER, "Pastas de jogos", line, "");
		snprintf(line, sizeof line, "%d jogos e %d programas", tab_count(ALL_GAMES), tab_count(PROGRAMS));
		add_row(ROW_LINK, DO_RESCAN, ICON_REFRESH, "Procurar jogos de novo", scan_busy ? "Procurando..." : line, "");
	} else if (section == SEC_PROFILES) {
		add_switch(DO_ASK, ICON_POWER, "Perguntar ao ligar", "Escolha quem vai jogar toda vez que ligar o Xbox", ask_profile);
		add_row(ROW_LINK, DO_WHO, ICON_USER, "Trocar de perfil", "", signed_name[0] ? signed_name : "Sem perfil");
		for (int i = 0; i < profile_count; i++) {
			add_switch(DO_PROFILE, profiles[i].hidden ? ICON_HIDE : ICON_EYE, profiles[i].name, "Aparece na tela de perfis", !profiles[i].hidden);
			rows[row_count - 1].arg = i;
		}
	} else if (section == SEC_BOOT) {
		add_switch(DO_BOOT, ICON_POWER, "Abrir ao ligar", "O Xbox entra direto na Nossa Dash", autoboot);
		add_row(ROW_LINK, DO_RESTART, ICON_REFRESH, "Reiniciar o console", "", "");
		add_row(ROW_LINK, DO_OFF, ICON_CLOSE, "Desligar o console", "", "");
		add_row(ROW_LINK, DO_MICROSOFT, ICON_SHIELD, "Tela da Microsoft", "Ou segure RB ao ligar", "");
		add_row(ROW_LINK, DO_XEXMENU, ICON_FILE_GEAR, "XeXMenu", "Outro gerenciador de arquivos", "");
		add_row(ROW_LINK, DO_SETUP, ICON_PALETTE, "Configurar do zero", "Abre o passo a passo da primeira vez", "");
	} else if (section == SEC_NET) {
		char ip[32];
		const bool up = online(ip);
		add_row(ROW_INFO, DO_NOTHING, ICON_WIFI, "Rede", "", up ? "Conectada" : "Sem conexão")->on = up;
		add_row(ROW_INFO, DO_NOTHING, ICON_INFO, "Endereço do Xbox", "", ip);
		add_switch(DO_FTP, ICON_FOLDER, "FTP", ftp_on ? "Copie jogos do PC pela rede, porta 2121" : "Falta o arquivo ftp.cfg na pasta da dash",
			ftp_on && ftp_allowed);
#ifdef NOSSA_SWITCH
		if (ftp_on && ftp_allowed)
			add_row(ROW_INFO, DO_NOTHING, ICON_USER, "Usuário e senha do FTP", "Para trocar, edite nossa-dash/ftp.cfg", ftp_login());
#endif
		add_switch(DO_CHAT, ICON_STAR, "Chat da comunidade", chat_state() == CHAT_ON ? "Conectado agora" : "Entra no chat ao abrir a Comunidade", chat_auto);
		add_row(ROW_LINK, DO_MICROSOFT, ICON_GEAR, "Escolher Wi-Fi e senha", "Abre as configurações de rede da Microsoft", "");
	} else if (section == SEC_PADS) {
		link_refresh();
		for (uint32_t u = 0; u < 4; u++) {
			INPUT_STATE state;
			if (XamInputGetState(u, 0, &state) != 0)
				continue;
			snprintf(line, sizeof line, "Jogador %u", (unsigned)u + 1);
			add_row(ROW_INFO, DO_NOTHING, ICON_PAD, "Controle do Xbox 360", line, "Conectado")->on = true;
		}
		const bool ready = !link_note[0] && link_status.dongle;
		add_row(ROW_INFO, DO_NOTHING, ICON_BLUETOOTH, "Adaptador Bluetooth",
			link_note[0] ? link_note : ready ? link_status.adapter : "Ligue um adaptador USB no Xbox", ready ? "Pronto" : "Desligado")->on = ready;
		if (ready)
			add_switch(DO_SCAN, ICON_REFRESH, "Procurar aparelhos", "Deixe o aparelho em modo de pareamento", link_status.scanning);
		static const char *const kinds[] = { "Aparelho", "Áudio", "Controle", "Teclado", "Mouse" };
		static const UiIcon icons[] = { ICON_BLUETOOTH, ICON_HEADPHONES, ICON_PAD, ICON_KEYBOARD, ICON_MOUSE };
		for (uint32_t i = 0; i < link_status.count; i++) {
			const LinkDevice *d = &link_status.devices[i];
			const int kind = d->kind < 5 ? d->kind : 0;
			snprintf(other, sizeof other, "%.63s", d->name[0] ? d->name : d->mac);
			snprintf(line, sizeof line, d->saved ? "%s, Y para esquecer" : "%s", kinds[kind]);
			Row *r = add_row(ROW_LINK, DO_DEVICE, icons[kind], other, line, d->connected ? "Conectado" : d->saved ? "Salvo" : "Novo");
			r->arg = (int)i;
			r->on = d->connected;
		}
	} else if (section == SEC_DISK) {
		// uma linha para cada unidade que respondeu na última procura
		for (int d = 0; d < DRIVES; d++) {
			const float total = drive_total[d], free_gb = drive_free[d];
			if (!(drives_here >> d & 1) || total <= 0 || free_gb < 0)
				continue;
			snprintf(line, sizeof line, "%.1f GB livres de %.*f GB", free_gb, total < 10 ? 1 : 0, total);
			snprintf(other, sizeof other, "%d%% usado", (int)(100 - 100 * free_gb / total));
			add_row(ROW_BAR, DO_NOTHING, ICON_DATABASE, drives[d].label, line, other)->fill = 1 - free_gb / total;
		}
		if (!row_count)
			add_row(ROW_INFO, DO_NOTHING, ICON_DATABASE, "HD do Xbox", "", scan_busy ? "Lendo..." : "Sem leitura");
		add_row(ROW_LINK, DO_DISC, ICON_DISC, "Copiar jogo do disco", "Do leitor para Hdd1\\Games", "");
		add_row(ROW_LINK, DO_FILES, ICON_FOLDER, "Arquivos", "Ver as pastas do HD e do pendrive", "");
	} else {
		const SystemStats *s = stats_now();
		add_row(ROW_INFO, DO_NOTHING, ICON_INFO, "Nossa Dash", "", VERSION);
		add_update_row();
		snprintf(line, sizeof line, "%d", tab_count(0));
		add_row(ROW_INFO, DO_NOTHING, ICON_PAD, "Jogos", "", line);
		snprintf(line, sizeof line, "%d", tab_count(1));
		add_row(ROW_INFO, DO_NOTHING, ICON_APPS, "Programas", "", line);
		snprintf(line, sizeof line, "%d", fav_count);
		add_row(ROW_INFO, DO_NOTHING, ICON_STAR, "Favoritos", "", line);
		snprintf(line, sizeof line, "%d de %d MB", s->ram_used_mb, s->ram_total_mb);
		add_row(ROW_INFO, DO_NOTHING, ICON_CPU, "Memória usada", "", line);
	}
}

// Em Aparência, a linha do tema em uso.
static int look_row(void)
{
	build_rows();
	for (int i = 0; i < row_count; i++)
		if (rows[i].kind == ROW_THEME && rows[i].on)
			return i;
	return 0;
}

// área das opções em cada estilo
typedef struct {
	float x, y, w, bottom, gap, row, tall, thumb;
} Pane;

static const Pane panes[THEMES] = {
	{ 342, 136, 856, 590, 20, 48, 62, 124 },
	{ 384, 74, 848, 662, 16, 52, 66, 151 },
	{ 496, 124, 720, 652, 24, 78, 78, 126 },
	{ 428, 104, 788, 632, 16, 198, 198, 142 },
	{ 456, 112, 768, 650, 24, 76, 76, 134 },
	{ 384, 74, 848, 662, 16, 52, 66, 151 },
	{ 384, 74, 848, 662, 16, 52, 66, 151 },
	{ 384, 74, 848, 662, 16, 52, 66, 151 },
	{ 384, 74, 848, 662, 16, 52, 66, 151 },
};

// Coloca cada opção na tela; devolve a altura total.
static float place_rows(void)
{
	const Pane *p = &panes[theme];
	const float cell = (p->w - 2 * p->gap) / 3;
	float y = 0;
	int column = 0;
	for (int i = 0; i < row_count; i++) {
		Row *r = &rows[i];
		const bool tiled = STYLE == STYLE_XBOX || r->kind == ROW_THEME;
		if (tiled) {
			r->w = cell;
			r->h = STYLE == STYLE_XBOX ? p->row : p->thumb + 30;
			r->x = p->x + column * (cell + p->gap);
			r->y = y;
			const bool last = i + 1 == row_count || (STYLE != STYLE_XBOX && rows[i + 1].kind != ROW_THEME);
			if (++column == 3 || last) {
				column = 0;
				y += r->h + (STYLE == STYLE_XBOX ? 16 : last ? 14 : 8);
			}
		} else {
			r->x = p->x;
			r->y = y;
			r->w = p->w;
			r->h = r->sub[0] && STYLE != STYLE_PS5 && STYLE != STYLE_SWITCH ? p->tall : p->row;
			y += r->h + (STYLE == STYLE_PS5 ? 8 : STYLE == STYLE_SWITCH ? 14 : 0);
		}
	}
	return y;
}

static int move_rows(int dx, int dy)
{
	// a opção mais perto na direção apertada
	const Row *from = &rows[row_sel];
	const float cx = from->x + from->w / 2, cy = from->y + from->h / 2;
	int best = row_sel;
	float score = 1e9f;
	for (int i = 0; i < row_count; i++) {
		const Row *r = &rows[i];
		const float ox = r->x + r->w / 2 - cx, oy = r->y + r->h / 2 - cy;
		const float ahead = dx ? ox * dx : oy * dy;
		if (i == row_sel || ahead < 2 || (dx && (oy > 2 || oy < -2)))
			continue;
		const float side = dx ? oy : ox, s = ahead * 4 + (side < 0 ? -side : side);
		if (s < score) {
			score = s;
			best = i;
		}
	}
	return best;
}

static void theme_thumb(const Row *r, float x, float y, float w, float h, float radius)
{
	const Look *mine;
	const int look = r->arg - LOOK_ROW;
	const bool own = look >= 0 && look < looks_installed(&mine);
	const int style = own ? mine[look].base : r->arg < THEMES ? r->arg : STYLE_STEAM;
	const Cover *c = own && looks_preview(&mine[look])[0] ? banner_get(looks_preview(&mine[look])) : art_get((Art)(ART_LOOK + style));
	const uint32_t back = own ? mine[look].colours[0] : themes[style].bg;
	if (c)
		fill_image(&c->texture, (float)c->width / c->height, false, x, y, w, h, radius, WHITE);
	else
		ui_round(x, y, w, h, radius, back, back);
}

static void draw_row(const Row *r, float y, bool lit, bool first, bool last)
{
	const float x = r->x, w = r->w, h = r->h;
	const uint32_t good = STYLE == STYLE_XBOX ? 0xFF7FD87F : STEAMY || STYLE == STYLE_PS5 ? 0xFF6FCB8A : GREEN;
	const bool asking = confirm >= 0 && confirm == r->action;
	if (r->kind == ROW_THEME) {
		if (STYLE == STYLE_XBOX) {
			ui_round(x, y, w, h, 9, lit ? 0xFF363636 : CARD, lit ? 0xFF363636 : CARD);
			theme_thumb(r, x, y, w, 142, 9);
			ui_text(x + 18, y + 158, lit || r->on ? UI_BOLD : UI_BODY, WHITE, 0, r->title);
			if (r->on)
				ui_icon(ICON_CHECK_FULL, x + w - 42, y + 156, 25, 0xFF7FD87F);
			if (lit)
				ui_ring(x, y, w, h, 9, 3, 3, WHITE);
			return;
		}
		const float th = h - 30, radius = STYLE == STYLE_TAHOE ? 16 : STEAMY ? 5 : STYLE == STYLE_PS5 ? 14 : 18;
		if (STYLE == STYLE_TAHOE)
			ui_shadow(x, y + 6, w, th, radius, 16, 0x40042548);
		theme_thumb(r, x, y, w, th, radius);
		// o foco usa o anel do estilo; o tema em uso, um visto ao lado do nome
		if (lit)
			ui_ring(x, y, w, th, radius, STYLE == STYLE_TAHOE ? 0 : 3, STYLE == STYLE_SWITCH ? 5 : STYLE == STYLE_TAHOE ? 4 : 3,
				STYLE == STYLE_PS5 ? WHITE : ACCENT);
		const float tw = ui_width(UI_SMALL, r->title), tx = STEAMY || STYLE == STYLE_PS5 ? x : x + (w - tw) / 2;
		ui_text(tx, y + th + 8, UI_SMALL, lit || r->on ? TEXT : DIM, 0, r->title);
		if (r->on)
			ui_icon(ICON_CHECK_FULL, tx + tw + 7, y + th + 7, 20, ACCENT);
		return;
	}
	if (STYLE == STYLE_XBOX) {
		ui_round(x, y, w, h, 9, lit ? 0xFF363636 : CARD, lit ? 0xFF363636 : CARD);
		if (lit)
			ui_ring(x, y, w, h, 9, 3, 3, WHITE);
		ui_icon(r->icon, x + 22, y + 22, 40, WHITE);
		const char *second = asking ? r->sub : r->value[0] ? r->value : r->sub;
		ui_text(x + 22, y + 132, UI_BOLD, WHITE, w - 36, r->title);
		ui_text(x + 22, y + 158, UI_SMALL, asking ? YELLOW : r->on ? good : 0x90FFFFFF, w - 36, second);
		if (r->kind == ROW_BAR) {
			const float used = r->fill;
			ui_round(x + 22, y + 104, w - 44, 8, 4, 0x30FFFFFF, 0x30FFFFFF);
			ui_round(x + 22, y + 104, 8 + (w - 52) * used, 8, 4, 0xFF3FB23F, 0xFF3FB23F);
		}
		return;
	}
	uint32_t text = TEXT, dim = DIM;
	float pad = 18;
	if (STYLE == STYLE_TAHOE) {
		if (lit) {
			ui_round(x + 4, y + 3, w - 8, h - 6, 14, ACCENT, ACCENT);
			text = WHITE;
			dim = 0xD0FFFFFF;
		} else if (!last) {
			ui_rect(x + 18, y + h - 1, w - 36, 1, LINE);
		}
	} else if (STEAMY) {
		if (lit)
			ui_round(x - 12, y, w + 24, h, 5, 0xFF3D4450, 0xFF3D4450);
		else if (!last)
			ui_rect(x, y + h - 1, w, 1, LINE);
		pad = lit ? 4 : 0;
		pad = 0;
	} else if (STYLE == STYLE_PS5) {
		if (lit) {
			ui_round(x, y, w, h, 16, CARD, CARD);
			ui_ring(x, y, w, h, 16, 0, 3, WHITE);
		}
		pad = 26;
	} else {
		ui_shadow(x, y + 2, w, h, 18, 10, 0x18000000);
		ui_round(x, y, w, h, 18, CARD, CARD);
		if (lit)
			ui_ring(x, y, w, h, 18, 3, 5, ACCENT);
		ui_icon(r->icon, x + 22, y + (h - 34) / 2, 34, TEXT);
		pad = 74;
	}
	(void)first;
	const float left = x + pad;
	float right = x + w - (STEAMY ? 0 : STYLE == STYLE_TAHOE ? 18 : 26);
	const float mid = y + h / 2;
	const char *sub = r->sub;
	if (r->kind == ROW_BAR) {
		const float used = r->fill, bw = 240;
		ui_round(right - bw, mid - 5, bw, 10, 5, fade(text, 0.18f), fade(text, 0.18f));
		ui_round(right - bw, mid - 5, 10 + (bw - 10) * used, 10, 5, lit && STYLE == STYLE_TAHOE ? WHITE : ACCENT,
			lit && STYLE == STYLE_TAHOE ? WHITE : ACCENT);
		right -= bw + 20;
	} else if (r->kind == ROW_SWITCH) {
		switch_button(right - 52, mid - 14, r->on);
		right -= 70;
	} else {
		if (r->kind == ROW_LINK && r->action != DO_DEVICE) {
			ui_icon(ICON_CHEVRON, right - 20, mid - 12, 24, dim);
			right -= 28;
		}
		if (r->kind == ROW_SLIDER) {
			const float at = (screen_size - 80) / 20.0f;
			const uint32_t bar = lit && STYLE == STYLE_TAHOE ? WHITE : ACCENT;
			ui_text(right - ui_width(UI_BODY, r->value), mid - 11, UI_BODY, text, 0, r->value);
			ui_round(right - 280, mid - 3, 200, 6, 3, fade(text, 0.2f), fade(text, 0.2f));
			ui_round(right - 280, mid - 3, 6 + 194 * at, 6, 3, bar, bar);
			ui_circle(right - 277 + 194 * at, mid, 20, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
			right -= 300;
		} else if (r->value[0]) {
			const uint32_t colour = r->on ? (lit && STYLE == STYLE_TAHOE ? WHITE : good) : dim;
			right_text(right, mid - 11, UI_BODY, colour, r->value);
			right -= ui_width(UI_BODY, r->value) + 20;
		}
	}
	if (sub[0]) {
		ui_text(left, mid - 21, UI_BODY, text, right - left, r->title);
		ui_text(left, mid + 3, UI_SMALL, asking ? (STYLE == STYLE_TAHOE && !lit ? RED : STYLE == STYLE_SWITCH ? RED : YELLOW) : dim, right - left, sub);
	} else {
		ui_text(left, mid - 11, UI_BODY, text, right - left, r->title);
	}
}

static const char *section_help(void)
{
	static const char *const help[SECTIONS] = {
		"O estilo muda na hora. Se a imagem passa das bordas da TV, diminua o tamanho.",
		"Os jogos ficam em Hdd1\\Games, cada um na sua pasta. Capas e prints vêm do servidor da Microsoft.",
		"Desligue quem não deve aparecer na tela de perfis. Perfil com senha abre a janela do Xbox para digitar.",
		"Quando ligado, o Xbox abre direto na Nossa Dash. O arquivo original fica guardado e pode voltar a qualquer hora.",
		"No PC, abra um programa de FTP, digite o endereço do Xbox e use a porta 2121.",
		"Controles com fio e sem fio do Xbox 360 funcionam sempre. Bluetooth precisa do plugin AnyLink 360 e de um adaptador USB.",
		"Copiar do disco deixa o jogo no HD, sem precisar do disco depois.",
		"Projeto aberto, sem ligação com a Microsoft." };
	if (section == SEC_ABOUT && !message[0] && update_state() == UPDATE_FAILED)
		return update_error();
	return message[0] ? message : help[section];
}

// texto em várias linhas; devolve quantas
static int paragraph(float x, float y, UiFont font, uint32_t argb, float w, float step, const char *s, bool center)
{
	char line[200];
	int lines = 0;
	while (*s) {
		size_t end = 0, n = 0;
		while (s[n] && n < sizeof line - 1) {
			while (s[n] && s[n] != ' ' && n < sizeof line - 1)
				n++;
			snprintf(line, sizeof line, "%.*s", (int)n, s);
			if (ui_width(font, line) > w && end)
				break;
			end = n;
			while (s[n] == ' ')
				n++;
		}
		snprintf(line, sizeof line, "%.*s", (int)end, s);
		if (center)
			centered(x + w / 2, y + lines * step, font, argb, 0, line);
		else
			ui_text(x, y + lines * step, font, argb, 0, line);
		lines++;
		s += end;
		while (*s == ' ')
			s++;
	}
	return lines;
}

static void draw_settings(void)
{
	static float scroll;
	static int last_section = -1;
	build_rows();
	const float total = place_rows();
	if (row_sel >= row_count)
		row_sel = row_count - 1;
	const Pane *p = &panes[theme];

	if (STYLE == STYLE_TAHOE) {
		const float y = window("Configurações", GO_SETTINGS);
		for (int i = 0; i < SECTIONS; i++)
			side_row(y + i * 42, section_icons[i], i == SEC_PADS ? "Controles" : section_names[i], NULL, i == section, !in_rows);
		ui_text(342, 86, UI_HEAD, INK, 0, section_names[section]);
	} else if (STEAMY) {
		ui_rect(0, 0, 1280, 720, BG);
		ui_rect(0, 0, 336, 720, PANEL);
		ui_text(48, 32, UI_HEAD, WHITE, 0, "Configurações");
		for (int i = 0; i < SECTIONS; i++) {
			const float y = 83 + i * 56;
			const bool on = i == section, hot = on && !in_rows;
			if (on)
				ui_rect(0, y, 336, 56, hot ? WHITE : 0x26FFFFFF);
			const uint32_t colour = hot ? BG : on ? WHITE : DIM;
			ui_icon(section_icons[i], 48, y + 16, 24, colour);
			ui_text(88, y + 17, UI_BODY, colour, 244, section_names[i]);
		}
		ui_text(384, 30, UI_HEAD, WHITE, 0, section_names[section]);
	} else if (STYLE == STYLE_PS5) {
		ps5_blue();
		ui_text(64, 42, UI_LIGHT, WHITE, 0, "Configurações");
		right_text(1216, 50, UI_NAME, WHITE, clock_text());
		for (int i = 0; i < SECTIONS; i++) {
			const float y = 124 + i * 66;
			const bool on = i == section;
			if (on)
				ui_round(48, y, 368, 66, 14, 0x1FFFFFFF, 0x1FFFFFFF);
			if (on && !in_rows)
				ui_ring(48, y, 368, 66, 14, 0, 3, WHITE);
			ui_icon(section_icons[i], 68, y + 19, 28, on ? WHITE : DIM);
			ui_text(114, y + 22, on ? UI_BOLD : UI_BODY, on ? WHITE : DIM, 290, section_names[i]);
		}
		ui_rect(456, 124, 1, 536, LINE);
	} else if (STYLE == STYLE_XBOX) {
		ui_rect(0, 0, 1280, 720, BG);
		ui_rect(0, 0, 380, 720, PANEL);
		ui_text(56, 34, UI_HEAD, WHITE, 0, "Configurações");
		for (int i = 0; i < SECTIONS; i++) {
			const float y = 94 + i * 58;
			const bool on = i == section;
			if (on)
				ui_round(40, y, 316, 58, 8, in_rows ? 0xFF333333 : ACCENT, in_rows ? 0xFF333333 : ACCENT);
			ui_icon(section_icons[i], 56, y + 16, 25, on ? WHITE : 0xC0FFFFFF);
			ui_text(97, y + 18, on ? UI_BOLD : UI_BODY, on ? WHITE : 0xC0FFFFFF, 250, section_names[i]);
		}
		ui_text(428, 40, UI_HEAD, WHITE, 0, section_names[section]);
		right_text(1224, 40, UI_NAME, WHITE, clock_text());
	} else {
		ui_rect(0, 0, 1280, 720, BG);
		ui_rect(408, 96, 872, 562, PANEL);
		ui_icon(ICON_GEAR, 56, 30, 32, TEXT);
		ui_text(102, 31, UI_HEAD, TEXT, 0, "Configurações");
		right_text(1224, 33, UI_NAME, TEXT, clock_text());
		ui_rect(56, 80, 1168, 1.5f, LINE);
		for (int i = 0; i < SECTIONS; i++) {
			const float y = 112 + i * 64;
			const bool on = i == section;
			if (on)
				ui_round(74, y + 14, 4, 36, 2, ACCENT, ACCENT);
			if (on && !in_rows)
				ui_ring(60, y + 4, 328, 56, 10, 0, 4, ACCENT);
			ui_text(92, y + 21, on ? UI_BOLD : UI_BODY, on ? ACCENT : TEXT, 290, section_names[i]);
		}
	}

	// ajuda da seção no espaço que sobra embaixo
	const float seen = p->bottom - p->y;
	if (last_section != section)
		scroll = 0;
	last_section = section;
	const Row *s = &rows[row_sel];
	float want = scroll;
	if (in_rows) {
		if (s->y < want + 4)
			want = s->y;
		if (s->y + s->h > want + seen)
			want = s->y + s->h - seen + 4;
	}
	want = total - 8 <= seen ? 0 : want > total - seen ? total - seen : want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.35f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	const float margin = 10;
	ui_clip(p->x - 20, p->y - margin, p->w + 40, seen + margin);
	if (STYLE == STYLE_TAHOE) {
		// as linhas seguidas dividem um cartão só
		float top = -1, low = 0;
		for (int i = 0; i < row_count; i++)
			if (rows[i].kind != ROW_THEME) {
				top = top < 0 ? rows[i].y : top;
				low = rows[i].y + rows[i].h;
			}
		if (top >= 0) {
			ui_round(p->x, p->y + top - scroll, p->w, low - top, 20, 0x66FFFFFF, 0x66FFFFFF);
			ui_border(p->x, p->y + top - scroll, p->w, low - top, 20, 1, 0x90FFFFFF);
		}
	}
	for (int i = 0; i < row_count; i++) {
		const float y = p->y + rows[i].y - scroll;
		if (y + rows[i].h < p->y - margin || y > p->bottom)
			continue;
		draw_row(&rows[i], y, in_rows && i == row_sel, i == 0, i + 1 == row_count);
	}
	ui_noclip();
	const float y = p->y + total + (STEAMY ? 16 : 12);
	if (y + 44 < p->bottom)
		paragraph(p->x + (STYLE == STYLE_PS5 ? 26 : STYLE == STYLE_TAHOE ? 6 : 0), y, UI_SMALL, message[0] ? TEXT : DIM, p->w - 60, 22, section_help(), false);
	else if (message[0])
		paragraph(p->x, p->bottom - 24, UI_SMALL, TEXT, p->w, 22, message, false);

	const bool up = STEAMY;
	const Hint go = { "A", in_rows ? (up ? "MUDAR" : "Mudar") : (up ? "ENTRAR" : "Entrar") }, back = { "B", up ? "VOLTAR" : "Voltar" };
	if (STYLE == STYLE_SWITCH)
		hints((const Hint[]){ back, go }, 2, NULL);
	else
		hints((const Hint[]){ go, back }, 2, NULL);
}

// ---- menus por cima da tela ----

static int menu_sel;
static float menu_slide;
static const char *const menu_items[] = { "Início", "Biblioteca", "Programas", "Loja", "Comunidade", "Copiar disco", "Arquivos", "Rede e FTP",
	"Controles e Bluetooth", "Trocar de perfil", "Configurações", "Energia" };
static const UiIcon menu_icons[] = { ICON_HOME, ICON_GRID, ICON_APPS, ICON_BAG, ICON_USERS, ICON_DISC, ICON_FOLDER, ICON_WIFI, ICON_PAD, ICON_USER, ICON_GEAR, ICON_POWER };
static const UiIcon option_icons[] = { ICON_PLAY, ICON_STAR, ICON_GEAR, ICON_HIDE, ICON_CLOSE };
static const char *const power_items[] = { "Desligar", "Reiniciar", "Cancelar" };
static const UiIcon power_icons[] = { ICON_POWER, ICON_REFRESH, ICON_CLOSE };
enum { MENU_ITEMS = 12, OPTION_ITEMS = 5, POWER_ITEMS = 3, EDIT_ITEMS = 6 };

// SteamOS: coluna à esquerda. PS5: coluna à direita. Tahoe, Xbox e Switch: painel no centro.
static void draw_panel(const char *title, const char *const *names, const UiIcon *icons, int n)
{
	const bool side = STEAMY || STYLE == STYLE_PS5;
	// com mais de dez itens as linhas ficam mais juntas, para caber na altura da tela
	const float step = n > 11 ? 47 : n > 10 ? 50 : 56, tall = step - 4, w = side ? 380 : 440, h = side ? 720 : 98 + n * step + 22;
	const float open = 1 - menu_slide;
	const float x = STEAMY ? -menu_slide * w : STYLE == STYLE_PS5 ? 1280 - w * open : (1280 - w) / 2;
	const float y = side ? 0 : (720 - h) / 2 - 10 + menu_slide * 24;
	const float a = side ? 1 : open;
	ui_rect(0, 0, 1280, 720, fade(STYLE == STYLE_TAHOE ? 0x50042548 : 0xA0000000, open));
	if (STYLE == STYLE_TAHOE) {
		ui_glass(x, y, w, h, 30);
		ui_round(x, y, w, h, 30, 0x70FFFFFF, 0x70FFFFFF);
	} else {
		const float r = side ? 0 : STYLE == STYLE_XBOX ? 10 : 28;
		ui_shadow(x, y + 10, w, h, r, 60, fade(0xD0000000, a));
		ui_round(x, y, w, h, r, fade(PANEL, a), fade(PANEL, a));
	}
	ui_text(x + 30, y + (side ? 40 : 28), UI_HEAD, fade(TEXT, a), w - 60, title);
	for (int i = 0; i < n; i++) {
		const float ry = y + (side ? 104 : 84) + i * step;
		const bool lit = i == menu_sel;
		uint32_t colour = lit ? TEXT : STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH ? TEXT : DIM, ink = colour;
		if (lit && STYLE == STYLE_TAHOE) {
			ui_round(x + 14, ry, w - 28, tall, 14, ACCENT, ACCENT);
			colour = ink = WHITE;
		} else if (lit && STEAMY) {
			ui_rect(x, ry, w, tall, WHITE);
			colour = ink = BG;
		} else if (lit && STYLE == STYLE_PS5) {
			ui_round(x + 16, ry, w - 32, tall, 14, CARD, CARD);
			ui_ring(x + 16, ry, w - 32, tall, 14, 0, 3, WHITE);
		} else if (lit && STYLE == STYLE_XBOX) {
			ui_round(x + 14, ry, w - 28, tall, 8, ACCENT, ACCENT);
		} else if (lit) {
			ui_ring(x + 18, ry + 3, w - 36, tall - 6, 10, 0, 4, ACCENT);
			colour = ink = ACCENT;
		} else if (STYLE == STYLE_TAHOE) {
			ink = 0xFF0A6CF0;
		}
		ui_icon(icons[i], x + 34, ry + tall / 2 - 13, 26, fade(ink, a));
		ui_text(x + 76, ry + tall / 2 - 11, lit ? UI_BOLD : UI_BODY, fade(colour, a), w - 100, names[i]);
	}
	if (confirm >= 0) {
		const char *note = "Aperte A de novo para confirmar";
		const float nw = ui_width(UI_BOLD, note) + 48, nx = STEAMY ? w + 40 : STYLE == STYLE_PS5 ? 1280 - w - nw - 40 : 640 - nw / 2;
		const float ny = side ? 600 : y + h + 16;
		ui_round(nx, ny, nw, 48, 24, YELLOW, YELLOW);
		centered(nx + nw / 2, ny + 13, UI_BOLD, 0xFF201800, 0, note);
	}
}

// ---- páginas simples: arquivos e copiar disco ----

typedef struct {
	float x, y, w, bottom;
} Area;

static Area page(const char *title, const char *sub, int open)
{
	Area a = { 64, 130, 1152, 650 };
	if (STYLE == STYLE_TAHOE) {
		wallpaper();
		menu_bar(title);
		ui_glass(56, 62, 1168, 536, 30);
		ui_circle(86, 92, 13, 0xFFFF5F57);
		ui_circle(107, 92, 13, 0xFFFEBC2E);
		ui_circle(128, 92, 13, 0xFF28C840);
		ui_text(160, 78, UI_HEAD, INK, 0, title);
		ui_text(176 + ui_width(UI_HEAD, title), 85, UI_SMALL, DIM, 800, sub);
		dock(-1, open);
		return (Area){ 80, 122, 1120, 586 };
	}
	if (STYLE == STYLE_PS5)
		ps5_blue();
	else
		ui_rect(0, 0, 1280, 720, BG);
	right_text(1224, 40, UI_NAME, TEXT, clock_text());
	if (STYLE == STYLE_PS5)
		ui_text(64, 34, UI_LIGHT, TEXT, 0, title);
	else
		ui_text(64, 38, UI_HEAD, TEXT, 0, title);
	ui_text(64, 86, UI_SMALL, DIM, 1100, sub);
	if (STYLE == STYLE_SWITCH)
		ui_rect(56, 116, 1168, 1.5f, LINE);
	return a;
}

static void draw_files(void)
{
	const Area a = page(pick == 1 ? "Escolha a capa" : pick ? "Escolha o fundo" : "Arquivos",
		cwd[0] ? cwd : pick ? "Uma imagem JPG ou PNG do HD ou do pendrive" : "Escolha o HD ou o pendrive", GO_FILES);
	const float step = 38;
	const int seen = (int)((a.bottom - a.y) / step);
	const int first = file_sel >= seen ? file_sel - seen + 1 : 0;
	for (int i = first; i < file_count && i < first + seen; i++) {
		const float y = a.y + (i - first) * step;
		const bool lit = i == file_sel;
		uint32_t colour = TEXT, dim = DIM;
		if (lit) {
			const uint32_t back = STEAMY || STYLE == STYLE_PS5 ? WHITE : ACCENT;
			ui_round(a.x, y, a.w, step - 2, STEAMY ? 4 : 10, back, back);
			colour = back == WHITE ? 0xFF0E141B : WHITE;
			dim = fade(colour, 0.75f);
		}
		ui_icon(files[i].folder ? ICON_FOLDER : is_picture(files[i].name) ? ICON_PHOTO : ICON_FILE, a.x + 14, y + 7, 22, lit ? colour : files[i].folder ? ACCENT : DIM);
		ui_text(a.x + 50, y + 7, UI_BODY, colour, 700, cwd[0] || drive_of(files[i].name) < 0 ? files[i].name : drives[drive_of(files[i].name)].label);
		char full[330], info[32];
		snprintf(full, sizeof full, "%s%s", cwd, files[i].name);
		if (find(folders, folder_count, full) >= 0) {
			ui_icon(ICON_CHECK_FULL, a.x + a.w - 300, y + 8, 20, lit ? colour : ACCENT);
			ui_text(a.x + a.w - 274, y + 9, UI_SMALL, dim, 0, "Pasta de jogos");
		}
		if (files[i].folder)
			snprintf(info, sizeof info, "Pasta");
		else if (files[i].size >= 1024 * 1024)
			snprintf(info, sizeof info, "%.1f MB", files[i].size / (1024.0 * 1024.0));
		else
			snprintf(info, sizeof info, "%ld KB", (files[i].size + 1023) / 1024);
		right_text(a.x + a.w - 16, y + 9, UI_SMALL, dim, info);
	}
	if (!file_count)
		ui_text(a.x + 14, a.y + 8, UI_BODY, DIM, 0, pick ? "Nenhuma imagem JPG ou PNG aqui." : "Pasta vazia ou sem acesso.");
	if (pick)
		hints((const Hint[]){ { "A", STEAMY ? "ESCOLHER" : "Escolher" }, { "B", STEAMY ? "VOLTAR" : "Voltar" } }, 2, NULL);
	else if (STEAMY)
		hints((const Hint[]){ { "A", "ABRIR" }, { "X", "USAR COMO PASTA DE JOGOS" }, { "B", "VOLTAR" } }, 3, NULL);
	else
		hints((const Hint[]){ { "A", "Abrir" }, { "X", STYLE == STYLE_TAHOE ? "Pasta de jogos" : "Usar como pasta de jogos" }, { "B", "Voltar" } }, 3, NULL);
}

static void draw_disc(void)
{
	const Area a = page("Copiar disco", "O jogo vai para Hdd1\\Games e aparece na biblioteca quando terminar", GO_DISC);
	const float mid = a.x + a.w / 2, y = STYLE == STYLE_TAHOE ? 150 : 190;
	const float p = transfer_progress();
	const bool busy = transfer_busy();
	ui_icon(ICON_DISC, mid - 56, y, 112, busy ? ACCENT : DIM);
	centered(mid, y + 134, UI_HEAD, TEXT, a.w - 60, busy ? "Copiando o jogo" : "Coloque o disco no leitor e aperte A");
	centered(mid, y + 176, UI_BODY, DIM, a.w - 60, transfer_status());
	if (busy && p >= 0) {
		const float w = 640, x = mid - w / 2, at = p > 1 ? 1 : p;
		char line[80];
		ui_round(x, y + 226, w, 14, 7, fade(TEXT, 0.15f), fade(TEXT, 0.15f));
		ui_round(x, y + 226, 14 + (w - 14) * at, 14, 7, ACCENT, ACCENT);
		float speed;
		int minutes, n = snprintf(line, sizeof line, "%d%%", (int)(at * 100));
		if (transfer_speed(&speed, &minutes)) {
			n += snprintf(line + n, sizeof line - n, "  •  %.1f MB/s", speed);
			if (minutes > 0)
				snprintf(line + n, sizeof line - n, "  •  faltam %d min", minutes);
		}
		centered(mid, y + 256, UI_BOLD, TEXT, 0, line);
	}
	const bool up = STEAMY;
	hints((const Hint[]){ busy ? (Hint){ "X", up ? "PARAR" : "Parar" } : (Hint){ "A", up ? "COPIAR" : "Copiar" },
		{ "B", busy ? (up ? "VOLTAR E CONTINUAR COPIANDO" : "Voltar (continua)") : (up ? "VOLTAR" : "Voltar") } }, 2, NULL);
}

// ---- avisos por cima de tudo ----

static void draw_stats(void)
{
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
	}
	const SystemStats *s = stats_now();
	const char *const labels[] = { "FPS", "RAM", "HD LIVRE" };
	char values[3][32];
	snprintf(values[0], 32, "%d", fps);
	snprintf(values[1], 32, "%d / %d MB", s->ram_used_mb, s->ram_total_mb);
	snprintf(values[2], 32, s->disk_free_gb >= 0 ? "%.1f GB" : "-", s->disk_free_gb);
	float w = 24;
	for (int i = 0; i < 3; i++)
		w += ui_width(UI_TINY, labels[i]) + ui_width(UI_SMALLB, values[i]) + (i < 2 ? 30 : 8);
	// ao lado do que o estilo já mostra no canto de baixo
	const float left = STEAMY ? 200 : STYLE == STYLE_SWITCH ? 110 : 8, top = STEAMY ? 682 : STYLE == STYLE_SWITCH ? 676 : 688;
	ui_round(left, top, w, 26, 8, 0xD0000000, 0xD0000000);
	float x = left + 12;
	for (int i = 0; i < 3; i++) {
		x += ui_text(x, top + 4, UI_TINY, i ? 0xFF6FC3FF : 0xFF7FD87F, 0, labels[i]) + 8;
		x += ui_text(x, top + 4, UI_SMALLB, WHITE, 0, values[i]) + 22;
	}
}

// Tudo o que está chegando pelo FTP. Sem o total, um trecho vai e volta.
static void draw_ftp(void)
{
	static unsigned frame;
	FtpProgress p;
	if (!ftp_progress(&p))
		return;
	frame++;
	const float x = 460, y = 8, w = 360;
	ui_shadow(x, y + 6, w, 54, 16, 24, 0x80000000);
	ui_round(x, y, w, 54, 16, 0xF0101418, 0xF0101418);
	char line[80], size[24];
	if (p.done_kb >= 1024 * 1024)
		snprintf(size, sizeof size, "%.2f GB", p.done_kb / (1024.0 * 1024.0));
	else
		snprintf(size, sizeof size, "%u MB", (unsigned)(p.done_kb / 1024));
	const int percent = p.total_kb ? (int)((uint64_t)p.done_kb * 100 / p.total_kb) : -1;
	if (percent >= 0)
		snprintf(line, sizeof line, "Recebendo do PC  %d%%  •  %.1f MB/s", percent > 100 ? 100 : percent, p.kb_per_second / 1024.0);
	else
		snprintf(line, sizeof line, "Recebendo do PC  %s  •  %.1f MB/s", size, p.kb_per_second / 1024.0);
	ui_text(x + 18, y + 9, UI_SMALL, WHITE, w - 36, line);
	ui_round(x + 18, y + 36, w - 36, 6, 3, 0x40FFFFFF, 0x40FFFFFF);
	if (percent >= 0) {
		ui_round(x + 18, y + 36, 6 + (w - 42) * (percent > 100 ? 100 : percent) / 100.0f, 6, 3, 0xFF4DB5FF, 0xFF4DB5FF);
	} else {
		const int swing = (int)(frame % 160);
		ui_round(x + 18 + (w - 36 - 70) * (swing < 80 ? swing : 160 - swing) / 80.0f, y + 36, 70, 6, 3, 0xFF4DB5FF, 0xFF4DB5FF);
	}
}

// ---- assistente da primeira vez ----

enum { SETUP_WELCOME, SETUP_STYLE, SETUP_COVERS, SETUP_BOOT, SETUP_SIZE, SETUP_DONE, SETUP_STEPS };

static void draw_setup(int step, bool covers, bool boot)
{
	static const char *const titles[SETUP_STEPS] = { "Bem-vindo à Nossa Dash", "Escolha o seu estilo", "Baixar capas e prints?",
		"Abrir ao ligar o Xbox?", "Ajuste o tamanho da imagem", "Tudo pronto" };
	static const char *const texts[SETUP_STEPS] = {
		"Em poucos passos o seu Xbox 360 fica com a sua cara. Tudo pode ser mudado depois em Configurações.",
		"A tela muda na hora: use esquerda e direita para ver cada um. Os outros ficam na Loja de temas, no menu.",
		"Com internet, a dash busca a capa, o fundo e os prints de cada jogo que está no HD.",
		"Ligado, o console entra direto aqui. Segurando RB ao ligar, ele abre a tela da Microsoft.",
		"Use esquerda e direita até a moldura aparecer inteira na TV.",
		"Coloque os jogos em Hdd1\\Games, cada um na sua pasta. Aperte START para abrir o menu quando quiser." };
	static const UiIcon icons[SETUP_STEPS] = { ICON_PAD, ICON_PALETTE, ICON_DOWNLOAD, ICON_POWER, ICON_TV, ICON_CHECK_FULL };
	uint32_t ink = TEXT, dim = DIM;
	if (STYLE == STYLE_TAHOE) {
		wallpaper();
		ui_glass(140, 70, 1000, 560, 36);
	} else if (STYLE == STYLE_PS5) {
		ps5_blue();
	} else {
		ui_rect(0, 0, 1280, 720, BG);
		if (STYLE != STYLE_SWITCH)
			ui_glow(640, 0, 900, 460, fade(ACCENT, 0.35f));
	}
	const float s = 76;
	ui_round(640 - s / 2, 112, s, s, s * 0.27f, ACCENT, ACCENT);
	ui_icon(icons[step], 640 - s * 0.29f, 112 + s * 0.21f, s * 0.58f, WHITE);
	centered(640, 206, UI_LIGHT, ink, 0, titles[step]);
	paragraph(340, 264, UI_BODY, dim, 600, 26, texts[step], true);
	if (step == SETUP_STYLE) {
		for (int i = 0; i < THEMES; i++) {
			const Row r = { .arg = i };
			// todos numa fileira só, até o limite da tela
			const float step = 1216.0f / THEMES < 158 ? 1216.0f / THEMES : 158, w = step - 12, h = w * 0.5625f;
			const float x = 640 + (i - (THEMES - 1) / 2.0f) * step - w / 2, y = 407 - h / 2;
			theme_thumb(&r, x, y, w, h, 12);
			if (i == theme)
				ui_ring(x, y, w, h, 12, 3, 4, STYLE == STYLE_PS5 || STYLE == STYLE_XBOX ? WHITE : ACCENT);
			centered(x + w / 2, y + h + 16, i == theme ? UI_BOLD : UI_BODY, i == theme ? ink : dim, 0, themes[i].name);
		}
	} else if (step == SETUP_COVERS || step == SETUP_BOOT) {
		const bool on = step == SETUP_COVERS ? covers : boot;
		for (int i = 0; i < 2; i++) {
			const bool lit = on == (i == 0);
			const float x = 430 + i * 216, y = 390;
			const uint32_t back = lit ? ACCENT : fade(ink, 0.12f);
			ui_round(x, y, 204, 62, 31, back, back);
			centered(x + 102, y + 20, UI_BOLD, lit ? WHITE : ink, 0, i ? "Não" : "Sim");
		}
	} else if (step == SETUP_SIZE) {
		ui_border(0, 0, 1280, 720, 0, 6, ACCENT);
		char line[16];
		snprintf(line, sizeof line, "%d%%", screen_size);
		centered(640, 372, UI_HUGE, ink, 0, line);
	}
	for (int i = 0; i < SETUP_STEPS; i++)
		ui_round(640 + (i - SETUP_STEPS / 2.0f) * 22 + 6, 512, i == step ? 16 : 10, 10, 5, i == step ? ACCENT : fade(ink, 0.25f),
			i == step ? ACCENT : fade(ink, 0.25f));
	const char *go = step == SETUP_DONE ? "Começar" : step == SETUP_WELCOME ? "Vamos lá" : "Continuar";
	const float w = ui_width(UI_BOLD, go) + 86;
	ui_round(640 - w / 2, 548, w, 54, 27, STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? ACCENT : WHITE,
		STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? ACCENT : WHITE);
	const bool light = STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE;
	ui_circle(640 - w / 2 + 31, 575, 28, light ? WHITE : 0xFF101010);
	centered(640 - w / 2 + 31, 566, UI_SMALLB, light ? ACCENT : WHITE, 0, "A");
	ui_text(640 - w / 2 + 56, 564, UI_BOLD, light ? WHITE : 0xFF101010, 0, go);
	if (step > SETUP_WELCOME)
		hints((const Hint[]){ { "B", STEAMY ? "PASSO ANTERIOR" : "Passo anterior" } }, 1, NULL);
}
