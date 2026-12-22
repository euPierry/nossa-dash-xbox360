// Atualização pela internet: lê atualizar.txt da versão mais nova no GitHub, baixa a dash.xex, confere e troca.
#ifndef UPDATE_H
#define UPDATE_H

#include <stdbool.h>

enum { UPDATE_IDLE, UPDATE_CHECKING, UPDATE_NONE, UPDATE_FOUND, UPDATE_LOADING, UPDATE_READY, UPDATE_FAILED };

void update_check(const char *running); // running: a versão desta dash, "0.2"
void update_install(void);              // só depois de UPDATE_FOUND

int update_state(void);
const char *update_version(void); // a versão achada
const char *update_error(void);   // por que falhou, já para mostrar
float update_progress(void);      // 0 a 1
const char *update_program(void); // o arquivo desta dash, para abrir de novo quando estiver pronta

#endif
