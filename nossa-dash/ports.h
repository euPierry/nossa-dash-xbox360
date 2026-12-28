// Loja de ports: a lista (loja/ports.txt no GitHub), as artes, e o que já está neste console. Quem baixa e instala é package.c.
#ifndef PORTS_H
#define PORTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { PORTS_MAX = 256 };
enum { PORT_GAME, PORT_EMULATOR, PORT_APP };

typedef struct {
	char id[16], name[32], phrase[128], group[24]; // group: a categoria, como "Corrida"
	char needs[64], lacks[48], tip[160], check[96]; // vazios quando é só baixar e jogar
	char author[32], licence[32], version[24];
	char folder[96], program[64], file[43], make[64], inside[64]; // folder a partir do HD, program a partir de folder
	char url[256], sha256[65];
	uint32_t size, open_size;
	int art, kind;
} Port;

// NEW: não está aqui. BROKEN: a instalação parou no meio. LACKS: falta o arquivo da pessoa. DONE: pronto para abrir.
enum { PORT_NEW, PORT_BROKEN, PORT_LACKS, PORT_DONE };

// Chamar uma vez por quadro na thread da tela. seen: a loja está aberta, então vale procurar lista, artes e arquivos.
// true quando a lista mudou e as posições de antes não valem mais.
bool ports_frame(bool seen);
void ports_start(void); // lê a lista guardada, para mostrar itens dela fora da loja; sem internet
void ports_look(void); // olha o HD de novo já
bool ports_looked(void); // já olhou o HD ao menos uma vez

int ports_count(void);
const Port *port_at(int i);
int port_state(int i);
bool port_old(int i);     // instalado pela loja numa versão que não é a da lista
bool port_by_hand(int i); // está no console, mas não foi a loja que pôs: ela não remove
// A capa ou, com banner, a imagem larga já está no HD? Perguntar por uma que falta põe ela na fila para baixar.
bool port_has_art(int i, bool banner);
// Caminho para cover_get e banner_get: as artes ficam ao lado dele.
void port_art(int i, char *out, size_t size);
void port_program(int i, char *out, size_t size);
// Começam já ou entram na fila, que anda sozinha em ports_frame. false: ficou esperando a vez.
bool port_install(int i);
bool port_remove(int i); // passa na frente dos downloads que esperam
int port_place(int i);    // o lugar na fila, a partir de 1; 0 se não está nela
bool port_leaving(int i); // o que ele espera na fila é a vez de ser removido
void port_unqueue(int i);
int ports_waiting(void); // quantos esperam
bool ports_retry(void); // depois de PACKAGE_FAILED: true se o item voltou para o fim da fila para mais uma tentativa
int port_working(void);   // o item que está baixando ou saindo, ou -1
bool ports_space(float *free_gb, float *total_gb); // do HD; false se ainda não sabe

#endif
