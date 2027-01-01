/*
 * Stand-ins for the closed "kec" kernel extensions on giza.
 *  - digests: MD5 and SHA-1 written from RFC 1321 / RFC 3174; SHA-256 and HMAC are XNU's own built-ins.
 *  - prng: SHA-256 over (secret, counter, timebase). Fine for bring-up, NOT reviewed cryptography.
 *  - ciphers, SHA-384/512, RSA: absent (NULL), so any user fails loudly.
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
