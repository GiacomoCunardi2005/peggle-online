// Peggle Deluxe 1.01 / 1.0.2, Peggle Nights and Peggle Extreme (Steam) - online Duel mod.
// Built as a bass.dll proxy: every BASS_* export forwards to bass_orig.dll (bass.spec).
// Addresses are for the exact game builds identified in game_build.h (base 0x400000).
// See DESIGN.md for the design.
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ntfy.h"
#include "game_build.h"

typedef unsigned char u8;
typedef unsigned int u32;

// ---------------------------------------------------------------- game layout
#define LOGIC_STATE    0x004               // 1 PreShot, 2 Shot, 3 PostShot ... (same in every build)

typedef struct {
    u32 app_ptr, datawriter_vtbl;
    u32 audio_backend, set_music_tempo;
    u32 board_update, logic_update, beginshot, mousedown, mouseup;
    u32 mousemove, mousedrag, mousewheel;
    u32 get_syncpoint, set_syncpoint, set_gun_angle;
    u32 duel_lock, level_lock, level_picker_lock, challenge_lock;
    u32 character_progress, character_limit, random_character_progress;
    int mousemove_len, mousedrag_len;
    // object offsets: App->Board*, Board->LogicMgr*; LogicMgr: two-player flag, player to move, gun angle (radians)
    u32 app_board, board_logic, l_isduel, l_player, l_angle;
    // Peggle Nights is built with LTCG (this in EAX/EBX, own conventions): non-zero = use the register-convention
    // path, and this is the Board vtable (Update and the mouse methods are hooked there).
    u32 board_vtbl;
} GameLayout;

static const GameLayout layouts[] = {
    [GAME_101] = {
        .app_ptr = 0x00687394, .datawriter_vtbl = 0x0060db08,
        .audio_backend = 0x006874cc, .set_music_tempo = 0x0054b210,
        .board_update = 0x00410e10, .logic_update = 0x004730d0, .beginshot = 0x0046ac70,
        .mousedown = 0x00472810, .mouseup = 0x0045ebb0, .mousemove = 0x0043d5d0,
        .mousedrag = 0x0043d620, .mousewheel = 0x0043d6a0,
        .get_syncpoint = 0x004249c0, .set_syncpoint = 0x00424a70, .set_gun_angle = 0x00436fd0,
        .duel_lock = 0x004a9246, .level_lock = 0x004036b0,
        .level_picker_lock = 0x00493635, .challenge_lock = 0x004a92fd,
        .character_progress = 0x004b2d44,
        .character_limit = 0x00405e30, .random_character_progress = 0x0040f607,
        .mousemove_len = 10, .mousedrag_len = 6,
        .app_board = 0x7b8, .board_logic = 0x154, .l_isduel = 0x124, .l_player = 0x128, .l_angle = 0x0e0,
    },
    [GAME_102] = {
        .app_ptr = 0x0066344c, .datawriter_vtbl = 0x005fde6c,
        .audio_backend = 0x006645b4, .set_music_tempo = 0x0054a2e0,
        .board_update = 0x00410540, .logic_update = 0x004737e0, .beginshot = 0x0046a4f0,
        .mousedown = 0x00472f70, .mouseup = 0x0045e4c0, .mousemove = 0x0043d020,
        .mousedrag = 0x0043d070, .mousewheel = 0x0043d0f0,
        .get_syncpoint = 0x004251c0, .set_syncpoint = 0x00425270, .set_gun_angle = 0x00437840,
        .duel_lock = 0x004ab77d, .level_lock = 0x004035a0,
        .level_picker_lock = 0x00492a75, .challenge_lock = 0x004ab873,
        .character_progress = 0x004b7f48,
        .character_limit = 0x00405b70, .random_character_progress = 0x0040eb02,
        .mousemove_len = 7, .mousedrag_len = 10,
        .app_board = 0x7b8, .board_logic = 0x154, .l_isduel = 0x124, .l_player = 0x128, .l_angle = 0x0e0,
    },
    // Peggle Nights 1.0 (Steam), the game extracted from PeggleNights.exe. Addresses from our own disassembly,
    // cross-checked with the notes in supermandrew/peggleonline (MIT).
    [GAME_NIGHTS] = {
        .app_ptr = 0x006cbe10, .datawriter_vtbl = 0x00670684,
        .board_update = 0x0040e460, .logic_update = 0x004771a0, .beginshot = 0x0046c230,
        .get_syncpoint = 0x00405d00, .set_syncpoint = 0x00405db0, .set_gun_angle = 0x00468d00,
        .app_board = 0x864, .board_logic = 0x720, .l_isduel = 0x1a8, .l_player = 0x1ac, .l_angle = 0x0ec,
        .duel_lock = 0x004c1f51,           // jge after "stage reached >= 1": always open the Duel
        .board_vtbl = 0x006864a4,
    },
    // Peggle Extreme (Steam): the Deluxe 1.01 engine. Every address found by matching Deluxe 1.01's code
    // (relative calls and absolute addresses masked); the patched bytes are checked identical. Extreme has
    // fewer characters, so the two character-limit patches are left out.
    [GAME_EXTREME] = {
        .app_ptr = 0x0068b414, .datawriter_vtbl = 0x006116f0,
        .audio_backend = 0x0068b54c, .set_music_tempo = 0x0054a780,
        .board_update = 0x00410880, .logic_update = 0x00472e30, .beginshot = 0x0046a830,
        .mousedown = 0x00472570, .mouseup = 0x0045e7b0, .mousemove = 0x0043d470,
        .mousedrag = 0x0043d4c0, .mousewheel = 0x0043d540,
        .get_syncpoint = 0x00424870, .set_syncpoint = 0x00424920, .set_gun_angle = 0x00436f70,
        .duel_lock = 0x004a8a36, .level_lock = 0x004036c0,
        .level_picker_lock = 0x004929c5, .challenge_lock = 0x004a8aed,
        .character_progress = 0x004b1ff4,
        .mousemove_len = 10, .mousedrag_len = 6,
        .app_board = 0x7b8, .board_logic = 0x154, .l_isduel = 0x124, .l_player = 0x128, .l_angle = 0x0e0,
    },
};
static const GameLayout *game;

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
typedef void  (__thiscall *SetMusicTempo_t)(void *, double);

static Void_t       o_board_update, o_logic_update;
static BeginShot_t  o_beginshot;
static MouseDown_t  o_mousedown;
static MouseUp_t    o_mouseup;
static MouseXY_t    o_mousemove, o_mousedrag;
static MouseWheel_t o_mousewheel;
static SetMusicTempo_t o_set_music_tempo;

static char *board(void) { char *app = *(char **)game->app_ptr; return app ? *(char **)(app + game->app_board) : 0; }
static int  st(char *l)  { return *(int *)(l + LOGIC_STATE); }
static int  cur(char *l) { return *(int *)(l + game->l_player); }
static int  duel(char *l) { return l && *(u8 *)(l + game->l_isduel); }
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
    if (!at) return;                     // not known for this build
    if (!VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

// 5-byte jmp detour. n = whole prologue instructions moved to the trampoline,
// checked by hand per target. Only Board::Update has a rel32 call in it (offset 3).
static void *hook(u32 at, void *fn, int n) {
    u8 *t = VirtualAlloc(0, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    u8 *p = (u8 *)at; DWORD old;
    memcpy(t, p, n);
    if (at == game->board_update) {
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

// The original tempo setter dereferences the shared BASS instance unconditionally.
static void __fastcall h_set_music_tempo(void *self, void *edx, double tempo) {
    if (*(void *volatile *)game->audio_backend) {
        o_set_music_tempo(self, tempo);
    } else {
        static LONG logged;
        if (!InterlockedExchange(&logged, 1)) logf_("BASS unavailable: tempo change skipped");
    }
}

// ---------------------------------------------------------------- net
enum { M_HELLO = 1, M_SNAP, M_ACK, M_SHOT, M_CLICK, M_TICK, M_DONE, M_AIM, M_READY, M_AUTH, M_SHOTOK, M_STATE };
#define VERSION 4
#define NIGHTS_BIT 0x100   // Deluxe and Nights snapshots are different: never pair them
#define EXTREME_BIT 0x200  // nor with Extreme
#define MAXMSG (1u << 20)                  // biggest message accepted (snapshots are ~8 KB)
#define MAXQUEUE (4u << 20)                // unsent bytes before the link is declared dead
#define PORT_DEFAULT 27615

static int is_host, enabled, me;          // me = my player index: host 0, guest 1
static char peer_addr[128] = "127.0.0.1";
static int port = PORT_DEFAULT;
static unsigned char auth_key[32];        // from the code, see ntfy.h

// One live session at a time. Every session gets a new id; messages of an older
// one (still draining from a dying socket) are dropped, and both queues start empty.
static CRITICAL_SECTION slock;            // sock, sid, connected, out queue
static SOCKET sock = INVALID_SOCKET;
static volatile u32 sid;
static volatile int connected;
#define PREP_ESTIMATE 220                    // seconds a new tunnel usually needs to be reachable (indicative)
static volatile DWORD prep_start;            // host: tunnel started and not yet published (0 = not preparing)
static volatile int lost;                 // the friend was here and the link dropped: Duel paused
static volatile LONG sessions;            // session threads alive (host), capped
static int auth_fail, host_locked;

typedef struct Msg { struct Msg *next; u32 sid; u8 type; u32 len; u8 data[]; } Msg;
static CRITICAL_SECTION qlock;            // in queue
static Msg *qhead, *qtail;
static Msg *ohead, *otail; static u32 obytes;   // out queue, under slock
static HANDLE oev;

static int send_all(SOCKET s, const void *b, int n) {
    const char *p = b; while (n > 0) { int k = send(s, p, n, 0); if (k <= 0) return 0; p += k; n -= k; } return 1;
}
static int recv_all(SOCKET s, void *b, int n) {
    char *p = b; while (n > 0) { int k = recv(s, p, n, 0); if (k <= 0) return 0; p += k; n -= k; } return 1;
}
static void free_list(Msg *m) { while (m) { Msg *n = m->next; free(m); m = n; } }

// Never blocks the game: queue it for the session's sender thread.
static void net_send(u8 type, const void *data, u32 len) {
    EnterCriticalSection(&slock);
    if (connected) {
        Msg *m = malloc(sizeof(Msg) + 5 + len);
        m->next = 0; m->sid = sid; m->type = type; m->len = 5 + len;
        memcpy(m->data, &len, 4); m->data[4] = type; if (len) memcpy(m->data + 5, data, len);
        if (otail) otail->next = m; else ohead = m; otail = m;
        obytes += m->len;
        if (obytes > MAXQUEUE) { logf_("send queue full: connection closed"); shutdown(sock, SD_BOTH); }
        SetEvent(oev);
    }
    LeaveCriticalSection(&slock);
}

typedef struct { SOCKET s; u32 sid; } Sender;
static DWORD WINAPI sender_thread(LPVOID p) {
    Sender me_ = *(Sender *)p; free(p);
    DWORD to = 10000; setsockopt(me_.s, SOL_SOCKET, SO_SNDTIMEO, (char *)&to, sizeof to);
    for (;;) {
        WaitForSingleObject(oev, 250);
        EnterCriticalSection(&slock);
        if (sid != me_.sid || !connected) { LeaveCriticalSection(&slock); return 0; }
        Msg *m = ohead; ohead = otail = 0; obytes = 0;
        LeaveCriticalSection(&slock);
        for (Msg *k = m; k; k = k->next)
            if (!send_all(me_.s, k->data, k->len)) { shutdown(me_.s, SD_BOTH); free_list(m); return 0; }
        free_list(m);
    }
}

static void set_title(const char *status);

static void enqueue(Msg *m) {
    EnterCriticalSection(&qlock);
    if (qtail) qtail->next = m; else qhead = m; qtail = m;
    LeaveCriticalSection(&qlock);
}
static limb speke_g[BN];                  // generator from the code, see ntfy.h
static void speke_init(void) {
    unsigned char h[256], blk[32], ctr[8] = "speke-0";
    for (int i = 0; i < 8; i++) { ctr[6] = '0' + i; hmac256(auth_key, 32, ctr, 7, blk); memcpy(h + 32 * i, blk, 32); }
    h[0] &= 0x7f;                          // < p
    limb hl[BN]; unsigned char two = 2;
    bn_from_bytes(hl, h); bn_pow(speke_g, hl, &two, 1);
}
// Handshake (15 s max, scanners hit public tunnel addresses too), SPEKE:
//   both: HELLO(version, X = g^x), g = H(code)^2 mod p
//   both: K = Y^x, key = HMAC(K, X_guest | X_host)
//   guest -> host: AUTH = HMAC(key, 'G'); host checks it, then host -> guest: HMAC(key, 'H')
// Without the code nobody can compute K, and nothing seen on the wire lets an
// attacker (posing as guest or as host) test code guesses offline: one guess per
// connection, and after 20 wrong ones the host stops accepting. A valid new
// connection replaces the old one (e.g. half-open after the friend's network dropped).
static void session(SOCKET s) {
    BOOL one = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one);
    DWORD to = 15000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&to, sizeof to);
    enum { HL = 5 + 4 + 256 };
    u8 hello[HL] = { (u8)(HL - 5), (HL - 5) >> 8, 0, 0, M_HELLO }, rh[HL], x[40];
    u32 v = VERSION | (game->board_vtbl ? NIGHTS_BIT : 0) | (game == &layouts[GAME_EXTREME] ? EXTREME_BIT : 0), rv = 0; memcpy(hello + 5, &v, 4);
    limb X[BN], Y[BN], K[BN];
    BCryptGenRandom(0, x, sizeof x, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    bn_pow(X, speke_g, x, sizeof x); bn_to_bytes(hello + 9, X);
    if (!send_all(s, hello, HL) || !recv_all(s, rh, 9) || memcmp(rh, hello, 5)) { closesocket(s); return; }
    memcpy(&rv, rh + 5, 4);
    if (rv != v) {
        set_title(((rv ^ v) & ~(NIGHTS_BIT | EXTREME_BIT)) == 0 ? "ERROR: you are playing different Peggle games (Deluxe / Nights / Extreme)" : "ERROR: mod versions differ, both of you reinstall");
        closesocket(s); return;
    }
    if (!recv_all(s, rh + 9, 256)) { closesocket(s); return; }
    bn_from_bytes(Y, rh + 9);
    int ok = bn_valid(Y);
    u8 kb[256], tr[512], key[32], out[37] = { 32, 0, 0, 0, M_AUTH }, in[37], want[32];
    if (ok) {
        bn_pow(K, Y, x, sizeof x); bn_to_bytes(kb, K);
        memcpy(tr, is_host ? rh + 9 : hello + 9, 256); memcpy(tr + 256, is_host ? hello + 9 : rh + 9, 256);
        hmac256(kb, 256, tr, 512, key);
        hmac256(key, 32, (const u8 *)(is_host ? "H" : "G"), 1, out + 5);
        hmac256(key, 32, (const u8 *)(is_host ? "G" : "H"), 1, want);
        if (is_host) ok = recv_all(s, in, 37) && !memcmp(in, out, 5) && !memcmp(in + 5, want, 32) && send_all(s, out, 37);
        else         ok = send_all(s, out, 37) && recv_all(s, in, 37) && !memcmp(in, out, 5) && !memcmp(in + 5, want, 32);
    }
    SecureZeroMemory(x, sizeof x); SecureZeroMemory(kb, sizeof kb);
    if (!ok) {
        if (is_host && ++auth_fail >= 20) { host_locked = 1; set_title("ERROR: too many wrong-code attempts, restart the game"); }
        else if (!is_host) set_title("ERROR: the host does not recognise the code, check it");
        logf_("handshake failed (%s)", is_host ? "guest code wrong" : "host not authenticated");
        closesocket(s); return;
    }
    to = 0; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&to, sizeof to);

    // take over: new session id, empty queues, old socket closed
    EnterCriticalSection(&slock);
    SOCKET old = sock; sock = s; connected = 1; u32 my = ++sid;
    free_list(ohead); ohead = otail = 0; obytes = 0;
    LeaveCriticalSection(&slock);
    if (old != INVALID_SOCKET) shutdown(old, SD_BOTH);
    EnterCriticalSection(&qlock); free_list(qhead); qhead = qtail = 0; LeaveCriticalSection(&qlock);
    Msg *hm = malloc(sizeof(Msg) + 4); hm->next = 0; hm->sid = my; hm->type = M_HELLO; hm->len = 4; memcpy(hm->data, &rv, 4);
    enqueue(hm);
    Sender *sp = malloc(sizeof *sp); sp->s = s; sp->sid = my;
    CloseHandle(CreateThread(0, 0, sender_thread, sp, 0, 0));
    set_title(is_host ? "friend connected" : "connected to host");

    for (;;) {
        u8 h[5]; u32 len;
        if (!recv_all(s, h, 5)) break;
        memcpy(&len, h, 4);
        if (len > MAXMSG) { logf_("message too big (%u bytes): connection closed", len); break; }
        Msg *m = malloc(sizeof(Msg) + len); m->next = 0; m->sid = my; m->type = h[4]; m->len = len;
        if (len && !recv_all(s, m->data, len)) { free(m); break; }
        enqueue(m);
    }
    EnterCriticalSection(&slock);
    int current = sid == my;
    if (current) { lost = 1; connected = 0; sock = INVALID_SOCKET; free_list(ohead); ohead = otail = 0; obytes = 0; SetEvent(oev); }
    LeaveCriticalSection(&slock);
    closesocket(s);
    if (current) { set_title("CONNECTION LOST - game paused, reconnecting..."); }
}

int upnp_map(int port, char *ext_ip, int ext_len);   // upnp.cpp

// ---------------------------------------------------------------- Cloudflare tunnel
// If cloudflared.exe sits in the game folder the mod runs it itself: the host
// opens a quick tunnel (address shown in the title and copied to the clipboard),
// the guest runs "cloudflared access" to the address in the ini or, if that is
// empty, to the one it finds in the clipboard. A job object kills it with the game.
static int have_cf;
static HANDLE cf_job;
static char tunnel_host[128], code[8], hostid[40];

static int local_port;   // guest: where cloudflared access listens
static int free_port(int from) {   // first local port nobody listens on
    for (int p = from; p < from + 80; p += 2) {
        SOCKET t = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(p); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int ok = !bind(t, (struct sockaddr *)&a, sizeof a);
        closesocket(t);
        if (ok) return p;
    }
    return from;
}

static HANDLE cf_spawn(const char *args) {
    if (!cf_job) {
        cf_job = CreateJobObjectA(0, 0);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {0};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(cf_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
    SECURITY_ATTRIBUTES sa = { sizeof sa, 0, TRUE };
    HANDLE f = CreateFileA("cloudflared.log", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE) {
        logf_("cannot open cloudflared.log (%lu)", GetLastError());
        return 0;
    }
    STARTUPINFOA si = { sizeof si }; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = f;
    PROCESS_INFORMATION pi; char cmd[400];
    snprintf(cmd, sizeof cmd, "cloudflared.exe %s", args);
    int ok = CreateProcessA(0, cmd, 0, 0, TRUE, CREATE_NO_WINDOW, 0, 0, &si, &pi);
    CloseHandle(f);
    logf_("start %s: %s", cmd, ok ? "ok" : "failed");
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

static int publish_err, published, waiting_dns;
static const char *cf_err;
static void host_waiting(void) {
    char msg[200];
    if (cf_err)         snprintf(msg, sizeof msg, "%s", cf_err);
    else if (waiting_dns) snprintf(msg, sizeof msg, "code %s: waiting for Cloudflare DNS (may take a few minutes)...", code);
    else if (publish_err) snprintf(msg, sizeof msg, "ERROR: code %s is not published yet (internet / ntfy.sh?), retrying...", code);
    else if (code[0])        snprintf(msg, sizeof msg, "code for your friend: %s - %s", code, published ? "READY, waiting for your friend" : "preparing the tunnel...");
    else if (tunnel_host[0]) snprintf(msg, sizeof msg, "waiting for your friend - address to send them (already copied): %s", tunnel_host);
    else if (have_cf)   snprintf(msg, sizeof msg, "opening the Cloudflare tunnel...");
    else                snprintf(msg, sizeof msg, "waiting for your friend on port %d", port);
    set_title(msg);
}

// Keeps the tunnel up for the whole game: if cloudflared does not start, gives no
// address within 90 s or dies later, it is restarted and the new address republished.
static DWORD WINAPI host_tunnel_thread(LPVOID unused) {
    char buf[8192], args[100];
    snprintf(args, sizeof args, "tunnel --no-autoupdate --url tcp://localhost:%d", port);
    for (;;) {
        tunnel_host[0] = 0; published = 0; publish_err = 0;
        if (code[0]) prep_start = GetTickCount() | 1;
        HANDLE cf = cf_spawn(args);
        for (int i = 0; cf && i < 90 && !tunnel_host[0] && WaitForSingleObject(cf, 1000) == WAIT_TIMEOUT; i++) {
            FILE *f = fopen("cloudflared.log", "rb"); if (!f) continue;
            buf[fread(buf, 1, sizeof buf - 1, f)] = 0; fclose(f);
            find_tunnel(buf, tunnel_host, sizeof tunnel_host);
        }
        if (!tunnel_host[0]) {
            prep_start = 0;
            cf_err = cf ? "ERROR: Cloudflare tunnel did not start (internet?), retrying..."
                        : "ERROR: cloudflared.exe will not start (antivirus? reinstall), retrying...";
            host_waiting();
            if (cf) { TerminateProcess(cf, 1); CloseHandle(cf); }
            Sleep(10000); continue;
        }
        cf_err = 0;
        if (!code[0]) {   // no code: hand the address over by clipboard
            clipboard_set(tunnel_host);
            if (!connected) host_waiting();
            WaitForSingleObject(cf, INFINITE); CloseHandle(cf); continue;
        }
        if (!connected && !lost) host_waiting();
        waiting_dns = 1;
        if (!connected && !lost) host_waiting();
        int resolved = 0;
        DWORD dns_started = GetTickCount(), last_notice = dns_started;
        logf_("tunnel created: waiting for DNS publication");
        while (WaitForSingleObject(cf, 0) == WAIT_TIMEOUT) {
            if (dns_ready(tunnel_host)) { resolved = 1; break; }
            DWORD now = GetTickCount();
            if ((DWORD)(now - last_notice) >= 60000) {
                logf_("tunnel DNS still unavailable after %lu seconds",
                      (unsigned long)((DWORD)(now - dns_started) / 1000));
                last_notice = now;
            }
            if (WaitForSingleObject(cf, 5000) != WAIT_TIMEOUT) break;
        }
        waiting_dns = 0;
        if (!resolved) {
            logf_("tunnel ended while waiting for DNS: restarting");
            CloseHandle(cf);
            Sleep(3000);
            continue;
        }
        logf_("tunnel DNS available after %lu seconds",
              (unsigned long)((DWORD)(GetTickCount() - dns_started) / 1000));

        // Publish only a resolvable tunnel. Refresh the address every hour.
        char body[200]; snprintf(body, sizeof body, "T %s %s", hostid, tunnel_host);
        while (WaitForSingleObject(cf, 0) == WAIT_TIMEOUT) {
            if (ntfy(code, body, 0, 0) < 0) {
                publish_err = 1;
                if (!connected && !lost) host_waiting();
                logf_("publishing the code failed, retrying");
                if (WaitForSingleObject(cf, 10000) != WAIT_TIMEOUT) break;
                continue;
            }
            if (publish_err || !published) {
                publish_err = 0;
                published = 1;
                prep_start = 0;
                logf_("address published for code %s", code);
                if (!connected && !lost) host_waiting();
            }
            if (WaitForSingleObject(cf, 3600 * 1000) != WAIT_TIMEOUT) break;
        }
        logf_("cloudflared exited: restarting the tunnel");
        CloseHandle(cf);
    }
}

static DWORD WINAPI host_session(LPVOID s) {
    session((SOCKET)s);
    if (!connected && !lost) host_waiting();
    InterlockedDecrement(&sessions);
    return 0;
}

static DWORD WINAPI net_thread(LPVOID unused) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    pbkdf2(code, "peggle-online auth v4", auth_key, 32);   // slow on purpose: not in DllMain
    speke_init();
    if (is_host && code[0] && !hostid[0]) random_hex(hostid, 8);
    if (is_host) {
        SOCKET ls = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port);
        a.sin_addr.s_addr = have_cf ? htonl(INADDR_LOOPBACK) : INADDR_ANY;   // tunnel: only cloudflared may connect
        // with the tunnel the port is only local: if it is taken (another program, a second
        // copy of the game) take the next free one; cloudflared is told which
        int tries = have_cf ? 40 : 1, bound = 0;
        for (int i = 0; i < tries && !bound; i++) {
            a.sin_port = htons(port + 2 * i);
            if (!bind(ls, (struct sockaddr *)&a, sizeof a)) { bound = 1; port += 2 * i; }
        }
        if (!bound || listen(ls, 4)) {
            logf_("bind/listen on port %d failed (%d)", port, WSAGetLastError());
            set_title("ERROR: port in use");
            return 0;
        }
        if (have_cf) {
            CloseHandle(CreateThread(0, 0, host_tunnel_thread, 0, 0, 0));
            host_waiting();
        } else {
            char ip[64] = "", msg[160];
            if (upnp_map(port, ip, sizeof ip))
                snprintf(msg, sizeof msg, "waiting for your friend - address to give them: %s port %d", ip, port);
            else
                snprintf(msg, sizeof msg, "waiting for your friend on port %d (UPnP unavailable: open the TCP port on your router)", port);
            set_title(msg);
        }
        for (;;) {
            SOCKET s = accept(ls, 0, 0);
            if (s == INVALID_SOCKET) { Sleep(100); continue; }
            // at most the live session + a few handshakes in progress
            if (host_locked || InterlockedIncrement(&sessions) > 4) { if (!host_locked) InterlockedDecrement(&sessions); closesocket(s); continue; }
            CloseHandle(CreateThread(0, 0, host_session, (LPVOID)s, 0, 0));
        }
    }
    HANDLE access = 0; char want[128], clip[512];
    set_title("connecting to the host...");
    for (;;) {
        const char *target = peer_addr; int tport = port;
        if (have_cf && (!peer_addr[0] || strstr(peer_addr, "trycloudflare.com"))) {
            // tunnel: (re)start cloudflared access for the address in the ini or in the clipboard
            if (peer_addr[0]) find_tunnel(peer_addr, want, sizeof want);
            else if (code[0]) {   // look the code up; re-check while not connected (host may restart)
                static char resp[16384];
                if (ntfy(code, 0, resp, sizeof resp) < 0 || !code_lookup(resp, want, sizeof want)) want[0] = 0;
            } else { clipboard_get(clip, sizeof clip); if (!find_tunnel(clip, want, sizeof want)) want[0] = 0; }
            if (!want[0]) {
                static int asked;
                if (!tunnel_host[0] && !asked++) {
                    char m[120];
                    if (code[0]) snprintf(m, sizeof m, "looking for the game with code %s (the host must have started the game)...", code);
                    else snprintf(m, sizeof m, "copy the ....trycloudflare.com address your friend sent you");
                    set_title(m);
                }
                Sleep(code[0] ? 4000 : 1000); continue;
            }
            if (access && WaitForSingleObject(access, 0) == WAIT_OBJECT_0) tunnel_host[0] = 0;   // cloudflared died: restart it
            if (strcmp(want, tunnel_host)) {
                if (access) { TerminateProcess(access, 0); CloseHandle(access); }
                local_port = free_port(port + 1);
                char args[300]; snprintf(args, sizeof args, "access tcp --hostname %s --url 127.0.0.1:%d", want, local_port);
                access = cf_spawn(args);
                if (!access) { set_title("ERROR: cloudflared.exe will not start (antivirus? reinstall), retrying..."); Sleep(5000); continue; }
                strcpy(tunnel_host, want);
                set_title("connecting to the host through Cloudflare...");
                Sleep(3000);
            }
            target = "127.0.0.1"; tport = local_port;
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

static int shooting;               // I fired, my shot is in progress
static int following;              // replaying the opponent's shot
static u32 step;                   // LogicMgr::Update calls since the shot started
static u32 remote_step;            // shooter's last reported step
static int remote_done;
static Click *clicks; static int nclick, clickpos, cap_click;          // watcher: opponent's clicks
static Click *mine; static int nmine, cap_mine;                         // shooter: my clicks
static Msg *shot_start;            // shooter: my SHOT message, kept until the watcher has the whole shot
static int shot_open;              // shooter: shot not yet confirmed (M_SHOTOK) by the watcher
static Msg *turn_snap;             // host: snapshot sent at the start of this turn
static void push_click(Click **a, int *n, int *cap, Click c) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 256; *a = realloc(*a, *cap * sizeof(Click)); }
    (*a)[(*n)++] = c;
}
static Msg *msg_copy(u8 type, const u8 *d, u32 len) {
    Msg *m = malloc(sizeof(Msg) + len); m->next = 0; m->sid = 0; m->type = type; m->len = len; memcpy(m->data, d, len); return m;
}
static int injecting;
static int prev_state = -1;
static u32 snap_seq, ack_seq;      // host
static int synced;                 // guest: host SNAP applied for this PreShot
static Msg *pending_snap;          // guest
static float last_aim = 1e9f; static int aim_tick;

static int online(char *l) { return enabled && connected && duel(l); }

// Peggle Nights: the board copy does not hold the random numbers, so the Sexy::Rand Mersenne Twister
// (624 words + index, contiguous) travels with every snapshot and both PCs draw alike from then on.
#define MT_ADDR 0x704268u
#define MT_LEN  2500u
static u32 mt_len(void) { return game->board_vtbl ? MT_LEN : 0; }

static DataWriter *get_sync(void) {
    if (game->board_vtbl) return ((DataWriter *(__stdcall *)(void *))game->get_syncpoint)(board());
    return ((GetSyncPoint_t)game->get_syncpoint)(board());
}
static char set_sync(char *b, DataWriter *w) {
    if (!game->board_vtbl) return ((SetSyncPoint_t)game->set_syncpoint)(b, w, 0);
    static u32 fn; fn = game->set_syncpoint; char r;   // ECX = writer, EDX = board, one stack argument (0)
    __asm__ volatile("pushl $0\n\tcall *%3" : "=a"(r) : "c"(w), "d"(b), "m"(fn) : "ebx", "esi", "edi", "memory", "cc");
    return r;
}
static void set_gun_angle(char *l, float a) {
    if (!game->board_vtbl) { ((SetGunAngle_t)game->set_gun_angle)(l, a); return; }
    static u32 fn; fn = game->set_gun_angle; u32 bits; memcpy(&bits, &a, 4);   // ESI = LogicMgr, float on the stack
    __asm__ volatile("pushl %2\n\tcall *%1" : "+S"(l) : "m"(fn), "g"(bits) : "eax", "ecx", "edx", "ebx", "edi", "memory", "cc");
}

static void send_snapshot(u8 type, u32 seq) {
    DataWriter *w = get_sync();
    if (!w) return;
    u32 mt = mt_len(), len = 4 + w->pos + mt; u8 *buf = malloc(len);
    memcpy(buf, &seq, 4); memcpy(buf + 4, w->mem, w->pos);
    if (mt) memcpy(buf + 4 + w->pos, (void *)MT_ADDR, mt);
    net_send(type, buf, len);
    Msg **keep = type == M_SHOT ? &shot_start : &turn_snap;   // restore points
    free(*keep); *keep = msg_copy(type, buf, len);
    free(buf);
    ((void (__thiscall *)(void *, int))(*(void ***)w)[0])(w, 1);   // delete w
    logf_("sent %s seq=%u (%u byte)", type == M_SNAP ? "SNAP" : "SHOT", seq, len - 4);
}

static int apply_snapshot(Msg *m) {
    DataWriter w = {0};
    u32 mt = mt_len(); if (m->len < 4 + mt + 16) return 0;
    w.vtbl = (void *)game->datawriter_vtbl; w.mem = m->data + 4; w.pos = w.len = m->len - 4 - mt;
    char ok = set_sync(board(), &w);
    if (ok && mt) memcpy((void *)MT_ADDR, m->data + m->len - mt, mt);
    logf_("applied %s (%u bytes) ok=%d", m->type == M_SNAP ? "SNAP" : "SHOT", m->len - 4, ok);
    return ok;
}

// may the local player touch the board right now?
static int local_may_act(char *l) {
    if (enabled && !connected && duel(l)) return 0;   // online Duel without the friend (yet, or dropped): wait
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
        if (m->sid != sid) { free(m); continue; }   // left over from an older connection
        int keep = 0;
        switch (m->type) {
        case M_HELLO: {
            u32 v = 0; if (m->len >= 4) memcpy(&v, m->data, 4);
            if (v != (VERSION | (game->board_vtbl ? NIGHTS_BIT : 0) | (game == &layouts[GAME_EXTREME] ? EXTREME_BIT : 0))) set_title("ERROR: mod versions differ");
            lost = 0; synced = 0;
            if (pending_snap) { free(pending_snap); pending_snap = 0; }
            // A shot of mine the friend may not have whole: send it again from its start
            // (snapshot + every click + how far I am). The watcher restarts the replay from
            // that snapshot and catches up, so both end the shot in the same state.
            u32 has = shot_open && shot_start && duel(l);
            if (has) {
                net_send(M_SHOT, shot_start->data, shot_start->len);
                for (int i = 0; i < nmine; i++) net_send(M_CLICK, &mine[i], sizeof(Click));
                net_send(M_TICK, &step, 4);
                if (!shooting) net_send(M_DONE, 0, 0);
                logf_("reconnected: resending the shot in progress (%d clicks, step %u)", nmine, step);
            }
            net_send(M_STATE, &has, 4);
            // new friend: the host may not shoot until the guest has acked a fresh snapshot
            if (is_host) { ++snap_seq; if (duel(l) && st(l) == ST_PRESHOT && !following && !shooting) send_snapshot(M_SNAP, snap_seq); }
            break; }
        case M_STATE: {   // after a reconnection: does the friend still have the shot I am replaying?
            u32 has = 0; if (m->len >= 4) memcpy(&has, m->data, 4);
            if (!has && following) {
                // the shooter restarted its game: the shot is lost, go back to the start of the turn
                following = 0; nclick = clickpos = 0;
                if (is_host && turn_snap) { apply_snapshot(turn_snap); prev_state = -1; logf_("friend's shot lost: back to the start of the turn"); }
            }
            break; }
        case M_SHOTOK: shot_open = 0; break;
        case M_READY:   // guest (re)entered the Duel without this turn: resend it, same seq (one pending sync)
            if (is_host && duel(l) && st(l) == ST_PRESHOT && !following && !shooting) send_snapshot(M_SNAP, snap_seq);
            break;
        case M_SNAP:
            if (!is_host && m->len >= 64) { if (pending_snap) free(pending_snap); pending_snap = m; keep = 1; synced = 0; }
            break;
        case M_ACK:   // the guest took the new turn: it has my last shot whole
            if (m->len >= 4) memcpy(&ack_seq, m->data, 4);
            if (ack_seq == snap_seq) shot_open = 0;
            break;
        case M_SHOT:
            if (m->len >= 64 && duel(l) && apply_snapshot(m)) {
                following = 1; shooting = 0; step = remote_step = 0; remote_done = 0; nclick = clickpos = 0;
                if (pending_snap) { free(pending_snap); pending_snap = 0; }
            }
            break;
        case M_CLICK:
            if (m->len == sizeof(Click)) {
                Click c; memcpy(&c, m->data, sizeof c);
                if (c.kind <= 1 && c.x >= -100 && c.x <= 1000 && c.y >= -100 && c.y <= 800 && c.btn >= -3 && c.btn <= 3) push_click(&clicks, &nclick, &cap_click, c);
            }
            break;
        case M_TICK: if (m->len >= 4) memcpy(&remote_step, m->data, 4); break;
        case M_DONE: remote_done = 1; break;
        case M_AIM:
            if (online(l) && cur(l) != me && st(l) == ST_PRESHOT && m->len >= 4) {
                float a; memcpy(&a, m->data, 4);
                if (a == a && a > -3.2f && a < 3.2f) set_gun_angle(l, a);
            }
            break;
        }
        if (!keep) free(m);
    }
}

// ---------------------------------------------------------------- hook bodies
static void __fastcall h_board_update(char *self, void *edx) {
    char *l = *(char **)(self + game->board_logic);
    if (!duel(l)) lost = 0;                     // left the Duel: nothing to wait for
    process_messages(l);
    if (enabled && lost && duel(l)) return;    // friend dropped mid-Duel: the whole board waits (ball included)
    if (!online(l)) { following = shooting = 0; prev_state = -1; o_board_update(self); return; }

    // guest: adopt the host's turn snapshot once idle at PreShot
    if (!is_host && pending_snap && !following && st(l) == ST_PRESHOT) {
        u32 seq; memcpy(&seq, pending_snap->data, 4);
        if (apply_snapshot(pending_snap)) { synced = 1; shot_open = 0; net_send(M_ACK, &seq, 4); }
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
    if (following && remote_done && clickpos >= nclick && !shot_state(s)) { following = 0; net_send(M_SHOTOK, 0, 0); }
    if (s != ST_PRESHOT) synced = 0;
    if (is_host && s == ST_PRESHOT && prev_state != ST_PRESHOT && !following) send_snapshot(M_SNAP, ++snap_seq);
    prev_state = following ? -1 : s;

    if (s == ST_PRESHOT && cur(l) == me && ++aim_tick % 3 == 0) {
        float a = *(float *)(l + game->l_angle);
        if (a != last_aim) { last_aim = a; net_send(M_AIM, &a, 4); }
    }
}

// Peggle Nights: LogicMgr's mouse methods use hidden registers, so the Board's own mouse methods
// (normal thiscall, they forward to LogicMgr) carry the clicks instead.
typedef void (__thiscall *BMouse_t)(void *, int, int, int);
typedef void (__thiscall *BMouse2_t)(void *, int, int);
typedef void (__thiscall *BWheel_t)(void *, int);
static BMouse_t ob_mousedown, ob_mouseup;
static BMouse2_t ob_mousemove, ob_mousedrag;
static BWheel_t ob_mousewheel;

static void inject(char *self, Click *c) {
    if (game->board_vtbl) (c->kind == 0 ? ob_mousedown : ob_mouseup)(board(), c->x, c->y, c->btn);
    else if (c->kind == 0) o_mousedown(self, c->x, c->y, c->btn, c->b1, c->b2);
    else o_mouseup(self, c->x, c->y, c->btn, c->b1);
}

static void logic_pre(char *self) {   // before every logic step
    if (following) {
        injecting = 1;
        while (clickpos < nclick && clicks[clickpos].step <= step) inject(self, &clicks[clickpos++]);
        injecting = 0;
        step++;
    } else if (shooting) step++;
}
static void __fastcall h_logic_update(char *self, void *edx) { logic_pre(self); o_logic_update(self); }

static void beginshot_post(char *self) {   // right after BeginShot
    if (online(self) && cur(self) == me && !following) {
        shooting = 1; step = 0; nmine = 0; shot_open = 1;
        send_snapshot(M_SHOT, 0);
    }
}
static void __fastcall h_beginshot(char *self, void *edx, char replay_point) {
    o_beginshot(self, replay_point);
    beginshot_post(self);
}

static void send_click(char *l, u8 kind, int x, int y, int btn, char b1, char b2) {
    if (!shooting || !shot_state(st(l))) return;
    Click c = { step, x, y, btn, kind, (u8)b1, (u8)b2, 0 };
    push_click(&mine, &nmine, &cap_mine, c);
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

// ---- Peggle Nights hooks. LogicMgr::Update has the LogicMgr in EAX and BeginShot in EBX (no stack arguments);
// the thunks keep every register the callee expects and call our C code around the original.
void *n_logic_tramp, *n_bs_tramp;
void __cdecl n_logic_pre(char *l) { logic_pre(l); }
void __cdecl n_bs_post(char *l) { beginshot_post(l); }
void n_logic_thunk(void);
void n_bs_thunk(void);
__asm__(
    ".text\n.globl _n_logic_thunk\n_n_logic_thunk:\n"
    "\tpushl %eax\n\tpushl %ecx\n\tpushl %edx\n\tpushl %eax\n\tcall _n_logic_pre\n\taddl $4, %esp\n"
    "\tpopl %edx\n\tpopl %ecx\n\tpopl %eax\n\tjmp *_n_logic_tramp\n"
    ".globl _n_bs_thunk\n_n_bs_thunk:\n"
    "\tpushl %ebx\n\tcall *_n_bs_tramp\n\tpopl %ebx\n\tpushl %ebx\n\tcall _n_bs_post\n\taddl $4, %esp\n\tret\n");

static char *logic_of(void *b) { return *(char **)((char *)b + game->board_logic); }
static void __fastcall nb_mousedown(void *b, void *edx, int x, int y, int btn) {
    char *l = logic_of(b);
    if (!local_may_act(l)) return;
    if (online(l)) send_click(l, 0, x, y, btn, 0, 0);
    ob_mousedown(b, x, y, btn);
}
static void __fastcall nb_mouseup(void *b, void *edx, int x, int y, int btn) {
    char *l = logic_of(b);
    if (!local_may_act(l)) return;
    if (online(l)) send_click(l, 1, x, y, btn, 0, 0);
    ob_mouseup(b, x, y, btn);
}
static void __fastcall nb_mousemove(void *b, void *edx, int x, int y) { if (local_may_act(logic_of(b))) ob_mousemove(b, x, y); }
static void __fastcall nb_mousedrag(void *b, void *edx, int x, int y) { if (local_may_act(logic_of(b))) ob_mousedrag(b, x, y); }
static void __fastcall nb_mousewheel(void *b, void *edx, int d) { if (local_may_act(logic_of(b))) ob_mousewheel(b, d); }

static void *vt_swap(u32 vtbl, int slot, void *fn) {   // replace a virtual method; returns the original
    void **p = (void **)(vtbl + 4 * slot); DWORD old;
    VirtualProtect(p, 4, PAGE_READWRITE, &old);
    void *o = *p; *p = fn;
    VirtualProtect(p, 4, old, &old);
    return o;
}

// ---------------------------------------------------------------- status in the window title
static char status[200];
static BOOL CALLBACK find_win(HWND h, LPARAM p) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h)) { *(HWND *)p = h; return FALSE; }
    return TRUE;
}
// The title shows how long the current state has lasted ("... - 1:23"), except once connected.
static CRITICAL_SECTION tlock;
static DWORD status_since;
static int status_timer;
static void show_title(void) {
    char t[240];
    EnterCriticalSection(&tlock);
    DWORD ps = prep_start;
    if (ps && !connected) {   // indicative countdown until the code works
        long left = PREP_ESTIMATE - (long)((GetTickCount() - ps) / 1000);
        if (left > 0) snprintf(t, sizeof t, "%s - ready in about %ld:%02ld", status, left / 60, left % 60);
        else snprintf(t, sizeof t, "%s - almost ready...", status);
    } else if (status_timer) {
        DWORD sec = (GetTickCount() - status_since) / 1000;
        snprintf(t, sizeof t, "%s - %lu:%02lu", status, (unsigned long)(sec / 60), (unsigned long)(sec % 60));
    } else snprintf(t, sizeof t, "%s", status);
    LeaveCriticalSection(&tlock);
    HWND h = 0; EnumWindows(find_win, (LPARAM)&h);
    if (h && t[0]) SetWindowTextA(h, t);
}
static void set_title(const char *s) {
    char t[200];
    snprintf(t, sizeof t, "Peggle Online %s - %s", is_host ? "(host)" : "(guest)", s);
    EnterCriticalSection(&tlock);
    int changed = strcmp(t, status) != 0;
    if (changed) {
        strcpy(status, t);
        status_since = GetTickCount();
        status_timer = !strstr(s, "connected");   // "friend connected", "connected to host": no timer
    }
    LeaveCriticalSection(&tlock);
    if (changed) logf_("%s", t);
    show_title();
}
static DWORD WINAPI title_thread(LPVOID unused) {   // the game sets its own title later; also ticks the timer
    for (;;) { Sleep(1000); show_title(); }
}

// ---------------------------------------------------------------- config / init
static void config(void) {
    char mode[16], buf[128];
    const char *ini = ".\\peggle-online.ini";
    GetPrivateProfileStringA("online", "mode", "off", mode, sizeof mode, ini);
    GetPrivateProfileStringA("online", "address", "", peer_addr, sizeof peer_addr, ini);
    GetPrivateProfileStringA("online", "code", "", code, sizeof code, ini);
    GetPrivateProfileStringA("online", "hostid", "", hostid, sizeof hostid, ini);
    have_cf = GetPrivateProfileIntA("online", "tunnel", 1, ini) && GetFileAttributesA("cloudflared.exe") != INVALID_FILE_ATTRIBUTES;
    port = GetPrivateProfileIntA("online", "port", PORT_DEFAULT, ini);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_MODE", buf, sizeof mode)) strcpy(mode, buf);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_ADDRESS", buf, sizeof buf)) strcpy(peer_addr, buf);
    if (GetEnvironmentVariableA("PEGGLE_ONLINE_PORT", buf, sizeof buf)) port = atoi(buf);
    is_host = !_stricmp(mode, "host");
    enabled = is_host || !_stricmp(mode, "join");
    me = is_host ? 0 : 1;
}

// ---------------------------------------------------------------- resizable window (upscaling)
// Windowed Peggle copies each 800x600 frame to the primary DirectDraw surface with Blt.
// We let the window be resized/maximized, stretch that Blt to the client area (4:3, black bars)
// and map mouse coordinates back to 800x600. Fullscreen is left alone.
#define GAME_W 800
#define GAME_H 600
typedef HRESULT (__stdcall *Blt_t)(void *, RECT *, void *, RECT *, DWORD, void *);
typedef HRESULT (__stdcall *GetCaps_t)(void *, DWORD *);
typedef HRESULT (__stdcall *DDCreateEx_t)(void *, void **, const void *, void *);
typedef BOOL (WINAPI *ScreenToClient_t)(HWND, POINT *);
static Blt_t o_blt_v[2];
static ScreenToClient_t o_screen_to_client;
static WNDPROC o_wndproc;
static volatile HWND gwin;
static void *volatile primary;

static void **iat_slot(const char *dll, const char *fn) {   // the game exe's import slot for dll!fn
    BYTE *b = (BYTE *)GetModuleHandleA(0);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!d.VirtualAddress) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *id = (IMAGE_IMPORT_DESCRIPTOR *)(b + d.VirtualAddress); id->Name; id++) {
        if (_stricmp((char *)b + id->Name, dll) || !id->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *on = (IMAGE_THUNK_DATA *)(b + id->OriginalFirstThunk), *ft = (IMAGE_THUNK_DATA *)(b + id->FirstThunk);
        for (; on->u1.AddressOfData; on++, ft++)
            if (!(on->u1.Ordinal & IMAGE_ORDINAL_FLAG) &&
                !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + on->u1.AddressOfData))->Name, fn))
                return (void **)&ft->u1.Function;
    }
    return 0;
}
static void *swap_ptr(void **slot, void *fn) {
    DWORD old; void *o = *slot;
    if (o == fn || !VirtualProtect(slot, sizeof *slot, PAGE_EXECUTE_READWRITE, &old)) return o;
    *slot = fn;
    VirtualProtect(slot, sizeof *slot, old, &old);
    return o;
}

// letterboxed 4:3 area inside the client area; 0 when the window isn't scaled
static int fit_rect(RECT *fit) {
    HWND h = gwin; RECT c;
    if (!h || IsIconic(h) || !(GetWindowLongA(h, GWL_STYLE) & WS_CAPTION) || !GetClientRect(h, &c)) return 0;
    int w = c.right, ht = c.bottom;
    if ((w == GAME_W && ht == GAME_H) || w < 8 || ht < 6) return 0;
    int fw = w, fh = w * GAME_H / GAME_W;
    if (fh > ht) { fh = ht; fw = ht * GAME_W / GAME_H; }
    fit->left = (w - fw) / 2; fit->top = (ht - fh) / 2; fit->right = fit->left + fw; fit->bottom = fit->top + fh;
    return 1;
}
static void to_game(int *x, int *y, const RECT *f) {
    int fw = f->right - f->left, fh = f->bottom - f->top;
    *x = (*x - f->left) * GAME_W / fw; *y = (*y - f->top) * GAME_H / fh;
    if (*x < 0) *x = 0; if (*x >= GAME_W) *x = GAME_W - 1;
    if (*y < 0) *y = 0; if (*y >= GAME_H) *y = GAME_H - 1;
}

static int is_primary(void *surf) {
    if (surf == primary) return 1;
    DWORD caps[4] = { 0 };
    if (((GetCaps_t)(*(void ***)surf)[14])(surf, caps) >= 0 && (caps[0] & 0x200)) {   // DDSCAPS_PRIMARYSURFACE
        primary = surf;
        logf_("primary surface found");
        return 1;
    }
    return 0;
}
static HRESULT blt_scaled(Blt_t o_blt, void *self, RECT *dst, void *src, RECT *sr, DWORD flags, void *fx) {
    RECT f;
    if (!src || !fit_rect(&f) || !is_primary(self)) return o_blt(self, dst, src, sr, flags, fx);
    POINT o = { 0, 0 }; RECT c;
    ClientToScreen(gwin, &o); GetClientRect(gwin, &c);
    DWORD bfx[25] = { sizeof bfx };   // DDBLTFX, dwFillColor at offset 0x50: black bars
    RECT bars[4] = {
        { 0, 0, c.right, f.top }, { 0, f.bottom, c.right, c.bottom },
        { 0, f.top, f.left, f.bottom }, { f.right, f.top, c.right, f.bottom } };
    for (int i = 0; i < 4; i++) {
        RECT r = bars[i];
        if (r.right <= r.left || r.bottom <= r.top) continue;
        OffsetRect(&r, o.x, o.y);
        o_blt(self, &r, 0, 0, 0x400 | 0x1000000, bfx);   // DDBLT_COLORFILL | DDBLT_WAIT
    }
    // always the whole frame: the game may send only its dirty rectangles
    static RECT last;
    if (memcmp(&last, &f, sizeof f)) { last = f; logf_("scaled image %ldx%ld", f.right - f.left, f.bottom - f.top); }
    RECT d = f, s = { 0, 0, GAME_W, GAME_H };
    OffsetRect(&d, o.x, o.y);
    return o_blt(self, &d, src, &s, flags, fx);
}
static HRESULT __stdcall h_blt1(void *self, RECT *d, void *src, RECT *sr, DWORD fl, void *fx) { return blt_scaled(o_blt_v[0], self, d, src, sr, fl, fx); }
static HRESULT __stdcall h_blt7(void *self, RECT *d, void *src, RECT *sr, DWORD fl, void *fx) { return blt_scaled(o_blt_v[1], self, d, src, sr, fl, fx); }
// The surface method table is shared by all IDirectDrawSurface7 objects of ddraw.dll: get it from a
// throwaway surface of our own (the game created its DirectDraw before this dll was loaded).
static int hook_surface_blt(void) {
    static const GUID iid_dd7 = { 0x15e65ec0, 0x3b9c, 0x11d2, { 0xb9, 0x2f, 0x00, 0x60, 0x97, 0x97, 0xea, 0x5b } };
    static void *const fns[2] = { (void *)h_blt1, (void *)h_blt7 };
    HMODULE m = LoadLibraryA("ddraw.dll");
    if (!m) return 0;
    DDCreateEx_t create_ex = (DDCreateEx_t)GetProcAddress(m, "DirectDrawCreateEx");
    HRESULT (WINAPI *create)(void *, void **, void *) = (void *)GetProcAddress(m, "DirectDrawCreate");
    int ok = 0;
    for (int v = 0; v < 2; v++) {
        void *dd = 0, *surf = 0;
        if (v == 0 ? (!create || create(0, &dd, 0) < 0) : (!create_ex || create_ex(0, &dd, &iid_dd7, 0) < 0)) continue;
        if (!dd) continue;
        void **ddv = *(void ***)dd;
        ((HRESULT (__stdcall *)(void *, HWND, DWORD))ddv[20])(dd, 0, 8);             // SetCooperativeLevel(NORMAL)
        DWORD desc[31] = { v == 0 ? 108 : 124, 1 | 2 | 4, 8, 8 };                     // DDSURFACEDESC(2): caps, height, width
        desc[0x68 / 4] = 0x40 | 0x800;                                                 // OFFSCREENPLAIN | SYSTEMMEMORY
        if (((HRESULT (__stdcall *)(void *, void *, void **, void *))ddv[6])(dd, desc, &surf, 0) >= 0 && surf) {
            void *ob = swap_ptr(&(*(void ***)surf)[5], fns[v]);                        // Blt
            if (ob != fns[v]) o_blt_v[v] = ob;
            ok |= o_blt_v[v] != 0;
            ((ULONG (__stdcall *)(void *))(*(void ***)surf)[2])(surf);                 // Release
        }
        ((ULONG (__stdcall *)(void *))ddv[2])(dd);
    }
    logf_("DirectDraw Blt hooked (v1 %s, v7 %s)", o_blt_v[0] ? "yes" : "no", o_blt_v[1] ? "yes" : "no");
    return ok;
}
static BOOL WINAPI h_screen_to_client(HWND h, POINT *pt) {
    BOOL r = o_screen_to_client(h, pt); RECT f;
    if (r && pt && h == gwin && fit_rect(&f)) { int x = pt->x, y = pt->y; to_game(&x, &y, &f); pt->x = x; pt->y = y; }
    return r;
}
static LRESULT CALLBACK h_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    RECT f;
    if (m >= WM_MOUSEMOVE && m <= WM_MBUTTONDBLCLK && fit_rect(&f)) {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        to_game(&x, &y, &f);
        lp = MAKELPARAM(x, y);
    } else if (m == WM_GETMINMAXINFO) {
        RECT r = { 0, 0, GAME_W / 2, GAME_H / 2 };
        AdjustWindowRectEx(&r, GetWindowLongA(h, GWL_STYLE), FALSE, GetWindowLongA(h, GWL_EXSTYLE));
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = r.right - r.left;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = r.bottom - r.top;
    }
    return IsWindowUnicode(h) ? CallWindowProcW(o_wndproc, h, m, wp, lp) : CallWindowProcA(o_wndproc, h, m, wp, lp);
}
static DWORD WINAPI window_thread(LPVOID unused) {   // makes the game window resizable once it's there
    if (!hook_surface_blt()) { logf_("resizable window: DirectDraw not hooked"); return 0; }
    for (;;) {
        Sleep(500);
        HWND h = 0; EnumWindows(find_win, (LPARAM)&h);
        if (!h || h == gwin) continue;
        LONG st = GetWindowLongA(h, GWL_STYLE);
        if (!(st & WS_CAPTION)) continue;        // fullscreen: nothing to do (checked again later)
        WNDPROC cur = (WNDPROC)(IsWindowUnicode(h) ? GetWindowLongPtrW(h, GWLP_WNDPROC) : GetWindowLongPtrA(h, GWLP_WNDPROC));
        if (cur != h_wndproc) {
            o_wndproc = cur;
            if (IsWindowUnicode(h)) SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)h_wndproc);
            else SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)h_wndproc);
        }
        gwin = h;
        if (!(st & WS_THICKFRAME)) {   // add a sizing border and maximize, keeping the 800x600 client area
            st |= WS_THICKFRAME | WS_MAXIMIZEBOX;
            SetWindowLongA(h, GWL_STYLE, st);
            RECT r = { 0, 0, GAME_W, GAME_H };
            AdjustWindowRectEx(&r, st, FALSE, GetWindowLongA(h, GWL_EXSTYLE));
            SetWindowPos(h, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
            // start bigger: the largest 4:3 size that fits the screen (whole multiples when possible: crisp)
            MONITORINFO mi = { sizeof mi };
            if (GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) {
                int bw = (r.right - r.left) - GAME_W, bh = (r.bottom - r.top) - GAME_H;    // frame size
                int aw = mi.rcWork.right - mi.rcWork.left - bw, ah = mi.rcWork.bottom - mi.rcWork.top - bh;
                double k = aw * 1.0 / GAME_W < ah * 1.0 / GAME_H ? aw * 1.0 / GAME_W : ah * 1.0 / GAME_H;
                if (k >= 2) k = (int)k;
                int cw = (int)(GAME_W * k), ch = (int)(GAME_H * k);
                if (cw > GAME_W) {
                    int ww = cw + bw, wh = ch + bh;
                    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2;
                    int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - wh) / 2;
                    // GNOME (mutter) can drop a resize sent right after the style change: wait, then ask
                    // again through a different size so Wine sends the request once more
                    Sleep(1000);
                    SetWindowPos(h, 0, x, y, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
                    Sleep(1500);
                    SetWindowPos(h, 0, x, y, ww - 1, wh - 1, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
                    SetWindowPos(h, 0, x, y, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
                    logf_("window enlarged to %dx%d", cw, ch);
                }
            }
        }
        logf_("resizable window active");
    }
}
// cnc-ddraw (the ddraw.dll in the game folder) does the upscaling: only give its window the starting size
static int cnc_ddraw(void) {
    char p[MAX_PATH] = "";
    HMODULE m = GetModuleHandleA("ddraw.dll");
    if (!m || !GetModuleFileNameA(m, p, sizeof p)) return 0;
    for (char *c = p; *c; c++) *c = (char)tolower((unsigned char)*c);
    return !strstr(p, "\\system32\\") && !strstr(p, "\\syswow64\\");
}
static DWORD WINAPI cnc_size_thread(LPVOID unused) {
    char v[16]; int cw, ch;
    GetPrivateProfileStringA("ddraw", "width", "0", v, sizeof v, ".\\ddraw.ini"); cw = atoi(v);
    GetPrivateProfileStringA("ddraw", "height", "0", v, sizeof v, ".\\ddraw.ini"); ch = atoi(v);
    if (cw <= GAME_W || ch <= GAME_H) return 0;
    for (int i = 0; i < 120; i++) {   // up to a minute for the window
        Sleep(500);
        HWND h = 0; EnumWindows(find_win, (LPARAM)&h);
        if (!h) continue;
        RECT c; GetClientRect(h, &c);
        if (c.right == cw && c.bottom == ch) return 0;
        Sleep(1000);
        RECT r = { 0, 0, cw, ch };
        AdjustWindowRectEx(&r, GetWindowLongA(h, GWL_STYLE), FALSE, GetWindowLongA(h, GWL_EXSTYLE));
        int ww = r.right - r.left, wh = r.bottom - r.top;
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - ww) / 2, y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - wh) / 2;
        SetWindowPos(h, 0, x, y, ww - 1, wh - 1, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(h, 0, x, y, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
        logf_("cnc-ddraw: window %dx%d", cw, ch);
        return 0;
    }
    return 0;
}
static void scaling_init(void) {
    if (cnc_ddraw()) {
        logf_("upscaling with cnc-ddraw: internal scaling off");
        CloseHandle(CreateThread(0, 0, cnc_size_thread, 0, 0, 0));
        return;
    }
    void **sc = iat_slot("USER32.dll", "ScreenToClient");
    if (sc) o_screen_to_client = swap_ptr(sc, h_screen_to_client);
    CloseHandle(CreateThread(0, 0, window_thread, 0, 0, 0));
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    char exe[MAX_PATH], hex[65] = "";
    DWORD len = GetModuleFileNameA(0, exe, MAX_PATH);
    GameBuild build = len && len < MAX_PATH ? identify_game(exe, hex) : GAME_UNKNOWN;
    if (build == GAME_UNKNOWN) {
        logf_("unrecognised Peggle version (%s): mod disabled", hex);
        return TRUE;
    }
    game = &layouts[build];
    logf_("recognised Peggle version: %s", build == GAME_NIGHTS ? "Nights" : build == GAME_EXTREME ? "Extreme" : build == GAME_102 ? "Deluxe 1.0.2" : "Deluxe 1.01");
    config();
    logf_("mod loaded: mode=%s address=%s port=%d", enabled ? (is_host ? "host" : "join") : "off", peer_addr, port);
    if (game->duel_lock && GetPrivateProfileIntA("online", "unlock", 1, ".\\peggle-online.ini")) {
        // Unlock the menus and character picker for the recognized Steam builds.
        static const u8 jump[] = { 0xEB };
        static const u8 nop_branch[] = { 0x90, 0x90 };
        // Both the picker and its selection handler use the highest character index.
        static const u8 last_character[] = { 0xB8, 0x09, 0x00, 0x00, 0x00, 0xC3 };
        // Replace the Adventure stage used by the random pick. The game adds one.
        static const u8 random_stage[] = { 0x6A, 0x09, 0x5F };
        static const u8 level_unlocked[] = { 0xB0, 0x01, 0xC2, 0x08, 0x00 };
        patch(game->duel_lock, jump, sizeof jump);
        patch(game->level_lock, level_unlocked, sizeof level_unlocked);
        patch(game->level_picker_lock, nop_branch, sizeof nop_branch);
        patch(game->challenge_lock, nop_branch, sizeof nop_branch);
        patch(game->character_progress, jump, sizeof jump);
        patch(game->character_limit, last_character, sizeof last_character);
        patch(game->random_character_progress, random_stage, sizeof random_stage);
        logf_("Duel, Challenges, levels and characters unlocked");
    }
    if (game->set_music_tempo) o_set_music_tempo = hook(game->set_music_tempo, h_set_music_tempo, 6);
    if (GetPrivateProfileIntA("online", "resizable_window", 1, ".\\peggle-online.ini")) scaling_init();
    if (!enabled) return TRUE;
    InitializeCriticalSection(&tlock);
    InitializeCriticalSection(&qlock);
    InitializeCriticalSection(&slock);
    oev = CreateEventA(0, FALSE, FALSE, 0);
    if (game->board_vtbl) {   // Peggle Nights
        o_board_update  = vt_swap(game->board_vtbl, 22, h_board_update);
        n_logic_tramp   = hook(game->logic_update, n_logic_thunk, 6);
        n_bs_tramp      = hook(game->beginshot, n_bs_thunk, 6);
        ob_mousemove    = vt_swap(game->board_vtbl, 52, nb_mousemove);
        ob_mousedown    = vt_swap(game->board_vtbl, 54, nb_mousedown);
        ob_mouseup      = vt_swap(game->board_vtbl, 56, nb_mouseup);
        ob_mousedrag    = vt_swap(game->board_vtbl, 58, nb_mousedrag);
        ob_mousewheel   = vt_swap(game->board_vtbl, 59, nb_mousewheel);
        CloseHandle(CreateThread(0, 0, net_thread, 0, 0, 0));
        CloseHandle(CreateThread(0, 0, title_thread, 0, 0, 0));
        return TRUE;
    }
    o_board_update = hook(game->board_update, h_board_update, 8);
    o_logic_update = hook(game->logic_update, h_logic_update, 6);
    o_beginshot    = hook(game->beginshot,    h_beginshot,    6);
    o_mousedown    = hook(game->mousedown,    h_mousedown,    5);
    o_mouseup      = hook(game->mouseup,      h_mouseup,      6);
    o_mousemove    = hook(game->mousemove,    h_mousemove,    game->mousemove_len);
    o_mousedrag    = hook(game->mousedrag,    h_mousedrag,   game->mousedrag_len);
    o_mousewheel   = hook(game->mousewheel,   h_mousewheel,   5);
    CloseHandle(CreateThread(0, 0, net_thread, 0, 0, 0));
    CloseHandle(CreateThread(0, 0, title_thread, 0, 0, 0));
    return TRUE;
}
