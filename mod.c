// Peggle Deluxe 1.01 (Steam) - online Duel mod.
// Built as a bass.dll proxy: every BASS_* export forwards to bass_orig.dll (bass.spec).
// Addresses are for the game exe (base 0x400000), cross-checked with
// Thunderball (decomp) and Haggle (mod SDK). See PIANO.md for the design.
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef unsigned char u8;
typedef unsigned int u32;

// ---------------------------------------------------------------- game layout
#define APP_PTR        0x00687394          // ThunderballApp*
#define APP_BOARD      0x7b8               // Board*
#define BOARD_LOGIC    0x154               // LogicMgr*
#define LOGIC_STATE    0x004               // 1 PreShot, 2 Shot, 3 PostShot ...
#define LOGIC_ISDUEL   0x124
#define LOGIC_PLAYER   0x128               // player whose turn it is (0/1)
#define LOGIC_ANGLE    0x0e0               // gun angle (radians)

#define FN_BOARD_UPDATE   0x00410e10
#define FN_LOGIC_UPDATE   0x004730d0
#define FN_BEGINSHOT      0x0046ac70
#define FN_MOUSEDOWN      0x00472810
#define FN_MOUSEUP        0x0045ebb0
#define FN_MOUSEMOVE      0x0043d5d0
#define FN_MOUSEDRAG      0x0043d620
#define FN_MOUSEWHEEL     0x0043d6a0
#define FN_GETSYNCPOINT   0x004249c0       // Board::GetSyncPoint() -> DataWriter*
#define FN_SETSYNCPOINT   0x00424a70       // Board::SetSyncPoint(DataWriter*, bool)
#define FN_SETGUNANGLE    0x00436fd0       // LogicMgr::SetGunAngle(float rad)
#define DATAWRITER_VTBL   0x0060db08

enum { ST_PRESHOT = 1 };

typedef struct { void *vtbl; void *file; u8 *mem; u32 pos; u32 len; u8 b14; int i18; } DataWriter;

typedef void  (__thiscall *Void_t)(void *);
typedef void  (__thiscall *BeginShot_t)(void *, char);
typedef char  (__thiscall *MouseDown_t)(void *, int, int, int, char, char);
typedef char  (__thiscall *MouseUp_t)(void *, int, int, int, char);
typedef char  (__thiscall *MouseXY_t)(void *, int, int);
typedef char  (__thiscall *MouseWheel_t)(void *, int);
typedef DataWriter *(__thiscall *GetSyncPoint_t)(void *);
typedef char  (__thiscall *SetSyncPoint_t)(void *, DataWriter *, char);
typedef void  (__thiscall *SetGunAngle_t)(void *, float);

static Void_t       o_board_update, o_logic_update;
static BeginShot_t  o_beginshot;
static MouseDown_t  o_mousedown;
static MouseUp_t    o_mouseup;
static MouseXY_t    o_mousemove, o_mousedrag;
static MouseWheel_t o_mousewheel;

static char *board(void) { char *app = *(char **)APP_PTR; return app ? *(char **)(app + APP_BOARD) : 0; }
static int  st(char *l)  { return *(int *)(l + LOGIC_STATE); }
static int  cur(char *l) { return *(int *)(l + LOGIC_PLAYER); }
static int  duel(char *l) { return l && *(u8 *)(l + LOGIC_ISDUEL); }
// states that belong to a shot in flight / its aftermath
static int shot_state(int s) { return s == 2 || s == 3 || s == 4 || s == 6 || s == 7 || s == 10; }

// ---------------------------------------------------------------- log
static void logf_(const char *fmt, ...) {
    FILE *f = fopen("peggle-online.log", "a"); if (!f) return;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc('\n', f); fclose(f);
}

// ---------------------------------------------------------------- hooks
static void patch(u32 at, const u8 *b, int n) {
    DWORD old;
    VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, old, &old);
}

// 5-byte jmp detour. n = whole prologue instructions moved to the trampoline,
// checked by hand per target. Only Board::Update has a rel32 call in it (offset 3).
static void *hook(u32 at, void *fn, int n) {
    u8 *t = VirtualAlloc(0, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    u8 *p = (u8 *)at; DWORD old;
    memcpy(t, p, n);
    if (at == FN_BOARD_UPDATE) {
        u32 dst = at + 8 + *(int *)(p + 4);
        *(int *)(t + 4) = (int)(dst - ((u32)t + 8));
    }
    t[n] = 0xE9; *(int *)(t + n + 1) = (int)((at + n) - ((u32)t + n + 5));
    VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(int *)(p + 1) = (int)((u32)fn - (at + 5));
    for (int i = 5; i < n; i++) p[i] = 0x90;
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return t;
}

// ---------------------------------------------------------------- net
enum { M_HELLO = 1, M_SNAP, M_ACK, M_SHOT, M_CLICK, M_TICK, M_DONE, M_AIM, M_READY };
#define VERSION 2
#define PORT_DEFAULT 27615

static int is_host, enabled, me;          // me = my player index: host 0, guest 1
static char peer_addr[128] = "127.0.0.1";
static int port = PORT_DEFAULT;
static volatile SOCKET sock = INVALID_SOCKET;
static volatile int connected;
static CRITICAL_SECTION slock;            // one writer at a time

typedef struct Msg { struct Msg *next; u8 type; u32 len; u8 data[]; } Msg;
static CRITICAL_SECTION qlock;
static Msg *qhead, *qtail;

static int send_all(SOCKET s, const void *b, int n) {
    const char *p = b; while (n > 0) { int k = send(s, p, n, 0); if (k <= 0) return 0; p += k; n -= k; } return 1;
}
static int recv_all(SOCKET s, void *b, int n) {
    char *p = b; while (n > 0) { int k = recv(s, p, n, 0); if (k <= 0) return 0; p += k; n -= k; } return 1;
}
static void net_send(u8 type, const void *data, u32 len) {
    EnterCriticalSection(&slock);
    SOCKET s = sock;
    if (connected && s != INVALID_SOCKET) {
        u8 h[5]; memcpy(h, &len, 4); h[4] = type;
        if (!send_all(s, h, 5) || (len && !send_all(s, data, len))) { connected = 0; shutdown(s, SD_BOTH); }
    }
    LeaveCriticalSection(&slock);
}

static void set_title(const char *status);

static void enqueue(Msg *m) {
    EnterCriticalSection(&qlock);
    if (qtail) qtail->next = m; else qhead = m; qtail = m;
    LeaveCriticalSection(&qlock);
}
// Both sides send HELLO first. A connection that does not answer with our HELLO
// within 15 s (scanners hit public tunnel addresses too) is dropped; a valid new
// one replaces the old (e.g. half-open after the friend's network dropped).
static void session(SOCKET s) {
    BOOL one = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one);
    DWORD to = 15000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);
    u8 hello[9] = { 4, 0, 0, 0, M_HELLO }; u32 v = VERSION; memcpy(hello + 5, &v, 4);
    u8 rh[9]; u32 rv = 0;
    if (!send_all(s, hello, 9) || !recv_all(s, rh, 9) || memcmp(rh, hello, 5)) { closesocket(s); return; }
    memcpy(&rv, rh + 5, 4);
    if (rv != VERSION) { set_title("ERRORE: versioni della mod diverse, reinstallate entrambi"); closesocket(s); return; }
    to = 0; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);
    EnterCriticalSection(&slock);
    SOCKET old = sock; sock = s; connected = 1;
    LeaveCriticalSection(&slock);
    if (old != INVALID_SOCKET) shutdown(old, SD_BOTH);
    Msg *hm = malloc(sizeof(Msg) + 4); hm->next = 0; hm->type = M_HELLO; hm->len = 4; memcpy(hm->data, &rv, 4);
    enqueue(hm);
    set_title(is_host ? "amico connesso" : "connesso all'host");
    for (;;) {
        u8 h[5]; u32 len;
        if (!recv_all(s, h, 5)) break;
        memcpy(&len, h, 4);
        if (len > (64u << 20)) break;
        Msg *m = malloc(sizeof(Msg) + len); m->next = 0; m->type = h[4]; m->len = len;
        if (len && !recv_all(s, m->data, len)) { free(m); break; }
        enqueue(m);
    }
    EnterCriticalSection(&slock);
    int current = sock == s;
    if (current) { connected = 0; sock = INVALID_SOCKET; }
    LeaveCriticalSection(&slock);
    closesocket(s);
    if (current) set_title(is_host ? "amico disconnesso, in attesa..." : "disconnesso, riconnessione...");
}

int upnp_map(int port, char *ext_ip, int ext_len);   // upnp.cpp

// ---------------------------------------------------------------- Cloudflare tunnel
// If cloudflared.exe sits in the game folder the mod runs it itself: the host
// opens a quick tunnel (address shown in the title and copied to the clipboard),
// the guest runs "cloudflared access" to the address in the ini or, if that is
// empty, to the one it finds in the clipboard. A job object kills it with the game.
static int have_cf;
static HANDLE cf_job;
static char tunnel_host[128], code[8];
#include "ntfy.h"

static HANDLE cf_spawn(const char *args) {
    if (!cf_job) {
        cf_job = CreateJobObjectA(0, 0);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {0};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(cf_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
    SECURITY_ATTRIBUTES sa = { sizeof sa, 0, TRUE };
    HANDLE f = CreateFileA("cloudflared.log", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, 0, 0);
    STARTUPINFOA si = { sizeof si }; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = f;
    PROCESS_INFORMATION pi; char cmd[400];
    snprintf(cmd, sizeof cmd, "cloudflared.exe %s", args);
    int ok = CreateProcessA(0, cmd, 0, 0, TRUE, CREATE_NO_WINDOW, 0, 0, &si, &pi);
    CloseHandle(f);
    logf_("avvio %s: %s", cmd, ok ? "ok" : "fallito");
    if (!ok) return 0;
    AssignProcessToJobObject(cf_job, pi.hProcess);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

// first "xxx.trycloudflare.com" hostname in txt, without https:// or path
static int find_tunnel(const char *txt, char *out, int n) {
    const char *e = 0, *q = txt, *b;
    while ((q = strstr(q, ".trycloudflare.com"))) e = q++;
    if (!e) return 0;
    b = e;
    while (b > txt && (isalnum((u8)b[-1]) || b[-1] == '-')) b--;
    snprintf(out, n, "%.*s.trycloudflare.com", (int)(e - b), b);
    return e > b;
}

static void clipboard_get(char *out, int n) {
    out[0] = 0;
    if (!OpenClipboard(0)) return;
    HANDLE g = GetClipboardData(CF_TEXT); const char *p = g ? GlobalLock(g) : 0;
    if (p) { snprintf(out, n, "%s", p); GlobalUnlock(g); }
    CloseClipboard();
}

static BOOL CALLBACK find_win(HWND h, LPARAM p);
static void clipboard_set(const char *s) {
    HWND w = 0; EnumWindows(find_win, (LPARAM)&w);   // SetClipboardData needs an owner window
    if (!w || !OpenClipboard(w)) return;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, strlen(s) + 1);
    strcpy(GlobalLock(g), s); GlobalUnlock(g);
    if (!SetClipboardData(CF_TEXT, g)) GlobalFree(g);
    CloseClipboard();
}

static void host_waiting(void) {
    char msg[200];
    if (code[0])        snprintf(msg, sizeof msg, "codice per l'amico: %s - %s", code, tunnel_host[0] ? "in attesa dell'amico" : "apertura del tunnel...");
    else if (tunnel_host[0]) snprintf(msg, sizeof msg, "in attesa dell'amico - indirizzo da mandargli (gia' copiato): %s", tunnel_host);
    else if (have_cf)   snprintf(msg, sizeof msg, "apertura del tunnel Cloudflare...");
    else                snprintf(msg, sizeof msg, "in attesa dell'amico sulla porta %d", port);
    set_title(msg);
}

static DWORD WINAPI host_tunnel_thread(LPVOID unused) {
    char buf[8192];
    for (int i = 0; i < 90 && !tunnel_host[0]; i++) {
        Sleep(1000);
        FILE *f = fopen("cloudflared.log", "rb"); if (!f) continue;
        buf[fread(buf, 1, sizeof buf - 1, f)] = 0; fclose(f);
        find_tunnel(buf, tunnel_host, sizeof tunnel_host);
    }
    if (!tunnel_host[0]) { set_title("ERRORE: tunnel Cloudflare non partito (vedi cloudflared.log)"); return 0; }
    if (code[0]) {   // publish the address under the code, once the name resolves
        for (int i = 0; i < 40 && !dns_ready(tunnel_host); i++) Sleep(3000);
        int ok = 0;
        for (int i = 0; i < 5 && !(ok = ntfy(code, tunnel_host, 0, 0) >= 0); i++) Sleep(3000);
        logf_("pubblicato indirizzo per il codice %s: %s", code, ok ? "ok" : "ERRORE");
        if (!ok) set_title("ERRORE: non riesco a pubblicare il codice (ntfy.sh)");
    } else clipboard_set(tunnel_host);
    if (!connected) host_waiting();
    return 0;
}

static DWORD WINAPI host_session(LPVOID s) {
    session((SOCKET)s);
    if (!connected) host_waiting();
    return 0;
}

static DWORD WINAPI net_thread(LPVOID unused) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    if (is_host) {
        SOCKET ls = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = INADDR_ANY;
        if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 4)) {
            logf_("bind/listen sulla porta %d fallito (%d)", port, WSAGetLastError());
            set_title("ERRORE: porta occupata");
            return 0;
        }
        if (have_cf) {
            char args[100]; snprintf(args, sizeof args, "tunnel --no-autoupdate --url tcp://localhost:%d", port);
            if (cf_spawn(args)) CreateThread(0, 0, host_tunnel_thread, 0, 0, 0); else have_cf = 0;
            host_waiting();
        } else {
            char ip[64] = "", msg[160];
            if (upnp_map(port, ip, sizeof ip))
                snprintf(msg, sizeof msg, "in attesa dell'amico - indirizzo da dargli: %s porta %d", ip, port);
            else
                snprintf(msg, sizeof msg, "in attesa dell'amico sulla porta %d (UPnP non disponibile: apri la porta TCP sul router)", port);
            set_title(msg);
        }
        for (;;) { SOCKET s = accept(ls, 0, 0); if (s != INVALID_SOCKET) CreateThread(0, 0, host_session, (LPVOID)s, 0, 0); }
    }
    HANDLE access = 0; char want[128], clip[512];
    set_title("connessione all'host...");
    for (;;) {
        const char *target = peer_addr; int tport = port;
        if (have_cf && (!peer_addr[0] || strstr(peer_addr, "trycloudflare.com"))) {
            // tunnel: (re)start cloudflared access for the address in the ini or in the clipboard
            if (peer_addr[0]) find_tunnel(peer_addr, want, sizeof want);
            else if (code[0]) {   // look the code up; re-check while not connected (host may restart)
                static char resp[16384];
                if (ntfy(code, 0, resp, sizeof resp) < 0 || !find_tunnel(resp, want, sizeof want)) want[0] = 0;
            } else { clipboard_get(clip, sizeof clip); if (!find_tunnel(clip, want, sizeof want)) want[0] = 0; }
            if (!want[0]) {
                static int asked;
                if (!tunnel_host[0] && !asked++) {
                    char m[120];
                    if (code[0]) snprintf(m, sizeof m, "cerco la partita con codice %s (l'host deve aver avviato il gioco)...", code);
                    else snprintf(m, sizeof m, "copia l'indirizzo ....trycloudflare.com che ti ha mandato l'amico");
                    set_title(m);
                }
                Sleep(code[0] ? 4000 : 1000); continue;
            }
            if (strcmp(want, tunnel_host)) {
                if (access) { TerminateProcess(access, 0); CloseHandle(access); }
                char args[300]; snprintf(args, sizeof args, "access tcp --hostname %s --url 127.0.0.1:%d", want, port + 1);
                access = cf_spawn(args);
                strcpy(tunnel_host, want);
                set_title("connessione all'host tramite Cloudflare...");
                Sleep(3000);
            }
            target = "127.0.0.1"; tport = port + 1;
        }
        struct hostent *he = gethostbyname(target);
        if (he) {
            SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
            struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(tport);
            memcpy(&a.sin_addr, he->h_addr_list[0], 4);
            if (!connect(s, (struct sockaddr *)&a, sizeof a)) session(s); else closesocket(s);
        }
        Sleep(2000);
    }
}

// ---------------------------------------------------------------- sync
// A shot = the shooter's full board snapshot taken right after BeginShot (the
// same point the game's own replay uses) + its in-flight clicks tagged with a
// step counter. The watcher replays it and never runs ahead of the shooter.
// At every PreShot the host sends a snapshot (SNAP); nobody may shoot until the
// guest has applied it and ACKed, so every turn starts from identical state.

typedef struct { u32 step; int x, y, btn; u8 kind, b1, b2, pad; } Click;   // kind 0 down, 1 up
#define MAXCLICK 512

static int shooting;               // I fired, my shot is in progress
static int following;              // replaying the opponent's shot
static u32 step;                   // LogicMgr::Update calls since the shot started
static u32 remote_step;            // shooter's last reported step
static int remote_done;
static Click clicks[MAXCLICK]; static int nclick, clickpos;
static int injecting;
static int prev_state = -1;
static u32 snap_seq, ack_seq;      // host
static int synced;                 // guest: host SNAP applied for this PreShot
static Msg *pending_snap;          // guest
static float last_aim = 1e9f; static int aim_tick;

static int online(char *l) { return enabled && connected && duel(l); }

static void send_snapshot(u8 type, u32 seq) {
    DataWriter *w = ((GetSyncPoint_t)FN_GETSYNCPOINT)(board());
    if (!w) return;
    u32 len = 4 + w->pos; u8 *buf = malloc(len);
    memcpy(buf, &seq, 4); memcpy(buf + 4, w->mem, w->pos);
    net_send(type, buf, len); free(buf);
    ((void (__thiscall *)(void *, int))(*(void ***)w)[0])(w, 1);   // delete w
    logf_("inviato %s seq=%u (%u byte)", type == M_SNAP ? "SNAP" : "SHOT", seq, len - 4);
}

static int apply_snapshot(Msg *m) {
    DataWriter w = {0};
    w.vtbl = (void *)DATAWRITER_VTBL; w.mem = m->data + 4; w.pos = w.len = m->len - 4;
    char ok = ((SetSyncPoint_t)FN_SETSYNCPOINT)(board(), &w, 0);
    logf_("applicato %s (%u byte) ok=%d", m->type == M_SNAP ? "SNAP" : "SHOT", m->len - 4, ok);
    return ok;
}

// may the local player touch the board right now?
static int local_may_act(char *l) {
    if (!online(l)) return 1;
    if (following || cur(l) != me) return 0;
    if (st(l) == ST_PRESHOT) return is_host ? ack_seq == snap_seq : synced;
    return 1;
}

static void process_messages(char *l) {
    for (;;) {
        EnterCriticalSection(&qlock);
        Msg *m = qhead; if (m) { qhead = m->next; if (!qhead) qtail = 0; }
        LeaveCriticalSection(&qlock);
        if (!m) break;
        int keep = 0;
        switch (m->type) {
        case M_HELLO: {
            u32 v = 0; if (m->len >= 4) memcpy(&v, m->data, 4);
            if (v != VERSION) set_title("ERRORE: versioni della mod diverse");
            // new friend: the host may not shoot until the guest has acked a fresh snapshot
            if (is_host) { ++snap_seq; if (duel(l) && st(l) == ST_PRESHOT && !following) send_snapshot(M_SNAP, snap_seq); }
            break; }
        case M_READY:   // guest entered the Duel (maybe much later): send it the current turn
            if (is_host && duel(l) && st(l) == ST_PRESHOT && !following && !shooting) send_snapshot(M_SNAP, ++snap_seq);
            break;
        case M_SNAP:
            if (!is_host) { if (pending_snap) free(pending_snap); pending_snap = m; keep = 1; synced = 0; }
            break;
        case M_ACK: if (m->len >= 4) memcpy(&ack_seq, m->data, 4); break;
        case M_SHOT:
            if (duel(l) && apply_snapshot(m)) {
                following = 1; shooting = 0; step = remote_step = 0; remote_done = 0; nclick = clickpos = 0;
            }
            break;
        case M_CLICK: if (nclick < MAXCLICK && m->len == sizeof(Click)) memcpy(&clicks[nclick++], m->data, sizeof(Click)); break;
        case M_TICK: if (m->len >= 4) memcpy(&remote_step, m->data, 4); break;
        case M_DONE: remote_done = 1; break;
        case M_AIM:
            if (online(l) && cur(l) != me && st(l) == ST_PRESHOT && m->len >= 4) {
                float a; memcpy(&a, m->data, 4); ((SetGunAngle_t)FN_SETGUNANGLE)(l, a);
            }
            break;
        }
        if (!keep) free(m);
    }
}

// ---------------------------------------------------------------- hook bodies
static void __fastcall h_board_update(char *self, void *edx) {
    char *l = *(char **)(self + BOARD_LOGIC);
    process_messages(l);
    if (!online(l)) { following = shooting = 0; prev_state = -1; o_board_update(self); return; }

    // guest: adopt the host's turn snapshot once idle at PreShot
    if (!is_host && pending_snap && !following && st(l) == ST_PRESHOT) {
        u32 seq; memcpy(&seq, pending_snap->data, 4);
        if (apply_snapshot(pending_snap)) { synced = 1; net_send(M_ACK, &seq, 4); }
        free(pending_snap); pending_snap = 0;
    }
    // guest waiting in the Duel without the host's turn: ask for it (about once a second)
    static int ready_tick;
    if (!is_host && !synced && !pending_snap && !following && st(l) == ST_PRESHOT && ++ready_tick % 60 == 0) net_send(M_READY, 0, 0);
    // watcher: never run ahead of the shooter (one Board::Update can do ~10 steps)
    if (following && !remote_done && step + 12 > remote_step) return;

    o_board_update(self);

    int s = st(l);
    if (shooting) {
        net_send(M_TICK, &step, 4);
        if (!shot_state(s)) { shooting = 0; net_send(M_DONE, 0, 0); }
    }
    if (following && remote_done && clickpos >= nclick && !shot_state(s)) following = 0;
    if (s != ST_PRESHOT) synced = 0;
    if (is_host && s == ST_PRESHOT && prev_state != ST_PRESHOT && !following) send_snapshot(M_SNAP, ++snap_seq);
    prev_state = following ? -1 : s;

    if (s == ST_PRESHOT && cur(l) == me && ++aim_tick % 3 == 0) {
        float a = *(float *)(l + LOGIC_ANGLE);
        if (a != last_aim) { last_aim = a; net_send(M_AIM, &a, 4); }
    }
}

static void __fastcall h_logic_update(char *self, void *edx) {
    if (following) {
        injecting = 1;
        while (clickpos < nclick && clicks[clickpos].step <= step) {
            Click *c = &clicks[clickpos++];
            if (c->kind == 0) o_mousedown(self, c->x, c->y, c->btn, c->b1, c->b2);
            else o_mouseup(self, c->x, c->y, c->btn, c->b1);
        }
        injecting = 0;
        step++;
    } else if (shooting) step++;
    o_logic_update(self);
}

static void __fastcall h_beginshot(char *self, void *edx, char replay_point) {
    o_beginshot(self, replay_point);
    if (online(self) && cur(self) == me && !following) {
        shooting = 1; step = 0;
        send_snapshot(M_SHOT, 0);
    }
}

static void send_click(char *l, u8 kind, int x, int y, int btn, char b1, char b2) {
    if (!shooting || !shot_state(st(l))) return;
    Click c = { step, x, y, btn, kind, (u8)b1, (u8)b2, 0 };
    net_send(M_CLICK, &c, sizeof c);
}

static char __fastcall h_mousedown(char *self, void *edx, int x, int y, int btn, char b1, char b2) {
    if (!injecting) {
        if (!local_may_act(self)) return 1;
        if (online(self)) send_click(self, 0, x, y, btn, b1, b2);
    }
    return o_mousedown(self, x, y, btn, b1, b2);
}
static char __fastcall h_mouseup(char *self, void *edx, int x, int y, int btn, char b1) {
    if (!injecting) {
        if (!local_may_act(self)) return 1;
        if (online(self)) send_click(self, 1, x, y, btn, b1, 0);
    }
    return o_mouseup(self, x, y, btn, b1);
}
static char __fastcall h_mousemove(char *self, void *edx, int x, int y) {
    return local_may_act(self) ? o_mousemove(self, x, y) : 1;
}
static char __fastcall h_mousedrag(char *self, void *edx, int x, int y) {
    return local_may_act(self) ? o_mousedrag(self, x, y) : 1;
}
static char __fastcall h_mousewheel(char *self, void *edx, int d) {
    return local_may_act(self) ? o_mousewheel(self, d) : 1;
}

// ---------------------------------------------------------------- status in the window title
static char status[200];
static BOOL CALLBACK find_win(HWND h, LPARAM p) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h)) { *(HWND *)p = h; return FALSE; }
    return TRUE;
}
static void set_title(const char *s) {
    snprintf(status, sizeof status, "Peggle Online %s - %s", is_host ? "(host)" : "(ospite)", s);
    logf_("%s", status);
    HWND h = 0; EnumWindows(find_win, (LPARAM)&h);
    if (h) SetWindowTextA(h, status);
}
static DWORD WINAPI title_thread(LPVOID unused) {   // the game sets its own title later
    for (;;) { Sleep(2000); HWND h = 0; EnumWindows(find_win, (LPARAM)&h); if (h && status[0]) SetWindowTextA(h, status); }
}

// ---------------------------------------------------------------- config / init
static void config(void) {
    char mode[16], buf[128];
    const char *ini = ".\\peggle-online.ini";
    GetPrivateProfileStringA("online", "mode", "off", mode, sizeof mode, ini);
    GetPrivateProfileStringA("online", "address", "", peer_addr, sizeof peer_addr, ini);
    GetPrivateProfileStringA("online", "code", "", code, sizeof code, ini);
    have_cf = GetPrivateProfileIntA("online", "tunnel", 1, ini) && GetFileAttributesA("cloudflared.exe") != INVALID_FILE_ATTRIBUTES;
    port = GetPrivateProfileIntA("online", "port", PORT_DEFAULT, ini);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_MODE", buf, sizeof mode)) strcpy(mode, buf);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_ADDRESS", buf, sizeof buf)) strcpy(peer_addr, buf);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_PORT", buf, sizeof buf)) port = atoi(buf);
    is_host = !_stricmp(mode, "host");
    enabled = is_host || !_stricmp(mode, "join");
    me = is_host ? 0 : 1;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    // only touch the exact game build we know (bytes at LogicMgr::Update)
    if (IsBadReadPtr((void *)FN_LOGIC_UPDATE, 4) || *(u32 *)FN_LOGIC_UPDATE != 0x83ec8b55) {
        logf_("eseguibile non riconosciuto: mod disattivata");
        return TRUE;
    }
    config();
    logf_("mod caricata: mode=%s address=%s port=%d", enabled ? (is_host ? "host" : "join") : "off", peer_addr, port);
    if (GetPrivateProfileIntA("online", "sblocca", 0, ".\\peggle-online.ini")) {
        // Duel button lock (jge -> jmp) and PlayerInfo::IsLevelUnlocked -> true
        static const u8 duel[] = { 0xEB }, lvl[] = { 0xB0, 0x01, 0xC2, 0x08, 0x00 };
        patch(0x004a9246, duel, sizeof duel);
        patch(0x004036b0, lvl, sizeof lvl);
        logf_("Duello e livelli sbloccati");
    }
    if (!enabled) return TRUE;
    InitializeCriticalSection(&qlock);
    InitializeCriticalSection(&slock);
    o_board_update = hook(FN_BOARD_UPDATE, h_board_update, 8);
    o_logic_update = hook(FN_LOGIC_UPDATE, h_logic_update, 6);
    o_beginshot    = hook(FN_BEGINSHOT,    h_beginshot,    6);
    o_mousedown    = hook(FN_MOUSEDOWN,    h_mousedown,    5);
    o_mouseup      = hook(FN_MOUSEUP,      h_mouseup,      6);
    o_mousemove    = hook(FN_MOUSEMOVE,    h_mousemove,    10);
    o_mousedrag    = hook(FN_MOUSEDRAG,    h_mousedrag,    6);
    o_mousewheel   = hook(FN_MOUSEWHEEL,   h_mousewheel,   5);
    CreateThread(0, 0, net_thread, 0, 0, 0);
    CreateThread(0, 0, title_thread, 0, 0, 0);
    return TRUE;
}
