// Tarefas em segundo plano que mexem em arquivos. Abrir um jogo no meio de uma leitura do HD pode travar o console em
// tela preta: antes de sair, a dash pede para todas pararem e espera.
#ifndef WORK_H
#define WORK_H

#include <stdbool.h>

bool work_begin(void); // false: a dash está saindo, não comece
void work_end(void);
bool work_closing(void); // para olhar no meio de uma tarefa longa
extern volatile bool work_stop; // o mesmo, para quem recebe um ponteiro

bool work_quiet(int wait_ms); // manda parar e espera; false se alguma não parou a tempo
void work_resume(void);       // o programa não abriu: pode voltar a trabalhar

// Para funções com várias saídas: WORK_SCOPE(ok); if (!ok) return; A tarefa termina sozinha no fim do bloco.
static inline void work_leave(const bool *held)
{
	if (*held)
		work_end();
}
#define WORK_SCOPE(name) const bool name __attribute__((cleanup(work_leave))) = work_begin()

#endif
