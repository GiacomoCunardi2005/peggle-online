#ifndef PEGGLE_GAME_BUILD_H
#define PEGGLE_GAME_BUILD_H

#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>

typedef enum { GAME_UNKNOWN, GAME_101, GAME_102, GAME_NIGHTS, GAME_EXTREME } GameBuild;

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
static GameBuild identify_game(const char *path, char hex[65]) {
    if (!sha256_file(path, hex)) return GAME_UNKNOWN;
    if (!strcmp(hex, "fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13"))
        return GAME_101;
    if (!strcmp(hex, "020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3"))
        return GAME_102;
    if (!strcmp(hex, "63831a348ef9f3f0af8637aa9a86fc615ace184002b846e13bce9647b4551e4c"))
        return GAME_NIGHTS;
    if (!strcmp(hex, "d8091f6393652c8c2196b7f72c5c4d2fd56af6b96b6257f152bcd3ac0a9f82b9"))
        return GAME_EXTREME;
    return GAME_UNKNOWN;
}

#endif
