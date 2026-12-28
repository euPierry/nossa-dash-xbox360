// Pacotes da loja: baixa do GitHub gravando no HD aos poucos, confere o SHA-256, abre o zip numa pasta e anota o que pôs
// lá, para remover só isso depois. Não sabe o que há dentro: serve para ports, temas e o que vier. Um por vez.
#ifndef PACKAGE_H
#define PACKAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { PACKAGE_IDLE, PACKAGE_LOADING, PACKAGE_OPENING, PACKAGE_READY, PACKAGE_REMOVING, PACKAGE_REMOVED, PACKAGE_FAILED, PACKAGE_CANCELLED };

typedef struct {
	char url[256];    // no GitHub; terminado em .zip é aberto, o resto é gravado como veio
	char sha256[65];
	uint32_t size;      // do arquivo baixado
	uint32_t open_size; // depois de aberto, para conferir o espaço antes de baixar; 0 se não sabe
	char title[32]; // nome para mostrar, no lugar do nome da pasta
	char version[24];
	char folder[160];  // onde instalar, "hdd:\\Games\\Balatro360"; se o zip tem uma pasta só na raiz, ela é trocada por esta
	char inside[64];   // só esta pasta do zip é instalada, contando de dentro da pasta única; vazio: tudo
	char file[43];     // nome do arquivo que não é zip
	char make[64];     // pastas a mais que devem existir, separadas por |
	struct {
		char from[128], to[43];
	} extra[2]; // arquivos já no console a copiar para a pasta, se ela ainda não tiver um com esse nome
} Package;

bool package_install(const Package *package); // em segundo plano; false se já há um em andamento
void package_cancel(void);
int package_state(void);
bool package_busy(void);
float package_progress(void);     // 0 a 1
const char *package_error(void);  // por que falhou, já para mostrar
bool package_try_again(void);     // falhou pela internet: outra tentativa pode dar certo
void package_seen(void);          // volta para PACKAGE_IDLE quando a tela já contou como terminou

// O que há na pasta. Leem só o caderno (instalado.txt): rápidos, mas não para todo quadro.
enum { PACKAGE_NONE, PACKAGE_BROKEN, PACKAGE_HERE }; // BROKEN: a instalação parou no meio
int package_look(const char *folder, char *version, size_t size);
// Tira o que foi instalado e as pastas que ficarem vazias, em segundo plano. O que a pessoa copiou fica.
bool package_remove(const char *folder);
bool package_left_over(void); // depois de PACKAGE_REMOVED: ficou algo da pessoa na pasta
// O nome guardado na instalação; false se a pasta não veio da loja.
bool package_title(const char *folder, char *out, size_t size);
// O arquivo foi posto pela instalação? name é relativo à pasta.
bool package_owns(const char *folder, const char *name);

#endif
