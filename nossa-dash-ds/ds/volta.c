// Quando um programa aberto pela dash termina, ele chama este código, que lê a dash do cartão e entra nela de novo.
// Roda sozinho no fim da memória: nada de variáveis globais nem de funções de fora.
#include <nds.h>
#include <nds/arm9/dldi.h>

#include "pulo.h"

__attribute__((target("arm"), section(".text.volta"), noreturn, used, optimize("Os", "no-tree-loop-distribute-patterns", "no-jump-tables")))
void volta_code(void)
{
	Volta *const v = (Volta *)VOLTA_AT;
	const DLDI_INTERFACE *const card = (const DLDI_INTERFACE *)v->dldi;
	REG_IME = 0;
	REG_EXMEMCNT &= (uint16_t)~(1 << 7 | 1 << 11); // os dois slots para o ARM9
	bool ok = card->ioInterface.startup();
	uint8_t *to = (uint8_t *)v->load;
	for (uint32_t i = 0; i < v->extents && ok; i++) {
		// de 32 em 32 KB: alguns drivers não aceitam pedidos maiores
		uint32_t at = v->extent[i].sector, left = v->extent[i].count;
		while (left && ok) {
			const uint32_t n = left > 64 ? 64 : left;
			ok = card->ioInterface.readSectors(at, n, to);
			at += n;
			left -= n;
			to += n * 512;
		}
	}
	if (ok) {
		void (*const go)(const Jump *) = (void (*)(const Jump *))v->arm7; // a cópia de pular
		go(&v->jump);
	}
	// o cartão não respondeu: tela vermelha em vez de tela preta, para saber que foi aqui
	REG_POWERCNT = 0x8203;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	*(vu16 *)0x05000000 = *(vu16 *)0x05000400 = 31;
	while (1)
		;
}
__attribute__((target("arm"), section(".text.volta"), naked, used)) void volta_code_end_mark(void) { __asm__("nop"); }
