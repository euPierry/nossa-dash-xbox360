// O salto de um programa para outro: os dois processadores saem da memória principal, copiam o novo programa e entram nele.
#pragma once
#include <stdint.h>

typedef struct {
	uint32_t from, to, bytes; // múltiplos de 4
} Move;

enum { MOVES = 5 };
typedef struct {
	uint32_t entry9, entry7;
	Move seven;        // o ARM7 mesmo copia: quando o destino é a memória que só ele enxerga
	Move moves[MOVES]; // o ARM9 copia, nesta ordem, já fora da memória principal
	const uint32_t *stub9, *stub7;
	uint32_t stub9_bytes, stub7_bytes;
} Jump;

// Os dois pedaços de código que rodam na memória de vídeo. Os parâmetros vão logo depois de cada um.
extern const uint32_t pulo_arm9[], pulo_arm9_end[], pulo_arm7[], pulo_arm7_end[];

// Não usa nada de fora dela, então funciona em qualquer endereço: a volta leva uma cópia.
__attribute__((noreturn)) void pular(const Jump *j);
extern const uint8_t pular_end[];

// ---- a volta: fica no fim da memória enquanto o outro programa roda e traz a dash de novo quando ele termina ----

enum { VOLTA_AT = 0x023F4000, VOLTA_LIMIT = 0x023FD800, EXTENTS = 40 };
typedef struct {
	uint32_t sector, count; // setores seguidos do cartão
} Extent;

typedef struct {
	uint64_t magic; // "bootstub", onde a libnds dos programas procura
	uint32_t arm9, arm7, bytes;
	uint32_t dldi; // onde ficou o driver do cartão
	Jump jump;     // from e bytes prontos; os moves apontam para load
	uint32_t load; // para onde o arquivo é lido, inteiro até o fim do ARM7
	uint32_t extents;
	Extent extent[EXTENTS];
} Volta;

void volta_code(void); // entra com r0 = nada; acha a Volta em VOLTA_AT
extern const uint8_t volta_code_end[];
