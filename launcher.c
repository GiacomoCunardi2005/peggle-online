// Peggle Online launcher: installed as Peggle.exe, so Steam starts it.
// Asks Host / Join (4-digit code) / Solo, writes peggle-online.ini, then runs
// the real game (PeggleGame.exe) and waits for it so Steam sees it running.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ntfy.h"

#define INI ".\\peggle-online.ini"
enum { ID_HOST = 1, ID_JOIN, ID_SOLO, ID_CODE };
static HWND edit;
static char mode[8];

static void set(const char *k, const char *v) { WritePrivateProfileStringA("online", k, v, INI); }

static void host(HWND w) {
    char code[8], buf[4096], msg[300];
    srand(GetTickCount() ^ GetCurrentProcessId());
    int net = 0;
    for (int i = 0; i < 8; i++) {           // pick a code nobody used in the last 12 h
        snprintf(code, sizeof code, "%04d", rand() % 10000);
        int n = ntfy(code, 0, buf, sizeof buf);
        if (n >= 0) net = 1;
        if (n >= 0 && !strstr(buf, "\"event\":\"message\"")) break;
    }
    if (!net) MessageBoxA(w, "Non riesco a raggiungere internet (ntfy.sh). Il codice potrebbe non funzionare.", "Peggle Online", MB_ICONWARNING);
    set("mode", "host"); set("code", code); set("address", "");
    snprintf(msg, sizeof msg, "Il tuo codice: %s\n\nDallo al tuo amico. Quando si collega, entrambi:\nDuello -> Play a Friend -> Play Now.", code);
    MessageBoxA(w, msg, "Peggle Online - ospiti tu", MB_ICONINFORMATION);
    strcpy(mode, "host");
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id == ID_HOST) host(w);
        else if (id == ID_JOIN) {
            char code[16]; GetWindowTextA(edit, code, sizeof code);
            if (strlen(code) != 4 || strspn(code, "0123456789") != 4) {
                MessageBoxA(w, "Scrivi le 4 cifre che ti ha dato il tuo amico.", "Peggle Online", MB_ICONWARNING);
                return 0;
            }
            set("mode", "join"); set("code", code); set("address", "");
            strcpy(mode, "join");
        } else if (id == ID_SOLO) { set("mode", "off"); strcpy(mode, "off"); }
        else return 0;
        DestroyWindow(w);
        return 0;
    }
    if (m == WM_CLOSE) { DestroyWindow(w); return 0; }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(w, m, wp, lp);
}

static HWND ctl(HWND p, const char *cls, const char *txt, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExA(!strcmp(cls, "EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, p, (HMENU)(INT_PTR)id, 0, 0);
    SendMessageA(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE prev, LPSTR args, int show) {
    char dir[MAX_PATH]; GetModuleFileNameA(0, dir, MAX_PATH);
    *strrchr(dir, '\\') = 0; SetCurrentDirectoryA(dir);
    if (GetFileAttributesA("PeggleGame.exe") == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(0, "PeggleGame.exe non trovato: rilancia l'installazione di Peggle Online.", "Peggle Online", MB_ICONERROR);
        return 1;
    }
    WNDCLASSA wc = {0}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = "PeggleOnline";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(0, IDC_ARROW);
    RegisterClassA(&wc);
    RECT r = { 0, 0, 300, 230 };
    AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    HWND w = CreateWindowA("PeggleOnline", "Peggle Online", WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, 0, 0, hi, 0);
    ctl(w, "STATIC", "Duello online con un amico", 0, 20, 14, 260, 18, 0);
    ctl(w, "BUTTON", "Ospita una partita (ti do un codice)", BS_PUSHBUTTON, 20, 40, 260, 32, ID_HOST);
    ctl(w, "STATIC", "Codice dell'amico:", 0, 20, 92, 110, 18, 0);
    edit = ctl(w, "EDIT", "", ES_NUMBER | ES_CENTER, 130, 88, 60, 24, ID_CODE);
    SendMessageA(edit, EM_LIMITTEXT, 4, 0);
    ctl(w, "BUTTON", "Unisciti", BS_PUSHBUTTON, 200, 86, 80, 28, ID_JOIN);
    ctl(w, "BUTTON", "Gioca da solo", BS_PUSHBUTTON, 20, 140, 260, 32, ID_SOLO);
    ctl(w, "STATIC", "Poi in Peggle: Duello -> Play a Friend", 0, 20, 190, 260, 18, 0);
    SetForegroundWindow(w);

    MSG m;
    while (GetMessageA(&m, 0, 0, 0) > 0)
        if (!IsDialogMessageA(w, &m)) { TranslateMessage(&m); DispatchMessageA(&m); }
    if (!mode[0]) return 0;                 // window closed: don't start the game

    char cmd[MAX_PATH + 512]; snprintf(cmd, sizeof cmd, "\"%s\\PeggleGame.exe\" %s", dir, args);
    AllowSetForegroundWindow(ASFW_ANY);   // let the game window come to the front
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessA(0, cmd, 0, 0, FALSE, 0, 0, dir, &si, &pi)) {
        MessageBoxA(0, "Non riesco ad avviare PeggleGame.exe.", "Peggle Online", MB_ICONERROR);
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    return 0;
}
