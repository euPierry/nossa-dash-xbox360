// Nossa Dash para Nintendo DS: os nove estilos da Nossa Dash do Xbox 360, em duas telas.
#include "dash.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gfx.h"
#include "imagens.h"
#include "sistema.h"

static bool animating, dirty = true; // animating: outro quadro já em seguida; dirty: algo mudou

#include "estilos.inc"
#include "dados.inc"
#include "inicio.inc"
#include "telas.inc"
#include "ajustes.inc"

static char toast_text[80];
static int slide_from; // o movimento segue o relógio: dura sempre o mesmo tempo, em quantos quadros couberem
static uint32_t slide_at;
static int toast_left; // em passos de 33 ms
static bool trying;    // experimentando um tema, sem guardar
static int kept_style;
static char kept_skin[32];
static int fps, frame_ms;

static void toast(const char *text)
{
	snprintf(toast_text, sizeof toast_text, "%s", text);
	toast_left = 110;
	dirty = true;
}

// ---- ir de uma tela para outra ----

static void push(Page page, int arg)
{
	if (depth < (int)(sizeof places / sizeof *places) - 1)
		depth++;
	NOW = (Place){ .page = page, .arg = arg };
	dirty = true;
}

static void pop(void)
{
	if (NOW.page == P_FILES) {
		free(entries);
		free(found);
		entries = NULL;
		found = NULL;
	}
	if (depth)
		depth--;
	dirty = true;
}

static void refill(int list)
{
	shown_count = fill_list(list, shown);
	if (selected >= shown_count)
		selected = shown_count ? shown_count - 1 : 0;
	dirty = true;
}

static int list_now(void) { return area == AREA_HOME ? (STYLE == STYLE_PANELS && panel_list ? (panel_list == 1 ? FAVORITES : RANKED) : HOME_GAMES) : tab; }

static void go_area(int a)
{
	area = (a + AREAS) % AREAS;
	depth = 0;
	NOW = (Place){ .page = area == AREA_HOME ? P_HOME : P_GRID };
	tab = area == AREA_PROGRAMS ? PROGRAMS : ALL_GAMES;
	zone = Z_GAMES;
	card = selected = slide = grid_scroll = 0;
	on_lists = false;
	refill(list_now());
}

// a lista mudou: continua no mesmo item, se ele ainda existe
static void reload(void)
{
	char path[MAX_PATH] = "";
	if (shown_count)
		snprintf(path, sizeof path, "%s", items[shown[selected]].path);
	sort_items();
	count_lists();
	refill(list_now());
	for (int i = 0; i < shown_count; i++)
		if (!strcmp(items[shown[i]].path, path))
			selected = i;
	scene_reset();
}

static void notice(const char *title, const char *text)
{
	snprintf(note_title, sizeof note_title, "%s", title);
	snprintf(note_text, sizeof note_text, "%s", text);
	push(P_NOTICE, 0);
}

static void ask(const char *title, const char *text, int what, int arg)
{
	snprintf(note_title, sizeof note_title, "%s", title);
	snprintf(note_text, sizeof note_text, "%s", text);
	ask_for = what;
	push(P_ASK, arg);
}

static void wait_frame(Icon icon, const char *title, const char *text)
{
	hit_count = 0;
	top_on = low_on = true;
	g_only(TOP, 0, SCREEN_H);
	g_only(BOTTOM, 0, SCREEN_H);
	top_info(icon, title, text);
	scene_new = false;
	low_back();
	g_center(128, 86, F_HEAD, STYLE == STYLE_TAHOE ? WHITE : TEXT, 0, "Só um instante...");
	sys_present(TOP_NEW, 0, SCREEN_H);
	dirty = true;
}

static void loading_frame(int found)
{
	char line[60];
	snprintf(line, sizeof line, found == 1 ? "1 item encontrado" : "%d itens encontrados", found);
	wait_frame(ICON_REFRESH, "Procurando jogos", line);
}

// ---- abrir jogos ----

static const char *const loaders[] = { "/_nds/nds-bootstrap-release.nds", "/_nds/nds-bootstrap-nightly.nds", "/nds-bootstrap-release.nds", "/nds-bootstrap.nds" };

static const char *find_loader(void)
{
	struct stat st;
	for (int i = 0; i < 4; i++)
		if (!stat(full_path(loaders[i]), &st))
			return loaders[i];
	return NULL;
}

// O nds-bootstrap lê de um .ini qual jogo abrir. As outras linhas ficam como a pessoa deixou.
static bool write_ini(const char *game, const char *save)
{
	static const char *const ours[] = { "NDS_PATH", "SAV_PATH", "APP_PATH", "HOMEBREW_ARG", "QUIT_PATH" };
	char line[320], to[300], quit[200];
	struct stat st;
	snprintf(to, sizeof to, "%s/_nds", sys_root);
	mkdir(to, 0777);
	snprintf(to, sizeof to, "%s/_nds/nds-bootstrap.ini", sys_root);
	snprintf(quit, sizeof quit, "%s/nossa-dash.nds", sys_root);
	FILE *old = fopen(to, "rb"), *f = save_begin();
	bool inside = false, wrote = false;
	if (!f) {
		if (old)
			fclose(old);
		return false;
	}
	const bool had = old;
	for (int part = 0; part < 2; part++) {
		while (part == 0 && old && fgets(line, sizeof line, old)) {
			line[strcspn(line, "\r\n")] = 0;
			if (line[0] == '[') {
				inside = !strncasecmp(line, "[NDS-BOOTSTRAP]", 15);
				fprintf(f, "%s\n", line);
				if (inside && !wrote) {
					wrote = true;
					goto values;
				}
				continue;
			}
			bool mine = false;
			for (int i = 0; i < 5 && inside; i++)
				mine = mine || (!strncmp(line, ours[i], strlen(ours[i])) && strchr(" =", line[strlen(ours[i])]));
			if (!mine && line[0])
				fprintf(f, "%s\n", line);
			continue;
		values:
			fprintf(f, "NDS_PATH = %s%s\nSAV_PATH = %s%s\nAPP_PATH = \nHOMEBREW_ARG = \n", sys_root, game, sys_root, save);
			fprintf(f, "QUIT_PATH = %s\n", !stat(quit, &st) ? quit : "");
		}
		if (part == 0 && !wrote) {
			fprintf(f, "[NDS-BOOTSTRAP]\nNDS_PATH = %s%s\nSAV_PATH = %s%s\nAPP_PATH = \nHOMEBREW_ARG = \n", sys_root, game, sys_root, save);
			fprintf(f, "QUIT_PATH = %s\n", !stat(quit, &st) ? quit : "");
			if (!had)
				fprintf(f, "DSI_MODE = 0\nBOOST_CPU = 0\nBOOST_VRAM = 0\nLANGUAGE = -1\nREGION = -1\n");
		}
	}
	if (old)
		fclose(old);
	const bool ok = !ferror(f);
	if (fclose(f) || !ok)
		return false;
	char from[200];
	snprintf(from, sizeof from, "%s/NossaDash/novo.tmp", sys_root);
	remove(to);
	return !rename(from, to);
}

// Cada menu de flashcard dá um nome ao save: Jogo.sav ou Jogo.nds.sav. Vale o que já existe, e com os dois, o mais novo.
static void save_path(char *out, size_t size, const char *game)
{
	struct stat plain, full;
	const char *dot = strrchr(game, '.');
	snprintf(out, size, "%s.sav", game);
	const bool has_full = !stat(full_path(out), &full);
	snprintf(out, size, "%.*s.sav", dot ? (int)(dot - game) : (int)strlen(game), game);
	const bool has_plain = !stat(full_path(out), &plain);
	if (has_full && (!has_plain || full.st_mtime > plain.st_mtime))
		snprintf(out, size, "%s.sav", game);
}

// o jogo grava num arquivo ao lado dele, que precisa já existir
static bool make_save(const char *path)
{
	struct stat st;
	if (!stat(full_path(path), &st))
		return true;
	FILE *f = fopen(full_path(path), "wb");
	if (!f)
		return false;
	uint8_t *blank = malloc(8192);
	bool ok = blank;
	if (blank)
		memset(blank, 0xFF, 8192);
	for (int i = 0; i < 64 && ok; i++)
		ok = fwrite(blank, 1, 8192, f) == 8192;
	free(blank);
	return !fclose(f) && ok;
}

static void launch_path(const char *path, bool card_game, const char *name)
{
	char full[300];
	wait_frame(card_game ? ICON_PLAY : ICON_APPS, name, "Abrindo...");
	const char *run = path;
	if (card_game) {
		char save[MAX_PATH + 8];
		save_path(save, sizeof save, path);
		run = find_loader();
		if (!run) {
			notice("Falta o nds-bootstrap", "Para abrir jogos, a dash usa o nds-bootstrap, um programa gratuito. No computador, copie o arquivo nds-bootstrap-release.nds para a pasta "
				"_nds do cartão SD. O passo a passo está no LEIA-ME.");
			return;
		}
		if (!make_save(save) || !write_ini(path, save)) {
			notice("Não deu para abrir", "O cartão SD não aceitou gravar. Veja se ele tem espaço livre e se a trava do adaptador está solta.");
			return;
		}
	}
	art_forget();
	g_forget();
	paper_free();
	snprintf(full, sizeof full, "%s%s", sys_root, run);
	const char *why = sys_launch(full);
	scene_reset();
	notice("Não deu para abrir", why);
}

// Conta ao programa do Wi-Fi quais são os jogos e abre ele. No fim, ele volta para a dash.
static void open_wifi(void)
{
	FILE *f = fopen(full_path("/NossaDash/wifi.txt"), "w");
	for (int i = 0; f && i < count; i++) {
		if (!items[i].card)
			continue;
		const char *file = strrchr(items[i].path, '/');
		file = file ? file + 1 : items[i].path;
		const char *dot = strrchr(file, '.');
		fprintf(f, "%s\t%.*s\t%s\n", items[i].key, dot ? (int)(dot - file) : (int)strlen(file), file, items[i].name);
	}
	if (!f || fclose(f)) {
		notice("Não deu para abrir", "O cartão SD não aceitou gravar. Veja se ele tem espaço livre e se a trava do adaptador está solta.");
		return;
	}
	launch_path("/NossaDash/sistema/wifi.nds", false, "");
}

static void launch(int n)
{
	const Item it = items[n];
	if (!it.card || find_loader()) // sem o que abre os jogos, este não conta como aberto
		count_open(n);
	launch_path(it.path, it.card, it.name);
	count_lists();
	refill(list_now());
}

// ---- ações ----

static void favorite(void)
{
	if (!shown_count)
		return;
	toggle_favorite(shown[selected]);
	toast(is_fav(shown[selected]) ? "Está nos favoritos" : "Saiu dos favoritos");
	count_lists();
	if (tab == FAVORITES && area == AREA_LIBRARY)
		refill(FAVORITES);
}

static void open_settings(int section) { push(P_SETTINGS, section); }

static void open_who(bool first)
{
	push(P_WHO, first);
	NOW.sel = profile_now;
}

static void open_themes(void)
{
	push(P_THEMES, 0);
	NOW.sel = look_now();
}

static void open_files(int why)
{
	snprintf(here, sizeof here, "%s", why == PICK_COVER || why == PICK_BACK ? "/Capas" : "");
	push(P_FILES, why);
	read_folder();
}

static void find_ready(const char *words)
{
	snprintf(looking, sizeof looking, "%s", words);
	entry_count = found ? ready_find(looking, found, ready_count()) : 0;
	NOW.sel = NOW.scroll = 0;
	dirty = true;
}

// começa pelas capas com o nome do jogo; se não houver nenhuma, tira a última palavra até achar
static void open_ready(void)
{
	char words[64];
	snprintf(words, sizeof words, "%.*s", (int)strcspn(items[shown[selected]].name, "(["), items[shown[selected]].name);
	push(P_FILES, PICK_READY);
	found = malloc(sizeof *found * (size_t)ready_count());
	for (;;) {
		size_t n = strlen(words);
		while (n && words[n - 1] == ' ')
			words[--n] = 0;
		find_ready(words);
		if (entry_count || !n)
			return;
		char *space = strrchr(words, ' ');
		*(space ? space : words) = 0;
	}
}

static void open_cart(void)
{
	push(P_CART, 0);
	memset(&gba, 0, sizeof gba);
	gba.found = sys_gba(gba.name, &gba.bytes);
}

static void go(int where)
{
	switch (where) {
	case GO_HOME: go_area(AREA_HOME); break;
	case GO_LIBRARY: go_area(AREA_LIBRARY); break;
	case GO_FAVORITES:
		go_area(AREA_LIBRARY);
		tab = FAVORITES;
		refill(tab);
		break;
	case GO_PROGRAMS: go_area(AREA_PROGRAMS); break;
	case GO_THEMES: open_themes(); break;
	case GO_CARTRIDGE: open_cart(); break;
	case GO_FILES: open_files(PICK_NOTHING); break;
	case GO_PADS: push(P_PADS, 0); break;
	case GO_WHO: open_who(false); break;
	case GO_SETTINGS: open_settings(SEC_LOOK); break;
	case GO_POWER: push(P_POWER, 0); break;
	}
}

static void open_keyboard(int what, const char *text, int max)
{
	typing_for = what;
	typing_max = max;
	letters_page = text[0] ? 0 : 1;
	snprintf(typing, sizeof typing, "%s", text);
	push(P_KEYS, 0);
	NOW.sel = 20;
}

static void enter_profile(int p)
{
	load_profile(p);
	save_settings();
	count_lists();
	go_area(AREA_HOME);
}

static void do_row(int id, int arg, int turn) // turn: -1 e 1 para os lados, 0 com A
{
	const int n = shown_count ? shown[selected] : -1;
	switch (id) {
	case DO_HOME: go(GO_HOME); break;
	case DO_LIBRARY: go(GO_LIBRARY); break;
	case DO_PROGRAMS: go(GO_PROGRAMS); break;
	case DO_THEMES: open_themes(); break;
	case DO_CART: open_cart(); break;
	case DO_FILES: open_files(PICK_NOTHING); break;
	case DO_PADS: push(P_PADS, 0); break;
	case DO_WHO: open_who(false); break;
	case DO_SETTINGS: open_settings(SEC_LOOK); break;
	case DO_POWER: push(P_POWER, 0); break;
	case DO_BACK: pop(); break;
	case DO_MENU:
		pop();
		push(P_MENU, 0);
		break;
	case DO_LIGHT: {
		const int now = sys_light(-1);
		sys_light(turn ? (now + turn < 0 ? 0 : now + turn > 3 ? 3 : now + turn) : (now + 1) % 4);
		save_settings();
		break;
	}
	case DO_STATS: show_stats = !show_stats; save_settings(); break;
	case DO_ORDER:
		reverse_order = !reverse_order;
		save_settings();
		reload();
		break;
	case DO_COVERS:
		use_covers = !use_covers;
		save_settings();
		scene_reset();
		break;
	case DO_REDO_COVERS:
		wait_frame(ICON_REFRESH, "Capas", "Jogando fora as reduzidas");
		art_clean();
		scene_reset();
		toast("As capas vão ser lidas de novo");
		break;
	case DO_HIDDEN:
		if (hidden_count) {
			hidden_count = 0;
			save_settings();
			scan_all(false);
			reload();
			toast("Tudo de volta");
		}
		break;
	case DO_FOLDERS: push(P_FOLDERS, 0); break;
	case DO_ADD_FOLDER: open_files(PICK_FOLDER); break;
	case DO_DROP_FOLDER:
		memmove(folders[arg], folders[arg + 1], (size_t)(--folder_count - arg) * sizeof folders[0]);
		save_settings();
		scan_all(false);
		reload();
		break;
	case DO_RESCAN: {
		char line[60];
		loading_frame(0);
		scan_all(true);
		reload();
		snprintf(line, sizeof line, count == 1 ? "1 item no cartão" : "%d itens no cartão", count);
		toast(line);
		break;
	}
	case DO_ASK: ask_profile = !ask_profile; save_settings(); break;
	case DO_PERSON: push(P_PERSON, arg); break;
	case DO_NEW_PERSON: open_keyboard(T_NEW, "", 20); break;
	case DO_COLOUR:
		profiles[NOW.arg].colour = (uint8_t)((profiles[NOW.arg].colour + (turn < 0 ? 7 : 1)) & 7);
		save_settings();
		break;
	case DO_ERASE_PERSON: ask("Apagar perfil?", "O estilo, os favoritos e os recentes deste perfil somem. Os jogos continuam no cartão.", DO_ERASE_PERSON, NOW.arg); break;
	case DO_SETUP: push(P_SETUP, S_WELCOME); break;
	case DO_RESTART: sys_power(true); break;
	case DO_OFF: sys_power(false); break;
	case DO_TOUCH: touch_on = !touch_on; save_settings(); break;
	case DO_RETURN_HELP: break;
	case DO_BOOT_HELP:
		if (!have_loader)
			notice("Para abrir jogos", "No computador, baixe o nds-bootstrap, que é gratuito, e copie o arquivo nds-bootstrap-release.nds para a pasta _nds do cartão SD. Os programas feitos "
				"em casa abrem sem ele.");
		break;
	case DO_PLAY:
		pop();
		launch(n);
		break;
	case DO_DETAILS:
		pop();
		push(P_DETAILS, 0);
		break;
	case DO_FAVORITE:
		pop();
		favorite();
		break;
	case DO_EDIT: push(P_EDIT, 0); break;
	case DO_HIDE:
		hidden[hidden_count < MAX_ITEMS ? hidden_count++ : MAX_ITEMS - 1] = item_hash(n);
		save_settings();
		memmove(&items[n], &items[n + 1], (size_t)(--count - n) * sizeof *items);
		save_list();
		pop();
		count_lists();
		refill(list_now());
		toast("Escondido. Volta em Configurações");
		break;
	case DO_NAME:
		if (NOW.page == P_PERSON)
			open_keyboard(T_PERSON, profiles[NOW.arg].name, 20);
		else
			open_keyboard(T_ITEM, items[n].name, 60);
		break;
	case DO_COVER: open_files(PICK_COVER); break;
	case DO_READY: open_ready(); break;
	case DO_WIFI: open_wifi(); break;
	case DO_BACKGROUND: open_files(PICK_BACK); break;
	case DO_KIND: {
		// o item muda de área: quem ficar escolhido aqui já é outro
		const bool game = !items[n].game;
		set_edit(item_hash(n), NULL, game ? "J" : "P");
		pop();
		if (NOW.page == P_OPTIONS || NOW.page == P_DETAILS)
			pop();
		reload();
		toast(game ? "Foi para Jogos" : "Foi para Programas");
		break;
	}
	case DO_ORIGINAL:
		set_edit(item_hash(n), "", "-");
		art_set(ART_COVER, items[n].key, NULL);
		art_set(ART_BACK, items[n].key, NULL);
		reload();
		toast("Voltou ao original");
		break;
	}
	dirty = true;
}

static void answered(bool yes)
{
	const int arg = NOW.arg;
	pop();
	if (!yes || ask_for != DO_ERASE_PERSON)
		return;
	pop(); // a página do perfil que acabou
	remove(full_path("/NossaDash/novo.tmp"));
	char from[200], to[64];
	snprintf(to, sizeof to, "/NossaDash/%s", profile_file(arg));
	remove(full_path(to));
	for (int i = arg; i < profile_count - 1; i++) {
		profiles[i] = profiles[i + 1];
		snprintf(to, sizeof to, "/NossaDash/%s", profile_file(i + 1));
		snprintf(from, sizeof from, "%s", full_path(to));
		snprintf(to, sizeof to, "/NossaDash/%s", profile_file(i));
		rename(from, full_path(to));
	}
	profile_count--;
	const int now = profile_now == arg ? 0 : profile_now > arg ? profile_now - 1 : profile_now;
	if (profile_now == arg)
		enter_profile(now);
	else
		profile_now = now;
	save_settings();
	toast("Perfil apagado");
}

static void typed(void)
{
	size_t n = strlen(typing);
	while (n && typing[n - 1] == ' ')
		typing[--n] = 0;
	const int item = shown_count ? shown[selected] : -1;
	pop();
	if (typing_for == T_FIND) {
		find_ready(typing);
		return;
	}
	if (!n && typing_for != T_ITEM)
		return;
	if (typing_for == T_ITEM && item >= 0) {
		set_edit(item_hash(item), typing, NULL);
		reload();
	} else if (typing_for == T_PERSON) {
		snprintf(profiles[NOW.arg].name, sizeof profiles[0].name, "%.23s", typing);
		save_settings();
	} else if (typing_for == T_NEW && profile_count < MAX_PROFILES) {
		profiles[profile_count].colour = (uint8_t)profile_count;
		snprintf(profiles[profile_count].name, sizeof profiles[0].name, "%.23s", typing);
		char path[64];
		snprintf(path, sizeof path, "/NossaDash/%s", profile_file(profile_count));
		remove(full_path(path)); // de um perfil antigo com o mesmo número
		profile_count++;
		save_settings();
		toast("Perfil criado");
	}
}

static void press_letter(int k)
{
	const size_t n = strlen(typing);
	if (k == KEY_CASE)
		letters_page = letters_page == 1 ? 0 : 1;
	else if (k == KEY_ACCENT)
		letters_page = letters_page == 2 ? 0 : 2;
	else if (k == KEY_DONE) {
		typed();
	} else if (k == KEY_ERASE) {
		size_t e = n;
		while (e && ((uint8_t)typing[--e] & 0xC0) == 0x80)
			;
		typing[e] = 0;
	} else {
		const char *s = k == KEY_SPACE ? " " : key_text(k);
		if (n + strlen(s) <= (size_t)typing_max && !(k == KEY_SPACE && !n))
			strcat(typing, s);
		// depois da primeira letra maiúscula, volta para as minúsculas
		if (letters_page == 1 && k < KEY_CASE)
			letters_page = 0;
	}
}

static void wear_index(int i) { wear(i < THEMES ? i : looks[i - THEMES].base, i < THEMES ? NULL : &looks[i - THEMES]); }

static void use_look(int i)
{
	wear_index(i);
	save_profile();
	toast("Tema em uso");
}

static void try_look(int i)
{
	kept_style = theme;
	snprintf(kept_skin, sizeof kept_skin, "%s", skin);
	wear_index(i);
	trying = true;
	go_area(AREA_HOME);
	toast("START: usar este.  B: voltar ao de antes");
	toast_left = 400;
}

// ---- botões e caneta em cada tela ----

static void step_select(int by)
{
	const int to = selected + by;
	if (to < 0 || to >= shown_count)
		return;
	selected = to;
	slide = slide_from = by > 0 ? 256 : -256;
	slide_at = sys_ms();
}

static void home_input(uint32_t p)
{
	int n;
	const uint8_t *k = keys(&n);
	const bool above = STYLE == STYLE_PS5 || STYLE == STYLE_XBOX;
	if (trying && p & (B_START | B_B)) {
		trying = false;
		if (p & B_START) {
			save_profile();
			toast("Tema em uso");
		} else {
			wear(kept_style, kept_skin[0] ? look_find(kept_skin) : NULL);
			open_themes();
			toast_left = 0;
		}
		return;
	}
	if (p & (B_L | B_R)) {
		go_area(area + (p & B_R ? 1 : -1));
		return;
	}
	if (p & B_START) {
		push(P_MENU, 0);
		return;
	}
	if (p & B_SELECT) {
		zone = zone == Z_KEYS ? Z_GAMES : Z_KEYS;
		card = 0;
	}
	if (p & B_Y && focus_item() >= 0 && zone != Z_KEYS && zone != Z_PILES) {
		if (zone == Z_TOP)
			for (int i = 0; i < shown_count; i++)
				if (shown[i] == tops[card])
					selected = i;
		zone = Z_GAMES;
		push(P_DETAILS, 0);
		return;
	}
	if (p & B_X && zone == Z_GAMES)
		favorite();
	const int side = p & B_RIGHT ? 1 : p & B_LEFT ? -1 : 0;
	switch (zone) {
	case Z_GAMES:
		if (STYLE == STYLE_BLOCKS) {
			if (p & B_LEFT && (selected % 2 == 0 || !shown_count)) {
				zone = Z_KEYS;
				card = 0;
			} else if (p & B_LEFT)
				selected--;
			else if (p & B_RIGHT && selected % 2 == 0 && selected + 1 < shown_count)
				selected++;
			else if (p & B_DOWN && selected + 2 < shown_count)
				selected += 2;
			else if (p & B_UP && selected >= 2)
				selected -= 2;
		} else {
			if (side)
				step_select(side);
			if (STYLE == STYLE_CATALOG && p & B_DOWN) {
				zone = top_count ? Z_TOP : Z_PILES;
				card = 0;
			} else if (STYLE == STYLE_PANELS && p & B_UP) {
				panel_list = (panel_list + 1) % 3;
				selected = 0;
				refill(list_now());
			} else if (p & (above ? B_UP : B_DOWN)) {
				zone = Z_KEYS;
				card = 0;
			}
		}
		if (p & B_A && shown_count)
			launch(shown[selected]);
		break;
	case Z_KEYS:
		if (STYLE == STYLE_BLOCKS) {
			card = p & B_DOWN && card < 2 ? card + 1 : p & B_UP && card > 0 ? card - 1 : card;
			if (p & B_RIGHT)
				zone = Z_GAMES;
			if (p & B_A)
				go(green_blocks[card].key);
			break;
		}
		card = (card + side + n) % n;
		if (p & (above ? B_DOWN : B_UP) || p & B_B) {
			zone = STYLE == STYLE_CATALOG && !(p & B_B) ? Z_PILES : Z_GAMES;
			card = 0;
		}
		if (p & B_A)
			go(k[card]);
		break;
	case Z_TOP:
		card = card + side < 0 || card + side >= top_count ? card : card + side;
		if (p & B_UP || p & B_B)
			zone = Z_GAMES;
		if (p & B_DOWN) {
			zone = Z_PILES;
			card = 0;
		}
		if (p & B_A && card < top_count)
			launch(tops[card]);
		break;
	default:
		card = (card + side + PILES) % PILES;
		if (p & B_UP || p & B_B) {
			zone = top_count && p & B_UP ? Z_TOP : Z_GAMES;
			card = 0;
		}
		if (p & B_DOWN) {
			zone = Z_KEYS;
			card = 0;
		}
		if (p & B_A) {
			const int to = piles[card].tab;
			go_area(to == PROGRAMS ? AREA_PROGRAMS : AREA_LIBRARY);
			tab = to;
			refill(tab);
		}
	}
}

static void go_tab(int to)
{
	tab = to;
	selected = grid_scroll = 0;
	refill(tab);
}

static void grid_input(uint32_t p)
{
	const int cols = grids[theme].cols;
	if (p & (B_L | B_R)) {
		go_area(area + (p & B_R ? 1 : -1));
		return;
	}
	if (p & B_START) {
		push(shown_count && !on_lists ? P_OPTIONS : P_MENU, 0);
		return;
	}
	if (p & B_B) {
		go_area(AREA_HOME);
		return;
	}
	if (on_lists) {
		if (p & (B_LEFT | B_RIGHT))
			go_tab((tab + (p & B_RIGHT ? 1 : 3)) % 4);
		if (p & (B_DOWN | B_A) && shown_count)
			on_lists = false;
		return;
	}
	if (p & B_UP) {
		if (selected >= cols)
			selected -= cols;
		else if (area == AREA_LIBRARY)
			on_lists = true;
	}
	if (p & B_DOWN && shown_count) {
		if (selected + cols < shown_count)
			selected += cols;
		else if (selected / cols < (shown_count - 1) / cols)
			selected = shown_count - 1;
	}
	if (p & B_LEFT && selected)
		selected--;
	if (p & B_RIGHT && selected + 1 < shown_count)
		selected++;
	if (!shown_count) {
		on_lists = area == AREA_LIBRARY;
		return;
	}
	if (p & B_X)
		favorite();
	else if (p & B_Y)
		push(P_DETAILS, 0);
	else if (p & B_A)
		launch(shown[selected]);
}

static void show_shot(void)
{
	const int n = shown[selected];
	wait_frame(ICON_PHOTO, items[n].name, "Abrindo o print");
	if (art_shot(items[n].key, items[n].path, top_px, low_px))
		push(P_SHOT, 0);
	else
		toast("Este jogo não tem print no cartão");
}

static void details_input(uint32_t p)
{
	const int n = shown[selected];
	if (p & B_B)
		pop();
	else if (p & B_START)
		push(P_MENU, 0);
	else if (p & B_X)
		favorite();
	else if (p & B_Y)
		show_shot();
	else if (p & (B_LEFT | B_RIGHT))
		NOW.sel = (NOW.sel + (p & B_RIGHT ? 1 : D_BUTTONS - 1)) % D_BUTTONS;
	else if (p & (B_L | B_R)) {
		selected = (selected + (p & B_R ? 1 : shown_count - 1)) % shown_count;
	} else if (p & B_A) {
		if (NOW.sel == D_PLAY)
			launch(n);
		else if (NOW.sel == D_FAV)
			favorite();
		else if (NOW.sel == D_EDIT)
			push(P_EDIT, 0);
		else
			do_row(DO_HIDE, 0, 0);
	}
}

static void list_input(uint32_t p)
{
	build_rows();
	if (!row_count) {
		pop();
		return;
	}
	NOW.sel = NOW.sel >= row_count ? row_count - 1 : NOW.sel;
	const Row r = rows[NOW.sel];
	if (p & B_B || (p & B_START && NOW.page != P_SETTINGS)) {
		pop();
		return;
	}
	if (p & B_UP)
		NOW.sel = (NOW.sel + row_count - 1) % row_count;
	if (p & B_DOWN)
		NOW.sel = (NOW.sel + 1) % row_count;
	const int turn = p & B_RIGHT ? 1 : p & B_LEFT ? -1 : 0;
	if (turn && r.kind == K_SLIDER) {
		do_row(r.id, r.arg, turn);
	} else if (NOW.page == P_SETTINGS && (turn || p & (B_L | B_R))) {
		NOW.arg = (NOW.arg + (turn > 0 || p & B_R ? 1 : SECTIONS - 1)) % SECTIONS;
		NOW.sel = NOW.scroll = 0;
	} else if (p & B_A) {
		do_row(r.id, r.arg, 0);
	}
}

static void themes_input(uint32_t p)
{
	const int n = look_total();
	int s = NOW.sel;
	s = p & B_RIGHT ? s + 1 : p & B_LEFT ? s - 1 : p & B_DOWN ? s + 3 : p & B_UP ? s - 3 : s;
	if (s >= n && p & B_DOWN && NOW.sel / 3 < (n - 1) / 3)
		s = n - 1;
	if (s >= 0 && s < n)
		NOW.sel = s;
	if (p & B_B)
		pop();
	else if (p & B_X)
		try_look(NOW.sel);
	else if (p & B_A)
		use_look(NOW.sel);
}

static void who_input(uint32_t p)
{
	const int total = profile_count < MAX_PROFILES ? profile_count + 1 : profile_count, cols = total <= 4 ? (total < 3 ? total : total == 4 ? 4 : 3) : 3;
	NOW.sel = NOW.sel >= total ? total - 1 : NOW.sel;
	if (p & B_RIGHT)
		NOW.sel = (NOW.sel + 1) % total;
	if (p & B_LEFT)
		NOW.sel = (NOW.sel + total - 1) % total;
	if (p & B_DOWN && NOW.sel + cols < total)
		NOW.sel += cols;
	if (p & B_UP && NOW.sel >= cols)
		NOW.sel -= cols;
	if (p & B_B && !NOW.arg)
		pop();
	else if (p & B_A) {
		if (NOW.sel < profile_count)
			enter_profile(NOW.sel);
		else
			open_keyboard(T_NEW, "", 20);
	} else if (p & B_Y && NOW.sel < profile_count)
		push(P_PERSON, NOW.sel);
}

static void folder_up(void)
{
	char *slash = strrchr(here, '/'), last[96] = "";
	if (!slash) {
		pop();
		return;
	}
	snprintf(last, sizeof last, "%s", slash + 1);
	*slash = 0;
	read_folder();
	NOW.sel = NOW.scroll = 0;
	for (int i = 0; i < entry_count; i++)
		if (!strcmp(entries[i].name, last))
			NOW.sel = i;
}

static void toggle_folder(const char *path)
{
	for (int i = 0; i < folder_count; i++)
		if (!strcasecmp(folders[i], path)) {
			do_row(DO_DROP_FOLDER, i, 0);
			toast("Não é mais pasta de jogos");
			return;
		}
	if (folder_count == MAX_FOLDERS || strlen(path) >= MAX_PATH) {
		toast("Já são pastas demais");
		return;
	}
	snprintf(folders[folder_count++], MAX_PATH, "%.*s", MAX_PATH - 1, path);
	save_settings();
	scan_all(false);
	reload();
	toast("Agora é uma pasta de jogos");
}

static void files_input(uint32_t p)
{
	const int why = NOW.arg;
	if (p & B_B) {
		if (why == PICK_READY)
			pop();
		else
			folder_up();
		return;
	}
	if (p & B_X && why == PICK_READY) {
		open_keyboard(T_FIND, looking, 40);
		return;
	}
	if (p & B_Y && why == PICK_READY && looking[0]) {
		// a escolhida continua escolhida no meio de todas
		const int n = entry_count ? found[NOW.sel] : 0;
		find_ready("");
		NOW.sel = n < entry_count ? n : 0;
		return;
	}
	if (!entry_count)
		return;
	if (why == PICK_COVER || why == PICK_BACK || why == PICK_READY) {
		const int by = p & B_RIGHT ? 1 : p & B_LEFT ? -1 : p & B_DOWN ? TILES_ACROSS : p & B_UP ? -TILES_ACROSS : p & B_R ? 3 * TILES_ACROSS : p & B_L ? -3 * TILES_ACROSS : 0;
		const int to = NOW.sel + by;
		NOW.sel = to < 0 ? (by == -1 ? entry_count - 1 : by < -TILES_ACROSS ? 0 : NOW.sel) : to < entry_count ? to : by == 1 ? 0 : entry_count - 1;
		p &= ~(uint32_t)(B_UP | B_DOWN | B_LEFT | B_RIGHT);
	}
	NOW.sel = p & B_DOWN ? (NOW.sel + 1) % entry_count : p & B_UP ? (NOW.sel + entry_count - 1) % entry_count : NOW.sel;
	NOW.sel = p & B_RIGHT ? (NOW.sel + 8 < entry_count ? NOW.sel + 8 : entry_count - 1) : p & B_LEFT ? (NOW.sel > 8 ? NOW.sel - 8 : 0) : NOW.sel;
	const Entry e = why == PICK_READY ? (Entry){ 0 } : entries[NOW.sel];
	char path[MAX_PATH + 100];
	snprintf(path, sizeof path, "%s", entry_path(NOW.sel));
	if (p & B_X && e.folder && (why == PICK_NOTHING || why == PICK_FOLDER)) {
		toggle_folder(path);
		if (why == PICK_FOLDER)
			pop();
		else
			read_folder();
	} else if (p & B_A && e.folder) {
		if (strlen(path) < sizeof here) {
			snprintf(here, sizeof here, "%.*s", (int)sizeof here - 1, path);
			NOW.sel = NOW.scroll = 0;
			read_folder();
		}
	} else if (p & B_A && (why == PICK_COVER || why == PICK_BACK || why == PICK_READY)) {
		const bool ok = shown_count && art_set(why == PICK_BACK ? ART_BACK : ART_COVER, items[shown[selected]].key, path);
		scene_reset();
		pop();
		toast(ok ? (why == PICK_BACK ? "Fundo trocado" : "Capa trocada") : "Não deu para usar essa imagem");
	} else if (p & B_A && is_rom(e.name)) {
		Item *it = malloc(sizeof *it);
		if (it && strlen(path) < MAX_PATH && read_rom(it, path, false)) {
			const bool card_game = it->card;
			char name[64];
			snprintf(name, sizeof name, "%s", it->first_name);
			free(it);
			it = NULL;
			pop();
			launch_path(path, card_game, name);
		} else {
			toast("Este arquivo não é um programa de DS");
		}
		free(it);
	} else if (p & B_A && !is_image(e.name)) {
		toast("A dash não sabe abrir este arquivo");
	}
}

static void keyboard_input(uint32_t p)
{
	int s = NOW.sel;
	if (p & B_B) {
		pop();
		return;
	}
	if (p & B_START) {
		typed();
		return;
	}
	if (p & B_A) {
		press_letter(s);
		return;
	}
	if (p & B_Y)
		press_letter(KEY_ERASE);
	if (p & B_X)
		press_letter(KEY_CASE);
	if (p & B_L)
		press_letter(KEY_ACCENT);
	if (p & B_R)
		press_letter(KEY_SPACE);
	static const int under[KEY_COLS] = { 0, 0, 1, 1, 2, 2, 2, 3, 4, 4 }, over[5] = { 30, 32, 35, 37, 39 };
	if (s >= KEY_CASE)
		s = p & B_RIGHT ? KEY_CASE + (s - KEY_CASE + 1) % 5 : p & B_LEFT ? KEY_CASE + (s - KEY_CASE + 4) % 5 : p & B_UP ? over[s - KEY_CASE] : p & B_DOWN ? over[s - KEY_CASE] - 30 : s;
	else if (p & B_RIGHT)
		s = s % KEY_COLS == KEY_COLS - 1 ? s - KEY_COLS + 1 : s + 1;
	else if (p & B_LEFT)
		s = s % KEY_COLS == 0 ? s + KEY_COLS - 1 : s - 1;
	else if (p & B_DOWN)
		s = s + KEY_COLS < KEY_CASE ? s + KEY_COLS : KEY_CASE + under[s % KEY_COLS];
	else if (p & B_UP)
		s = s >= KEY_COLS ? s - KEY_COLS : KEY_CASE + under[s];
	NOW.sel = s;
}

static void pads_input(const Input *in)
{
	pads_seen |= in->held;
	if (in->touching) {
		if (trail_count == 24)
			memmove(trail[0], trail[1], sizeof trail[0] * (size_t)--trail_count);
		trail[trail_count][0] = in->x;
		trail[trail_count++][1] = in->y;
	} else if (trail_count) {
		memmove(trail[0], trail[1], sizeof trail[0] * (size_t)--trail_count);
	}
	pads_hold = in->held & B_B ? pads_hold + 1 : 0;
	if (pads_hold > 45) {
		pads_hold = trail_count = 0;
		pads_seen = 0;
		pop();
	}
	dirty = true;
}

static void cart_name(char *to, size_t size)
{
	char name[16];
	snprintf(name, sizeof name, "%s", gba.name[0] ? gba.name : "cartucho");
	for (char *c = name; *c; c++)
		if (strchr("\\/:*?\"<>|", *c))
			*c = '_';
	snprintf(to, size, "/GBA/%s.gba", name);
}

static void cart_input(uint32_t p)
{
	char path[64];
	if (p & B_B) {
		if (gba.file) {
			fclose(gba.file);
			gba.file = NULL;
			cart_name(path, sizeof path);
			remove(full_path(path));
			gba.at = 0;
		} else {
			pop();
		}
	} else if (p & B_A && !gba.file) {
		gba.done = gba.failed = false;
		gba.at = 0;
		if (!gba.found) {
			gba.found = sys_gba(gba.name, &gba.bytes);
			return;
		}
		mkdir(full_path("/GBA"), 0777);
		cart_name(path, sizeof path);
		gba.file = fopen(full_path(path), "wb");
		gba.failed = !gba.file;
	}
}

static void cart_step(void)
{
	enum { PART = 32 * 1024 };
	static uint8_t *part;
	if (!part)
		part = malloc(PART);
	if (part)
		sys_gba_read(gba.at, part, PART);
	const bool ok = part && fwrite(part, 1, PART, gba.file) == PART;
	gba.at += PART;
	if (!ok || gba.at >= gba.bytes) {
		gba.done = !fclose(gba.file) && ok;
		gba.failed = !gba.done;
		gba.file = NULL;
		free(part);
		part = NULL;
	}
	dirty = true;
}

static void notice_input(uint32_t p)
{
	if (NOW.page == P_NOTICE) {
		if (p & (B_A | B_B | B_START))
			pop();
	} else if (p & (B_LEFT | B_RIGHT)) {
		NOW.sel ^= 1;
	} else if (p & B_B) {
		answered(false);
	} else if (p & B_A) {
		answered(NOW.sel);
	}
}

static void setup_input(uint32_t p)
{
	const int side = p & B_RIGHT ? 1 : p & B_LEFT ? -1 : p & B_DOWN ? 3 : p & B_UP ? -3 : 0;
	if (NOW.arg == S_STYLE && side) {
		wear((theme + side + THEMES) % THEMES, NULL);
	} else if (NOW.arg == S_COVERS && side) {
		use_covers = !use_covers;
		scene_reset();
	} else if (NOW.arg == S_LIGHT && side && sys_light(-1) >= 0) {
		const int to = sys_light(-1) + (side > 0 ? 1 : -1);
		sys_light(to < 0 ? 0 : to > 3 ? 3 : to);
	}
	if (p & B_B && NOW.arg)
		NOW.arg--;
	if (p & (B_A | B_START)) {
		if (++NOW.arg == STEPS) {
			save_profile();
			save_settings();
			go_area(AREA_HOME);
		}
	}
}

// um toque na tela de baixo
static void touched(int what, int arg)
{
	const Page page = NOW.page;
	switch (what) {
	case HIT_MENU: push(P_MENU, 0); return;
	case HIT_AREA: go_area(arg); return;
	case HIT_SHOT: show_shot(); return;
	case HIT_LETTER:
		NOW.sel = arg;
		press_letter(arg);
		return;
	case HIT_GAME:
		if (page == P_HOME || page == P_GRID) {
			// o primeiro toque escolhe, o segundo abre
			const bool again = arg == selected && (page == P_GRID ? !on_lists : zone == Z_GAMES);
			zone = Z_GAMES;
			on_lists = false;
			if (again)
				launch(shown[arg]);
			else if (page == P_HOME && (arg == selected + 1 || arg == selected - 1) && STYLE != STYLE_BLOCKS)
				step_select(arg - selected);
			else
				selected = arg;
		}
		return;
	case HIT_KEY: {
		int n;
		go(keys(&n)[arg]);
		return;
	}
	case HIT_LIST:
		if (page == P_HOME) {
			panel_list = arg;
			selected = 0;
			refill(list_now());
		} else {
			go_tab(arg);
		}
		return;
	case HIT_PLAY:
		if (page == P_SETUP)
			setup_input(B_A);
		else if (shown_count)
			launch(shown[selected]);
		return;
	case HIT_OPTIONS: push(P_OPTIONS, 0); return;
	case HIT_FAVORITE: favorite(); return;
	case HIT_TOP:
		if (zone == Z_TOP && card == arg)
			launch(tops[arg]);
		else {
			zone = Z_TOP;
			card = arg;
		}
		return;
	case HIT_PILE:
		zone = Z_PILES;
		card = arg;
		home_input(B_A);
		return;
	case HIT_BUTTON:
		if (page == P_HOME) {
			go(green_blocks[arg].key);
		} else if (page == P_DETAILS) {
			NOW.sel = arg;
			details_input(B_A);
		} else {
			NOW.sel = arg;
			notice_input(B_A);
		}
		return;
	case HIT_SECTION:
		if (page == P_SETTINGS) {
			NOW.arg = arg;
			NOW.sel = NOW.scroll = 0;
		} else if (NOW.arg == S_STYLE) {
			wear(arg, NULL);
		} else if (NOW.arg == S_COVERS) {
			use_covers = !arg;
			scene_reset();
		} else {
			sys_light(arg);
		}
		return;
	case HIT_ROW: {
		const bool again = NOW.sel == arg;
		NOW.sel = arg;
		if (page == P_THEMES || page == P_FILES || page == P_WHO) {
			if (!again)
				return;
			if (page == P_THEMES)
				use_look(arg);
			else if (page == P_FILES)
				files_input(B_A);
			else
				who_input(B_A);
		} else {
			list_input(B_A);
		}
		return;
	}
	}
}

static void pen(const Input *in)
{
	static int x0, y0, dragged;
	static bool down;
	if (!touch_on && NOW.page != P_SETTINGS && NOW.page != P_PADS)
		return;
	if (in->tapped) {
		x0 = in->x;
		y0 = in->y;
		dragged = 0;
		down = true;
		dirty = true;
	}
	if (in->touching && down && (NOW.page == P_HOME || NOW.page == P_GRID)) {
		// arrastar passa os jogos
		const bool home = NOW.page == P_HOME && STYLE != STYLE_BLOCKS;
		const int d = home ? x0 - in->x : y0 - in->y, each = home ? 38 : 48;
		if (d / each != dragged) {
			const int by = d / each > dragged ? 1 : -1;
			dragged += by;
			zone = Z_GAMES;
			if (home)
				step_select(by);
			else {
				const int cols = NOW.page == P_HOME ? 2 : grids[theme].cols, to = selected + by * cols;
				selected = to < 0 || to >= shown_count ? selected : to;
			}
			dirty = true;
		}
	}
	const int far = (in->x - x0) * (in->x - x0) + (in->y - y0) * (in->y - y0);
	// as letras respondem ao encostar; o resto, ao soltar
	if (down && (NOW.page == P_KEYS ? in->tapped : !in->touching)) {
		down = false;
		dirty = true;
		if (!dragged && (far < 200 || NOW.page == P_KEYS))
			for (int i = hit_count - 1; i >= 0; i--)
				if (x0 >= hits[i].x && x0 < hits[i].x + hits[i].w && y0 >= hits[i].y && y0 < hits[i].y + hits[i].h) {
					touched(hits[i].what, hits[i].arg);
					break;
				}
	}
}

static void input(const Input *in)
{
	const uint32_t p = in->pressed;
	if (NOW.page == P_PADS) {
		pads_input(in);
		return;
	}
	if (NOW.page == P_SHOT) {
		if (p || in->tapped)
			pop();
		return;
	}
	pen(in);
	if (!p)
		return;
	dirty = true;
	switch (NOW.page) {
	case P_HOME: home_input(p); break;
	case P_GRID: grid_input(p); break;
	case P_DETAILS: details_input(p); break;
	case P_THEMES: themes_input(p); break;
	case P_WHO: who_input(p); break;
	case P_FILES: files_input(p); break;
	case P_KEYS: keyboard_input(p); break;
	case P_CART: cart_input(p); break;
	case P_NOTICE:
	case P_ASK: notice_input(p); break;
	case P_SETUP: setup_input(p); break;
	default: list_input(p);
	}
}

// ---- um quadro ----

static void draw_stats(void)
{
	char line[80];
	int used, total;
	uint32_t left = 0, all = 0;
	sys_memory(&used, &total);
	const bool card_ok = sys_card(&left, &all);
	snprintf(line, sizeof line, "%d qps  %d ms   %d,%d MB   %u,%u GB livres", fps, frame_ms, used / 1024, used % 1024 * 10 / 1024, (unsigned)(card_ok ? left >> 10 : 0),
		(unsigned)(card_ok ? (left & 1023) * 10 >> 10 : 0));
	g_target(top_px);
	const int w = g_width(F_TINY, line) + 10;
	g_round(128 - w / 2, 178, w, 13, 4, 0xC0000000, 0xC0000000);
	g_center(128, 179, F_TINY, WHITE, 0, line);
}

static void draw_toast(void)
{
	const int w = g_width(F_SMALLB, toast_text) + 20, x = 128 - w / 2, in = 50 - toast_left, y = toast_left < 10 ? 148 + (10 - toast_left) : in >= 0 && in < 8 ? 156 - in : 148;
	g_target(low_px);
	g_shadow(x, y + 1, w, 21, 10, 4, 0x70000000);
	g_round(x, y, w, 21, 10, dark_ink() ? 0xFF2D2D30 : WHITE, dark_ink() ? 0xFF2D2D30 : WHITE);
	g_center(128, y + 4, F_SMALLB, dark_ink() ? WHITE : 0xFF0E141B, 236, toast_text);
}

static const Input *pads_input_now;

static void draw(void)
{
	if (low_on) {
		hit_count = 0;
		animating = false;
		slide_y0 = SCREEN_H;
		slide_y1 = 0;
	}
	scene_new = false;
	g_target(top_px);
	switch (NOW.page) {
	case P_HOME: draw_home(); break;
	case P_GRID: draw_grid(); break;
	case P_DETAILS: draw_details(); break;
	case P_THEMES: draw_themes(); break;
	case P_WHO: draw_who(); break;
	case P_FILES: draw_files(); break;
	case P_KEYS: draw_keyboard(); break;
	case P_CART: draw_cart(); break;
	case P_NOTICE:
	case P_ASK: draw_notice(); break;
	case P_SETUP: draw_setup(); break;
	case P_PADS: draw_pads(pads_input_now); break;
	case P_SHOT: break;
	default: draw_list_page();
	}
}

bool dash_open(void)
{
	char path[200];
	static const char *const own[] = { "", "/cache", "/capas", "/fundos", "/prints", "/minhas", "/temas" };
	for (int i = 0; i < 7; i++) {
		snprintf(path, sizeof path, "%s/NossaDash%s", sys_root, own[i]);
		mkdir(path, 0777);
	}
	art_folders();
	mkdir(full_path("/Capas"), 0777);
	for (int s = 0; s < 2; s++)
		g_screen[s] = calloc(SCREEN_W * SCREEN_H, 2);
	scene = calloc(SCREEN_W * SCREEN_H, 2);
	if (!g_screen[0] || !g_screen[1] || !scene || !make_room(1))
		return false;
	top_px = g_screen[TOP];
	low_px = g_screen[BOTTOM];
	const bool first = !data_exists("dados.txt");
	load_looks();
	load_settings();
	have_loader = find_loader() != NULL;
	// a lista da última vez abre na hora; depois só os arquivos novos são lidos
	if (!load_list())
		loading_frame(0);
	scan_all(!count);
	count_lists();
	go_area(AREA_HOME);
	if (first)
		push(P_SETUP, S_WELCOME);
	else if (ask_profile && profile_count > 1)
		open_who(true);
	return true;
}

void dash_style(int s)
{
	wear(s % THEMES, NULL);
	dirty = true;
}

// refaz só uma das telas, e na de baixo só as linhas de y0 a y1
static void draw_only(int screen, int y0, int y1)
{
	top_on = screen == TOP;
	low_on = !top_on;
	g_only(TOP, 0, top_on ? SCREEN_H : 0);
	g_only(BOTTOM, low_on ? y0 : 0, low_on ? y1 : 0);
	draw();
	if (low_on && toast_left)
		draw_toast();
	if (top_on && show_stats)
		draw_stats();
}

enum { SLIDE_MS = 200 };

bool dash_frame(const Input *in)
{
	static int minute = -1, frames;
	static uint32_t since, art_seen;
	static bool top_due = true, low_due = true;
	const uint32_t start = sys_ms();
	const int now = sys_clock()->tm_min;
	if (now != minute) {
		minute = now;
		dirty = true;
	}
	if (start - since >= 1000) {
		fps = start - since < 3000 ? frames : 0;
		since = start;
		frames = 0;
		top_due = top_due || show_stats;
	}
	input(in);
	if (gba.file)
		cart_step();
	if (NOW.page == P_SHOT) {
		if (!dirty)
			return false;
		dirty = false;
		sys_present(TOP_NEW, 0, SCREEN_H);
		return true;
	}
	if (dirty)
		top_due = low_due = true;
	dirty = false;

	// o que se mexe na tela de baixo: a fileira de jogos e o aviso
	int y0 = SCREEN_H, y1 = 0;
	if (slide) {
		const int left = SLIDE_MS - (int)(sys_ms() - slide_at);
		// rápido no começo e macio no fim
		slide = left <= 0 ? 0 : (int)((int64_t)slide_from * left / SLIDE_MS * left / SLIDE_MS * left / SLIDE_MS);
		y0 = slide_y0 - 8;
		y1 = slide_y1 + 8;
	}
	static uint32_t toast_at;
	if (!toast_left) {
		toast_at = start;
	} else if (start - toast_at >= 33) {
		const int steps = (int)(start - toast_at) / 33;
		toast_at = start;
		toast_left = toast_left > steps ? toast_left - steps : 0;
		if (toast_left < 11 || toast_left > 40) {
			y0 = y0 < 144 ? y0 : 144;
			y1 = y1 > 182 ? y1 : 182;
		}
	}
	const bool moves = y0 < y1;
	if (low_due || animating || moves || NOW.page == P_PADS) {
		if (low_due || animating || NOW.page == P_PADS) {
			y0 = 0;
			y1 = SCREEN_H;
		}
		low_due = false;
		y0 = y0 < 0 ? 0 : y0;
		y1 = y1 > SCREEN_H ? SCREEN_H : y1;
		pads_input_now = in;
		draw_only(BOTTOM, y0, y1);
		frames++;
		frame_ms = (int)(sys_ms() - start);
		sys_present(TOP_SAME, y0, y1);
		art_step(3);
		return true;
	}
	// a de cima é a mais demorada: espera os jogos pararem de andar e a troca anterior terminar
	if (top_due && !in->held && !sys_fading()) {
		top_due = false;
		draw_only(TOP, 0, SCREEN_H);
		frames++;
		frame_ms = (int)(sys_ms() - start);
		sys_present(scene_new ? TOP_FADE : TOP_NEW, 0, 0);
		return true;
	}
	// parada: abre as imagens que faltam, aos poucos. Cada tela é refeita quando chega o que ela usa
	static int came;
	came |= art_step(12);
	if (came && start - art_seen > 120) {
		art_seen = start;
		top_due = top_due || came & (1 << ART_COVER | 1 << ART_BACK | 1 << ART_FILE);
		low_due = low_due || came & ~(1 << ART_BACK);
		came = 0;
	}
	return false;
}
