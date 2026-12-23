// Conexão segura (TLS 1.2) com os certificados raiz de roots.inc. Usada pela atualização e pelo chat.
#ifndef TLS_H
#define TLS_H

#include <stdbool.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

typedef struct {
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context drbg;
	mbedtls_x509_crt roots;
	mbedtls_ssl_config conf;
} TlsBase;

// wait_ms: quanto uma leitura espera antes de devolver MBEDTLS_ERR_SSL_TIMEOUT.
bool tls_base_open(TlsBase *base, int wait_ms);
void tls_base_close(TlsBase *base);
bool tls_again(int result);

#endif
