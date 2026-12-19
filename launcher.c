// Peggle Online launcher: installed as Peggle.exe (Nights / Extreme: PeggleNights.exe / PeggleExtreme.exe), so Steam starts it.
// Asks Host / Join (4-digit code) / Solo, writes peggle-online.ini, then runs
// the real game (PeggleGame.exe) and waits for it so Steam sees it running.
//
// Flow:
//   1. check that PeggleGame.exe exists and is a build the mod knows (else: start it in solo mode);
//   2. small window with three choices. Host: reserve a free 4-digit code on ntfy.sh (on a background
//      thread, the window stays responsive) and show it. Join: take the 4 digits typed in. Solo: offline;
//   3. write the choice into peggle-online.ini, where the mod (bass.dll) reads it when the game starts;
//   4. adjust a few per-user display / audio settings, start the game, wait for it, put the settings back.
// Closing the small window without choosing does not start the game.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ntfy.h"
#include "game_build.h"

#define INI ".\\peggle-online.ini"                 // in the game folder (the current directory, see WinMain)
enum { ID_HOST = 1, ID_JOIN, ID_SOLO, ID_CODE };    // control ids of the buttons and the code box
static HWND edit;                                   // the 4-digit code box
static char mode[8];                                // chosen mode: "host", "join", "off"; empty = window closed

// Writes key=value in the [online] section of peggle-online.ini.
static void set(const char *k, const char *v) { WritePrivateProfileStringA("online", k, v, INI); }

// Current time in seconds (Windows FILETIME counts 100-ns intervals), to expire a reused code after 3 h.
static long long now_s(void) { FILETIME f; GetSystemTimeAsFileTime(&f); return (((long long)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10000000; }

#define WM_HOSTED (WM_APP + 1)   // host_thread -> window: wParam 1 = code reserved, lParam = internet reachable
static HWND win, status_txt, buttons[3];
static char code[8], hostid[40];   // the reserved code; random id that marks our messages on ntfy.sh
static int reused;                 // 1 = same code as the last session (game restarted)

// Greys out the window while a code is being reserved and shows what is going on.
static void busy(int on, const char *txt) {
    for (int i = 0; i < 3; i++) EnableWindow(buttons[i], !on);
    EnableWindow(edit, !on);
    SetWindowTextA(status_txt, txt);
}

// Reserve a code: free = no message in the last 12 h. Write "R <hostid>", read
// back, and keep it only if ours is the oldest message (two hosts racing for the
// same code both see the same order). Runs off the UI thread.
// Up to 10 candidate codes, spread over 0000-9999 from a random start (7919 is a prime, so the steps
// never repeat). If ntfy.sh never answered, the window says "no internet" instead of "no free code".
static DWORD WINAPI host_thread(LPVOID unused) {
    static char buf[16384]; char prev[8], when[32], owner[40], body[64];
    GetPrivateProfileStringA("online", "code", "", prev, sizeof prev, INI);
    GetPrivateProfileStringA("online", "hostid", "", hostid, sizeof hostid, INI);
    GetPrivateProfileStringA("online", "hosted", "0", when, sizeof when, INI);
    char m[8]; GetPrivateProfileStringA("online", "mode", "", m, sizeof m, INI);
    // game restarted within 3 h: same code, if it is still ours
    if (!strcmp(m, "host") && strlen(prev) == 4 && hostid[0] && now_s() - _atoi64(when) < 3 * 3600
        && ntfy(prev, 0, buf, sizeof buf) >= 0 && code_owner(buf, owner, sizeof owner) && !strcmp(owner, hostid)) {
        strcpy(code, prev); reused = 1;
        PostMessageA(win, WM_HOSTED, 1, 0); return 0;
    }
    random_hex(hostid, 8);
    unsigned int r; BCryptGenRandom(0, (PUCHAR)&r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    int net = 0;
    for (int i = 0; i < 10; i++) {
        snprintf(code, sizeof code, "%04u", (r + i * 7919u) % 10000);
        if (ntfy(code, 0, buf, sizeof buf) < 0) continue;
        net = 1;
        if (strstr(buf, "\"event\":\"message\"")) continue;          // taken
        snprintf(body, sizeof body, "R %s", hostid);
        if (ntfy(code, body, 0, 0) < 0) continue;
        Sleep(1500);                                                   // let a racing host's message land
        if (ntfy(code, 0, buf, sizeof buf) >= 0 && code_owner(buf, owner, sizeof owner) && !strcmp(owner, hostid)) {
            PostMessageA(win, WM_HOSTED, 1, 0); return 0;
        }
    }
    PostMessageA(win, WM_HOSTED, 0, net);
    return 0;
}

// Back on the UI thread once host_thread is done: show the code (or the error) and close the window.
static void hosted(HWND w, int ok, int net) {
    if (!ok) {
        busy(0, "");
        MessageBoxA(w, net ? "Could not find a free code, try again in a moment."
                           : "Cannot reach the internet (ntfy.sh). Check your connection and try again.",
                    "Peggle Online", MB_ICONWARNING);
        return;
    }
    char msg[400], when[32];
    snprintf(when, sizeof when, "%lld", now_s());
    set("mode", "host"); set("code", code); set("hostid", hostid); set("address", ""); set("hosted", when);
    snprintf(msg, sizeof msg,
             "Your code: %s%s\n\nGive it to your friend. The game will start now. Setup can take a few minutes.\n"
             "The game is reachable when the title says \"READY\".\n"
             "Your friend can enter the code earlier: they will wait on their own.\n\n"
             "Then both of you: Duel -> Play a Friend -> Play Now.", code, reused ? " (same as before)" : "");
    MessageBoxA(w, msg, "Peggle Online - you are hosting", MB_ICONINFORMATION);
    strcpy(mode, "host");
    DestroyWindow(w);
}

// Window procedure of the small window: buttons (WM_COMMAND), the result of the code reservation
// (WM_HOSTED), closing. Destroying the window ends the message loop in WinMain.
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id == ID_HOST) { busy(1, "Looking for a free code..."); CloseHandle(CreateThread(0, 0, host_thread, 0, 0, 0)); return 0; }
        else if (id == ID_JOIN) {
            char code[16]; GetWindowTextA(edit, code, sizeof code);
            if (strlen(code) != 4 || strspn(code, "0123456789") != 4) {
                MessageBoxA(w, "Enter the 4 digits your friend gave you.", "Peggle Online", MB_ICONWARNING);
                return 0;
            }
            set("mode", "join"); set("code", code); set("address", "");
            strcpy(mode, "join");
        } else if (id == ID_SOLO) { set("mode", "off"); strcpy(mode, "off"); }
        else return 0;
        DestroyWindow(w);
        return 0;
    }
    if (m == WM_HOSTED) { hosted(w, (int)wp, (int)lp); return 0; }
    if (m == WM_CLOSE) { DestroyWindow(w); return 0; }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(w, m, wp, lp);
}

// Creates one child control (static text, button, edit box) with the standard GUI font.
static HWND ctl(HWND p, const char *cls, const char *txt, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExA(!strcmp(cls, "EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, p, (HMENU)(INT_PTR)id, 0, 0);
    SendMessageA(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

// Entry point. args are Steam's command-line arguments: passed on to the game unchanged.
int WINAPI WinMain(HINSTANCE hi, HINSTANCE prev, LPSTR args, int show) {
    char dir[MAX_PATH]; GetModuleFileNameA(0, dir, MAX_PATH);
    // Work in the game folder whatever directory Steam started us from.
    *strrchr(dir, '\\') = 0; SetCurrentDirectoryA(dir);
    if (GetFileAttributesA("PeggleGame.exe") == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(0, "PeggleGame.exe not found: run the Peggle Online installer again.", "Peggle Online", MB_ICONERROR);
        return 1;
    }
    // Unknown build (an update, another edition): the addresses would be wrong, so no online play.
    char hex[65] = "";
    GameBuild build = identify_game("PeggleGame.exe", hex);
    if (build == GAME_UNKNOWN) {
        MessageBoxA(0, "Unrecognised Peggle version. The game will start in solo mode.\n"
                       "Online play supports the recognised Peggle Deluxe 1.01 / 1.0.2, Peggle Nights and Peggle Extreme builds.",
                    "Peggle Online", MB_ICONWARNING);
        set("mode", "off");
        strcpy(mode, "off");
    } else {
        WNDCLASSA wc = {0}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = "PeggleOnline";
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(0, IDC_ARROW);
        RegisterClassA(&wc);
        RECT r = { 0, 0, 300, 230 };
        AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
        int ww = r.right - r.left, wh = r.bottom - r.top;
        HWND w = win = CreateWindowA("PeggleOnline", "Peggle Online", WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, 0, 0, hi, 0);
        status_txt = ctl(w, "STATIC", "Online Duel with a friend", 0, 20, 14, 260, 18, 0);
        buttons[0] = ctl(w, "BUTTON", "Host a game (you get a code)", BS_PUSHBUTTON, 20, 40, 260, 32, ID_HOST);
        ctl(w, "STATIC", "Friend's code:", 0, 20, 92, 110, 18, 0);
        edit = ctl(w, "EDIT", "", ES_NUMBER | ES_CENTER, 130, 88, 60, 24, ID_CODE);
        SendMessageA(edit, EM_LIMITTEXT, 4, 0);
        buttons[1] = ctl(w, "BUTTON", "Join", BS_PUSHBUTTON, 200, 86, 80, 28, ID_JOIN);
        buttons[2] = ctl(w, "BUTTON", "Play solo", BS_PUSHBUTTON, 20, 140, 260, 32, ID_SOLO);
        ctl(w, "STATIC", "Then in Peggle: Duel -> Play a Friend", 0, 20, 190, 260, 18, 0);
        SetForegroundWindow(w);

        // Standard message loop; IsDialogMessage gives Tab / Enter keyboard navigation between controls.
        MSG m;
        while (GetMessageA(&m, 0, 0, 0) > 0)
            if (!IsDialogMessageA(w, &m)) { TranslateMessage(&m); DispatchMessageA(&m); }
    }
    if (!mode[0]) return 0;                 // window closed: don't start the game

    // Display settings, in the game's own registry key (Software\Steam\Peggle, \PeggleNights, \PeggleExtreme),
    // read by the game at start-up; the previous values are saved here and put back when the game exits.
    // - upscaling (cnc-ddraw + FSR, when its ddraw.dll is installed): the game runs "fullscreen" in
    //   software DirectDraw and cnc-ddraw shows it in a resizable 4:3 window, upscaled on the GPU;
    // - otherwise online: windowed, so the status in the title bar ("READY", ...) is visible.
    int cnc = GetPrivateProfileIntA("online", "upscaling", 1, ".\\peggle-online.ini") &&
              GetFileAttributesA("ddraw.dll") != INVALID_FILE_ATTRIBUTES;
    HKEY gk = 0; DWORD old_mode = 0, old_3d = 0, sz = 4; int had_mode = 0, had_3d = 0;
    if ((cnc || strcmp(mode, "off")) &&
        !RegCreateKeyExA(HKEY_CURRENT_USER, build == GAME_NIGHTS ? "Software\\Steam\\PeggleNights" : build == GAME_EXTREME ? "Software\\Steam\\PeggleExtreme" : "Software\\Steam\\Peggle", 0, 0, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, 0, &gk, 0)) {
        DWORD want_mode = cnc ? 1 : 0, zero = 0;
        had_mode = !RegQueryValueExA(gk, "ScreenMode", 0, 0, (BYTE *)&old_mode, &sz); sz = 4;
        had_3d = !RegQueryValueExA(gk, "Is3D", 0, 0, (BYTE *)&old_3d, &sz);
        RegSetValueExA(gk, "ScreenMode", 0, REG_DWORD, (BYTE *)&want_mode, 4);
        if (cnc) RegSetValueExA(gk, "Is3D", 0, REG_DWORD, (BYTE *)&zero, 4);   // cnc-ddraw needs software DirectDraw
    }
    {   // under Wine the game must load the ddraw.dll in its folder, not Wine's own
        // (a per-program "DLL override"; ntdll exporting wine_get_version is how a program knows it runs on Wine)
        HKEY k;
        if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") &&
            !RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Wine\\AppDefaults\\PeggleGame.exe\\DllOverrides",
                             0, 0, 0, KEY_SET_VALUE, 0, &k, 0)) {
            if (cnc) RegSetValueExA(k, "ddraw", 0, REG_SZ, (const BYTE *)"native,builtin", 15);
            else RegDeleteValueA(k, "ddraw");
            RegCloseKey(k);
        }
    }
    if (cnc) {   // cnc-ddraw settings: FSR, 4:3, the largest window that fits (whole multiples when possible)
        // k = scale factor: the window's work area divided by 800x600, rounded down to an integer from 2x
        // up (integer scaling keeps pixels crisp); ddraw.ini is rewritten every start so it follows the screen.
        RECT wa; SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
        RECT fr = { 0, 0, 800, 600 }; AdjustWindowRect(&fr, WS_OVERLAPPEDWINDOW, FALSE);
        int aw = wa.right - wa.left - (fr.right - fr.left - 800), ah = wa.bottom - wa.top - (fr.bottom - fr.top - 600);
        double k = aw / 800.0 < ah / 600.0 ? aw / 800.0 : ah / 600.0;
        if (k >= 2) k = (int)k;
        if (k < 1) k = 1;
        FILE *f = fopen("ddraw.ini", "w");
        if (f) {
            fprintf(f, "; written by Peggle Online at every start\n[ddraw]\nwindowed=true\nfullscreen=false\nmaintas=true\n"
                       "boxing=false\nwidth=%d\nheight=%d\nresizable=true\nborder=true\ncenter_window=1\n"
                       "shader=Shaders\\interpolation\\fsr.glsl\nrenderer=auto\nvsync=false\nmaxfps=-1\n"
                       "adjmouse=true\nsavesettings=0\n", (int)(800 * k), (int)(600 * k));
            fclose(f);
        }
        FILE *lg = fopen("peggle-online.log", "a");
        if (lg) fprintf(lg, "launcher: FSR upscaling (cnc-ddraw) %dx%d\n", (int)(800 * k), (int)(600 * k)), fclose(lg);
    }
    // The real game, with Steam's arguments.
    char cmd[MAX_PATH + 512]; snprintf(cmd, sizeof cmd, "\"%s\\PeggleGame.exe\" %s", dir, args);
    AllowSetForegroundWindow(ASFW_ANY);   // let the game window come to the front
    // Inside Steam's Linux runtime, Proton's winepulse makes DirectSoundCreate hang ~60 s at start
    // ("not responding"). There ALSA is routed to PulseAudio anyway, so the game uses winealsa
    // (Wine per-app override, only for PeggleGame.exe; removed again outside the runtime).
    {
        char env[512] = ""; HKEY k;
        int rt = GetEnvironmentVariableA("PULSE_SERVER", env, sizeof env) && strstr(env, "pressure-vessel");
        if (!RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Wine\\AppDefaults\\PeggleGame.exe\\DllOverrides",
                             0, 0, 0, KEY_SET_VALUE, 0, &k, 0)) {
            if (rt) RegSetValueExA(k, "winepulse.drv", 0, REG_SZ, (const BYTE *)"disabled", 9);
            else RegDeleteValueA(k, "winepulse.drv");
            RegCloseKey(k);
        }
    }
    // Start the game and wait: Steam shows the game as running for as long as this launcher runs.
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
    FILE *log = fopen("peggle-online.log", "a");
    if (log) fprintf(log, "launcher: starting %s (mode=%s)\n", cmd, mode), fclose(log);
    if (!CreateProcessA(0, cmd, 0, 0, FALSE, 0, 0, dir, &si, &pi)) {
        if ((log = fopen("peggle-online.log", "a"))) fprintf(log, "launcher: start failed (%lu)\n", GetLastError()), fclose(log);
        MessageBoxA(0, "Cannot start PeggleGame.exe.", "Peggle Online", MB_ICONERROR);
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD rc = 0; GetExitCodeProcess(pi.hProcess, &rc);
    // Game closed: restore the display settings exactly as they were (or remove values we created).
    if (gk) {
        if (had_mode) RegSetValueExA(gk, "ScreenMode", 0, REG_DWORD, (BYTE *)&old_mode, 4);
        else RegDeleteValueA(gk, "ScreenMode");
        if (cnc) {
            if (had_3d) RegSetValueExA(gk, "Is3D", 0, REG_DWORD, (BYTE *)&old_3d, 4);
            else RegDeleteValueA(gk, "Is3D");
        }
        RegCloseKey(gk);
    }
    if ((log = fopen("peggle-online.log", "a"))) fprintf(log, "launcher: game closed, exit code %lu\n", rc), fclose(log);
    return 0;
}
