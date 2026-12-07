#pragma once
// slowphaseOS release public key (Ed25519), written by tools/slowsign.py keygen.
// Public and safe to commit. The matching private key is never stored in the repository.
#define SLOWPHASE_RELEASE_KEY_ID "08ef876e6d9daae1"
#define SLOWPHASE_RELEASE_PUBKEY_HEX "d506f75fa0f9fc9d222edd3fe35ecbe1de9a612b13dffc51eed4abd9524b4904"
// "used" keeps the 32 bytes together in flash, so packaging can confirm them.
static const unsigned char SLOWPHASE_RELEASE_PUBKEY[32] __attribute__((used, aligned(4))) = {0xd5, 0x06, 0xf7, 0x5f, 0xa0, 0xf9, 0xfc, 0x9d, 0x22, 0x2e, 0xdd, 0x3f, 0xe3, 0x5e, 0xcb, 0xe1, 0xde, 0x9a, 0x61, 0x2b, 0x13, 0xdf, 0xfc, 0x51, 0xee, 0xd4, 0xab, 0xd9, 0x52, 0x4b, 0x49, 0x04};
