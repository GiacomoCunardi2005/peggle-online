// Code -> tunnel address exchange through ntfy.sh (free, no account).
// The host publishes its tunnel host name to topic peggle-online-v1-<code>,
// the guest reads the newest message of that topic (ntfy keeps them ~12 h).
#include <winhttp.h>
#include <bcrypt.h>
#include <ctype.h>
#include <stdio.h>

// ---- keys derived from the 4-digit code (PBKDF2-SHA256, deliberately slow)
// The topic name does not reveal the code, and the connection is authenticated
// with a second key: someone without the code can neither read the topic by
// guessing cheaply nor pass the handshake. 4 digits are still only 10000
// choices: this stops casual intruders, not a determined brute force.
static void pbkdf2(const char *code, const char *salt, unsigned char *out, int n) {
    BCRYPT_ALG_HANDLE a;
    BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCryptDeriveKeyPBKDF2(a, (PUCHAR)code, (ULONG)strlen(code), (PUCHAR)salt, (ULONG)strlen(salt), 200000, out, n, 0);
    BCryptCloseAlgorithmProvider(a, 0);
}
static void hmac256(const unsigned char *key, int kn, const unsigned char *msg, int mn, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a; BCRYPT_HASH_HANDLE h;
    BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCryptCreateHash(a, &h, 0, 0, (PUCHAR)key, kn, 0);
    BCryptHashData(h, (PUCHAR)msg, mn, 0);
    BCryptFinishHash(h, out, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(a, 0);
}
static void topic_of(const char *code, char *out /* 48 */) {
    unsigned char k[16]; pbkdf2(code, "peggle-online topic v3", k, 16);
    strcpy(out, "peggle-online-");
    for (int i = 0; i < 16; i++) sprintf(out + 14 + 2 * i, "%02x", k[i]);
}

// HTTPS GET (body == 0) or POST to host+path. Returns bytes read, -1 on error.
static int https(const wchar_t *host, const char *p, const char *body, char *out, int n) {
    wchar_t wp[256];
    MultiByteToWideChar(CP_ACP, 0, p, -1, wp, 256);
    int got = -1;
    HINTERNET s = WinHttpOpen(L"peggle-online", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0), c = 0, r = 0;
    if (s) c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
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
static int ntfy(const char *code, const char *body, char *out, int n) {
    static char topic[48], for_code[8];
    if (strcmp(for_code, code)) { topic_of(code, topic); strcpy(for_code, code); }
    char p[96];
    snprintf(p, sizeof p, body ? "/%s" : "/%s/json?poll=1&since=12h", topic);
    return https(L"ntfy.sh", p, body, out, n);
}

// does the name resolve on public DNS yet? (asked over HTTPS, so no local cache gets an NXDOMAIN)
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
static int valid_tunnel(const char *h) {
    size_t n = strlen(h), k = strlen(".trycloudflare.com");
    if (n <= k || n > 120 || strcmp(h + n - k, ".trycloudflare.com")) return 0;
    for (size_t i = 0; i < n - k; i++) if (!isalnum((unsigned char)h[i]) && h[i] != '-') return 0;
    return 1;
}
// next message text after *p, 0 when none
static int next_msg(const char **p, char *msg, int n) {
    const char *q = strstr(*p, "\"message\":\"");
    if (!q) return 0;
    q += 11; int i = 0;
    while (*q && *q != '"' && i < n - 1) msg[i++] = *q++;
    msg[i] = 0; *p = q;
    return 1;
}
static int code_owner(const char *resp, char *owner, int n) {
    char msg[256], kind, id[40]; const char *p = resp;
    while (next_msg(&p, msg, sizeof msg))
        if (sscanf(msg, "%c %39s", &kind, id) == 2 && (kind == 'R' || kind == 'T')) { snprintf(owner, n, "%s", id); return 1; }
    return 0;
}
static int code_lookup(const char *resp, char *out, int n) {
    char owner[40], msg[256], kind, id[40], host[160]; const char *p = resp;
    out[0] = 0;
    if (!code_owner(resp, owner, sizeof owner)) return 0;
    while (next_msg(&p, msg, sizeof msg))
        if (sscanf(msg, "%c %39s %159s", &kind, id, host) == 3 && kind == 'T' && !strcmp(id, owner) && valid_tunnel(host))
            snprintf(out, n, "%s", host);   // newest wins
    return out[0] != 0;
}
static void random_hex(char *out, int bytes) {
    unsigned char b[32]; BCryptGenRandom(0, b, bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    for (int i = 0; i < bytes; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

// ---- the only game build the addresses are for: Peggle Deluxe 1.01 (Steam), unwrapped exe
#define GAME_SHA256 "fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13"
static int sha256_file(const char *path, char hex[65]) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    BCRYPT_ALG_HANDLE a; BCRYPT_HASH_HANDLE h; unsigned char d[32]; DWORD k;
    static unsigned char buf[65536];
    BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, 0);
    BCryptCreateHash(a, &h, 0, 0, 0, 0, 0);
    while (ReadFile(f, buf, sizeof buf, &k, 0) && k) BCryptHashData(h, buf, k, 0);
    BCryptFinishHash(h, d, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(a, 0); CloseHandle(f);
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", d[i]);
    return 1;
}
// ---- SPEKE: password-authenticated key exchange over the 2048-bit MODP group (RFC 3526 #14).
// Generator from the code: g = H(code)^2 mod p (in the prime-order subgroup). Each side
// sends g^x; both get K = g^(xy). Somebody without the code learns nothing they can test
// guesses against offline: every guess costs one connection (and the host stops after 20).
// ponytail: plain Montgomery modexp, not constant time; fine for a game handshake.
#include <stdint.h>
#define BN 64                                  // 32-bit limbs, little endian
typedef uint32_t limb;
static const char MODP14[] =
"FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DD"
"EF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
"EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
"83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
"E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF6955817183995497CEA956AE515D2261898FA0510"
"15728E5A8AACAA68FFFFFFFFFFFFFFFF";
static limb bn_p[BN], bn_rr[BN], bn_pinv;

static void bn_from_bytes(limb *r, const unsigned char *b) {   // 256 bytes big endian
    for (int i = 0; i < BN; i++) { const unsigned char *q = b + 256 - 4 * (i + 1); r[i] = (limb)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]; }
}
static void bn_to_bytes(unsigned char *b, const limb *r) {
    for (int i = 0; i < BN; i++) { unsigned char *q = b + 256 - 4 * (i + 1); q[0] = r[i] >> 24; q[1] = r[i] >> 16; q[2] = r[i] >> 8; q[3] = r[i]; }
}
static int bn_cmp(const limb *a, const limb *b) {
    for (int i = BN - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
static void bn_sub(limb *a, const limb *b) {   // a -= b
    uint64_t br = 0;
    for (int i = 0; i < BN; i++) { uint64_t d = (uint64_t)a[i] - b[i] - br; a[i] = (limb)d; br = (d >> 32) & 1; }
}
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
