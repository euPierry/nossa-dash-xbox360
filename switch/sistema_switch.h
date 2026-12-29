#ifndef SISTEMA_SWITCH_H
#define SISTEMA_SWITCH_H
#include <stdbool.h>
#include <switch.h>

// Para as tarefas em segundo plano e espera cada thread terminar. Chamar antes de sair.
void porte_encerra(void);
// Uma frase para a pessoa, mostrada no próximo quadro.
void porte_avisa(const char *text);
// Chamar a cada quadro.
void porte_acordado(void);

// casa_switch.c: a dash no lugar do menu HOME
bool casa_ativa(void);
void casa_partida(PadState *pad);
void casa_quadro(void);
void casa_jogo(u64 id);
void casa_homebrew(void);
bool casa_energia(bool restart);
#endif
