/*
  sha256_hmac.h - SHA-256 y HMAC-SHA256 mínimos para el sketch de Tinkercad.
  Sin librerías externas: Tinkercad Circuits no permite instalar librerías.
  Se usa para firmar las tramas con el mismo criterio que la app Android
  (primeros 16 hex de HMAC-SHA256(DEVICE_KEY, "seq|TIPO|payload|ts")).
  Implementación compacta de dominio público (algoritmo FIPS 180-4).
*/
#ifndef ECO_SHA256_H
#define ECO_SHA256_H

#include <stdint.h>
#include <string.h>
#include <stddef.h>

static const uint32_t ECO_K[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define ECO_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

typedef struct {
  uint32_t h[8];
  uint64_t bits;
  uint8_t buf[64];
  size_t n;
} eco_sha256_ctx;

static void eco_sha256_init(eco_sha256_ctx *c) {
  c->h[0] = 0x6a09e667; c->h[1] = 0xbb67ae85; c->h[2] = 0x3c6ef372; c->h[3] = 0xa54ff53a;
  c->h[4] = 0x510e527f; c->h[5] = 0x9b05688c; c->h[6] = 0x1f83d9ab; c->h[7] = 0x5be0cd19;
  c->bits = 0;
  c->n = 0;
}

static void eco_sha256_block(eco_sha256_ctx *c, const uint8_t *p) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++) {
    w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
           ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
  }
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = ECO_ROR(w[i - 15], 7) ^ ECO_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = ECO_ROR(w[i - 2], 17) ^ ECO_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3];
  uint32_t e = c->h[4], f = c->h[5], g = c->h[6], h = c->h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t s1 = ECO_ROR(e, 6) ^ ECO_ROR(e, 11) ^ ECO_ROR(e, 25);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t t1 = h + s1 + ch + ECO_K[i] + w[i];
    uint32_t s0 = ECO_ROR(a, 2) ^ ECO_ROR(a, 13) ^ ECO_ROR(a, 22);
    uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
    uint32_t t2 = s0 + maj;
    h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
  }
  c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
  c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void eco_sha256_update(eco_sha256_ctx *c, const uint8_t *d, size_t len) {
  c->bits += (uint64_t)len * 8;
  while (len > 0) {
    size_t take = 64 - c->n;
    if (take > len) take = len;
    memcpy(c->buf + c->n, d, take);
    c->n += take;
    d += take;
    len -= take;
    if (c->n == 64) {
      eco_sha256_block(c, c->buf);
      c->n = 0;
    }
  }
}

static void eco_sha256_final(eco_sha256_ctx *c, uint8_t out[32]) {
  uint64_t bits = c->bits;
  uint8_t one = 0x80, zero = 0x00;
  eco_sha256_update(c, &one, 1);
  while (c->n != 56) eco_sha256_update(c, &zero, 1);
  uint8_t lenb[8];
  for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - 8 * i));
  eco_sha256_update(c, lenb, 8);
  for (int i = 0; i < 8; i++) {
    out[i * 4] = (uint8_t)(c->h[i] >> 24);
    out[i * 4 + 1] = (uint8_t)(c->h[i] >> 16);
    out[i * 4 + 2] = (uint8_t)(c->h[i] >> 8);
    out[i * 4 + 3] = (uint8_t)c->h[i];
  }
}

static void eco_hmac_sha256(const char *key, const uint8_t *msg, size_t len, uint8_t out[32]) {
  uint8_t k[64];
  memset(k, 0, sizeof(k));
  size_t klen = strlen(key);
  if (klen > 64) {
    eco_sha256_ctx kc;
    eco_sha256_init(&kc);
    eco_sha256_update(&kc, (const uint8_t *)key, klen);
    eco_sha256_final(&kc, k);
  } else {
    memcpy(k, key, klen);
  }
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; i++) {
    ipad[i] = (uint8_t)(k[i] ^ 0x36);
    opad[i] = (uint8_t)(k[i] ^ 0x5c);
  }
  uint8_t inner[32];
  eco_sha256_ctx c;
  eco_sha256_init(&c);
  eco_sha256_update(&c, ipad, 64);
  eco_sha256_update(&c, msg, len);
  eco_sha256_final(&c, inner);
  eco_sha256_init(&c);
  eco_sha256_update(&c, opad, 64);
  eco_sha256_update(&c, inner, 32);
  eco_sha256_final(&c, out);
}

/* Primeros 16 caracteres hex de HMAC-SHA256; out debe tener 17 bytes. */
static void eco_hmac_hex16(const char *key, const uint8_t *msg, size_t len, char out[17]) {
  static const char *hx = "0123456789abcdef";
  uint8_t mac[32];
  eco_hmac_sha256(key, msg, len, mac);
  for (int i = 0; i < 8; i++) {
    out[i * 2] = hx[(mac[i] >> 4) & 0x0F];
    out[i * 2 + 1] = hx[mac[i] & 0x0F];
  }
  out[16] = '\0';
}

#endif
