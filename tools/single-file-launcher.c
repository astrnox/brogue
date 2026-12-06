/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Brogue CE 中文版单文件启动器
 * 把 brogue.exe、SDL 运行库、字体与图块作为 RCDATA 资源嵌入本程序，
 * 首次运行时释放到用户数据目录，之后直接启动已释放的游戏。
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <zlib.h>

#ifndef PAYLOAD_RES_ID
#define PAYLOAD_RES_ID 101
#endif

static char g_root[MAX_PATH];

static void wide_of(const char *a, wchar_t *w, int n) {
    MultiByteToWideChar(CP_UTF8, 0, a, -1, w, n);
}

static BOOL ensure_dir(const char *path) {
    wchar_t w[MAX_PATH];
    wide_of(path, w, MAX_PATH);
    return CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

/* 把 payload（zlib 压缩的自定义归档）释放到目标目录 */
static int extract_payload(const char *dest) {
    HRSRC hres = FindResourceA(NULL, MAKEINTRESOURCEA(PAYLOAD_RES_ID), RT_RCDATA);
    if (!hres) { fprintf(stderr, "payload resource not found\n"); return 0; }
    HGLOBAL hglob = LoadResource(NULL, hres);
    if (!hglob) return 0;
    DWORD size = SizeofResource(NULL, hres);
    const unsigned char *src = (const unsigned char *)LockResource(hglob);
    if (!src || size < 8) return 0;

    uLongf out_size = 0;
    memcpy(&out_size, src, 4);
    if (out_size == 0 || out_size > 512UL * 1024 * 1024) return 0;
    unsigned char *out = (unsigned char *)malloc(out_size);
    if (!out) return 0;
    uLongf got = out_size;
    if (uncompress(out, &got, src + 4, size - 4) != Z_OK || got != out_size) {
        fprintf(stderr, "payload decompress failed\n");
        free(out);
        return 0;
    }

    /* 归档格式：uint32 nameLen | name | uint32 dataLen | data ... */
    size_t pos = 0;
    while (pos < out_size) {
        if (pos + 4 > out_size) break;
        uint32_t name_len;
        memcpy(&name_len, out + pos, 4);
        pos += 4;
        if (pos + name_len + 4 > out_size) break;
        char name[MAX_PATH];
        memcpy(name, out + pos, name_len);
        name[name_len] = 0;
        pos += name_len;
        uint32_t data_len;
        memcpy(&data_len, out + pos, 4);
        pos += 4;
        if (pos + data_len > out_size) break;

        char full[MAX_PATH * 2];
        snprintf(full, sizeof full, "%s\\%s", dest, name);
        /* 需要时创建子目录 */
        char *slash = strrchr(full, '\\');
        if (slash) {
            *slash = 0;
            char tmp[MAX_PATH * 2];
            strncpy(tmp, full, sizeof tmp - 1);
            tmp[sizeof tmp - 1] = 0;
            for (char *p = tmp + 1; *p; p++) {
                if (*p == '\\') { *p = 0; ensure_dir(tmp); *p = '\\'; }
            }
            ensure_dir(tmp);
            *slash = '\\';
        }
        FILE *f = fopen(full, "wb");
        if (f) {
            if (data_len) fwrite(out + pos, 1, data_len, f);
            fclose(f);
        }
        pos += data_len;
    }
    free(out);
    return 1;
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE hprev, LPSTR cmdline, int show) {
    (void)hinst; (void)hprev; (void)cmdline; (void)show;

    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return 1;
    }
    wchar_t root[MAX_PATH];
    _snwprintf(root, MAX_PATH, L"%s\\BrogueCE-zh", base);

    char dest[MAX_PATH];
    WideCharToMultiByte(CP_UTF8, 0, root, -1, dest, MAX_PATH, NULL, NULL);
    ensure_dir(dest);
    snprintf(g_root, sizeof g_root, "%s", dest);

    char marker[MAX_PATH * 2];
    snprintf(marker, sizeof marker, "%s\\.extracted", dest);
    FILE *m = fopen(marker, "rb");
    if (!m) {
        if (!extract_payload(dest)) return 1;
        m = fopen(marker, "wb");
        if (m) { fputs("ok", m); fclose(m); }
    } else {
        fclose(m);
    }

    char exe[MAX_PATH * 2];
    snprintf(exe, sizeof exe, "%s\\brogue.exe", dest);
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) {
        if (!extract_payload(dest)) return 1;
    }

    /* 资源目录指向释放目录，存档目录由 SDL_GetPrefPath 处理 */
    char assets[MAX_PATH * 2];
    snprintf(assets, sizeof assets, "%s\\assets", dest);
    ensure_dir(assets);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);

    char cmd[MAX_PATH * 3];
    snprintf(cmd, sizeof cmd, "\"%s\"", exe);

    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, dest, &si, &pi)) {
        char msg[512];
        snprintf(msg, sizeof msg, "启动失败，错误码 %lu\n", GetLastError());
        MessageBoxA(NULL, msg, "Brogue CE 中文版", MB_ICONERROR);
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return 0;
}
