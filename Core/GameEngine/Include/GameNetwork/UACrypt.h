// UA build: what the ways between players need to keep their packets to themselves.
// Sealing is ChaCha20-Poly1305 (RFC 8439); SHA-1 and MD5 are only here because TURN (RFC 8656) signs its requests with them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

enum { UACRYPT_KEY = 32, UACRYPT_NONCE = 12, UACRYPT_TAG = 16 };

/// appends the locked text and its tag to `out`; head goes openly but is guarded too. A nonce must never be used twice with one key
void UACrypt_seal( const uint8_t *key, const uint8_t *nonce, const uint8_t *head, size_t headSize, const uint8_t *text, size_t size, std::vector<uint8_t>& out );
/// false: not from somebody who has the key, or damaged
bool UACrypt_open( const uint8_t *key, const uint8_t *nonce, const uint8_t *head, size_t headSize, const uint8_t *sealed, size_t size, std::vector<uint8_t>& text );

void UACrypt_md5( const uint8_t *data, size_t size, uint8_t out[16] );
void UACrypt_hmacSha1( const uint8_t *key, size_t keySize, const uint8_t *data, size_t size, uint8_t out[20] );
