#include "Lock.h"
#include <stdio.h>
#include <string.h>
#include "mbedtls/base64.h"
#include "mbedtls/gcm.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"

static bool derive(const Lock::Phone& p, const char* what, uint8_t out[32]) {
  return !mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), nullptr, 0, p.key, sizeof p.key, (const uint8_t*)what, strlen(what), out, 32);
}

static bool to64(const uint8_t* in, size_t n, char* out, size_t room) {      // the web kind: - and _, no = at the end
  size_t len;
  if (mbedtls_base64_encode((uint8_t*)out, room, &len, in, n)) return false;
  while (len && out[len - 1] == '=') len--;
  out[len] = 0;
  for (size_t i = 0; i < len; i++) if (out[i] == '+') out[i] = '-'; else if (out[i] == '/') out[i] = '_';
  return true;
}

static bool from64(const char* in, uint8_t* out, size_t room, size_t& n) {
  char b[Lock::LOCKED + 4];
  size_t len = strlen(in);
  if (len > Lock::LOCKED) return false;
  for (size_t i = 0; i < len; i++) b[i] = in[i] == '-' ? '+' : in[i] == '_' ? '/' : in[i];
  while (len % 4) b[len++] = '=';
  return !mbedtls_base64_decode(out, room, &n, (const uint8_t*)b, len);
}

struct Terms { uint8_t nonce[12]; char with[48]; int len; };
static Terms terms(const Lock::Phone& p, uint64_t n, const char* way) {
  Terms t = {};
  for (int i = 0; i < 8; i++) t.nonce[11 - i] = n >> 8 * i;
  t.len = snprintf(t.with, sizeof t.with, "tinyou|%s|%llu|%s", p.id, (unsigned long long)n, way);
  return t;
}

void Lock::make(Phone& p, const uint8_t random[40]) {
  static const char set[] = "abcdefghijklmnopqrstuvwxyz234567";
  p = {};
  for (int i = 0; i < 8; i++) p.id[i] = set[random[i] & 31];
  memcpy(p.key, random + 8, 32);
}

void Lock::code(const Phone& p, char out[CODE]) {
  char k[48];
  to64(p.key, 32, k, sizeof k);
  snprintf(out, CODE, "tinyou:%s.%s", p.id, k);
  mbedtls_platform_zeroize(k, sizeof k);
}

bool Lock::badge(const Phone& p, char out[BADGE]) {
  uint8_t pass[32], hash[32];
  char b[48];
  if (!derive(p, "tinyou auth", pass) || !to64(pass, 32, b, sizeof b)) return false;
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t*)b, strlen(b), hash);
  bool ok = to64(hash, 32, b, sizeof b);
  strcpy(out, b);
  return ok;
}

bool Lock::seal(const Phone& p, uint64_t n, const char* words, char* out, size_t room) {
  uint8_t key[32], b[WORDS + 16];
  size_t len = strlen(words);
  if (len > WORDS || !derive(p, "tinyou down", key)) return false;
  Terms t = terms(p, n, "down");
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  bool ok = !mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) &&
            !mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, len, t.nonce, 12, (const uint8_t*)t.with, t.len, (const uint8_t*)words, b, 16, b + len) && to64(b, len + 16, out, room);
  mbedtls_gcm_free(&g);
  mbedtls_platform_zeroize(key, sizeof key);
  return ok;
}

bool Lock::open(const Phone& p, uint64_t n, const char* locked, char* words, size_t room) {
  uint8_t key[32], b[LOCKED];
  size_t len;
  if (!from64(locked, b, sizeof b, len) || len < 16 || len - 16 >= room || !derive(p, "tinyou up", key)) return false;
  len -= 16;
  Terms t = terms(p, n, "up");
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  bool ok = !mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) && !mbedtls_gcm_auth_decrypt(&g, len, t.nonce, 12, (const uint8_t*)t.with, t.len, b + len, 16, b, (uint8_t*)words);
  mbedtls_gcm_free(&g);
  mbedtls_platform_zeroize(key, sizeof key);
  words[ok ? len : 0] = 0;
  return ok;
}

// Messages can overtake each other on the way, so the newest eight numbers are remembered instead of only the last.
static int oldest(const Lock::Phone& p) { int k = 0; for (int i = 1; i < 8; i++) if (p.seen[i] < p.seen[k]) k = i; return k; }
bool Lock::fresh(const Phone& p, uint64_t n) {
  for (uint64_t s : p.seen) if (s == n) return false;
  return n > p.seen[oldest(p)];
}
void Lock::mark(Phone& p, uint64_t n) { p.seen[oldest(p)] = n; }
uint64_t Lock::next(Phone& p, uint64_t now) { return p.last = now > p.last ? now : p.last + 1; }
