// As linhas de cada lista, e o que cada uma faz. Incluído por dash.c.

enum { SEC_LOOK, SEC_LIBRARY, SEC_PEOPLE, SEC_BOOT, SEC_PADS, SEC_STORAGE, SEC_ABOUT, SECTIONS };
static const char *const section_names[SECTIONS] = { "Aparência", "Biblioteca", "Perfis", "Inicialização", "Controles", "Armazenamento", "Sobre" };
static const Icon section_icons[SECTIONS] = { ICON_PALETTE, ICON_GRID, ICON_USERS, ICON_POWER, ICON_PAD, ICON_DATABASE, ICON_INFO };

enum { DO_NOTHING, DO_THEMES, DO_LIGHT, DO_STATS, DO_ORDER, DO_COVERS, DO_REDO_COVERS, DO_HIDDEN, DO_FOLDERS, DO_RESCAN, DO_ASK, DO_WHO, DO_PERSON, DO_SETUP,
	DO_RESTART, DO_OFF, DO_TOUCH, DO_PADS, DO_CART, DO_FILES, DO_HOME, DO_LIBRARY, DO_PROGRAMS, DO_SETTINGS, DO_POWER, DO_BACK, DO_PLAY, DO_DETAILS, DO_FAVORITE,
	DO_EDIT, DO_HIDE, DO_MENU, DO_NAME, DO_COVER, DO_READY, DO_WIFI, DO_BACKGROUND, DO_KIND, DO_ORIGINAL, DO_ADD_FOLDER, DO_DROP_FOLDER, DO_COLOUR, DO_ERASE_PERSON, DO_NEW_PERSON,
	DO_RETURN_HELP, DO_BOOT_HELP };

static bool have_loader; // o nds-bootstrap está no cartão

static void build_settings(int section)
{
	char line[60];
	switch (section) {
	case SEC_LOOK:
		add(K_LINK, DO_THEMES, ICON_PALETTE, "Temas", look_name(look_now()), "Os nove estilos da dash e os temas da comunidade que estiverem no cartão.");
		if (sys_light(-1) >= 0) {
			snprintf(line, sizeof line, "%d de 4", sys_light(-1) + 1);
			add(K_SLIDER, DO_LIGHT, ICON_SUN, "Brilho", line, "Esquerda e direita mudam o brilho das duas telas. Vale para os jogos também.");
		}
		add_switch(DO_STATS, ICON_ACTIVITY, "Desempenho na tela", show_stats, "Quadros por segundo, memória usada e espaço livre no canto da tela de cima.");
		break;
	case SEC_LIBRARY:
		add(K_LINK, DO_ORDER, ICON_SORT, "Ordem dos jogos", reverse_order ? "Z a A" : "A a Z", "A ordem da biblioteca e da área Programas.");
		add_switch(DO_COVERS, ICON_PHOTO, "Capas e prints", use_covers, "Desligado, a dash usa só o ícone que vem dentro de cada jogo e abre mais rápido.");
		add(K_LINK, DO_WIFI, ICON_WIFI, "Capas por Wi-Fi", "", "Busca no Raspberry as imagens que faltam e as capas da pasta dele.");
		add(K_LINK, DO_REDO_COVERS, ICON_REFRESH, "Ler as capas de novo", "", "Use depois de trocar imagens na pasta NossaDash/capas do cartão.");
		snprintf(line, sizeof line, hidden_count ? "%d" : "Nenhum", hidden_count);
		add(K_LINK, DO_HIDDEN, hidden_count ? ICON_EYE : ICON_HIDE, "Mostrar itens ocultos", line, "Traz de volta tudo o que você escondeu.");
		snprintf(line, sizeof line, folder_count ? "%d a mais" : "As de sempre", folder_count);
		add(K_LINK, DO_FOLDERS, ICON_FOLDER, "Pastas de jogos", line, "A dash já procura em Jogos, Games, nds, DS e roms/nds. Aqui você escolhe outras.");
		snprintf(line, sizeof line, "%d", count);
		add(K_LINK, DO_RESCAN, ICON_REFRESH, "Procurar jogos de novo", line, "Lê todas as pastas do cartão outra vez.");
		break;
	case SEC_PEOPLE:
		add_switch(DO_ASK, ICON_POWER, "Perguntar ao ligar", ask_profile, "Mostra quem está jogando toda vez que a dash abre.");
		add(K_LINK, DO_WHO, ICON_USER, "Trocar de perfil", profiles[profile_now].name, "Cada perfil tem o seu estilo, os seus favoritos e os seus recentes.");
		for (int i = 0; i < profile_count; i++)
			add(K_LINK, DO_PERSON, ICON_PENCIL, profiles[i].name, "Editar", "Nome e cor deste perfil.")->arg = i;
		if (profile_count < MAX_PROFILES)
			add(K_LINK, DO_NEW_PERSON, ICON_PLUS, "Novo perfil", "", "Cabem seis perfis.");
		break;
	case SEC_BOOT:
		add(K_INFO, DO_RETURN_HELP, ICON_HOME, "Voltar para a dash", "Automático", "Os programas feitos em casa voltam para a dash quando você sai deles.");
		add(K_INFO, DO_BOOT_HELP, ICON_CARTRIDGE, "Abrir jogos", have_loader ? "Pronto" : "Falta um arquivo",
			have_loader ? "Os jogos abrem pelo nds-bootstrap, que está no cartão." : "Aperte A para ver o que copiar para o cartão.");
		if (sys_menu())
			add(K_LINK, DO_RESTART, ICON_REFRESH, "Menu do flashcard", "", "Sai da dash e volta para o menu do cartucho.");
		add(K_LINK, DO_OFF, ICON_POWER, "Desligar o DS", "", "Desliga o console.");
		add(K_LINK, DO_SETUP, ICON_PALETTE, "Configurar do zero", "", "Abre o passo a passo da primeira vez. Não apaga nada.");
		break;
	case SEC_PADS:
		add_switch(DO_TOUCH, ICON_PENCIL, "Usar a caneta", touch_on, "Tocar em qualquer coisa da tela de baixo funciona como o botão A.");
		add(K_LINK, DO_PADS, ICON_PAD, "Testar botões", "", "Mostra cada botão apertado e o risco da caneta.");
		break;
	case SEC_STORAGE: {
		uint32_t left = 0, all = 0;
		if (sys_card(&left, &all))
			snprintf(line, sizeof line, "%u,%u de %u,%u GB livres", (unsigned)(left >> 10), (unsigned)((left & 1023) * 10 >> 10), (unsigned)(all >> 10), (unsigned)((all & 1023) * 10 >> 10));
		else
			snprintf(line, sizeof line, "Sem leitura");
		add(K_INFO, DO_NOTHING, ICON_DATABASE, "Cartão SD", line, "O espaço do cartão que está no flashcard.");
		add(K_LINK, DO_CART, ICON_CARTRIDGE, "Copiar cartucho de GBA", "", "Copia o jogo de Game Boy Advance da entrada de baixo para o cartão SD.");
		add(K_LINK, DO_FILES, ICON_FOLDER, "Arquivos", "", "Ver as pastas do cartão SD e abrir programas e imagens.");
		break;
	}
	default: {
		int used, total;
		add(K_INFO, DO_NOTHING, ICON_DS, "Nossa Dash", VERSION, "Para Nintendo DS, feita pelo Pierry. O código é aberto e está no GitHub, junto com a versão do Xbox 360.");
		snprintf(line, sizeof line, "%d", sizes[ALL_GAMES]);
		add(K_INFO, DO_NOTHING, ICON_CARTRIDGE, "Jogos", line, "");
		snprintf(line, sizeof line, "%d", sizes[PROGRAMS]);
		add(K_INFO, DO_NOTHING, ICON_APPS, "Programas", line, "");
		snprintf(line, sizeof line, "%d", fav_count);
		add(K_INFO, DO_NOTHING, ICON_STAR, "Favoritos", line, "");
		sys_memory(&used, &total);
		snprintf(line, sizeof line, "%d,%d de %d MB", used / 1024, used % 1024 * 10 / 1024, (total + 512) / 1024);
		add(K_INFO, DO_NOTHING, ICON_CPU, "Memória usada", line, "As capas ficam na memória enquanto cabem.");
		add(K_INFO, DO_NOTHING, ICON_FILE, "Feita com", "", "BlocksDS, stb_image, ícones Tabler e letras Inter, Anton e Archivo. As licenças estão na pasta NossaDash.");
	}
	}
}

static void build_rows(void)
{
	const int n = shown_count ? shown[selected] : -1;
	const Item *it = n >= 0 ? &items[n] : NULL;
	char line[80];
	row_count = 0;
	switch (NOW.page) {
	case P_SETTINGS: build_settings(NOW.arg); break;
	case P_MENU:
		add(K_LINK, DO_HOME, ICON_HOME, "Início", "", "Os jogos que você abriu por último ficam na frente.");
		add(K_LINK, DO_LIBRARY, ICON_GRID, "Biblioteca", "", "Todos os jogos, os recentes, os favoritos e os mais abertos.");
		add(K_LINK, DO_PROGRAMS, ICON_APPS, "Programas", "", "Os programas feitos em casa, separados dos jogos.");
		add(K_LINK, DO_THEMES, ICON_PALETTE, "Temas", "", "Troque o estilo da dash inteira na hora.");
		add(K_LINK, DO_CART, ICON_CARTRIDGE, "Copiar cartucho", "", "Copia o jogo de Game Boy Advance da entrada de baixo para o cartão SD.");
		add(K_LINK, DO_FILES, ICON_FOLDER, "Arquivos", "", "Ver as pastas do cartão SD.");
		add(K_LINK, DO_WIFI, ICON_WIFI, "Capas por Wi-Fi", "", "Busca no Raspberry as imagens que faltam e as capas da pasta dele.");
		add(K_LINK, DO_PADS, ICON_PAD, "Testar botões", "", "Mostra cada botão apertado e o risco da caneta.");
		add(K_LINK, DO_WHO, ICON_USER, "Trocar de perfil", profiles[profile_now].name, "Cada perfil tem o seu estilo, os seus favoritos e os seus recentes.");
		add(K_LINK, DO_SETTINGS, ICON_GEAR, "Configurações", "", "Aparência, biblioteca, perfis, controles e armazenamento.");
		add(K_LINK, DO_POWER, ICON_POWER, "Energia", "", "Desligar o console ou voltar ao menu do flashcard.");
		break;
	case P_OPTIONS:
		if (it) {
			add(K_LINK, DO_PLAY, ICON_PLAY, it->game ? "Jogar" : "Abrir", "", it->name);
			add(K_LINK, DO_DETAILS, ICON_INFO, "Detalhes", "", it->name);
			add(K_LINK, DO_FAVORITE, is_fav(n) ? ICON_STAR_FULL : ICON_STAR, is_fav(n) ? "Tirar dos favoritos" : "Pôr nos favoritos", "", it->name);
			add(K_LINK, DO_EDIT, ICON_PENCIL, "Editar", "", "Trocar o nome, a capa, o fundo e a categoria.");
			add(K_LINK, DO_HIDE, ICON_HIDE, "Ocultar", "", "Some da dash. O arquivo continua no cartão, e dá para trazer de volta em Configurações.");
		}
		add(K_LINK, DO_MENU, ICON_DOTS, "Menu da dash", "", "Início, temas, arquivos, configurações e o resto.");
		break;
	case P_EDIT:
		if (!it)
			break;
		add(K_LINK, DO_NAME, ICON_PENCIL, "Nome", it->name, "Só muda aqui na dash. O arquivo continua com o nome dele.");
		if (ready_count()) {
			snprintf(line, sizeof line, "%d", ready_count());
			add(K_LINK, DO_READY, ICON_PHOTO, "Capas prontas", line, "Escolha entre todas as capas que já vêm com a dash. Dá para procurar pelo nome.");
		}
		add(K_LINK, DO_COVER, ICON_FOLDER, "Capa do cartão", "", "Escolha uma imagem JPG ou PNG da pasta Capas.");
		add(K_LINK, DO_BACKGROUND, ICON_PHOTO, "Fundo", "", "A imagem deitada que aparece na tela de cima.");
		add(K_LINK, DO_KIND, it->game ? ICON_PAD : ICON_APPS, "Categoria", it->game ? "Jogos" : "Programas", "Em qual área este item aparece.");
		add(K_LINK, DO_ORIGINAL, ICON_REFRESH, "Voltar ao original", "", "Desfaz o nome, a capa, o fundo e a categoria que você trocou.");
		break;
	case P_POWER:
		add(K_LINK, DO_OFF, ICON_POWER, "Desligar", "", "Desliga o console.");
		if (sys_menu())
			add(K_LINK, DO_RESTART, ICON_REFRESH, "Menu do flashcard", "", "Sai da dash e volta para o menu do cartucho.");
		add(K_LINK, DO_BACK, ICON_BACK, "Cancelar", "", "Continua na dash.");
		break;
	case P_FOLDERS:
		for (int i = 0; i < folder_count; i++)
			add(K_LINK, DO_DROP_FOLDER, ICON_FOLDER, folders[i], "Tirar", "A dash para de procurar nesta pasta. Os arquivos continuam no cartão.")->arg = i;
		if (folder_count < MAX_FOLDERS)
			add(K_LINK, DO_ADD_FOLDER, ICON_PLUS, "Escolher outra pasta", "", "A dash vai procurar jogos nela e nas pastas de dentro.");
		break;
	case P_PERSON:
		snprintf(line, sizeof line, "%d de 8", (profiles[NOW.arg].colour & 7) + 1);
		add(K_LINK, DO_NAME, ICON_PENCIL, "Nome", profiles[NOW.arg].name, "O nome que aparece na dash.");
		add(K_SLIDER, DO_COLOUR, ICON_PALETTE, "Cor", line, "Esquerda e direita trocam a cor.");
		if (profile_count > 1)
			add(K_LINK, DO_ERASE_PERSON, ICON_TRASH, "Apagar perfil", "", "Apaga o estilo, os favoritos e os recentes dele. Os jogos ficam.");
		break;
	default: break;
	}
}

static void draw_list_page(void)
{
	const bool set = NOW.page == P_SETTINGS;
	const char *const titles[PAGES] = { [P_MENU] = "Nossa Dash", [P_OPTIONS] = "Opções", [P_EDIT] = "Editar", [P_POWER] = "Energia", [P_FOLDERS] = "Pastas de jogos",
		[P_PERSON] = "Editar perfil", [P_SETTINGS] = section_names[set ? NOW.arg : 0] };
	const Icon icons[PAGES] = { [P_MENU] = ICON_DS, [P_OPTIONS] = ICON_DOTS, [P_EDIT] = ICON_PENCIL, [P_POWER] = ICON_POWER, [P_FOLDERS] = ICON_FOLDER, [P_PERSON] = ICON_USER,
		[P_SETTINGS] = section_icons[set ? NOW.arg : 0] };
	build_rows();
	NOW.sel = NOW.sel >= row_count ? row_count - 1 : NOW.sel;
	const Row *r = &rows[NOW.sel < 0 ? 0 : NOW.sel];
	if ((NOW.page == P_OPTIONS || NOW.page == P_EDIT) && shown_count) {
		top_only = true;
		draw_home();
		top_only = false;
	} else {
		top_info(NOW.page == P_PERSON ? ICONS : r->icon, NOW.page == P_PERSON ? profiles[NOW.arg].name : r->title, r->help ? r->help : "");
		if (NOW.page == P_PERSON) {
			avatar(104, 44, 48, 24, NOW.arg);
			g_ring(104, 44, 48, 48, 24, 0, 2, WHITE);
		}
	}
	low_head(icons[NOW.page], titles[NOW.page]);
	if (set) {
		// as seções numa coluna de ícones
		for (int i = 0; i < SECTIONS; i++) {
			const int y = 26 + i * 21;
			const bool lit = i == NOW.arg;
			if (lit)
				g_round(10, y, 24, 20, STYLE == STYLE_BLOCKS ? 0 : 6, ACCENT, shade(ACCENT, 210));
			g_icon(section_icons[i], 15, y + 3, 14, lit ? WHITE : DIM);
			hit(6, y - 1, 32, 21, HIT_SECTION, i);
		}
		draw_rows(39, 27, 205, 145);
	} else {
		draw_rows(11, 27, 233, 145);
	}
	static const Hint in_settings[] = { { "L R", "Seção" }, { "B", "Voltar" }, { "A", "Mudar" } };
	hints(set ? in_settings : choose_hints, set ? 3 : 2, false);
}
