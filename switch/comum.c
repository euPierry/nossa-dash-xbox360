// O que é igual no Switch e no PC: caminhos, textos e system.h.
#include "caminho.h"
// aqui são as funções de verdade
#undef stat
#undef rename
#undef statvfs
#include "porte.h"
#include "../nossa-dash/system.h"

#include <strings.h>

extern const char *const porte_raiz; // onde fica o cartão SD: "sdmc:" ou a pasta do teste

// "game:" é a pasta da dash no cartão, "hdd:" o cartão inteiro e "nx:" os jogos instalados. Cada thread tem o seu texto.
const char *porte_caminho(const char *path)
{
	static const struct {
		const char *name, *folder;
	} drives[] = { { "game:", "/nossa-dash" }, { "hdd:", "" }, { "nx:", "/nossa-dash/jogos" } };
	static _Thread_local char out[2][600];
	static _Thread_local int turn;
	for (size_t i = 0; i < sizeof drives / sizeof drives[0]; i++) {
		const size_t n = strlen(drives[i].name);
		if (strncasecmp(path, drives[i].name, n))
			continue;
		char *o = out[turn ^= 1];
		snprintf(o, sizeof out[0], "%s%s/%s", porte_raiz, drives[i].folder, path + n + (path[n] == '\\'));
		for (char *c = o; *c; c++)
			if (*c == '\\')
				*c = '/';
		// a barra no fim só fica na raiz
		size_t size = strlen(o);
		if (size > strlen(porte_raiz) + 1 && o[size - 1] == '/')
			o[size - 1] = 0;
		return o;
	}
	return path; // unidade que não existe aqui, como "dvd:": não abre
}

int porte_stat(const char *path, struct stat *st) { return stat(porte_caminho(path), st); }
int porte_rename(const char *from, const char *to)
{
#ifdef __SWITCH__
	// aqui rename não passa por cima de um arquivo que já existe
	struct stat st;
	if (porte_stat(from, &st) == 0 && porte_stat(to, &st) == 0)
		remove(to);
#endif
	return rename(porte_caminho(from), porte_caminho(to));
}
uint32_t XamContentOpenFile(uint32_t user, const char *root, const char *path, uint32_t flags, uint32_t a, uint32_t b, uint32_t *c)
{
	(void)user, (void)root, (void)path, (void)flags, (void)a, (void)b, (void)c;
	return ERROR_NOT_FOUND;
}

const char *porte_texto(const char *s)
{
	static const char *const texts[][2] = {
		{ "LB RB", "L R" }, { "LB", "L" }, { "RB", "R" }, { "START", "+" }, { "BACK", "-" },
		{ "HD do Xbox", "Cartão SD" }, { "HD DO XBOX", "CARTÃO SD" }, { "HD", "SD" }, { "HD LIVRE", "SD LIVRE" },
		{ "Sem leitura do HD", "Sem leitura do cartão" }, { "Olhando o HD...", "Olhando o cartão..." }, { "Já no seu Xbox", "Já no seu Switch" },
		{ "Copie os jogos para Hdd1\\Games, cada um na sua pasta, e aperte Y.", "Os jogos instalados no console aparecem aqui." },
		{ "Copie os jogos para Hdd1\\Games, cada um na sua pasta, e aperte A.", "Os jogos instalados no console aparecem aqui." },
		{ "Copie o jogo para o HD para poder editar", "Este item não pode ser editado" },
		{ "Endereço do Xbox", "Endereço do Switch" }, { "Controle do Xbox 360", "Controle" },
		{ "O que há no HD e no pendrive", "O que há no cartão SD" }, { "Ver as pastas do HD e do pendrive", "Ver as pastas do cartão SD" },
		{ "Escolha o HD ou o pendrive", "Escolha o cartão SD" }, { "Uma imagem JPG ou PNG do HD ou do pendrive", "Uma imagem JPG ou PNG do cartão SD" },
		{ "Nenhum perfil neste Xbox", "Os perfis do Switch ainda não aparecem aqui" },
		{ "Abrir ao ligar o Xbox?", "Abrir ao ligar o Switch?" }, { "O Xbox entra direto na Nossa Dash", "A Nossa Dash entra no lugar do menu HOME" },
		{ "Copie jogos do PC pela rede, porta 2121", "Mexa no cartão SD pelo PC, porta 2121" },
		{ "Falta o arquivo ftp.cfg na pasta da dash", "O arquivo ftp.cfg da pasta nossa-dash não serve: apague e abra de novo" },
		{ "No PC, abra um programa de FTP, digite o endereço do Xbox e use a porta 2121.",
			"No PC, abra um programa de FTP e use este endereço, a porta 2121, o usuário e a senha." },
		{ "Tela da Microsoft", "Menu da Nintendo" }, { "Ou segure RB ao ligar", "Reinicia no menu original. Ou segure L ao ligar" },
		{ "Abre as configurações de rede da Microsoft", "Reinicia no menu original, onde ficam as redes" },
		{ "Não abriu. Reinicie o console segurando RB.", "" }, { "Não desligue o Xbox", "Não desligue o Switch" },
		{ "Atualizada. Desligue e ligue o Xbox para usar", "Atualizada. Abra a dash de novo para usar" },
		{ "Faltou memória. Reinicie o Xbox e tente de novo.", "Faltou memória. Reinicie o Switch e tente de novo." },
		{ "Quando ligado, o Xbox abre direto na Nossa Dash. O arquivo original fica guardado e pode voltar a qualquer hora.",
			"Quando ligado, a Nossa Dash abre no lugar do menu HOME. O menu original fica guardado e pode voltar a qualquer hora." },
		{ "Em poucos passos o seu Xbox 360 fica com a sua cara. Tudo pode ser mudado depois em Configurações.",
			"Em poucos passos o seu Switch fica com a sua cara. Tudo pode ser mudado depois em Configurações." },
		{ "Com internet, a dash busca a capa, o fundo e os prints de cada jogo que está no HD.", "As capas vêm dos próprios jogos instalados no console." },
		{ "Ligado, o console entra direto aqui. Segurando RB ao ligar, ele abre a tela da Microsoft.", "Ligado, a dash entra no lugar do menu HOME. Segurando L ao ligar, o menu original volta." },
		{ "Coloque os jogos em Hdd1\\Games, cada um na sua pasta. Aperte START para abrir o menu quando quiser.",
			"Os jogos instalados aparecem sozinhos. Aperte + para abrir o menu quando quiser." },
		{ "Não desligue o Xbox. A dash abre de novo no fim.", "Não desligue o Switch. A dash abre de novo no fim." },
	};
	for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++)
		if (s[0] == texts[i][0][0] && !strcmp(s, texts[i][0]))
			return texts[i][1];
	return s;
}

// ---- system.h ----

void system_log_memory(const char *when) { (void)when; }
uint32_t system_load_plugin(const char *path) { (void)path; return 0xFFFFFFFF; }

bool system_space(const char *root, float *free_gb, float *total_gb)
{
	struct statvfs disk;
	if (statvfs(porte_caminho(root), &disk) != 0)
		return false;
	*free_gb = (float)((double)disk.f_bavail * (double)disk.f_frsize / 1e9);
	*total_gb = (float)((double)disk.f_blocks * (double)disk.f_frsize / 1e9);
	return true;
}

bool system_drive_opens(const char *name, const char *device)
{
	(void)device;
	return !strcmp(name, "hdd:");
}

void system_stats(SystemStats *stats)
{
	*stats = (SystemStats){ 0 };
	if (!system_space("hdd:\\", &stats->disk_free_gb, &stats->disk_total_gb))
		stats->disk_free_gb = -1;
}
