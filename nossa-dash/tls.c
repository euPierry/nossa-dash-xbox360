#include "tls.h"

#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "psa/crypto.h"
#include "roots.inc"

// Console sem internet da Microsoft costuma perder a data. Com o relógio antes desta data (a desta versão) não dá para
// julgar a validade de um certificado: só nesse caso a data é ignorada; o dono e a assinatura são conferidos sempre.
enum { CLOCK_FLOOR = 1797811200 }; // 21/12/2026

static int check_certificate(void *context, mbedtls_x509_crt *certificate, int depth, uint32_t *flags)
{
	(void)context;
	(void)certificate;
	(void)depth;
	if (time(NULL) < CLOCK_FLOOR)
		*flags &= ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
	return 0;
}

bool tls_base_open(TlsBase *s, int wait_ms)
{
	mbedtls_entropy_init(&s->entropy);
	mbedtls_ctr_drbg_init(&s->drbg);
	mbedtls_x509_crt_init(&s->roots);
	mbedtls_ssl_config_init(&s->conf);
	if (psa_crypto_init() != PSA_SUCCESS || mbedtls_ctr_drbg_seed(&s->drbg, mbedtls_entropy_func, &s->entropy, (const unsigned char *)"nossa-dash", 10) != 0
		|| mbedtls_x509_crt_parse(&s->roots, (const unsigned char *)roots_pem, sizeof roots_pem) != 0
		|| mbedtls_ssl_config_defaults(&s->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0)
		return false;
#ifdef NOSSA_DEBUG
	// só na versão de teste: um certificado a mais, para testar com um servidor de casa
	FILE *f = fopen("game:\\teste-ca.pem", "rb");
	if (f) {
		static unsigned char pem[4096];
		const size_t n = fread(pem, 1, sizeof pem - 1, f);
		fclose(f);
		pem[n] = 0;
		mbedtls_x509_crt_parse(&s->roots, pem, n + 1);
	}
#endif
	mbedtls_ssl_conf_authmode(&s->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
	mbedtls_ssl_conf_ca_chain(&s->conf, &s->roots, NULL);
	mbedtls_ssl_conf_verify(&s->conf, check_certificate, NULL);
	mbedtls_ssl_conf_rng(&s->conf, mbedtls_ctr_drbg_random, &s->drbg);
	mbedtls_ssl_conf_read_timeout(&s->conf, wait_ms);
#if MBEDTLS_VERSION_MAJOR < 3 // a do devkitPro
	mbedtls_ssl_conf_min_version(&s->conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
	mbedtls_ssl_conf_max_version(&s->conf, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
#else
	mbedtls_ssl_conf_min_tls_version(&s->conf, MBEDTLS_SSL_VERSION_TLS1_2);
	mbedtls_ssl_conf_max_tls_version(&s->conf, MBEDTLS_SSL_VERSION_TLS1_2);
#endif
	return true;
}

void tls_base_close(TlsBase *s)
{
	mbedtls_ssl_config_free(&s->conf);
	mbedtls_x509_crt_free(&s->roots);
	mbedtls_ctr_drbg_free(&s->drbg);
	mbedtls_entropy_free(&s->entropy);
}


bool tls_again(int result) { return result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE; }
