#ifndef DASH_FTP_H
#define DASH_FTP_H
#include <stdbool.h>
#include <stdint.h>

// Tudo o que está chegando pelo FTP, somado. total_kb é 0 se o PC não mandou "SITE TOTAL <bytes>".
typedef struct {
	uint32_t done_kb, total_kb, files, kb_per_second;
} FtpProgress;

bool ftp_progress(FtpProgress *progress);

// FTP de manutenção, porta 2121. Enxerga a pasta da dash e hdd:\Games e só liga se existir game:\ftp.cfg
// com "usuario senha".
bool ftp_start(void);
#ifdef NOSSA_SWITCH
// No Switch enxerga o cartão inteiro, e o ftp.cfg que falta é criado com uma senha sorteada.
const char *ftp_login(void); // "usuario / senha", para mostrar na tela
#endif
// Desligado, recusa conexões e encerra as abertas.
void ftp_set_enabled(bool enabled);
// Pedidos que a thread de desenho atende.
bool ftp_shot_wanted(void);
void ftp_shot_done(bool ok);
// Nome do .xex que o PC pediu para abrir, ou NULL.
const char *ftp_run_wanted(void);

// Botões apertados pelo PC (SITE KEY <máscara em hexa>), para testar de longe.
uint16_t ftp_key_wanted(void);

#endif
