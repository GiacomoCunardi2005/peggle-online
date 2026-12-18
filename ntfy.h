// Code -> tunnel address exchange through ntfy.sh (free, no account).
// The host publishes its tunnel host name to topic peggle-online-v1-<code>,
// the guest reads the newest message of that topic (ntfy keeps them ~12 h).
#include <winhttp.h>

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
    char p[96];
    snprintf(p, sizeof p, body ? "/peggle-online-v1-%s" : "/peggle-online-v1-%s/json?poll=1&since=12h", code);
    return https(L"ntfy.sh", p, body, out, n);
}

// does the name resolve on public DNS yet? (asked over HTTPS, so no local cache gets an NXDOMAIN)
static int dns_ready(const char *name) {
    char p[200], out[2048];
    snprintf(p, sizeof p, "/resolve?name=%s&type=A", name);
    return https(L"dns.google", p, 0, out, sizeof out) > 0 && strstr(out, "\"Status\":0") && strstr(out, "\"Answer\"");
}
