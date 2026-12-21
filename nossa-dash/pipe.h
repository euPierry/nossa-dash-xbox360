// Lê numa thread e grava em outra, ao mesmo tempo: nenhum lado fica parado esperando o outro.
#ifndef PIPE_H
#define PIPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Devolve os bytes lidos, 0 no fim, negativo em erro.
typedef int (*PipeRead)(void *context, uint8_t *to, size_t room);
typedef bool (*PipeWrite)(void *context, const uint8_t *from, size_t size);

// true se leu até o fim e gravou tudo; para cedo se *stop virar true (stop pode ser NULL).
bool pipe_copy(PipeRead read, void *from, PipeWrite write, void *to, const volatile bool *stop);

#endif
