// Atualização pela internet: lê atualizar.txt da versão mais nova no GitHub, baixa a dash.xex, confere e troca.
#ifndef UPDATE_H
#define UPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { UPDATE_IDLE, UPDATE_CHECKING, UPDATE_NONE, UPDATE_FOUND, UPDATE_LOADING, UPDATE_READY, UPDATE_FAILED };

void update_check(const char *running); // running: a versão desta dash, "0.3"
void update_install(void);              // só depois de UPDATE_FOUND

int update_state(void);
const char *update_version(void); // a versão achada
const char *update_error(void);   // por que falhou, já para mostrar
float update_progress(void);      // 0 a 1
void update_watch(const char *running); // procura sem ninguém pedir: se falhar, volta a UPDATE_IDLE calada
void update_cancel(void);               // desiste do download; o estado volta a UPDATE_FOUND
bool update_cancelling(void);
// Se a luz caiu bem na troca e a pessoa abriu a dash-anterior.xex, põe a dash.xex de volta.
void update_repair(void);
const char *update_program(void); // o arquivo desta dash, para abrir de novo quando estiver pronta

// Baixa um arquivo do GitHub (só github.com e githubusercontent.com) por HTTPS. Bloqueia: chame numa thread.
// Devolve quantos bytes vieram, ou -1.
int update_get(const char *address, uint8_t *to, size_t room);

#endif
