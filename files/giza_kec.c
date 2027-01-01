/*
 * Stand-ins for the closed "kec" kernel extensions on giza.
 *  - digests: MD5 and SHA-1 written from RFC 1321 / RFC 3174; SHA-256 and HMAC are XNU's own built-ins.
 *  - prng: SHA-256 over (secret, counter, timebase). Fine for bring-up, NOT reviewed cryptography.
 *  - AES-CBC and SHA-384/512: written from FIPS 197 / 180-4, slow, not constant-time.
 *  - other ciphers and RSA: absent (NULL), so any user fails loudly.
 * pthread is Apple's published libpthread kernel code, started from here.
 */
#ifndef GIZA_HOST_TEST
#include <stdint.h>
#include <string.h>
#include <mach/mach_types.h>
#include <corecrypto/ccdigest.h>
#include <corecrypto/ccsha1.h>
#include <corecrypto/ccsha2.h>
#include <corecrypto/cchmac.h>
#include <corecrypto/ccmode.h>
#include <corecrypto/cckprng.h>
#include <libkern/crypto/register_crypto.h>
#include <prng/random.h>
#include <machine/machine_routines.h>
#include <kern/debug.h>
extern void ccdigest_final_64be(const struct ccdigest_info *, ccdigest_ctx_t, unsigned char *);
extern int printf(const char *, ...);
extern uint64_t ml_get_timebase(void);
#endif
#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static const uint32_t md5_init[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
static const uint32_t md5_k[64] = {
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
	0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
	0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
	0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
	0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
	0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
	0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
	0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
	0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
	0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
};
static const uint8_t md5_s[4][4] = { {7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21} };

static void
md5_compress(ccdigest_state_t st, size_t n, const void *data)
{
	uint32_t *h = (uint32_t *)st;
	const uint8_t *p = data;
	for (; n; n--, p += 64) {
		uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3];
		memcpy(w, p, 64);
		for (int i = 0; i < 64; i++) {
			uint32_t f; int g;
			if (i < 16) { f = (b & c) | (~b & d); g = i; }
			else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
			else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
			else { f = c ^ (b | ~d); g = (7 * i) & 15; }
			f += a + md5_k[i] + w[g];
			a = d; d = c; c = b;
			b += ROL(f, md5_s[i >> 4][i & 3]);
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d;
	}
}

static const uint32_t sha1_init[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };

static void
sha1_compress(ccdigest_state_t st, size_t n, const void *data)
{
	uint32_t *h = (uint32_t *)st;
	const uint8_t *p = data;
	for (; n; n--, p += 64) {
		uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
		for (int i = 0; i < 16; i++) {
			w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) | ((uint32_t)p[4 * i + 2] << 8) | p[4 * i + 3];
		}
		for (int i = 16; i < 80; i++) { uint32_t t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = ROL(t, 1); }
		for (int i = 0; i < 80; i++) {
			uint32_t f, k;
			if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
			else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
			else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
			else { f = b ^ c ^ d; k = 0xca62c1d6; }
			uint32_t t = ROL(a, 5) + f + e + k + w[i];
			e = d; d = c; c = ROL(b, 30); b = a; a = t;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
	}
}

/* padding with a little-endian bit count, as MD5 wants */
static void
final_64le(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest)
{
	uint8_t *buf = ccdigest_data(di, ctx);
	unsigned num = ccdigest_num(di, ctx);
	uint64_t bits = ccdigest_nbits(di, ctx) + (uint64_t)num * 8;
	buf[num++] = 0x80;
	if (num > 56) {
		while (num < 64) { buf[num++] = 0; }
		di->compress(ccdigest_state(di, ctx), 1, buf);
		num = 0;
	}
	while (num < 56) { buf[num++] = 0; }
	memcpy(buf + 56, &bits, 8);
	di->compress(ccdigest_state(di, ctx), 1, buf);
	memcpy(digest, ccdigest_state(di, ctx), di->output_size);
}

const struct ccdigest_info giza_md5_di = {
	.output_size = 16, .state_size = 16, .block_size = 64, .oid_size = 10, .oid = CC_DIGEST_OID_MD5,
	.initial_state = md5_init, .compress = md5_compress, .final = final_64le,
};
const struct ccdigest_info giza_sha1_di = {
	.output_size = 20, .state_size = 20, .block_size = 64, .oid_size = 7, .oid = CC_DIGEST_OID_SHA1,
	.initial_state = sha1_init, .compress = sha1_compress, .final = ccdigest_final_64be,
};

/* AES (FIPS 197), byte-oriented. CBC only; not constant-time. */
static const uint8_t aes_sbox[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b,
	0xfe, 0xd7, 0xab, 0x76, 0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0,
	0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26,
	0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2,
	0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0,
	0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed,
	0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f,
	0x50, 0x3c, 0x9f, 0xa8, 0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5,
	0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec,
	0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14,
	0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c,
	0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79, 0xe7, 0xc8, 0x37, 0x6d,
	0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f,
	0x4b, 0xbd, 0x8b, 0x8a, 0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e,
	0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e, 0xe1, 0xf8, 0x98, 0x11,
	0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f,
	0xb0, 0x54, 0xbb, 0x16,
};
struct giza_aes { uint8_t rk[240]; uint32_t nr; };
static uint8_t aes_inv[256];
static uint8_t xt(uint8_t a) { return (uint8_t)((a << 1) ^ ((a >> 7) * 0x1b)); }

static int
aes_init(__unused const struct ccmode_cbc *m, cccbc_ctx *ctx, size_t klen, const void *key)
{
	struct giza_aes *c = (struct giza_aes *)ctx;
	unsigned nk = (unsigned)klen / 4; uint8_t rc = 1;
	if (klen != 16 && klen != 24 && klen != 32) { return -1; }
	for (int i = 0; i < 256; i++) { aes_inv[aes_sbox[i]] = (uint8_t)i; }
	c->nr = nk + 6;
	memcpy(c->rk, key, klen);
	for (unsigned i = nk; i < 4 * (c->nr + 1); i++) {
		uint8_t t[4]; memcpy(t, c->rk + 4 * (i - 1), 4);
		if (i % nk == 0) {
			uint8_t x = t[0]; t[0] = aes_sbox[t[1]] ^ rc; t[1] = aes_sbox[t[2]]; t[2] = aes_sbox[t[3]]; t[3] = aes_sbox[x]; rc = xt(rc);
		} else if (nk > 6 && i % nk == 4) {
			for (int j = 0; j < 4; j++) { t[j] = aes_sbox[t[j]]; }
		}
		for (int j = 0; j < 4; j++) { c->rk[4 * i + j] = c->rk[4 * (i - nk) + j] ^ t[j]; }
	}
	return 0;
}
static void xor16(uint8_t *d, const uint8_t *s) { for (int i = 0; i < 16; i++) { d[i] ^= s[i]; } }
static void
aes_enc(const struct giza_aes *c, uint8_t *s)
{
	xor16(s, c->rk);
	for (unsigned r = 1; r <= c->nr; r++) {
		uint8_t t[16];
		for (int i = 0; i < 16; i++) { t[i] = aes_sbox[s[(i + 4 * (i & 3)) & 15]]; }
		if (r != c->nr) {
			for (int i = 0; i < 16; i += 4) {
				uint8_t a = t[i], b = t[i + 1], d = t[i + 2], e = t[i + 3], x = a ^ b ^ d ^ e;
				t[i] ^= x ^ xt(a ^ b); t[i + 1] ^= x ^ xt(b ^ d); t[i + 2] ^= x ^ xt(d ^ e); t[i + 3] ^= x ^ xt(e ^ a);
			}
		}
		memcpy(s, t, 16); xor16(s, c->rk + 16 * r);
	}
}
static void
aes_dec(const struct giza_aes *c, uint8_t *s)
{
	for (unsigned r = c->nr; r >= 1; r--) {
		uint8_t t[16];
		xor16(s, c->rk + 16 * r);
		if (r != c->nr) {
			for (int i = 0; i < 16; i += 4) {
				uint8_t u = xt(xt(s[i] ^ s[i + 2])), v = xt(xt(s[i + 1] ^ s[i + 3]));
				s[i] ^= u; s[i + 1] ^= v; s[i + 2] ^= u; s[i + 3] ^= v;
				uint8_t a = s[i], b = s[i + 1], d = s[i + 2], e = s[i + 3], x = a ^ b ^ d ^ e;
				s[i] ^= x ^ xt(a ^ b); s[i + 1] ^= x ^ xt(b ^ d); s[i + 2] ^= x ^ xt(d ^ e); s[i + 3] ^= x ^ xt(e ^ a);
			}
		}
		for (int i = 0; i < 16; i++) { t[(i + 4 * (i & 3)) & 15] = aes_inv[s[i]]; }
		memcpy(s, t, 16);
	}
	xor16(s, c->rk);
}
static int
aes_cbc_enc(const cccbc_ctx *ctx, cccbc_iv *iv, size_t n, const void *in, void *out)
{
	const uint8_t *p = in; uint8_t *q = out, *v = (uint8_t *)iv;
	for (; n; n--, p += 16, q += 16) { xor16(v, p); aes_enc((const struct giza_aes *)ctx, v); memcpy(q, v, 16); }
	return 0;
}
static int
aes_cbc_dec(const cccbc_ctx *ctx, cccbc_iv *iv, size_t n, const void *in, void *out)
{
	const uint8_t *p = in; uint8_t *q = out, *v = (uint8_t *)iv;
	for (; n; n--, p += 16, q += 16) {
		uint8_t c[16], b[16]; memcpy(c, p, 16); memcpy(b, p, 16);
		aes_dec((const struct giza_aes *)ctx, b); xor16(b, v); memcpy(q, b, 16); memcpy(v, c, 16);
	}
	return 0;
}
const struct ccmode_cbc giza_aes_cbc_enc = { .size = sizeof(struct giza_aes), .block_size = 16, .init = aes_init, .cbc = aes_cbc_enc };
const struct ccmode_cbc giza_aes_cbc_dec = { .size = sizeof(struct giza_aes), .block_size = 16, .init = aes_init, .cbc = aes_cbc_dec };

/* SHA-512 / SHA-384 (FIPS 180-4) */
static const uint64_t sha512_k[80] = {
	0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
	0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
	0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
	0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
	0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
	0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
	0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
	0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
	0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
	0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
	0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
	0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
	0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
	0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
	0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
	0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
	0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
	0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
	0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
	0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};
static const uint64_t sha512_init[8] = {
	0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
	0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,
};
static const uint64_t sha384_init[8] = {
	0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL, 0x9159015a3070dd17ULL, 0x152fecd8f70e5939ULL,
	0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL, 0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL,
};
#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))
static void
sha512_compress(ccdigest_state_t st, size_t n, const void *data)
{
	uint64_t *h = (uint64_t *)st;
	const uint8_t *p = data;
	for (; n; n--, p += 128) {
		uint64_t w[80], s[8];
		for (int i = 0; i < 16; i++) { w[i] = 0; for (int j = 0; j < 8; j++) { w[i] = (w[i] << 8) | p[8 * i + j]; } }
		for (int i = 16; i < 80; i++) {
			uint64_t a = w[i - 15], b = w[i - 2];
			w[i] = w[i - 16] + (ROR64(a, 1) ^ ROR64(a, 8) ^ (a >> 7)) + w[i - 7] + (ROR64(b, 19) ^ ROR64(b, 61) ^ (b >> 6));
		}
		memcpy(s, h, 64);
		for (int i = 0; i < 80; i++) {
			uint64_t t1 = s[7] + (ROR64(s[4], 14) ^ ROR64(s[4], 18) ^ ROR64(s[4], 41)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + sha512_k[i] + w[i];
			uint64_t t2 = (ROR64(s[0], 28) ^ ROR64(s[0], 34) ^ ROR64(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
			for (int j = 7; j > 0; j--) { s[j] = s[j - 1]; }
			s[4] += t1; s[0] = t1 + t2;
		}
		for (int i = 0; i < 8; i++) { h[i] += s[i]; }
	}
}
static void
final_128be(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest)
{
	uint8_t *buf = ccdigest_data(di, ctx), *h = (uint8_t *)ccdigest_state(di, ctx);
	unsigned num = ccdigest_num(di, ctx);
	uint64_t bits = ccdigest_nbits(di, ctx) + (uint64_t)num * 8;
	buf[num++] = 0x80;
	if (num > 112) { while (num < 128) { buf[num++] = 0; } di->compress(ccdigest_state(di, ctx), 1, buf); num = 0; }
	while (num < 120) { buf[num++] = 0; }
	for (int i = 0; i < 8; i++) { buf[120 + i] = (uint8_t)(bits >> (56 - 8 * i)); }
	di->compress(ccdigest_state(di, ctx), 1, buf);
	for (size_t i = 0; i < di->output_size; i++) { digest[i] = h[i ^ 7]; }
}
const struct ccdigest_info giza_sha384_di = {
	.output_size = 48, .state_size = 64, .block_size = 128, .oid_size = 11, .oid = CC_DIGEST_OID_SHA384,
	.initial_state = sha384_init, .compress = sha512_compress, .final = final_128be,
};
const struct ccdigest_info giza_sha512_di = {
	.output_size = 64, .state_size = 64, .block_size = 128, .oid_size = 11, .oid = CC_DIGEST_OID_SHA512,
	.initial_state = sha512_init, .compress = sha512_compress, .final = final_128be,
};

#ifndef GIZA_HOST_TEST
static uint8_t  prng_key[32];
static _Atomic uint64_t prng_ctr;
static struct cckprng_ctx prng_ctx_storage;

static void
prng_mix(const void *a, size_t an, const void *b, size_t bn)
{
	const struct ccdigest_info *di = &ccsha256_ltc_di;
	uint64_t t = ml_get_timebase();
	ccdigest_di_decl(di, c);
	ccdigest_init(di, c);
	ccdigest_update(di, c, sizeof(prng_key), prng_key);
	ccdigest_update(di, c, sizeof(t), &t);
	ccdigest_update(di, c, an, a);
	ccdigest_update(di, c, bn, b);
	ccdigest_final(di, c, prng_key);
}
static void
prng_init(__unused struct cckprng_ctx *c, __unused unsigned n, size_t eb, const void *e, __unused const uint32_t *ns,
    size_t sb, const void *s, size_t nb, const void *nonce)
{
	prng_mix(s, sb, nonce, nb);
	prng_mix(e, eb, NULL, 0);
}
static void prng_initgen(__unused struct cckprng_ctx *c, __unused unsigned i) {}
static void prng_reseed(__unused struct cckprng_ctx *c, size_t n, const void *s) { prng_mix(s, n, NULL, 0); }
static void prng_refresh(__unused struct cckprng_ctx *c) {}
static void
prng_generate(__unused struct cckprng_ctx *x, __unused unsigned i, size_t n, void *out)
{
	const struct ccdigest_info *di = &ccsha256_ltc_di;
	uint8_t *p = out, block[32];
	while (n) {
		uint64_t in[2] = { atomic_fetch_add_explicit(&prng_ctr, 1, memory_order_relaxed), ml_get_timebase() };
		size_t m = n < sizeof(block) ? n : sizeof(block);
		ccdigest_di_decl(di, c);
		ccdigest_init(di, c);
		ccdigest_update(di, c, sizeof(prng_key), prng_key);
		ccdigest_update(di, c, sizeof(in), in);
		ccdigest_final(di, c, block);
		memcpy(p, block, m);
		p += m; n -= m;
	}
}
static const struct cckprng_funcs prng_table = {
	.init = prng_init, .initgen = prng_initgen, .reseed = prng_reseed, .refresh = prng_refresh, .generate = prng_generate,
};
static int
giza_rng(struct ccrng_state *r, size_t n, void *out)
{
	(void)r; prng_generate(NULL, 0, n, out); return 0;
}
static struct ccrng_state giza_rng_state = { .generate = giza_rng };
static struct ccrng_state *giza_ccrng(int *err) { if (err) { *err = 0; } return &giza_rng_state; }

static struct crypto_functions crypto_table;
extern kern_return_t pthread_start(void *ki, void *d);

void giza_kec_init(void);
void
giza_kec_init(void)
{
	crypto_table.ccdigest_init_fn   = (ccdigest_init_fn_t)ccdigest_init;
	crypto_table.ccdigest_update_fn = (ccdigest_update_fn_t)ccdigest_update;
	crypto_table.ccdigest_final_fn  = (ccdigest_final_fn_t)ccdigest_final;
	crypto_table.ccmd5_di    = &giza_md5_di;
	crypto_table.ccsha1_di   = &giza_sha1_di;
	crypto_table.ccsha256_di = &ccsha256_ltc_di;
	crypto_table.ccsha384_di = &giza_sha384_di;
	crypto_table.ccsha512_di = &giza_sha512_di;
	crypto_table.ccaes_cbc_encrypt = &giza_aes_cbc_enc;
	crypto_table.ccaes_cbc_decrypt = &giza_aes_cbc_dec;
	crypto_table.cchmac_init_fn   = (cchmac_init_fn_t)cchmac_init;
	crypto_table.cchmac_update_fn = (cchmac_update_fn_t)cchmac_update;
	crypto_table.cchmac_final_fn  = (cchmac_final_fn_t)cchmac_final;
	crypto_table.cchmac_fn        = (cchmac_fn_t)cchmac;
	crypto_table.ccrng_fn         = (ccrng_fn_t)giza_ccrng;
	register_crypto_functions(&crypto_table);
	register_and_init_prng(&prng_ctx_storage, &prng_table);
	pthread_start(NULL, NULL);
	printf("giza: crypto, random and pthread support ready\n");
}
#endif
