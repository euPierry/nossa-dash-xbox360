// Os temas da comunidade ainda não são baixados no Switch: sem a conta feita, nenhum arquivo confere e nada é instalado.
#ifndef PORTE_SHA256_H
#define PORTE_SHA256_H
#include <stddef.h>
#include <string.h>
static inline int mbedtls_sha256(const unsigned char *data, size_t size, unsigned char out[32], int is224)
{
	(void)data, (void)size, (void)is224;
	memset(out, 0, 32);
	return -1;
}
#endif
