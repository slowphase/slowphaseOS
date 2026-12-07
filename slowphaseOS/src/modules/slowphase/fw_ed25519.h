#pragma once
// Ed25519 signature verification (RFC 8032), small-stack implementation for slowphaseOS.
// Based on TweetNaCl (Bernstein, van Gastel, Janssen, Lange, Schwabe, Smetsers; public
// domain). Verification only. Peak stack use is about 3 KB, so it runs directly in the
// menu task (no heap use). Rejects non-canonical S (S >= L) as RFC 8032 requires.
#include <stddef.h>
#include <stdint.h>

constexpr size_t FW_ED25519_MAX_MESSAGE = 384; // release messages are ~200 bytes

// Returns true only if sig (64 bytes) is a valid signature of msg by pk (32 bytes).
bool fwEd25519Verify(const uint8_t pk[32], const uint8_t *msg, size_t len, const uint8_t sig[64]);

// SHA-512 one-shot (FIPS 180-4), used by the verifier and exposed for tests.
void fwSha512(const uint8_t *data, size_t len, uint8_t out[64]);
