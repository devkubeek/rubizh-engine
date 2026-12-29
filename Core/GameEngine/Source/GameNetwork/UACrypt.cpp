// UA build: see UACrypt.h. Checked against the examples of RFC 8439, 1321 and 2202 (tools/online/crypt_test.cpp).
#ifndef UACRYPT_STANDALONE_TEST
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#endif

#include "GameNetwork/UACrypt.h"

#include <cmath>
#include <cstring>

namespace
{
	uint32_t left( uint32_t x, int n ) { return x << n | x >> (32 - n); }
	uint32_t little( const uint8_t *p ) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
	void putLittle( uint8_t *p, uint32_t v ) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }

	// ---- ChaCha20

	void quarter( uint32_t *x, int a, int b, int c, int d )
	{
		x[a] += x[b]; x[d] = left(x[d] ^ x[a], 16);
		x[c] += x[d]; x[b] = left(x[b] ^ x[c], 12);
		x[a] += x[b]; x[d] = left(x[d] ^ x[a], 8);
		x[c] += x[d]; x[b] = left(x[b] ^ x[c], 7);
	}

	void block( const uint8_t *key, uint32_t counter, const uint8_t *nonce, uint8_t out[64] )
	{
		uint32_t s[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 }, x[16];
		for (int i = 0; i < 8; ++i)
			s[4 + i] = little(key + 4 * i);
		s[12] = counter;
		for (int i = 0; i < 3; ++i)
			s[13 + i] = little(nonce + 4 * i);
		memcpy(x, s, sizeof(x));
		for (int i = 0; i < 10; ++i)
		{
			quarter(x, 0, 4, 8, 12); quarter(x, 1, 5, 9, 13); quarter(x, 2, 6, 10, 14); quarter(x, 3, 7, 11, 15);
			quarter(x, 0, 5, 10, 15); quarter(x, 1, 6, 11, 12); quarter(x, 2, 7, 8, 13); quarter(x, 3, 4, 9, 14);
		}
		for (int i = 0; i < 16; ++i)
			putLittle(out + 4 * i, x[i] + s[i]);
	}

	void chacha( const uint8_t *key, const uint8_t *nonce, uint8_t *text, size_t size )
	{
		uint8_t pad[64];
		for (size_t at = 0; at < size; at += 64)
		{
			block(key, (uint32_t)(at / 64) + 1, nonce, pad);
			for (size_t i = 0; i < 64 && at + i < size; ++i)
				text[at + i] ^= pad[i];
		}
	}

	// ---- Poly1305, five limbs of 26 bits

	struct Poly
	{
		uint32_t r[5], h[5] = {}, end[4];

		explicit Poly( const uint8_t *key )
		{
			r[0] = little(key) & 0x3ffffff;
			r[1] = little(key + 3) >> 2 & 0x3ffff03;
			r[2] = little(key + 6) >> 4 & 0x3ffc0ff;
			r[3] = little(key + 9) >> 6 & 0x3f03fff;
			r[4] = little(key + 12) >> 8 & 0x00fffff;
			for (int i = 0; i < 4; ++i)
				end[i] = little(key + 16 + 4 * i);
		}

		/// whole blocks; the rest is filled with zeros, as the sealing wants it
		void add( const uint8_t *data, size_t size )
		{
			for (size_t at = 0; at < size; at += 16)
			{
				uint8_t b[16] = {};
				memcpy(b, data + at, size - at < 16 ? size - at : 16);
				h[0] += little(b) & 0x3ffffff;
				h[1] += little(b + 3) >> 2 & 0x3ffffff;
				h[2] += little(b + 6) >> 4 & 0x3ffffff;
				h[3] += little(b + 9) >> 6;
				h[4] += little(b + 12) >> 8 | 1u << 24;
				uint64_t d[5];
				for (int i = 0; i < 5; ++i)
				{
					d[i] = 0;
					for (int j = 0; j < 5; ++j)
						d[i] += (uint64_t)h[j] * (j <= i ? r[i - j] : 5 * r[5 + i - j]);
				}
				uint64_t carry = 0;
				for (int i = 0; i < 5; ++i)
				{
					d[i] += carry;
					carry = d[i] >> 26;
					h[i] = (uint32_t)d[i] & 0x3ffffff;
				}
				h[0] += (uint32_t)carry * 5;
				h[1] += h[0] >> 26;
				h[0] &= 0x3ffffff;
			}
		}

		void finish( uint8_t tag[16] )
		{
			uint32_t carry = 0;
			for (int round = 0; round < 2; ++round)
			{
				for (int i = 0; i < 5; ++i)
				{
					h[i] += carry;
					carry = h[i] >> 26;
					h[i] &= 0x3ffffff;
				}
				carry *= 5;
			}
			h[0] += carry;
			// h - (2^130 - 5), taken when it is not below zero
			uint32_t g[5];
			carry = 5;
			for (int i = 0; i < 5; ++i)
			{
				g[i] = h[i] + carry;
				carry = g[i] >> 26;
				g[i] &= 0x3ffffff;
			}
			const uint32_t take = 0u - carry;
			for (int i = 0; i < 5; ++i)
				h[i] = (h[i] & ~take) | (g[i] & take);
			const uint32_t w[4] = { h[0] | h[1] << 26, h[1] >> 6 | h[2] << 20, h[2] >> 12 | h[3] << 14, h[3] >> 18 | h[4] << 8 };
			uint64_t sum = 0;
			for (int i = 0; i < 4; ++i)
			{
				sum += (uint64_t)w[i] + end[i];
				putLittle(tag + 4 * i, (uint32_t)sum);
				sum >>= 32;
			}
		}
	};

	void tagOf( const uint8_t *key, const uint8_t *nonce, const uint8_t *head, size_t headSize, const uint8_t *sealed, size_t size, uint8_t tag[16] )
	{
		uint8_t once[64], sizes[16] = {};
		block(key, 0, nonce, once);
		Poly poly(once);
		poly.add(head, headSize);
		poly.add(sealed, size);
		putLittle(sizes, (uint32_t)headSize);
		putLittle(sizes + 8, (uint32_t)size);
		poly.add(sizes, 16);
		poly.finish(tag);
	}

	// ---- MD5 and SHA-1: both take blocks of 64 bytes with the length at the end

	std::vector<uint8_t> padded( const uint8_t *data, size_t size, bool bigEnd )
	{
		std::vector<uint8_t> v(data, data + size);
		v.push_back(0x80);
		while (v.size() % 64 != 56)
			v.push_back(0);
		const uint64_t bits = (uint64_t)size * 8;
		for (int i = 0; i < 8; ++i)
			v.push_back((uint8_t)(bits >> (bigEnd ? 56 - 8 * i : 8 * i)));
		return v;
	}

	void sha1( const uint8_t *data, size_t size, uint8_t out[20] )
	{
		uint32_t h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };
		const std::vector<uint8_t> v = padded(data, size, true);
		for (size_t at = 0; at < v.size(); at += 64)
		{
			uint32_t w[80];
			for (int i = 0; i < 16; ++i)
				w[i] = (uint32_t)v[at + 4 * i] << 24 | (uint32_t)v[at + 4 * i + 1] << 16 | (uint32_t)v[at + 4 * i + 2] << 8 | v[at + 4 * i + 3];
			for (int i = 16; i < 80; ++i)
				w[i] = left(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
			uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
			for (int i = 0; i < 80; ++i)
			{
				const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
				const uint32_t k = i < 20 ? 0x5a827999 : i < 40 ? 0x6ed9eba1 : i < 60 ? 0x8f1bbcdc : 0xca62c1d6;
				const uint32_t t = left(a, 5) + f + e + k + w[i];
				e = d; d = c; c = left(b, 30); b = a; a = t;
			}
			h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
		}
		for (int i = 0; i < 20; ++i)
			out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
	}
}

void UACrypt_seal( const uint8_t *key, const uint8_t *nonce, const uint8_t *head, size_t headSize, const uint8_t *text, size_t size, std::vector<uint8_t>& out )
{
	std::vector<uint8_t> v(text, text + size);
	v.resize(size + UACRYPT_TAG);
	chacha(key, nonce, v.data(), size);
	tagOf(key, nonce, head, headSize, v.data(), size, v.data() + size);
	out.insert(out.end(), v.begin(), v.end());
}

bool UACrypt_open( const uint8_t *key, const uint8_t *nonce, const uint8_t *head, size_t headSize, const uint8_t *sealed, size_t size, std::vector<uint8_t>& text )
{
	if (size < UACRYPT_TAG)
		return false;
	size -= UACRYPT_TAG;
	uint8_t tag[UACRYPT_TAG], wrong = 0;
	tagOf(key, nonce, head, headSize, sealed, size, tag);
	for (int i = 0; i < UACRYPT_TAG; ++i)
		wrong |= tag[i] ^ sealed[size + i];
	if (wrong)
		return false;
	text.assign(sealed, sealed + size);
	chacha(key, nonce, text.data(), size);
	return true;
}

void UACrypt_md5( const uint8_t *data, size_t size, uint8_t out[16] )
{
	static const int s_turn[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
	uint32_t h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	const std::vector<uint8_t> v = padded(data, size, false);
	for (size_t at = 0; at < v.size(); at += 64)
	{
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
		for (int i = 0; i < 64; ++i)
		{
			const uint32_t f = i < 16 ? (b & c) | (~b & d) : i < 32 ? (d & b) | (~d & c) : i < 48 ? b ^ c ^ d : c ^ (b | ~d);
			const int g = i < 16 ? i : i < 32 ? (5 * i + 1) % 16 : i < 48 ? (3 * i + 5) % 16 : 7 * i % 16;
			const uint32_t k = (uint32_t)(int64_t)floor(fabs(sin((double)(i + 1))) * 4294967296.0);
			const uint32_t t = a + f + k + little(&v[at + 4 * g]);
			a = d; d = c; c = b;
			b += left(t, s_turn[i / 16][i % 4]);
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d;
	}
	for (int i = 0; i < 4; ++i)
		putLittle(out + 4 * i, h[i]);
}

void UACrypt_hmacSha1( const uint8_t *key, size_t keySize, const uint8_t *data, size_t size, uint8_t out[20] )
{
	uint8_t k[64] = {}, inner[20];
	if (keySize > 64)
		sha1(key, keySize, k);
	else
		memcpy(k, key, keySize);
	std::vector<uint8_t> v(64);
	for (int i = 0; i < 64; ++i)
		v[i] = k[i] ^ 0x36;
	v.insert(v.end(), data, data + size);
	sha1(v.data(), v.size(), inner);
	v.resize(64);
	for (int i = 0; i < 64; ++i)
		v[i] = k[i] ^ 0x5c;
	v.insert(v.end(), inner, inner + 20);
	sha1(v.data(), v.size(), out);
}
