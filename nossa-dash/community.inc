// Comunidade: servidores da lista do GitHub, salas, chat, parties e amigos. Incluído por main.c, depois de people.inc.

enum { CT_SERVERS, CT_ROOMS, CT_CHAT, CT_FRIENDS, COMMUNITY_TABS };
static const char *const community_tab_names[COMMUNITY_TABS] = { "Servidores", "Salas", "Chat", "Amigos" };
enum { KEYS_NAME, KEYS_CHAT, KEYS_ROOM, KEYS_FRIEND, KEYS_SHOP };
enum { PERSON_ITEMS = 5, VOICE_ITEMS = 3, PEOPLE_SEEN = 96 };

static int ctab, csel[COMMUNITY_TABS];
static char croom[CHAT_NAME];   // sala (ou pessoa) aberta no Chat
static int chat_scroll;         // mensagens escondidas embaixo
static bool people_focus;       // no Chat, o foco está na lista de pessoas
static int people_sel;
static char person[CHAT_NICK];  // de quem é o menu aberto
static char party_room[CHAT_NAME], party_key[24];
static ChatInvite pending;
static bool has_pending;
static int keys_for = KEYS_NAME;

static const char *my_name(void) { return signed_name[0] ? signed_name : "Jogador"; }

static bool chat_ready(void) { return chat_state() == CHAT_ON; }

static void chat_connect(void)
{
	const CommunityChat *c = community_chat();
	chat_start(c->host, c->port, my_name(), c->lobby);
	if (!croom[0])
		snprintf(croom, sizeof croom, "%s", c->lobby);
}

static void open_community(void)
{
	community_load();
	if (!croom[0])
		snprintf(croom, sizeof croom, "%s", community_chat()->lobby);
	if (chat_auto && chat_state() == CHAT_OFF)
		chat_connect();
	people_focus = false;
	view = COMMUNITY;
}

// Uma vez por quadro, em qualquer tela: a lista nova, os convites e, com as salas na tela, a lista delas.
static void community_frame(void)
{
	community_changed();
	static int frames, tab_before = -1;
	const bool rooms_open = view == COMMUNITY && ctab == CT_ROOMS && chat_ready();
	if (rooms_open && (ctab != tab_before || ++frames >= 60 * 30)) {
		frames = 0;
		chat_list_rooms();
	}
	tab_before = rooms_open ? ctab : -1;
	// a conversa aberta conta como lida, mesmo com o teclado ou um menu por cima
	const bool here = view == COMMUNITY || (view >= MENU && under == COMMUNITY);
	if (here && ctab == CT_CHAT && croom[0] != '#')
		chat_seen(croom);
	char from[CHAT_NICK];
	if (chat_take_message(from)) {
		char line[96];
		snprintf(line, sizeof line, "Mensagem de %s (Comunidade, Salas)", from);
		toast(line);
	}
	ChatInvite in;
	if (chat_take_invite(&in) && !chat_is_blocked(in.from)) {
		pending = in;
		has_pending = true;
		char line[96];
		snprintf(line, sizeof line, "%s te chamou para a party (Comunidade, Y)", in.from);
		toast(line);
	}
}

// "#nossadash-futebol" vira "futebol"; o geral é "Geral"; uma pessoa é a conversa com ela
static void room_label(const char *room, char *out, size_t size)
{
	const char *lobby = community_chat()->lobby;
	const size_t base = strlen(lobby);
	if (!strcasecmp(room, lobby)) {
		snprintf(out, size, "Geral");
	} else if (room[0] != '#') {
		snprintf(out, size, "Conversa com %s", room);
	} else if (!strncasecmp(room, lobby, base) && room[base] == '-') {
		const char *rest = room + base + 1;
		if (!strncasecmp(rest, "party-", 6))
			snprintf(out, size, "Party");
		else
			snprintf(out, size, "%s", rest);
	} else {
		snprintf(out, size, "%s", room);
	}
	ChatRoom list[48];
	const int n = chat_rooms(list, 48);
	for (int i = 0; i < n; i++)
		if (!strcasecmp(list[i].name, room) && list[i].topic[0] && strcasecmp(room, lobby))
			snprintf(out, size, "%s", list[i].topic);
}

static void open_room(const char *room)
{
	snprintf(croom, sizeof croom, "%s", room);
	chat_scroll = 0;
	people_focus = false;
	ctab = CT_CHAT;
}

// ---- voz ----

// Só em sala ou party em que se entrou: no Geral, qualquer desconhecido veria o endereço de internet de quem fala.
static bool voice_fits(const char *room) { return room[0] == '#' && strcasecmp(room, community_chat()->lobby); }

static bool voice_here(void) { return voice_room()[0] && !strcasecmp(voice_room(), croom); }

static const VoicePerson *voice_of(const VoicePerson *list, int n, const char *nick)
{
	for (int i = 0; i < n; i++)
		if (!strcasecmp(list[i].nick, nick))
			return &list[i];
	return NULL;
}

// Em qualquer tela, enquanto a voz está ligada: o microfone nunca fica aberto sem aviso.
static void draw_voice(void)
{
	const int st = voice_state();
	if (st != VOICE_ON && st != VOICE_STARTING)
		return;
	const char *text = st == VOICE_STARTING ? "Ligando a voz..." : !voice_headset() ? "Voz: sem microfone"
		: voice_muted() ? "Voz: microfone mudo" : "Voz: microfone aberto";
	const uint32_t dot = st == VOICE_STARTING ? YELLOW : !voice_headset() || voice_muted() ? RED : voice_speaking() ? GREEN : WHITE;
	const float w = ui_width(UI_SMALLB, text) + 48, x = 640 - w / 2;
	ui_round(x, 8, w, 28, 14, 0xE0101418, 0xE0101418);
	ui_circle(x + 18, 22, 10, dot);
	ui_text(x + 32, 13, UI_SMALLB, WHITE, 0, text);
}

static int voice_names(const char *names[VOICE_ITEMS])
{
	if (!voice_here()) {
		names[0] = voice_room()[0] ? "Trocar para a voz desta sala" : "Entrar na voz";
		names[1] = "Cancelar";
		return 2;
	}
	names[0] = voice_muted() ? "Abrir o microfone" : "Fechar o microfone";
	names[1] = "Sair da voz";
	names[2] = "Cancelar";
	return 3;
}

static char voice_next[CHAT_NAME]; // sala em que a voz entra assim que sair da outra

static void voice_choice(int item)
{
	if (voice_here()) {
		if (item == 0)
			voice_mute(!voice_muted());
		else if (item == 1)
			voice_leave();
	} else if (item == 0) {
		snprintf(voice_next, sizeof voice_next, "%s", croom);
		voice_leave();
	}
}

static void voice_frame(void)
{
	static int before = VOICE_OFF;
	const int st = voice_state();
	if (chat_state() == CHAT_OFF)
		voice_leave();
	if (st != before) {
		if (st == VOICE_FAILED)
			toast(voice_error());
		else if (st == VOICE_ON && !voice_headset())
			toast("Na voz. Ligue um headset no controle para falar");
		else if (st == VOICE_ON)
			toast(voice_strict() ? "Na voz. Esta internet pode não ligar com todos" : "Você está na voz");
		before = st;
	}
	if (voice_next[0] && (st == VOICE_OFF || st == VOICE_FAILED)) {
		voice_join(voice_next);
		voice_next[0] = 0;
	}
}

// ---- salas na tela: o geral, as conversas, as abertas e as da lista ----

typedef struct {
	char name[CHAT_NAME], label[96];
	int people, unread;
	bool inside;
} RoomRow;

static int room_rows(RoomRow *out, int max)
{
	const char *lobby = community_chat()->lobby;
	char open[8][CHAT_NAME];
	const int opened = chat_joined(open, 8);
	ChatRoom list[48];
	const int listed = chat_rooms(list, 48);
	int n = 0;
	// o geral primeiro, depois as conversas, as que você abriu e por fim as outras
	out[n] = (RoomRow){ .inside = false };
	snprintf(out[n].name, CHAT_NAME, "%s", lobby);
	n++;
	ChatTalk talks[CHAT_TALKS];
	const int talking = chat_talks(talks, CHAT_TALKS);
	for (int i = 0; i < talking && n < max; i++) {
		out[n] = (RoomRow){ .unread = talks[i].unread, .inside = true };
		snprintf(out[n++].name, CHAT_NAME, "%s", talks[i].nick);
	}
	for (int i = 0; i < opened && n < max; i++)
		if (strcasecmp(open[i], lobby)) {
			out[n] = (RoomRow){ .inside = true };
			snprintf(out[n++].name, CHAT_NAME, "%s", open[i]);
		}
	for (int i = 0; i < listed && n < max; i++) {
		bool seen = false;
		for (int k = 0; k < n && !seen; k++)
			seen = !strcasecmp(out[k].name, list[i].name);
		if (!seen) {
			out[n] = (RoomRow){ .people = list[i].people };
			snprintf(out[n++].name, CHAT_NAME, "%s", list[i].name);
		}
	}
	for (int i = 0; i < n; i++) {
		room_label(out[i].name, out[i].label, sizeof out[i].label);
		for (int k = 0; k < opened; k++)
			if (!strcasecmp(open[k], out[i].name))
				out[i].inside = true;
		for (int k = 0; k < listed; k++)
			if (!strcasecmp(list[k].name, out[i].name))
				out[i].people = list[k].people;
		char people[PEOPLE_SEEN][CHAT_NICK];
		if (out[i].inside) {
			const int p = chat_people(out[i].name, people, PEOPLE_SEEN);
			if (p)
				out[i].people = p;
		}
	}
	return n;
}

// A lista muda sozinha: a seleção acompanha a sala em que estava, para o A não abrir outra.
static char room_at[CHAT_NAME];

static void keep_room(const RoomRow *list, int n)
{
	int *sel = &csel[CT_ROOMS];
	for (int i = 0; i < n; i++)
		if (!strcasecmp(list[i].name, room_at))
			*sel = i;
	if (*sel >= n)
		*sel = n - 1;
	snprintf(room_at, sizeof room_at, "%s", list[*sel].name);
}

// ---- texto em várias linhas ----

// Como paragraph(), mas só desenha se draw; devolve quantas linhas ocupa.
static int wrapped(float x, float y, UiFont font, uint32_t argb, float w, float step, const char *s, bool draw)
{
	char line[CHAT_TEXT];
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
		// uma palavra sozinha mais larga que a linha: corta no meio
		if (!end) {
			end = 1;
			while (s[end] && end < sizeof line - 1) {
				snprintf(line, sizeof line, "%.*s", (int)(end + 1), s);
				if (ui_width(font, line) > w)
					break;
				end++;
			}
			while (((uint8_t)s[end] & 0xC0) == 0x80)
				end++;
		}
		if (draw) {
			snprintf(line, sizeof line, "%.*s", (int)end, s);
			ui_text(x, y + lines * step, font, argb, 0, line);
		}
		lines++;
		s += end;
		while (*s == ' ')
			s++;
	}
	return lines ? lines : 1;
}

// ---- desenho ----

static void lit_row(const Area *a, float x, float y, float w, float h, bool lit, uint32_t *ink, uint32_t *dim)
{
	(void)a;
	*ink = TEXT;
	*dim = DIM;
	if (!lit)
		return;
	const uint32_t back = STEAMY || STYLE == STYLE_PS5 ? WHITE : ACCENT;
	ui_round(x, y, w, h, STEAMY ? 4 : 10, back, back);
	*ink = back == WHITE ? 0xFF0E141B : WHITE;
	*dim = fade(*ink, 0.75f);
}

static void soft_card(float x, float y, float w, float h)
{
	ui_round(x, y, w, h, STEAMY ? 6 : 16, fade(TEXT, 0.06f), fade(TEXT, 0.06f));
}

static float community_tabs(const Area *a)
{
	float x = a->x;
	ChatTalk talks[CHAT_TALKS];
	const int talking = chat_talks(talks, CHAT_TALKS);
	int unread = 0;
	for (int i = 0; i < talking; i++)
		unread += talks[i].unread;
	for (int i = 0; i < COMMUNITY_TABS; i++) {
		const bool on = i == ctab;
		char name[32];
		if (i == CT_ROOMS && unread)
			snprintf(name, sizeof name, "%s (%d)", community_tab_names[i], unread);
		else
			snprintf(name, sizeof name, "%s", community_tab_names[i]);
		const float w = ui_width(UI_BOLD, name) + 36;
		if (on) {
			const uint32_t back = STEAMY || STYLE == STYLE_PS5 ? WHITE : ACCENT;
			ui_round(x, a->y, w, 36, 18, back, back);
			centered(x + w / 2, a->y + 8, UI_BOLD, back == WHITE ? 0xFF0E141B : WHITE, 0, name);
		} else {
			centered(x + w / 2, a->y + 8, UI_BODY, DIM, 0, name);
		}
		x += w + 8;
	}
	// estado do chat à direita
	const int st = chat_state();
	const char *s = st == CHAT_ON ? chat_nick() : st == CHAT_CONNECTING ? "Conectando..." : st == CHAT_FAILED ? "Chat fora do ar" : "Chat desligado";
	const uint32_t dot = st == CHAT_ON ? GREEN : st == CHAT_CONNECTING ? YELLOW : st == CHAT_FAILED ? RED : fade(TEXT, 0.3f);
	const float sw = ui_width(UI_SMALL, s);
	ui_circle(a->x + a->w - sw - 22, a->y + 18, 10, dot);
	right_text(a->x + a->w, a->y + 9, UI_SMALL, DIM, s);
	if (has_pending) {
		char line[96];
		snprintf(line, sizeof line, "Convite de %s para a party: Y para entrar", pending.from);
		const float lw = ui_width(UI_SMALLB, line) + 32, lx = a->x + a->w - lw;
		ui_round(lx, a->y + 40, lw, 28, 14, YELLOW, YELLOW);
		centered(lx + lw / 2, a->y + 45, UI_SMALLB, 0xFF201800, 0, line);
	}
	return a->y + 52;
}

// O chat ainda não está ligado: explica e espera o A.
static void chat_gate(const Area *a, float y)
{
	const float w = 640, x = a->x + (a->w - w) / 2;
	soft_card(x, y + 30, w, 300);
	ui_icon(ICON_USER, x + w / 2 - 24, y + 56, 48, ACCENT);
	const int st = chat_state();
	const char *title = st == CHAT_CONNECTING ? "Entrando no chat..." : st == CHAT_FAILED ? "O chat não conectou" : "Chat da comunidade";
	centered(x + w / 2, y + 116, UI_HEAD, TEXT, w - 40, title);
	char text[300];
	if (st == CHAT_FAILED)
		snprintf(text, sizeof text, "%s. Aperte A para tentar de novo.", chat_error()[0] ? chat_error() : "Sem conexão");
	else if (st == CHAT_CONNECTING)
		snprintf(text, sizeof text, "Conectando a %s.", community_chat()->host);
	else
		snprintf(text, sizeof text, "O chat é público: qualquer pessoa com a Nossa Dash pode ler. Você aparece como %s. "
			"Não diga sua senha nem seu endereço. Aperte A para entrar.", my_name());
	paragraph(x + 40, y + 160, UI_BODY, DIM, w - 80, 26, text, true);
}

static void draw_servers(const Area *a, float y)
{
	const CommunityEntry *list;
	const int n = community_entries(&list);
	if (!n) {
		ui_text(a->x + 14, y + 8, UI_BODY, DIM, 0, community_busy() ? "Baixando a lista da comunidade..." : "A lista ainda não chegou. Confira a internet e aperte Y.");
		return;
	}
	int *sel = &csel[CT_SERVERS];
	if (*sel >= n)
		*sel = n - 1;
	const float lw = a->w * 0.4f, step = 62, bottom = a->bottom;
	const int seen = (int)((bottom - y) / step);
	const int first = *sel >= seen ? *sel - seen + 1 : 0;
	for (int i = first; i < n && i < first + seen; i++) {
		const float ry = y + (i - first) * step;
		uint32_t ink, dim;
		lit_row(a, a->x, ry, lw, step - 6, i == *sel, &ink, &dim);
		ui_text(a->x + 16, ry + 8, UI_BOLD, ink, lw - 32, list[i].name);
		ui_text(a->x + 16, ry + 32, UI_SMALL, dim, lw - 32, list[i].kind[0] ? list[i].kind : "Comunidade");
	}
	const CommunityEntry *e = &list[*sel];
	const float px = a->x + lw + 24, pw = a->w - lw - 24;
	soft_card(px, y, pw, bottom - y);
	ui_text(px + 28, y + 24, UI_TITLE, TEXT, pw - 56, e->name);
	float ty = y + 70;
	if (e->kind[0]) {
		ui_text(px + 28, ty, UI_SMALLB, ACCENT, pw - 56, e->kind);
		ty += 30;
	}
	if (e->about[0])
		ty += paragraph(px + 28, ty, UI_BODY, TEXT, pw - 56, 26, e->about, false) * 26 + 16;
	const char *labels[] = { "Jogos", "Site", "Discord" };
	const char *values[] = { e->games, e->site, e->discord };
	for (int i = 0; i < 3; i++) {
		if (!values[i][0])
			continue;
		ui_text(px + 28, ty, UI_TINY, DIM, 0, labels[i]);
		ty += 22;
		ty += paragraph(px + 28, ty, UI_BOLD, TEXT, pw - 56, 24, values[i], false) * 24 + 12;
	}
	if (e->site[0] || e->discord[0])
		ui_text(px + 28, bottom - 40, UI_SMALL, DIM, pw - 56, "Abra o endereço no celular ou no PC para entrar.");
}

static void draw_rooms(const Area *a, float y)
{
	if (!chat_ready()) {
		chat_gate(a, y);
		return;
	}
	RoomRow list[40];
	const int n = room_rows(list, 40);
	int *sel = &csel[CT_ROOMS];
	keep_room(list, n);
	const float step = 56;
	const int seen = (int)((a->bottom - y) / step);
	const int first = *sel >= seen ? *sel - seen + 1 : 0;
	for (int i = first; i < n && i < first + seen; i++) {
		const float ry = y + (i - first) * step;
		uint32_t ink, dim;
		lit_row(a, a->x, ry, a->w, step - 6, i == *sel, &ink, &dim);
		const bool talk = list[i].name[0] != '#', party = strstr(list[i].name, "-party-") != NULL;
		ui_icon(i == 0 ? ICON_HOME : talk ? ICON_USER : party ? ICON_STAR : ICON_PAD, a->x + 16, ry + 13, 24, i == *sel ? ink : ACCENT);
		ui_text(a->x + 56, ry + 14, UI_BOLD, ink, a->w - 300, list[i].label);
		char info[48];
		if (talk && !list[i].unread)
			info[0] = 0;
		else if (talk)
			snprintf(info, sizeof info, list[i].unread == 1 ? "%d mensagem nova" : "%d mensagens novas", list[i].unread);
		else if (list[i].people == 1)
			snprintf(info, sizeof info, "%s1 pessoa", list[i].inside ? "Você está aqui · " : "");
		else
			snprintf(info, sizeof info, "%s%d pessoas", list[i].inside ? "Você está aqui · " : "", list[i].people);
		right_text(a->x + a->w - 16, ry + 16, UI_SMALL, dim, info);
	}
	if (n <= 1)
		ui_text(a->x + 16, y + step + 10, UI_SMALL, DIM, a->w - 32, "Ninguém criou sala ainda. Aperte X para criar uma, ou Y para uma party fechada.");
}

static void draw_chat(const Area *a, float y)
{
	if (!chat_ready()) {
		chat_gate(a, y);
		return;
	}
	const float side = 280, mw = a->w - side - 20, bottom = a->bottom - 52;
	char label[96];
	room_label(croom, label, sizeof label);
	ui_text(a->x, y, UI_HEAD, TEXT, mw, label);
	y += 40;
	soft_card(a->x, y, mw, bottom - y);
	// mensagens de baixo para cima
	static ChatLine got[120];
	const int n = chat_lines(croom, got, 120);
	if (chat_scroll > n - 1)
		chat_scroll = n > 0 ? n - 1 : 0;
	ui_clip(a->x, y + 8, mw, bottom - y - 16);
	float by = bottom - 14;
	const float tw = mw - 40;
	for (int i = n - 1 - chat_scroll; i >= 0 && by > y; i--) {
		const ChatLine *l = &got[i];
		if (l->kind == CHAT_SAID) {
			const int lines = wrapped(0, 0, UI_BODY, 0, tw, 24, l->text, false);
			const float h = 22 + lines * 24 + 10;
			by -= h;
			ui_text(a->x + 20, by, UI_SMALLB, l->mine ? GREEN : ACCENT, tw, l->from);
			wrapped(a->x + 20, by + 22, UI_BODY, TEXT, tw, 24, l->text, true);
		} else {
			char text[CHAT_TEXT + CHAT_NICK + 4];
			if (l->kind == CHAT_ME)
				snprintf(text, sizeof text, "* %s %s", l->from, l->text);
			else
				snprintf(text, sizeof text, "%s%s%s", l->from, l->from[0] ? ": " : "", l->text);
			const int lines = wrapped(0, 0, UI_SMALL, 0, tw, 21, text, false);
			by -= lines * 21 + 10;
			wrapped(a->x + 20, by, UI_SMALL, DIM, tw, 21, text, true);
		}
	}
	ui_noclip();
	if (!n)
		centered(a->x + mw / 2, (y + bottom) / 2 - 10, UI_BODY, DIM, mw - 40, "Ninguém falou nada ainda. Aperte A para escrever.");
	if (chat_scroll)
		centered(a->x + mw / 2, bottom - 30, UI_SMALLB, ACCENT, 0, "Mensagens novas embaixo");
	// campo para escrever
	ui_round(a->x, bottom + 10, mw, 42, 21, fade(TEXT, 0.10f), fade(TEXT, 0.10f));
	ui_icon(ICON_KEYBOARD, a->x + 16, bottom + 19, 24, DIM);
	ui_text(a->x + 52, bottom + 21, UI_BODY, DIM, mw - 70, "Aperte A para escrever");

	// pessoas na sala
	const float sx = a->x + mw + 20;
	char people[PEOPLE_SEEN][CHAT_NICK];
	const int pn = croom[0] == '#' ? chat_people(croom, people, PEOPLE_SEEN) : 0;
	char head[32];
	snprintf(head, sizeof head, croom[0] == '#' ? "Na sala (%d)" : "Conversa", pn);
	ui_text(sx, y - 34, UI_SMALLB, DIM, side, head);
	soft_card(sx, y, side, a->bottom - y);
	if (people_sel >= pn)
		people_sel = pn ? pn - 1 : 0;
	const bool talking = voice_here() && voice_state() == VOICE_ON;
	VoicePerson voices[VOICE_PEERS];
	const int vn = talking ? voice_people(voices, VOICE_PEERS) : 0;
	const float step = 40;
	const int seen = (int)((a->bottom - y - 16) / step);
	const int first = people_sel >= seen ? people_sel - seen + 1 : 0;
	for (int i = first; i < pn && i < first + seen; i++) {
		const float ry = y + 8 + (i - first) * step;
		uint32_t ink, dim;
		lit_row(a, sx + 6, ry, side - 12, step - 4, people_focus && i == people_sel, &ink, &dim);
		const VoicePerson *v = voice_of(voices, vn, people[i]);
		if (v || (talking && !strcasecmp(people[i], chat_nick()))) {
			// verde: falando; cinza: na voz, calado; amarelo: ainda ligando
			const bool on = v ? v->speaking : voice_speaking(), closed = v ? v->muted : voice_muted() || !voice_headset();
			ui_icon(closed ? ICON_CLOSE : ICON_HEADPHONES, sx + side - 40, ry + 8, 20, on ? GREEN : v && !v->linked ? YELLOW : people_focus && i == people_sel ? ink : DIM);
		}
		const bool friend = chat_is_friend(people[i]);
		ui_icon(friend ? ICON_STAR_FULL : ICON_USER, sx + 18, ry + 8, 20, people_focus && i == people_sel ? ink : friend ? YELLOW : DIM);
		ui_text(sx + 48, ry + 9, UI_BODY, ink, side - 96, people[i]);
	}
	if (croom[0] != '#')
		paragraph(sx + 16, y + 16, UI_SMALL, DIM, side - 32, 21, "Só vocês dois veem estas mensagens.", false);
}

static void draw_friends(const Area *a, float y)
{
	ChatFriend list[48];
	const int n = chat_friends(list, 48);
	int *sel = &csel[CT_FRIENDS];
	if (*sel >= n)
		*sel = n ? n - 1 : 0;
	if (!n) {
		paragraph(a->x + 16, y + 10, UI_BODY, DIM, a->w - 32, 26,
			"Nenhum amigo ainda. Aperte Y para adicionar pelo nome, ou abra o menu de alguém no Chat (direita e A).", false);
		return;
	}
	const float step = 56;
	const int seen = (int)((a->bottom - y) / step);
	const int first = *sel >= seen ? *sel - seen + 1 : 0;
	for (int i = first; i < n && i < first + seen; i++) {
		const float ry = y + (i - first) * step;
		uint32_t ink, dim;
		lit_row(a, a->x, ry, a->w, step - 6, i == *sel, &ink, &dim);
		ui_circle(a->x + 28, ry + 25, 14, list[i].online ? GREEN : fade(TEXT, 0.25f));
		ui_text(a->x + 52, ry + 14, UI_BOLD, ink, a->w - 300, list[i].nick);
		right_text(a->x + a->w - 16, ry + 16, UI_SMALL, dim, !chat_ready() ? "Chat desligado" : list[i].online ? "Online" : "Offline");
	}
}

static void draw_community(void)
{
	const Area a = page("Comunidade", "Servidores, salas e chat da Nossa Dash", -1);
	const float y = community_tabs(&a) + (has_pending ? 24 : 8);
	if (ctab == CT_SERVERS)
		draw_servers(&a, y);
	else if (ctab == CT_ROOMS)
		draw_rooms(&a, y);
	else if (ctab == CT_CHAT)
		draw_chat(&a, y);
	else
		draw_friends(&a, y);

	const bool steam = STEAMY;
	if (ctab != CT_SERVERS && !chat_ready() && ctab != CT_FRIENDS)
		hints((const Hint[]){ { "LB RB", steam ? "ABAS" : "Abas" }, { "A", steam ? "ENTRAR NO CHAT" : "Entrar no chat" }, { "B", steam ? "VOLTAR" : "Voltar" } }, 3, NULL);
	else if (ctab == CT_SERVERS)
		hints((const Hint[]){ { "LB RB", steam ? "ABAS" : "Abas" }, { "Y", steam ? "ATUALIZAR" : "Atualizar" }, { "B", steam ? "VOLTAR" : "Voltar" } }, 3, NULL);
	else if (ctab == CT_ROOMS)
		hints((const Hint[]){ { "A", steam ? "ENTRAR" : "Entrar" }, { "X", steam ? "CRIAR SALA" : "Criar sala" }, { "Y", steam ? "PARTY" : "Party" },
			{ "B", steam ? "VOLTAR" : "Voltar" } }, 4, NULL);
	else if (ctab == CT_CHAT && people_focus)
		hints((const Hint[]){ { "A", steam ? "OPÇÕES" : "Opções" }, { "ESQUERDA", steam ? "MENSAGENS" : "Mensagens" }, { "B", steam ? "VOLTAR" : "Voltar" } }, 3, NULL);
	else if (ctab == CT_CHAT && voice_fits(croom))
		hints((const Hint[]){ { "A", steam ? "ESCREVER" : "Escrever" }, { "Y", steam ? "VOZ" : "Voz" }, { "X", steam ? "SAIR DA SALA" : "Sair da sala" },
			{ "DIREITA", steam ? "PESSOAS" : "Pessoas" }, { "B", steam ? "VOLTAR" : "Voltar" } }, 5, NULL);
	else if (ctab == CT_CHAT)
		hints((const Hint[]){ { "A", steam ? "ESCREVER" : "Escrever" }, { "X", steam ? "SAIR DA SALA" : "Sair da sala" }, { "DIREITA", steam ? "PESSOAS" : "Pessoas" },
			{ "B", steam ? "VOLTAR" : "Voltar" } }, 4, NULL);
	else
		hints((const Hint[]){ { "A", steam ? "OPÇÕES" : "Opções" }, { "X", steam ? "TIRAR" : "Tirar" }, { "Y", steam ? "ADICIONAR" : "Adicionar" },
			{ "B", steam ? "VOLTAR" : "Voltar" } }, 4, NULL);
}

// ---- entrada ----

static void shop_search(const char *text); // main.c, junto da loja

static int left_to = HOME; // para onde o B sai da Comunidade, guardado enquanto um painel usa under

// Teclado ou menu de uma pessoa por cima da Comunidade.
static void open_over(int panel)
{
	left_to = under;
	under = view;
	open_panel(panel);
}

// O painel fechou: under volta a ser a tela de onde se veio, senão o B abriria a própria Comunidade.
static void panel_closed(void)
{
	if (under == COMMUNITY)
		under = left_to;
}

static void open_keyboard(int purpose, const char *title, size_t max)
{
	keys_for = purpose;
	keys_title = title;
	key_open("");
	typed_max = max < sizeof typed ? max : sizeof typed - 1;
	open_over(KEYS);
}

// "Futebol do Zé!" vira "futebol-do-ze"
static void slug(const char *name, char *out, size_t size)
{
	size_t n = 0;
	for (const unsigned char *c = (const unsigned char *)name; *c && n + 1 < size && n < 24; c++) {
		unsigned char k = *c;
		if (k == 0xC3 && c[1]) { // letras acentuadas do português, em UTF-8
			const unsigned char low = (unsigned char)(c[1] | 0x20);
			k = low >= 0xA0 && low <= 0xA5 ? 'a' : low == 0xA7 ? 'c' : low >= 0xA8 && low <= 0xAB ? 'e' : low >= 0xAC && low <= 0xAF ? 'i'
				: low >= 0xB2 && low <= 0xB6 ? 'o' : low >= 0xB9 && low <= 0xBC ? 'u' : '-';
			c++;
		}
		if (isalnum(k))
			out[n++] = (char)tolower(k);
		else if (n && out[n - 1] != '-')
			out[n++] = '-';
	}
	while (n && out[n - 1] == '-')
		n--;
	out[n] = 0;
}

static void random_text(char *out, int n)
{
	static const char digits[] = "abcdefghijkmnpqrstuvwxyz23456789";
	for (int i = 0; i < n; i++)
		out[i] = digits[(unsigned)rand() % (sizeof digits - 1)];
	out[n] = 0;
}

static void make_party(void)
{
	char id[8];
	random_text(id, 6);
	snprintf(party_room, sizeof party_room, "%s-party-%s", community_chat()->lobby, id);
	random_text(party_key, 10);
	chat_party(party_room, party_key);
	open_room(party_room);
	toast("Party criada. Convide pelo menu de alguém ou em Amigos");
}

// O teclado fechou com START.
static void keys_done(void)
{
	size_t n = strlen(typed);
	while (n && typed[n - 1] == ' ')
		typed[--n] = 0;
	const char *text = typed + strspn(typed, " ");
	if (keys_for == KEYS_CHAT && text[0]) {
		chat_say(croom, text);
		chat_scroll = 0;
	} else if (keys_for == KEYS_ROOM && text[0]) {
		char name[32], room[CHAT_NAME];
		slug(text, name, sizeof name);
		if (!name[0]) {
			toast("Use letras ou números no nome da sala");
			return;
		}
		snprintf(room, sizeof room, "%s-%s", community_chat()->lobby, name);
		chat_join(room, NULL);
		chat_topic(room, text);
		open_room(room);
	} else if (keys_for == KEYS_FRIEND && text[0]) {
		char nick[CHAT_NICK];
		snprintf(nick, sizeof nick, "%.*s", (int)strcspn(text, " "), text);
		chat_friend(nick, true);
		toast("Amigo adicionado");
	} else if (keys_for == KEYS_SHOP) {
		shop_search(text);
	}
}

static void person_menu(const char *who)
{
	snprintf(person, sizeof person, "%s", who);
	open_over(PERSON);
}

// Amigo fora do chat: o convite não chegaria. O aviso de online demora um pouco, então quem está na sala aberta conta.
static bool friend_away(const char *who)
{
	char people[PEOPLE_SEEN][CHAT_NICK];
	const int pn = chat_people(croom, people, PEOPLE_SEEN);
	for (int i = 0; i < pn; i++)
		if (!strcasecmp(people[i], who))
			return false;
	ChatFriend list[48];
	const int n = chat_friends(list, 48);
	for (int i = 0; i < n; i++)
		if (!strcasecmp(list[i].nick, who))
			return !list[i].online;
	return false;
}

static void person_choice(int item)
{
	if (item == 0) {
		open_room(person);
	} else if (item == 1) {
		const bool friend = chat_is_friend(person);
		chat_friend(person, !friend);
		toast(friend ? "Saiu dos amigos" : "Agora é seu amigo");
	} else if (item == 2 && friend_away(person)) {
		char line[96];
		snprintf(line, sizeof line, "%s não está no chat agora", person);
		toast(line);
	} else if (item == 2) {
		if (!party_room[0])
			make_party();
		chat_invite(person, party_room, party_key);
		toast("Convite mandado");
	} else if (item == 3) {
		const bool blocked = chat_is_blocked(person);
		chat_block(person, !blocked);
		toast(blocked ? "Desbloqueado" : "Bloqueado: você não vê mais as mensagens");
	}
}

static void person_names(const char *names[PERSON_ITEMS])
{
	names[0] = "Mandar mensagem";
	names[1] = chat_is_friend(person) ? "Tirar dos amigos" : "Adicionar aos amigos";
	names[2] = party_room[0] ? "Convidar para a party" : "Criar party e convidar";
	names[3] = chat_is_blocked(person) ? "Desbloquear" : "Bloquear";
	names[4] = "Cancelar";
}

static void input_community(uint16_t pressed, int dx, int dy)
{
	if (pressed & INPUT_GAMEPAD_LEFT_SHOULDER) {
		ctab = (ctab + COMMUNITY_TABS - 1) % COMMUNITY_TABS;
		people_focus = false;
	}
	if (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER) {
		ctab = (ctab + 1) % COMMUNITY_TABS;
		people_focus = false;
	}
	if ((pressed & INPUT_GAMEPAD_Y) && has_pending && chat_ready()) {
		has_pending = false;
		chat_join(pending.room, pending.key);
		snprintf(party_room, sizeof party_room, "%s", pending.room);
		snprintf(party_key, sizeof party_key, "%s", pending.key);
		open_room(pending.room);
		return;
	}
	if (pressed & INPUT_GAMEPAD_B) {
		if (people_focus)
			people_focus = false;
		else
			view = under;
		return;
	}
	int *sel = &csel[ctab];
	if (ctab == CT_SERVERS) {
		const CommunityEntry *list;
		const int n = community_entries(&list);
		if (dy && *sel + dy >= 0 && *sel + dy < n)
			*sel += dy;
		if (pressed & INPUT_GAMEPAD_Y)
			community_load();
		return;
	}
	if (ctab != CT_FRIENDS && !chat_ready()) {
		if ((pressed & INPUT_GAMEPAD_A) && chat_state() != CHAT_CONNECTING) {
			if (!chat_auto) {
				chat_auto = true;
				save_data();
			}
			chat_connect();
		}
		return;
	}
	if (ctab == CT_ROOMS) {
		RoomRow list[40];
		const int n = room_rows(list, 40);
		keep_room(list, n);
		if (dy && *sel + dy >= 0 && *sel + dy < n) {
			*sel += dy;
			snprintf(room_at, sizeof room_at, "%s", list[*sel].name);
		}
		if ((pressed & INPUT_GAMEPAD_A) && *sel < n) {
			if (!list[*sel].inside)
				chat_join(list[*sel].name, NULL);
			open_room(list[*sel].name);
		}
		if (pressed & INPUT_GAMEPAD_X)
			open_keyboard(KEYS_ROOM, "Nome da sala", 40);
		if (pressed & INPUT_GAMEPAD_Y)
			make_party();
	} else if (ctab == CT_CHAT) {
		char people[PEOPLE_SEEN][CHAT_NICK];
		const int pn = croom[0] == '#' ? chat_people(croom, people, PEOPLE_SEEN) : 0;
		if (dx > 0 && pn)
			people_focus = true;
		if (dx < 0)
			people_focus = false;
		if (people_focus) {
			if (dy && people_sel + dy >= 0 && people_sel + dy < pn)
				people_sel += dy;
			if ((pressed & INPUT_GAMEPAD_A) && people_sel < pn) {
				if (!strcasecmp(people[people_sel], chat_nick()))
					toast("Esse é você");
				else
					person_menu(people[people_sel]);
			}
			return;
		}
		if (dy < 0)
			chat_scroll++;
		if (dy > 0 && chat_scroll > 0)
			chat_scroll--;
		if (pressed & INPUT_GAMEPAD_A)
			open_keyboard(KEYS_CHAT, croom[0] == '#' ? "Mensagem para a sala" : "Mensagem", 240);
		if ((pressed & INPUT_GAMEPAD_Y) && voice_fits(croom)) {
			if (!voice_here())
				toast("Na voz, os outros podem ver o endereço da sua internet");
			open_over(VOICE_MENU);
		}
		if ((pressed & INPUT_GAMEPAD_X) && strcasecmp(croom, community_chat()->lobby)) {
			if (voice_here())
				voice_leave();
			if (croom[0] == '#')
				chat_part(croom);
			if (!strcasecmp(croom, party_room))
				party_room[0] = 0;
			open_room(community_chat()->lobby);
		}
	} else {
		ChatFriend list[48];
		const int n = chat_friends(list, 48);
		if (dy && *sel + dy >= 0 && *sel + dy < n)
			*sel += dy;
		if (pressed & INPUT_GAMEPAD_Y)
			open_keyboard(KEYS_FRIEND, "Nome do amigo no chat", 15);
		if (*sel >= n)
			return;
		if (pressed & INPUT_GAMEPAD_X) {
			chat_friend(list[*sel].nick, false);
			toast("Saiu dos amigos");
		}
		if ((pressed & INPUT_GAMEPAD_A) && chat_ready())
			person_menu(list[*sel].nick);
		else if (pressed & INPUT_GAMEPAD_A)
			toast("Entre no chat primeiro, nas abas Salas ou Chat");
	}
}
