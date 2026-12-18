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
