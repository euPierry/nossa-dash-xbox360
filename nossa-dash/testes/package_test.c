// Testa package.c no PC, com pacotes feitos na hora por pacotes.py. uso: package_test <pasta de trabalho>
// Um servidor de mentira entrega os arquivos de <pasta>/rede em pedaços de tamanhos variados.
#include "../package.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "../system.h"
#include "../update.h"
#include "../work.h"

static const char *base;
static float free_gb = 50;
static int cut_at = -1, cancel_at = -1;
volatile bool work_stop;

const char *casa(const char *path)
{
	static _Thread_local char out[2][600];
	static _Thread_local int turn;
	char *o = out[turn ^= 1];
	int n = snprintf(o, 600, "%s/", base);
	for (; *path && n < 599; path++)
		if (*path != ':')
			o[n++] = *path == '\\' ? '/' : *path;
	o[n] = 0;
	return o;
}
#undef rename
#undef stat
int casa_rename(const char *a, const char *b) { return rename(casa(a), casa(b)); }
int casa_stat(const char *path, struct stat *st) { return stat(casa(path), st); }

bool work_begin(void) { return !work_stop; }
void work_end(void) {}
bool work_closing(void) { return work_stop; }
void xsdk_log_write(const char *format, ...) { (void)format; }
bool system_space(const char *root, float *f, float *t) { (void)root; *f = free_gb; *t = 100; return true; }
const char *update_why(int r) { return r == -4 ? "sumiu" : "rede"; }

int update_stream(const char *address, uint32_t size, UpdateSink put, void *context, const volatile bool *stop)
{
	char path[300];
	snprintf(path, sizeof path, "rede\\%s", strrchr(address, '/') + 1);
	FILE *f = fopen(path, "rb");
	if (!f)
		return -4;
	uint8_t part[16384];
	int sent = 0;
	size_t n;
	while ((n = fread(part, 1, 1 + (size_t)rand() % sizeof part, f)) > 0) {
		if (cut_at >= 0 && sent >= cut_at)
			break;
		if (cancel_at >= 0 && sent >= cancel_at)
			package_cancel();
		if (*stop || !put(context, part, n))
			break;
		sent += (int)n;
	}
	fclose(f);
	return sent == (int)size ? sent : -1;
}

static int wait(void)
{
	while (package_busy()) {
		const float now = package_progress();
		assert(now >= 0 && now <= 1.0001f);
		nanosleep(&(struct timespec){ .tv_nsec = 1000000 }, NULL);
	}
	return package_state();
}

static bool is(const char *path, const char *text)
{
	char data[256] = "";
	FILE *f = fopen(path, "rb");
	if (!f)
		return text == NULL;
	data[fread(data, 1, sizeof data - 1, f)] = 0;
	fclose(f);
	return text && !strcmp(data, text);
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");
	assert(f);
	fputs(text, f);
	fclose(f);
}

static Package next(FILE *list)
{
	Package p = { 0 };
	char name[64];
	assert(fscanf(list, "%63s %u %64s", name, &p.size, p.sha256) == 3);
	snprintf(p.url, sizeof p.url, "https://github.com/x/%s", name);
	snprintf(p.version, sizeof p.version, "1");
	snprintf(p.folder, sizeof p.folder, "hdd:\\Games\\%.*s", (int)strcspn(name, "."), name);
	return p;
}

#define DIR_OF(p, rest) (snprintf(at, sizeof at, "%s\\%s", (p).folder, rest), at)

int main(int argc, char **argv)
{
	assert(argc == 2);
	base = argv[1];
	char at[300], version[24];
	srand(7);
	FILE *list = fopen("lista.txt", "rb");
	assert(list);

	// zip com uma pasta de fora, subpastas, pasta vazia, \ nos nomes e arquivo vazio
	Package p = next(list);
	snprintf(p.make, sizeof p.make, "roms|games");
	put("game:\\capa.jpg", "capa");
	snprintf(p.extra[0].from, sizeof p.extra[0].from, "game:\\capa.jpg");
	snprintf(p.extra[0].to, sizeof p.extra[0].to, "cover.jpg");
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_NONE);
	assert(package_install(&p) && !package_install(&p) && wait() == PACKAGE_READY);
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_HERE && !strcmp(version, "1"));
	assert(is(DIR_OF(p, "default.xex"), "XEX2 um") && is(DIR_OF(p, "a\\b\\c.txt"), "fundo") && is(DIR_OF(p, "vazio.txt"), ""));
	assert(is(DIR_OF(p, "cover.jpg"), "capa") && is("hdd:\\baixando.tmp", NULL));
	struct stat st;
	assert(casa_stat(DIR_OF(p, "roms"), &st) == 0 && casa_stat(DIR_OF(p, "Mods"), &st) == 0 && casa_stat(DIR_OF(p, "grande.bin"), &st) == 0);
	assert(st.st_size == 3000000);
	assert(package_owns(p.folder, "default.xex") && !package_owns(p.folder, "Jogo.exe"));

	// versão nova por cima: o que saiu do pacote sai do HD, o arquivo da pessoa fica
	put(DIR_OF(p, "Jogo.exe"), "da pessoa");
	put(DIR_OF(p, "roms\\x.z64"), "da pessoa");
	Package p2 = next(list);
	memcpy(p2.folder, p.folder, sizeof p.folder);
	snprintf(p2.version, sizeof p2.version, "2");
	assert(package_install(&p2) && wait() == PACKAGE_READY);
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_HERE && !strcmp(version, "2"));
	assert(is(DIR_OF(p, "default.xex"), "XEX2 dois") && is(DIR_OF(p, "a\\b\\c.txt"), NULL) && is(DIR_OF(p, "Jogo.exe"), "da pessoa"));

	// remover: só o que a loja pôs
	assert(package_remove(p.folder) && wait() == PACKAGE_REMOVED && package_left_over());
	assert(is(DIR_OF(p, "default.xex"), NULL) && is(DIR_OF(p, "Jogo.exe"), "da pessoa") && is(DIR_OF(p, "roms\\x.z64"), "da pessoa"));
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_NONE);

	// sem pasta de fora, sem compressão; ao remover some tudo
	p = next(list);
	assert(package_install(&p) && wait() == PACKAGE_READY && is(DIR_OF(p, "jogo.xex"), "XEX2 solto"));
	assert(package_remove(p.folder) && wait() == PACKAGE_REMOVED && !package_left_over() && casa_stat(p.folder, &st) != 0);
	mkdir(p.folder, 0777);

	// luz que caiu no meio: a pasta fica marcada, e instalar de novo resolve
	put("hdd:\\Games\\Solto\\instalado.txt", "versao 1\ninstalando\narquivo sobra.txt\n");
	put("hdd:\\Games\\Solto\\sobra.txt", "meio");
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_BROKEN);
	assert(package_install(&p) && wait() == PACKAGE_READY && is(DIR_OF(p, "sobra.txt"), NULL));
	assert(package_look(p.folder, version, sizeof version) == PACKAGE_HERE);

	// arquivo que não é zip
	p = next(list);
	snprintf(p.file, sizeof p.file, "default.xex");
	assert(package_install(&p) && wait() == PACKAGE_READY && is(DIR_OF(p, "default.xex"), "XEX2 sozinho"));
	assert(package_remove(p.folder) && wait() == PACKAGE_REMOVED && casa_stat(p.folder, &st) != 0);

	// só uma pasta do pacote: o que está fora dela não vai para o HD, e pasta que não existe não instala nada
	p = next(list);
	snprintf(p.inside, sizeof p.inside, "apps\\jogo");
	assert(package_install(&p) && wait() == PACKAGE_READY && is(DIR_OF(p, "default.xex"), "XEX2 dentro") && is(DIR_OF(p, "dados\\a.txt"), "dado"));
	assert(is(DIR_OF(p, "lllllllllllllllllllllllllllllllllllllllllll.txt"), NULL)); // documento de nome longo: fica fora
	assert(is(DIR_OF(p, "LEIA.txt"), NULL) && is(DIR_OF(p, "apps\\jogo2\\x.txt"), NULL));
	assert(package_remove(p.folder) && wait() == PACKAGE_REMOVED && casa_stat(p.folder, &st) != 0);
	snprintf(p.inside, sizeof p.inside, "apps\\jog");
	assert(package_install(&p) && wait() == PACKAGE_FAILED && casa_stat(p.folder, &st) != 0);

	// cancelar, rede que cai, conferência errada, disco cheio: nada fica
	Package big = next(list);
	cancel_at = 100000;
	assert(package_install(&big) && wait() == PACKAGE_CANCELLED && casa_stat(big.folder, &st) != 0);
	cancel_at = -1;
	cut_at = 100000;
	assert(package_install(&big) && wait() == PACKAGE_FAILED && casa_stat(big.folder, &st) != 0);
	cut_at = -1;
	Package wrong = big;
	wrong.sha256[0] = wrong.sha256[0] == '0' ? '1' : '0';
	assert(package_install(&wrong) && wait() == PACKAGE_FAILED && casa_stat(big.folder, &st) != 0);
	free_gb = 0.001f;
	assert(package_install(&big) && wait() == PACKAGE_FAILED && casa_stat(big.folder, &st) != 0);
	free_gb = 50;
	Package outside = big;
	snprintf(outside.folder, sizeof outside.folder, "hdd:\\Games\\..\\x");
	assert(package_install(&outside) && wait() == PACKAGE_FAILED);
	assert(is("hdd:\\baixando.tmp", NULL));

	// pacotes ruins: ../, nome longo, letra proibida, senha, dados trocados, cortado, tamanho mentido
	int bad = 0;
	while (fscanf(list, " %n", &(int){ 0 }) != EOF && !feof(list)) {
		p = next(list);
		assert(package_install(&p));
		const int end = wait();
		if (end != PACKAGE_FAILED || casa_stat(p.folder, &st) == 0) {
			fprintf(stderr, "passou o que não devia: %s\n", p.url);
			return 1;
		}
		bad++;
	}
	assert(is("escapou.txt", NULL) && is("hdd:\\escapou.txt", NULL) && is("hdd:\\Games\\escapou.txt", NULL));
	fclose(list);
	printf("tudo certo, %d pacotes ruins recusados\n", bad);
	return 0;
}
