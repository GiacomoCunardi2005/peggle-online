// Code -> tunnel address exchange through ntfy.sh (free, no account).
// The host publishes its tunnel host name to a topic derived from the code (see topic_of),
// the guest reads the newest message of that topic (ntfy keeps them ~12 h).
//
// ntfy.sh is a public publish/subscribe service: anyone can POST a text message to
// https://ntfy.sh/<topic> and anyone can read the topic's recent messages. We use it as a tiny
// rendezvous point, so no server of our own is needed. Everything here goes over HTTPS (WinHTTP).
//
// This header also holds the cryptography both programs share (key derivation, HMAC, and the big-number
// arithmetic for SPEKE). It is included by mod.c and launcher.c; everything is static (one copy each).
// All primitives come from Windows' own crypto library (bcrypt) except the modular exponentiation.
#include <winhttp.h>
#include <bcrypt.h>
#include <ctype.h>
#include <stdio.h>

// ---- keys derived from the 4-digit code (PBKDF2-SHA256, deliberately slow)
// The topic name does not reveal the code, and the connection is authenticated
// with a second key: someone without the code can neither read the topic by
// guessing cheaply nor pass the handshake. 4 digits are still only 10000
// choices: this stops casual intruders, not a determined brute force.
// PBKDF2-HMAC-SHA256 with 200,000 iterations: turns the 4-digit code into n bytes. Different salts give
// unrelated keys (one for the topic name, one for authentication), so knowing one reveals nothing of the other.
static void pbkdf2(const char *code, const char *salt, unsigned char *out, int n) {
    BCRYPT_ALG_HANDLE a;
    BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCryptDeriveKeyPBKDF2(a, (PUCHAR)code, (ULONG)strlen(code), (PUCHAR)salt, (ULONG)strlen(salt), 200000, out, n, 0);
    BCryptCloseAlgorithmProvider(a, 0);
}
// HMAC-SHA256(key, msg) -> 32 bytes. Used for the SPEKE generator, the session key and the proofs.
static void hmac256(const unsigned char *key, int kn, const unsigned char *msg, int mn, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a; BCRYPT_HASH_HANDLE h;
    BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCryptCreateHash(a, &h, 0, 0, (PUCHAR)key, kn, 0);
    BCryptHashData(h, (PUCHAR)msg, mn, 0);
    BCryptFinishHash(h, out, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(a, 0);
}
// Topic name for a code: "peggle-online-" + 32 hex chars of a code-derived key. The name does not
// contain the code, so reading topic names on ntfy.sh doesn't reveal codes.
static void topic_of(const char *code, char *out /* 48 */) {
    unsigned char k[16]; pbkdf2(code, "peggle-online topic v3", k, 16);
    strcpy(out, "peggle-online-");
    for (int i = 0; i < 16; i++) sprintf(out + 14 + 2 * i, "%02x", k[i]);
}

// HTTPS GET (body == 0) or POST to host+path. Returns bytes read, -1 on error.
// The answer (at most n-1 bytes, zero-terminated) goes to out if given. 5-second timeouts, and the
// system proxy settings are respected. Anything but HTTP 200 counts as an error.
static int https(const wchar_t *host, const char *p, const char *body, char *out, int n) {
    wchar_t wp[256];
    MultiByteToWideChar(CP_ACP, 0, p, -1, wp, 256);
    int got = -1;
    HINTERNET s = WinHttpOpen(L"peggle-online", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0), c = 0, r = 0;
    if (s) {
        WinHttpSetTimeouts(s, 5000, 5000, 5000, 5000);
        c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    }
    if (c) r = WinHttpOpenRequest(c, body ? L"POST" : L"GET", wp, 0, 0, 0, WINHTTP_FLAG_SECURE);
    DWORD len = body ? (DWORD)strlen(body) : 0;
    if (r && WinHttpSendRequest(r, 0, 0, (void *)body, len, len, 0) && WinHttpReceiveResponse(r, 0)) {
        DWORD st = 0, sz = sizeof st, k;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &sz, 0);
        got = 0;
        while (out && got < n - 1 && WinHttpReadData(r, out + got, n - 1 - got, &k) && k) got += k;
        if (out) out[got] = 0;
        if (st != 200) got = -1;
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return got;
}

// POST body (body != 0) or GET the cached messages of the code's topic.
// GET asks for every message of the last 12 hours, one JSON object per line ("poll=1": answer at once
// instead of keeping the connection open). The topic name is cached because PBKDF2 is slow on purpose.
static int ntfy(const char *code, const char *body, char *out, int n) {
    static char topic[48], for_code[8];
    if (strcmp(for_code, code)) { topic_of(code, topic); strcpy(for_code, code); }
    char p[96];
    snprintf(p, sizeof p, body ? "/%s" : "/%s/json?poll=1&since=12h", topic);
    return https(L"ntfy.sh", p, body, out, n);
}

// does the name resolve on public DNS yet? (asked over HTTPS, so no local cache gets an NXDOMAIN)
// Asking the PC's own resolver too early would make it remember "does not exist" for a while; Google's
// DNS-over-HTTPS API answers with JSON: Status 0 = found, and an "Answer" section = it has an address.
static int dns_ready(const char *name) {
    char p[200], out[2048];
    snprintf(p, sizeof p, "/resolve?name=%s&type=A", name);
    return https(L"dns.google", p, 0, out, sizeof out) > 0 && strstr(out, "\"Status\":0") && strstr(out, "\"Answer\"");
}

// ---- reading a code's topic
// Messages, oldest first: "R <hostid>" (reservation by the launcher) and
// "T <hostid> <name>.trycloudflare.com" (address, renewed hourly by the mod).
// The code belongs to whoever wrote the oldest message still cached: two hosts
// picking the same code at once agree on who got it, and only the owner's
// addresses are used.
// Accept only "<letters, digits, dashes>.trycloudflare.com" (max 120 chars): whatever someone posts on
// the topic can never make the guest connect anywhere else or pass odd characters to cloudflared.
static int valid_tunnel(const char *h) {
    size_t n = strlen(h), k = strlen(".trycloudflare.com");
    if (n <= k || n > 120 || strcmp(h + n - k, ".trycloudflare.com")) return 0;
    for (size_t i = 0; i < n - k; i++) if (!isalnum((unsigned char)h[i]) && h[i] != '-') return 0;
    return 1;
}
// next message text after *p, 0 when none
// (A minimal reader of ntfy's JSON: finds each "message":"..." field; our messages contain no quotes.)
static int next_msg(const char **p, char *msg, int n) {
    const char *q = strstr(*p, "\"message\":\"");
    if (!q) return 0;
    q += 11; int i = 0;
    while (*q && *q != '"' && i < n - 1) msg[i++] = *q++;
    msg[i] = 0; *p = q;
    return 1;
}
// The owner of the code = the hostid in the oldest R or T message. Returns 0 if the topic is empty.
static int code_owner(const char *resp, char *owner, int n) {
    char msg[256], kind, id[40]; const char *p = resp;
    while (next_msg(&p, msg, sizeof msg))
        if (sscanf(msg, "%c %39s", &kind, id) == 2 && (kind == 'R' || kind == 'T')) { snprintf(owner, n, "%s", id); return 1; }
    return 0;
}
// Guest: the newest valid tunnel address published by the code's owner (messages by others are ignored).
static int code_lookup(const char *resp, char *out, int n) {
    char owner[40], msg[256], kind, id[40], host[160]; const char *p = resp;
    out[0] = 0;
    if (!code_owner(resp, owner, sizeof owner)) return 0;
    while (next_msg(&p, msg, sizeof msg))
        if (sscanf(msg, "%c %39s %159s", &kind, id, host) == 3 && kind == 'T' && !strcmp(id, owner) && valid_tunnel(host))
            snprintf(out, n, "%s", host);   // newest wins
    return out[0] != 0;
}
// bytes random bytes from the system's secure generator, as 2*bytes hex characters (e.g. the hostid).
static void random_hex(char *out, int bytes) {
    unsigned char b[32]; BCryptGenRandom(0, b, bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    for (int i = 0; i < bytes; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

// ---- SPEKE: password-authenticated key exchange over the 2048-bit MODP group (RFC 3526 #14).
// Generator from the code: g = H(code)^2 mod p (in the prime-order subgroup). Each side
// sends g^x; both get K = g^(xy). Somebody without the code learns nothing they can test
// guesses against offline: every guess costs one connection (and the host stops after 20).
// ponytail: plain Montgomery modexp, not constant time; fine for a game handshake.
#include <stdint.h>
// Numbers are 2048 bits = 64 "limbs" of 32 bits, least significant limb first.
#define BN 64                                  // 32-bit limbs, little endian
typedef uint32_t limb;
// The prime p of RFC 3526 group 14, a standard, well-studied "safe prime" (p = 2q + 1, q prime).
static const char MODP14[] =
"FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DD"
"EF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
"EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
"83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
"E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF6955817183995497CEA956AE515D2261898FA0510"
"15728E5A8AACAA68FFFFFFFFFFFFFFFF";
static limb bn_p[BN], bn_rr[BN], bn_pinv;      // p, R^2 mod p (R = 2^2048), -p^-1 mod 2^32 (Montgomery constants)

static void bn_from_bytes(limb *r, const unsigned char *b) {   // 256 bytes big endian
    for (int i = 0; i < BN; i++) { const unsigned char *q = b + 256 - 4 * (i + 1); r[i] = (limb)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]; }
}
static void bn_to_bytes(unsigned char *b, const limb *r) {
    for (int i = 0; i < BN; i++) { unsigned char *q = b + 256 - 4 * (i + 1); q[0] = r[i] >> 24; q[1] = r[i] >> 16; q[2] = r[i] >> 8; q[3] = r[i]; }
}
// -1 / 0 / 1 like memcmp, comparing from the most significant limb.
static int bn_cmp(const limb *a, const limb *b) {
    for (int i = BN - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
static void bn_sub(limb *a, const limb *b) {   // a -= b
    uint64_t br = 0;
    for (int i = 0; i < BN; i++) { uint64_t d = (uint64_t)a[i] - b[i] - br; a[i] = (limb)d; br = (d >> 32) & 1; }
}
// One-time setup: parse p from hex and compute the constants Montgomery multiplication needs.
// pinv: Newton's iteration doubles the correct bits each round (5 rounds = 32 bits) of p^-1 mod 2^32.
static void bn_init(void) {
    if (bn_pinv) return;
    unsigned char b[256];
    for (int i = 0; i < 256; i++) { unsigned v; sscanf(MODP14 + 2 * i, "%2x", &v); b[i] = v; }
    bn_from_bytes(bn_p, b);
    limb inv = bn_p[0]; for (int i = 0; i < 5; i++) inv *= 2 - bn_p[0] * inv;
    bn_pinv = -inv;
    memset(bn_rr, 0, sizeof bn_rr); bn_rr[0] = 1;   // R^2 mod p = 2^4096 mod p, by doubling
    for (int k = 0; k < 4096; k++) {
        limb top = bn_rr[BN - 1] >> 31;
        for (int i = BN - 1; i > 0; i--) bn_rr[i] = bn_rr[i] << 1 | bn_rr[i - 1] >> 31;
        bn_rr[0] <<= 1;
        if (top || bn_cmp(bn_rr, bn_p) >= 0) bn_sub(bn_rr, bn_p);
    }
}
// Montgomery multiplication: r = a*b/R mod p, using only multiplications and shifts (no slow division).
// Numbers kept "in Montgomery form" (x*R mod p) multiply into Montgomery form again; bn_pow converts
// in and out. Standard word-by-word (CIOS) algorithm, with two extra limbs for the carries.
static void bn_mont(limb *r, const limb *a, const limb *b) {   // r = a*b/R mod p
    limb t[BN + 2] = {0};
    for (int i = 0; i < BN; i++) {
        uint64_t c = 0;
        for (int j = 0; j < BN; j++) { c += (uint64_t)t[j] + (uint64_t)a[j] * b[i]; t[j] = (limb)c; c >>= 32; }
        c += t[BN]; t[BN] = (limb)c; t[BN + 1] = (limb)(c >> 32);
        limb m = t[0] * bn_pinv;
        c = (uint64_t)t[0] + (uint64_t)m * bn_p[0]; c >>= 32;
        for (int j = 1; j < BN; j++) { c += (uint64_t)t[j] + (uint64_t)m * bn_p[j]; t[j - 1] = (limb)c; c >>= 32; }
        c += t[BN]; t[BN - 1] = (limb)c; t[BN] = t[BN + 1] + (limb)(c >> 32);
    }
    if (t[BN] || bn_cmp(t, bn_p) >= 0) bn_sub(t, bn_p);
    memcpy(r, t, BN * sizeof(limb));
}
// r = base^e mod p, e big endian of n bytes; all values plain (not Montgomery)
// Square-and-multiply, scanning the exponent's bits from the most significant one.
static void bn_pow(limb *r, const limb *base, const unsigned char *e, int n) {
    limb b[BN], x[BN], one[BN] = {1};
    bn_init();
    bn_mont(b, base, bn_rr);
    bn_mont(x, one, bn_rr);
    for (int i = 0; i < n; i++)
        for (int k = 7; k >= 0; k--) { bn_mont(x, x, x); if (e[i] >> k & 1) bn_mont(x, x, b); }
    bn_mont(r, x, one);
}
// valid public value: 1 < y < p-1 and y in the order-q subgroup (y^q == 1)
// Rejecting 0, 1, p-1 and values outside the subgroup stops a malicious peer from forcing the shared
// secret into a tiny set of values it could guess.
static int bn_valid(const limb *y) {
    limb one[BN] = {1}, pm1[BN], r[BN]; unsigned char q[256];
    bn_init();
    memcpy(pm1, bn_p, sizeof pm1); pm1[0] -= 1;
    if (bn_cmp(y, one) <= 0 || bn_cmp(y, pm1) >= 0) return 0;
    bn_to_bytes(q, pm1);                                   // q = (p-1)/2
    for (int i = 255; i >= 0; i--) q[i] = q[i] >> 1 | (i ? q[i - 1] << 7 : 0);
    bn_pow(r, y, q, 256);
    return !bn_cmp(r, one);
}
