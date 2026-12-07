#pragma once
/* Host-test stand-in for libssh's wrapper.h: only what the Ed25519 ref code uses. */
#include <stddef.h>
typedef struct sha512_shim *SHA512CTX;
SHA512CTX sha512_init(void);
void sha512_update(SHA512CTX c, const void *data, size_t len);
void sha512_final(unsigned char *md, SHA512CTX c);
int ssh_get_random(void *where, int len, int strong);
