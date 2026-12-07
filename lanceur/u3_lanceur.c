/* Copyright (C) 2026 Sasi_Slk */
/* u3_lanceur.c : lanceur en petite fenetre sans bordure, style menu Uncharted 3, a la souris seulement.
 * Rien du jeu n'est embarque : fond, logo, papier et police sont lus dans les fichiers du joueur.
 *   uiextra.psarc gallery1/menu-high-res.dds ; core.psarc vtex1/ps4/logo, vtex1/ps4/frontend ; data.psarc data/fonts/ps4 ;
 *   pak23/ps4/hud.pak art/general/hud (BC tuiles, tuiles de 8x8 blocs en Morton, images retournees).
 * On deplace la fenetre en la tirant par n'importe quelle zone qui n'est pas un bouton.
 * u3_lanceur.exe [--capture dossier] : --capture ecrit les ecrans en .rgba sans ouvrir de fenetre. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <zlib.h>
#include <zstd.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define COBJMACROS                /* IFileOpenDialog en C (choisir_dossier) */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wincred.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <shellapi.h>
/* CHEMINS-UTF8 (29 nov. 2026). Le lanceur tient tous ses chemins en UTF-8 : c'est ce que donne SDL (SDL_GetBasePath, argv)
 * et ce qu'il dessine. Les fonctions « A » de Windows et fopen, elles, lisent la page ANSI (1252 en France) : un lanceur pose
 * dans « Jeux d'été » cherchait son ini, ses donnees et sa mise a jour dans « Jeux d'Ã©tÃ© », et EXTRAIRE-INTERNE y extrayait.
 * Ces enveloppes passent les memes chaines aux fonctions « W ». Les appels restent ecrits en A (les #define plus bas). Aucune
 * dependance a la page ANSI : Windows 7 a 11, et Wine quelle que soit la langue du systeme. Une chaine qui n'est pas de
 * l'UTF-8 (un ancien ini ecrit en ANSI) est lue en ANSI, comme avant. */
static int u8_vers_w(const char *s, wchar_t *w, int n) {
    if (!s || n <= 0) return 0;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n) > 0) return 1;
    if (MultiByteToWideChar(CP_ACP, 0, s, -1, w, n) > 0) return 1;
    w[0] = 0;
    return 0;
}
static wchar_t *u8_vers_w_neuf(const char *s) {          /* longueur libre (variables d'environnement) ; free() */
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    const UINT cp = n > 0 ? CP_UTF8 : CP_ACP;
    if (n <= 0) n = MultiByteToWideChar(CP_ACP, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc(sizeof(wchar_t) * (size_t)n) : NULL;
    if (w && MultiByteToWideChar(cp, 0, s, -1, w, n) <= 0) { free(w); w = NULL; }
    return w;
}
static int w_vers_u8(const wchar_t *w, char *s, int n) {   /* octets ecrits sans le zero final ; 0 si ca ne tient pas */
    const int k = WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    if (k <= 0 && n > 0) s[0] = 0;
    return k > 0 ? k - 1 : 0;
}
static FILE *u8_fopen(const char *p, const char *m) {
    wchar_t w[1100], wm[16];
    if (!u8_vers_w(p, w, 1100) || !u8_vers_w(m, wm, 16)) { errno = ENOENT; return NULL; }
    return _wfopen(w, wm);
}
static BOOL u8_DeleteFileA(LPCSTR p) { wchar_t w[1100]; return u8_vers_w(p, w, 1100) && DeleteFileW(w); }
static BOOL u8_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES a) { wchar_t w[1100]; return u8_vers_w(p, w, 1100) && CreateDirectoryW(w, a); }
static BOOL u8_RemoveDirectoryA(LPCSTR p) { wchar_t w[1100]; return u8_vers_w(p, w, 1100) && RemoveDirectoryW(w); }
static DWORD u8_GetFileAttributesA(LPCSTR p) { wchar_t w[1100]; return u8_vers_w(p, w, 1100) ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES; }
static BOOL u8_GetFileAttributesExA(LPCSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID d) {
    wchar_t w[1100]; return u8_vers_w(p, w, 1100) && GetFileAttributesExW(w, l, d);
}
static BOOL u8_SetFileAttributesA(LPCSTR p, DWORD a) { wchar_t w[1100]; return u8_vers_w(p, w, 1100) && SetFileAttributesW(w, a); }
static BOOL u8_MoveFileA(LPCSTR a, LPCSTR b) {
    wchar_t wa[1100], wb[1100]; return u8_vers_w(a, wa, 1100) && u8_vers_w(b, wb, 1100) && MoveFileW(wa, wb);
}
static BOOL u8_MoveFileExA(LPCSTR a, LPCSTR b, DWORD f) {
    wchar_t wa[1100], wb[1100];
    if (!u8_vers_w(a, wa, 1100) || (b && !u8_vers_w(b, wb, 1100))) return FALSE;
    return MoveFileExW(wa, b ? wb : NULL, f);
}
static BOOL u8_CopyFileA(LPCSTR a, LPCSTR b, BOOL f) {
    wchar_t wa[1100], wb[1100]; return u8_vers_w(a, wa, 1100) && u8_vers_w(b, wb, 1100) && CopyFileW(wa, wb, f);
}
static HANDLE u8_CreateFileA(LPCSTR p, DWORD acc, DWORD par, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl, HANDLE mod) {
    wchar_t w[1100]; return u8_vers_w(p, w, 1100) ? CreateFileW(w, acc, par, sa, disp, fl, mod) : INVALID_HANDLE_VALUE;
}
static void u8_trouve(const WIN32_FIND_DATAW *w, WIN32_FIND_DATAA *a) {
    a->dwFileAttributes = w->dwFileAttributes;
    a->ftCreationTime = w->ftCreationTime; a->ftLastAccessTime = w->ftLastAccessTime; a->ftLastWriteTime = w->ftLastWriteTime;
    a->nFileSizeHigh = w->nFileSizeHigh; a->nFileSizeLow = w->nFileSizeLow;
    a->dwReserved0 = w->dwReserved0; a->dwReserved1 = w->dwReserved1;
    if (!w_vers_u8(w->cFileName, a->cFileName, MAX_PATH)) snprintf(a->cFileName, MAX_PATH, "?");   /* nom trop long en UTF-8 */
    if (!w_vers_u8(w->cAlternateFileName, a->cAlternateFileName, 14)) a->cAlternateFileName[0] = 0;
}
static HANDLE u8_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA a) {
    wchar_t w[1100]; WIN32_FIND_DATAW f;
    if (!u8_vers_w(p, w, 1100)) return INVALID_HANDLE_VALUE;
    const HANDLE h = FindFirstFileW(w, &f);
    if (h != INVALID_HANDLE_VALUE) u8_trouve(&f, a);
    return h;
}
static BOOL u8_FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA a) {
    WIN32_FIND_DATAW f;
    if (!FindNextFileW(h, &f)) return FALSE;
    u8_trouve(&f, a);
    return TRUE;
}
static HANDLE u8_FindFirstFileExA(LPCSTR p, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS o, LPVOID filtre, DWORD fl) {
    wchar_t w[1100]; WIN32_FIND_DATAW f;
    if (!u8_vers_w(p, w, 1100)) return INVALID_HANDLE_VALUE;
    const HANDLE h = FindFirstFileExW(w, l, &f, o, filtre, fl);
    if (h != INVALID_HANDLE_VALUE) u8_trouve(&f, (WIN32_FIND_DATAA *)d);
    return h;
}
static DWORD u8_GetModuleFileNameA(HMODULE m, LPSTR s, DWORD n) {
    wchar_t w[1100];
    const DWORD k = GetModuleFileNameW(m, w, 1100);
    if (!k || k >= 1100) { if (n) s[0] = 0; return 0; }
    return (DWORD)w_vers_u8(w, s, (int)n);
}
static DWORD u8_GetTempPathA(DWORD n, LPSTR s) {
    wchar_t w[MAX_PATH + 2];
    const DWORD k = GetTempPathW(MAX_PATH + 2, w);
    if (!k || k > MAX_PATH + 1) { if (n) s[0] = 0; return 0; }
    return (DWORD)w_vers_u8(w, s, (int)n);
}
static BOOL u8_GetDiskFreeSpaceExA(LPCSTR p, PULARGE_INTEGER a, PULARGE_INTEGER b, PULARGE_INTEGER c) {
    wchar_t w[1100]; return u8_vers_w(p, w, 1100) && GetDiskFreeSpaceExW(w, a, b, c);
}
static UINT u8_GetDriveTypeA(LPCSTR p) { wchar_t w[64]; return u8_vers_w(p, w, 64) ? GetDriveTypeW(w) : DRIVE_UNKNOWN; }
static BOOL u8_SetEnvironmentVariableA(LPCSTR nom, LPCSTR v) {
    wchar_t wn[128];
    if (!u8_vers_w(nom, wn, 128)) return FALSE;
    if (!v) return SetEnvironmentVariableW(wn, NULL);
    wchar_t *wv = u8_vers_w_neuf(v);
    const BOOL r = wv && SetEnvironmentVariableW(wn, wv);
    free(wv);
    return r;
}
static BOOL u8_CreateProcessA(LPCSTR app, LPSTR ligne, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL herite, DWORD fl,
                              LPVOID env, LPCSTR dossier, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi) {
    wchar_t wa[1100], wl[2100], wd[1100];
    if (env) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }   /* bloc d'environnement ANSI : jamais utilise ici */
    if ((app && !u8_vers_w(app, wa, 1100)) || (ligne && !u8_vers_w(ligne, wl, 2100)) || (dossier && !u8_vers_w(dossier, wd, 1100)))
        return FALSE;
    STARTUPINFOW s; memset(&s, 0, sizeof s); s.cb = sizeof s;
    s.dwFlags = si->dwFlags; s.wShowWindow = si->wShowWindow;
    s.hStdInput = si->hStdInput; s.hStdOutput = si->hStdOutput; s.hStdError = si->hStdError;
    return CreateProcessW(app ? wa : NULL, ligne ? wl : NULL, pa, ta, herite, fl, NULL, dossier ? wd : NULL, &s, pi);
}
static HINSTANCE u8_ShellExecuteA(HWND f, LPCSTR op, LPCSTR fic, LPCSTR par, LPCSTR dossier, INT montrer) {
    wchar_t wo[32], wf[2100], wp[1100], wd[1100];
    if ((op && !u8_vers_w(op, wo, 32)) || !u8_vers_w(fic, wf, 2100) || (par && !u8_vers_w(par, wp, 1100)) ||
        (dossier && !u8_vers_w(dossier, wd, 1100)))
        return (HINSTANCE)(INT_PTR)SE_ERR_FNF;
    return ShellExecuteW(f, op ? wo : NULL, wf, par ? wp : NULL, dossier ? wd : NULL, montrer);
}
#define fopen u8_fopen
#define DeleteFileA u8_DeleteFileA
#define CreateDirectoryA u8_CreateDirectoryA
#define RemoveDirectoryA u8_RemoveDirectoryA
#define GetFileAttributesA u8_GetFileAttributesA
#define GetFileAttributesExA u8_GetFileAttributesExA
#define SetFileAttributesA u8_SetFileAttributesA
#define MoveFileA u8_MoveFileA
#define MoveFileExA u8_MoveFileExA
#define CopyFileA u8_CopyFileA
#define CreateFileA u8_CreateFileA
#define FindFirstFileA u8_FindFirstFileA
#define FindNextFileA u8_FindNextFileA
#define FindFirstFileExA u8_FindFirstFileExA
#define GetModuleFileNameA u8_GetModuleFileNameA
#define GetTempPathA u8_GetTempPathA
#define GetDiskFreeSpaceExA u8_GetDiskFreeSpaceExA
#define GetDriveTypeA u8_GetDriveTypeA
#define SetEnvironmentVariableA u8_SetEnvironmentVariableA
#define CreateProcessA u8_CreateProcessA
#define ShellExecuteA u8_ShellExecuteA
#endif

#define SW 1024
#define SH 576
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef struct { int w, h; u8 *p; } Img;   /* RGBA */
/* Qualite : tout se dessine a Q fois la taille logique SW x SH (Q >= 2), puis la carte reduit l'image a la fenetre.
 * Les coordonnees passees aux fonctions de dessin restent logiques (0..SW, 0..SH). */
static int Q = 2;
static int presse;   /* l'element survole est enfonce (bouton gauche) : son fond s'assombrit tout de suite */

static Img img_new(int w, int h) { Img i = {w, h, calloc((size_t)w * h, 4)}; return i; }
static void img_flip(Img *m) {
    u8 *t = malloc((size_t)m->w * 4);
    for (int y = 0; y < m->h / 2; ++y) {
        u8 *a = m->p + (size_t)y * m->w * 4, *b = m->p + (size_t)(m->h - 1 - y) * m->w * 4;
        memcpy(t, a, m->w * 4); memcpy(a, b, m->w * 4); memcpy(b, t, m->w * 4);
    }
    free(t);
}
static u8 *file_read(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long z = ftell(f); fseek(f, 0, SEEK_SET);
    u8 *d = malloc(z + 1);
    if (fread(d, 1, z, f) != (size_t)z) { fclose(f); free(d); return NULL; }
    fclose(f); d[z] = 0; if (n) *n = z;
    return d;
}

/* ---- psarc ---- */
typedef struct { FILE *f; u32 n, block, ent; u8 *toc; char **names; int nn; } Psarc;
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u64 be40(const u8 *p) { return (u64)p[0] << 32 | (u64)be32(p + 1); }
static u8 *psarc_entry(Psarc *a, u32 k, size_t *len) {
    const u8 *e = a->toc + (size_t)k * a->ent;
    u32 bi = be32(e + 16); u64 us = be40(e + 20), off = be40(e + 25);
    const u8 *bl = a->toc + (size_t)a->n * a->ent;
    u8 *out = malloc(us + 1), *buf = malloc(a->block);
    _fseeki64(a->f, (long long)off, SEEK_SET);
    u64 pos = 0;
    while (pos < us) {
        u32 z = (u32)bl[bi * 2] << 8 | bl[bi * 2 + 1]; ++bi;
        size_t want = z ? z : a->block;
        size_t got = fread(buf, 1, want, a->f);
        uLongf cap = (uLongf)((us - pos < a->block) ? us - pos : a->block);
        if (z && got >= 2 && buf[0] == 0x78 && uncompress(out + pos, &cap, buf, (uLong)got) == Z_OK) pos += cap;
        else { size_t c = got < us - pos ? got : (size_t)(us - pos); memcpy(out + pos, buf, c); pos += c; if (!got) break; }
    }
    free(buf); if (len) *len = (size_t)us; out[us] = 0;
    return out;
}
static int psarc_open(Psarc *a, const char *path) {
    memset(a, 0, sizeof *a);
    a->f = fopen(path, "rb");
    if (!a->f) return 0;
    u8 h[32];
    if (fread(h, 1, 32, a->f) != 32 || memcmp(h, "PSAR", 4)) return 0;
    u32 tl = be32(h + 12); a->ent = be32(h + 16); a->n = be32(h + 20); a->block = be32(h + 24);
    a->toc = malloc(tl);
    if (fread(a->toc, 1, tl - 32, a->f) != tl - 32) return 0;
    size_t len; char *s = (char *)psarc_entry(a, 0, &len);
    a->names = calloc(a->n + 1, sizeof(char *));
    for (char *t = strtok(s, "\r\n"); t && a->nn < (int)a->n; t = strtok(NULL, "\r\n")) a->names[a->nn++] = t;
    return 1;
}
static u8 *psarc_get(Psarc *a, const char *name, size_t *len) {
    for (int i = 0; i < a->nn; ++i) if (!strcmp(a->names[i], name)) return psarc_entry(a, (u32)i + 1, len);
    return NULL;
}

/* ---- blocs BC ---- */
static void bc1_block(const u8 *b, u8 o[16][4]) {
    int c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, p[4][4];
    for (int k = 0; k < 2; ++k) { int c = k ? c1 : c0; p[k][0] = (c >> 11 & 31) * 255 / 31; p[k][1] = (c >> 5 & 63) * 255 / 63; p[k][2] = (c & 31) * 255 / 31; p[k][3] = 255; }
    for (int j = 0; j < 3; ++j) {
        p[2][j] = c0 > c1 ? (2 * p[0][j] + p[1][j]) / 3 : (p[0][j] + p[1][j]) / 2;
        p[3][j] = c0 > c1 ? (p[0][j] + 2 * p[1][j]) / 3 : 0;
    }
    p[2][3] = 255; p[3][3] = c0 > c1 ? 255 : 0;
    u32 idx = b[4] | b[5] << 8 | b[6] << 16 | (u32)b[7] << 24;
    for (int i = 0; i < 16; ++i) { int k = idx >> (2 * i) & 3; for (int j = 0; j < 4; ++j) o[i][j] = (u8)p[k][j]; }
}
static void bc4_block(const u8 *b, u8 o[16]) {
    int a0 = b[0], a1 = b[1], p[8]; p[0] = a0; p[1] = a1;
    if (a0 > a1) for (int i = 1; i < 7; ++i) p[i + 1] = ((7 - i) * a0 + i * a1) / 7;
    else { for (int i = 1; i < 5; ++i) p[i + 1] = ((5 - i) * a0 + i * a1) / 5; p[6] = 0; p[7] = 255; }
    u64 bits = 0; for (int i = 0; i < 6; ++i) bits |= (u64)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; ++i) o[i] = (u8)p[bits >> (3 * i) & 7];
}
/* un bloc de format f (0 BC1, 1 BC3, 2 BC4) vers l'image, en bx, by */
static void put_block(Img *m, int f, const u8 *s, int bx, int by) {
    u8 px[16][4], al[16];
    if (f == 0) bc1_block(s, px);
    else if (f == 1) { bc4_block(s, al); bc1_block(s + 8, px); for (int i = 0; i < 16; ++i) px[i][3] = al[i]; }
    else { bc4_block(s, al); for (int i = 0; i < 16; ++i) { px[i][0] = px[i][1] = px[i][2] = al[i]; px[i][3] = 255; } }
    for (int i = 0; i < 16; ++i) {
        int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x < m->w && y < m->h) memcpy(m->p + ((size_t)y * m->w + x) * 4, px[i], 4);
    }
}
static Img dds_decode(const u8 *d) {
    int h = *(const int *)(d + 12), w = *(const int *)(d + 16), f = !memcmp(d + 84, "DXT1", 4) ? 0 : 1, bs = f ? 16 : 8;
    Img m = img_new(w, h);
    const u8 *s = d + 128;
    for (int y = 0; y < (h + 3) / 4; ++y) for (int x = 0; x < (w + 3) / 4; ++x, s += bs) put_block(&m, f, s, x, y);
    return m;
}

/* ---- pak PS4 ---- */
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static int morton(int x, int y) { int r = 0; for (int i = 0; i < 3; ++i) r |= (x >> i & 1) << (2 * i) | (y >> i & 1) << (2 * i + 1); return r; }
static int pak_texture(const u8 *D, size_t n, const char *motif, Img *out) {   /* 24 nov. 2026 : chaque lecture bornee (un pak abime ne fait plus tomber le lanceur) */
    if (n < 0x18) return 0;
    const u32 pc = le32(D + 0x10), pt = le32(D + 0x14);
    if (!pc || pc > 65536 || (u64)pt + (u64)pc * 12 > n) return 0;
    const u64 vr = (u64)le32(D + pt + (pc - 1) * 12) + le32(D + pt + (pc - 1) * 12 + 4);
    for (u32 pi = 0; pi < pc; ++pi) {
        const u64 base = le32(D + pt + pi * 12);
        if (base + 0x14 > n) continue;
        const int ne = D[base + 0x12] | D[base + 0x13] << 8;
        if (base + 0x14 + (u64)ne * 16 > n) continue;
        for (int e = 0; e < ne; ++e) {
            const u64 it = base + le32(D + base + 0x14 + e * 16 + 8);
            if (it + 0x20 + 0x3c > n) continue;
            const u64 ty = base + le32(D + it + 8), no = base + le32(D + it + 0x20 + 0x38);
            if (ty >= n || no >= n || !memchr(D + ty, 0, n - (size_t)ty) || strcmp((const char *)D + ty, "VRAM_DESC")) continue;
            if (!memchr(D + no, 0, n - (size_t)no) || !strstr((const char *)D + no, motif)) continue;
            const u8 *a = D + it + 0x20;
            const u32 fmt = le32(a + 0x1c);
            const int w = (int)le32(a + 0x28), h = (int)le32(a + 0x2c);
            const int f = (fmt == 0x47 || fmt == 0x48) ? 0 : (fmt == 0x4d || fmt == 0x4e) ? 1 : fmt == 0x50 ? 2 : -1;
            if (f < 0 || w < 1 || h < 1 || w > 8192 || h > 8192) continue;
            const int bs = f == 1 ? 16 : 8, bw = (w + 3) / 4, bh = (h + 3) / 4, tw = (bw + 7) / 8;
            const u64 deb = vr + le32(a + 8);
            if (deb + (u64)((bh + 7) / 8) * tw * 64 * bs > n) continue;
            const u8 *t = D + deb;
            *out = img_new(w, h);
            for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) {
                const int k = ((y / 8) * tw + x / 8) * 64 + morton(x & 7, y & 7);
                put_block(out, f, t + (size_t)k * bs, x, y);
            }
            img_flip(out);
            return 1;
        }
    }
    return 0;
}

/* ---- TGA et police ---- */
static Img tga_decode(const u8 *d) {
    int w = d[12] | d[13] << 8, h = d[14] | d[15] << 8, bpp = d[16] / 8, top = d[17] & 0x20;
    Img m = img_new(w, h);
    const u8 *s = d + 18 + d[0];
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x, s += bpp) {
        u8 *o = m.p + ((size_t)(top ? y : h - 1 - y) * w + x) * 4;
        o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = bpp == 4 ? s[3] : 255;   /* gardes en B, V, R, A */
    }
    return m;
}
typedef struct { short x, y, w, h, ox, oy, adv, chn; } Glyph;
static Glyph G[1024];
static Img atlas, distress;
static int line_h = 42;
static void fnt_parse(char *t) {
    for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        int id, x, y, w, h, ox, oy, adv, pg, ch;
        if (sscanf(l, "char id=%d x=%d y=%d width=%d height=%d xoffset=%d yoffset=%d xadvance=%d page=%d chnl=%d", &id, &x, &y, &w, &h, &ox, &oy, &adv, &pg, &ch) == 10 && id >= 0 && id < 1024) {
            Glyph g = {(short)x, (short)y, (short)w, (short)h, (short)ox, (short)oy, (short)adv, (short)ch};
            G[id] = g;
        } else { char *p = strstr(l, "lineHeight="); if (p) line_h = atoi(p + 11); }
    }
}
static int utf8_next(const char **s) {
    const u8 *p = (const u8 *)*s; int c = *p;
    if (c < 0x80) { *s += 1; return c; }
    if ((c & 0xe0) == 0xc0) { *s += 2; return (c & 31) << 6 | (p[1] & 63); }
    if ((c & 0xf0) == 0xe0) { *s += 3; return (c & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63); }
    *s += 1; return '?';
}
static int text_width(const char *t, int size) {
    int w = 0; while (*t) { int c = utf8_next(&t); w += c < 1024 ? G[c].adv : 12; }
    return (int)(w * (float)size / line_h);
}
static inline void blend(u8 *d, const int rgb[3], float a) {
    for (int j = 0; j < 3; ++j) d[j] = (u8)(d[j] + (rgb[j] - d[j]) * a);
}
/* APPARENCE (23 nov. 2026, nouveau lanceur) : deux habillages. 0 : le papier brun des menus d'Uncharted 3 (celui d'avant).
 * 1 : le bleu des menus multijoueur du jeu. Les ecrans sont dessines une seule fois, en brun ; en bleu, chaque couleur
 * « de papier » (brun, creme : rouge >= vert >= bleu, peu saturee) echange son rouge et son bleu au moment du dessin.
 * Les couleurs d'etat (vert en ligne, ambre, orange des alertes, bleu de Discord) ne bougent pas. Ini : apparence=. */
static int theme;
static inline void teinte(int *r, int g, int *b) {
    if (theme && *r >= g && g >= *b && *r - *b <= 100) { const int t = *r; *r = *b; *b = t; }
}
/* le masque du texte a taille 1, puis echantillonne : ombre, puis le texte, use par distress.tga */
static int draw_text(Img *dst, int x0, int y0, const char *t, int size, int r, int g, int b) {
    int W = 8, Hh = line_h + 12; { const char *q = t; while (*q) { int c = utf8_next(&q); W += c < 1024 ? G[c].adv : 12; } }
    float *m = calloc((size_t)W * Hh, sizeof(float));
    int x = 4; const char *q = t;
    while (*q) {
        int c = utf8_next(&q); if (c >= 1024) { x += 12; continue; }
        Glyph *gl = &G[c];
        int k = gl->chn == 1 ? 0 : gl->chn == 2 ? 1 : gl->chn == 4 ? 2 : 3;
        for (int yy = 0; yy < gl->h; ++yy) for (int xx = 0; xx < gl->w; ++xx) {
            int oy = gl->oy + 2 + yy, ox = x + gl->ox + xx;
            if (oy < 0 || oy >= Hh || ox < 0 || ox >= W) continue;
            float v = atlas.p[((size_t)(gl->y + yy) * atlas.w + gl->x + xx) * 4 + k] / 255.f;
            if (v > m[oy * W + ox]) m[oy * W + ox] = v;
        }
        x += gl->adv;
    }
    float s = (float)size * Q / line_h;
    int dw = (int)(W * s), dh = (int)(Hh * s);
    teinte(&r, g, &b);
    const int noir[3] = {0, 0, 0}, col[3] = {r, g, b};
    for (int pass = 0; pass < 2; ++pass) for (int yy = 0; yy < dh; ++yy) for (int xx = 0; xx < dw; ++xx) {
        float fx = xx / s, fy = yy / s; int ix = (int)fx, iy = (int)fy;
        if (ix >= W - 1 || iy >= Hh - 1) continue;
        float ax = fx - ix, ay = fy - iy;
        float v = (m[iy * W + ix] * (1 - ax) + m[iy * W + ix + 1] * ax) * (1 - ay) + (m[(iy + 1) * W + ix] * (1 - ax) + m[(iy + 1) * W + ix + 1] * ax) * ay;
        if (v <= 0.01f) continue;
        int px = x0 * Q + xx + (pass ? 0 : Q + Q / 2), py = y0 * Q + yy + (pass ? 0 : Q + Q / 2);
        if (px < 0 || py < 0 || px >= dst->w || py >= dst->h) continue;
        u8 *d = dst->p + ((size_t)py * dst->w + px) * 4;
        if (!pass) blend(d, noir, v * 0.55f);
        else blend(d, col, v * (0.72f + 0.28f * distress.p[(((size_t)((yy / Q) % distress.h)) * distress.w + (xx / Q) % distress.w) * 4] / 255.f));
    }
    free(m);
    return (int)((x + 4) * (float)size / line_h);
}
static void blit(Img *dst, const Img *src, int x0, int y0, int w, int h, int cx, int cy, int cw, int ch) {
    x0 *= Q; y0 *= Q; w *= Q; h *= Q;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float fx = cx + (x + .5f) * cw / w - .5f, fy = cy + (y + .5f) * ch / h - .5f;
        int ix = (int)fx, iy = (int)fy; if (ix < 0) ix = 0; if (iy < 0) iy = 0;
        int ix1 = ix + 1 < src->w ? ix + 1 : ix, iy1 = iy + 1 < src->h ? iy + 1 : iy;
        float ax = fx - ix, ay = fy - iy; if (ax < 0) ax = 0; if (ay < 0) ay = 0;
        const u8 *a = src->p + ((size_t)iy * src->w + ix) * 4, *b = src->p + ((size_t)iy * src->w + ix1) * 4,
                 *c = src->p + ((size_t)iy1 * src->w + ix) * 4, *e = src->p + ((size_t)iy1 * src->w + ix1) * 4;
        int rgb[3]; float v[4];
        for (int j = 0; j < 4; ++j) v[j] = (a[j] * (1 - ax) + b[j] * ax) * (1 - ay) + (c[j] * (1 - ax) + e[j] * ax) * ay;
        for (int j = 0; j < 3; ++j) rgb[j] = (int)v[j];
        int px = x0 + x, py = y0 + y;
        if (px < 0 || py < 0 || px >= dst->w || py >= dst->h) continue;
        blend(dst->p + ((size_t)py * dst->w + px) * 4, rgb, v[3] / 255.f);
    }
}
/* rectangle a coins arrondis (rayon logique rad), bords lisses */
static void rrect(Img *d, int x0, int y0, int w, int h, int rad, int r, int g, int b, float a) {
    teinte(&r, g, &b);
    const int c[3] = {r, g, b};
    const float R = (float)rad * Q;
    const int X0 = x0 * Q, Y0 = y0 * Q, W = w * Q, H = h * Q;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float cov = 1.f, dx = 0, dy = 0;
        const float fx = x + .5f, fy = y + .5f;
        if (fx < R) dx = R - fx; else if (fx > W - R) dx = fx - (W - R);
        if (fy < R) dy = R - fy; else if (fy > H - R) dy = fy - (H - R);
        if (dx > 0 && dy > 0) {
            cov = R - sqrtf(dx * dx + dy * dy) + .5f;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
        }
        const int px = X0 + x, py = Y0 + y;
        if (px < 0 || py < 0 || px >= d->w || py >= d->h) continue;
        blend(d->p + ((size_t)py * d->w + px) * 4, c, a * cov);
    }
}
/* un filet arrondi (contour de rayon rad, epaisseur 1 logique) */
static void rcadre(Img *d, int x0, int y0, int w, int h, int rad, int r, int g, int b, float a) {
    teinte(&r, g, &b);
    const int c[3] = {r, g, b};
    const float R = (float)rad * Q, e = (float)Q;
    const int X0 = x0 * Q, Y0 = y0 * Q, W = w * Q, H = h * Q;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const float fx = x + .5f, fy = y + .5f;
        float dx = 0, dy = 0, dist;
        if (fx < R) dx = R - fx; else if (fx > W - R) dx = fx - (W - R);
        if (fy < R) dy = R - fy; else if (fy > H - R) dy = fy - (H - R);
        if (dx > 0 && dy > 0) dist = R - sqrtf(dx * dx + dy * dy);
        else { float m1 = fx < W - fx ? fx : W - fx, m2 = fy < H - fy ? fy : H - fy; dist = m1 < m2 ? m1 : m2; }
        float cov = dist < 0 ? 0 : dist > e ? (dist > e + 1 ? 0 : e + 1 - dist) : 1;
        if (cov <= 0) continue;
        const int px = X0 + x, py = Y0 + y;
        if (px < 0 || py < 0 || px >= d->w || py >= d->h) continue;
        blend(d->p + ((size_t)py * d->w + px) * 4, c, a * cov);
    }
}

/* ---- donnees ---- */
static Img bg, vignette, pfill, pgrime, pedge;
/* 15 nov. 2026 : les deux logos du jeu, 0 = francais (L'Illusion de Drake), 1 = anglais (Drake's Deception), avec leur cadre utile */
static struct { Img i; int x0, y0, w, h; } logos[2];
/* Valeurs de depart d'un joueur : vides, le lanceur les demande. Le u3_lanceur.ini de chacun les remplace. */
static char jeu[512] = "";
static char pseudo[64] = "", cmd[512] = "";      /* cmd vide : jouer.cmd a cote du lanceur */
static int community_ui;
static char community_user[17], community_session[44], community_password[97], community_error[128];
static char community_host_input[16], community_host_error[96];
#define COMMUNITY_HOST_EDIT 7
static int community_focus, community_remember;
static int community_arena4 = 1;
static int community_arena5, community_adventure4;
enum { COMMUNITY_ACCOUNT_PAGE = 9, CO_USER = 201, CO_PASSWORD, CO_LOGIN, CO_CREATE, CO_REMEMBER, CO_BACK };
enum {
    CO_COLUMN_W = 200, CO_COLUMN_GAP = 10, CO_FORM_W = 2 * CO_COLUMN_W + CO_COLUMN_GAP,
    CO_REMEMBER_Y = 313, CO_REMEMBER_H = 32,
    CO_ACTION_Y = 356, CO_OPTIONS_Y = 406, CO_BUTTON_H = 40
};
static char serveur[64] = "89.168.33.77";
static char http_donnees[96] = "";               /* hote:port des donnees ; vide : serveur, port 80 */
static int salon = 7303;                         /* port du salon : 7303 les PC (sortie), 6303 les PS3 */
static char relais[96] = "";                     /* vide : serveur:7305 ; 0 : pas de relais (essais en LAN) */
static char moteur[512] = "";                    /* vide : le dossier moteur a cote du lanceur */
static char maj[512] = "";                       /* la mise a jour 1.02, trouvee a cote du jeu */
static char maj_choisie[512] = "";               /* 15 nov. 2026 : la 1.02 posee par RecompLauncher (cle maj=) ; vide : cherchee a cote du jeu */
static char maj_trouvee[512] = "";               /* MAJ-CHERCHE : la 1.02 trouvee sur le PC (cle maj_trouvee=) */
/* MAJ-DOSSIER (23 nov. 2026) : maj= se choisit aussi dans Reglages > Jeu ; ce que vaut la 1.02 (bloc MAJ-DOSSIER plus bas) */
enum { ME_ABSENTE, ME_OK, ME_DANS_JEU, ME_INCOMPLETE, ME_MAUVAISE };
static int maj_etat;                             /* ce que vaut la 1.02 trouvee ou choisie */
static char maj_pb[400], maj_court[120];         /* la raison quand ce n'est pas ME_OK : en entier, et pour l'aide des reglages */
static int journaux = 1;                         /* JOURNAUX-AUTO : 0 (ini journaux=0) : aucun journal n'est envoye */
static int maj_controle = 1;                     /* 0 (ini maj_controle=0) : Jouer lance meme sans 1.02 valable, comme avant */
static int dossier_controle = 1;                 /* LANCEUR-DIAG : 0 (ini dossier_controle=0) : un dossier temporaire n'est pas refuse (essais) */
static char base_dir[600];                       /* le dossier du lanceur, fini par \ */
static char community_footer[64] = "Comunidad Obesa";
enum { CO_UPDATE_NONE, CO_UPDATE_CHECKING, CO_UPDATE_INSTALLING };
static int community_update_view;
static int saisie;                               /* saisie en cours : 1 le pseudo, 2 les amis */
static char amis[17 * 256 + 64] = "";           /* pseudos des amis, separes par des virgules -> GOW3_U3MP_FRIENDS ; AMIS-100
                                                    (15 nov. 2026) : 100 amis de 16 caracteres, comme la liste de la PS3 (400
                                                    avant : environ 30 amis, le jeu n'en montrait que 24). AMIS-256 (23 nov.
                                                    2026) : 256, comme le moteur (1800 : l'ajout echouait sans rien dire
                                                    vers 160 amis ; kafka-phobia ajoutait tout le monde) */
static char cle[80] = "";                        /* cle secrete de ce PC aupres de l'annuaire (pseudo reserve) */
/* CODE-SECOURS (30 nov. 2026) : les cles que ce PC avait avant (ini cles_avant=, 4 au plus, la plus recente d'abord).
 * Reprendre un pseudo par son code (ou par Discord) remplace la cle du PC : sans elles, un pseudo reserve avant avec
 * l'ancienne cle serait perdu pour ce PC. inscrire() les reessaie quand l'annuaire repond « pris ». */
#define N_CLES_AVANT 4
static char cles_avant[N_CLES_AVANT][80];
static void cle_garder(const char *k) {          /* k vient d'etre remplacee par cle : gardee, sauf vide, egale a cle ou deja la */
    if (strlen(k) < 32 || strlen(k) >= sizeof cles_avant[0] || !strcmp(k, cle)) return;
    for (int i = 0; i < N_CLES_AVANT; ++i) if (!strcmp(cles_avant[i], k)) return;
    memmove(cles_avant[1], cles_avant[0], (N_CLES_AVANT - 1) * sizeof cles_avant[0]);
    snprintf(cles_avant[0], sizeof cles_avant[0], "%s", k);
}
static int inscrit;                              /* le pseudo est enregistre a l'annuaire avec cette cle */
static char discord_nom[64] = "", discord_jeton[80] = "", discord_cid[40] = "";   /* Discord, facultatif */
static int reglages = 1;                         /* 0 : langue et affichage du jeu laisses tels quels (IMAGES-JEU : les images/s le sont toujours) */
static int flou = 1;                             /* SANS-FLOU (28 nov. 2026) : 0 (ini flou=0) : le jeu sans flou de profondeur */
static int tous_friends = 1;                     /* ENLIGNE (17 nov. 2026) : les joueurs dans le jeu aussi dans Friends (ini tous_friends) */
static int en_ligne, langue, plein = 1;
/* IMAGES-JEU (1er dec. 2026) : les images/s ne se reglent plus ici mais dans le jeu (bouton PS ou F1, Settings, ou
 * Insert : onglet Performance, « Frame rate limit » ; de 30 a 120). Le menu du jeu ecrit fps_limit dans probe-u3.ini ;
 * au-dela de 60, le moteur a besoin du vblank rapide (480 Hz), choisi au demarrage seulement : tools/probe_uncharted.py
 * lit fps_limit et pose GOW3_VBLANK_HZ=0 quand il depasse 60. Le lanceur n'ecrit donc plus jamais fps_limit (avant, a
 * chaque Jouer, il remettait sa propre valeur par-dessus celle choisie dans le jeu), et la ligne deja la reste intacte.
 * Ini : les anciennes lignes images= (0 ou 1) et images_s= (30, 60, 90, 120) sont lues, gardees telles quelles et
 * recrites si elles y etaient (un ancien lanceur ou RecompLauncher les lit encore) ; rien ne s'en sert plus ici. */
static char ini_images[16], ini_images_s[16];
static const char *LANGUES[] = {"Français", "English"}, *AFF[] = {"Fenêtre", "Plein écran"};
/* VOIX-LANGUES (26 nov. 2026) : la langue du jeu parmi les 10 du multi PS3 (les voix du disque PS3, sound1/streams/speech/
 * <code>-mp.psarc). Francais et anglais sont dans les donnees ; les 8 autres sont des packs a part, telecharges seulement
 * pour la langue choisie (donnees.txt : « voix <code> <nom> <octets> <sha256> », ignore par les anciens lanceurs).
 * Le lanceur reste en francais pour le francais, en anglais sinon (langue). Le numero est la langue du systeme PS4
 * (UNCHARTED_LANGUAGE), lu dans la 1.02 (0xf30db0) : 2 francais, 1 anglais, 4, 5, 3, 6, 7, 16, 8 (russe : prouve par le
 * journal d'un joueur), 19. Ini : voix=<code>. La police du jeu n'a pas le cyrillique : « Russian ». */
#define N_VOIX 10
static const char *VOIX_CODE[N_VOIX] = {"french", "english", "german", "italian", "spanish", "dutch", "portuguese", "polish", "russian", "turkish"};
static const char *VOIX_NOM[N_VOIX] = {"Français", "English", "Deutsch", "Italiano", "Español", "Nederlands", "Português", "Polski", "Russian", "Türkçe"};
static const char *const VOIX_NOM_ES[N_VOIX] = {"Francés", "Inglés", "Alemán", "Italiano", "Español", "Neerlandés", "Portugués", "Polaco", "Ruso", "Turco"};
static const int VOIX_PS4[N_VOIX] = {2, 1, 4, 5, 3, 6, 7, 16, 8, 19};
static int voix = -1;                            /* le choix (ini voix=) ; voix_k() l'accorde a langue */
/* la langue du jeu : francais si le lanceur est en francais (langue=0, aussi quand RecompLauncher l'ecrit), sinon le choix */
static int voix_k(void) { return !langue ? 0 : voix >= 1 && voix < N_VOIX ? voix : 1; }
/* RESOL (17 nov. 2026) : la resolution du jeu, onglet Affichage : 720p, 1080p, 1440p ou 4K (choix de l'auteur). Le jeu dessine
 * vraiment a cette taille : tools/probe_uncharted.py lit UNCHARTED_RESOLUTION_U3 et change la taille d'image du jeu et sa
 * memoire d'images ; en Fenetre, la fenetre prend la meme taille (GOW3_WINDOW_SIZE, src/probe.c du moteur). Pas de mise a
 * l'echelle (choix de l'auteur : vraie 4K). Seules les tailles qui tiennent dans l'ecran principal sont proposees (choix de
 * l'auteur) : le jeu s'ouvre sur cet ecran. 1080p par defaut, la taille de la PS4 et celle d'avant ce reglage. */
#define N_RES 4
static const int RES_W[N_RES] = {1280, 1920, 2560, 3840}, RES_H[N_RES] = {720, 1080, 1440, 2160};
static const char *RES_NOM[N_RES] = {"720p", "1080p", "1440p", "4K"};
static int resol = 1;                            /* le choix du joueur (ini resolution=LxH) ; res_eff() le borne a l'ecran */
static int ecran_w, ecran_h;                     /* l'ecran principal, en vrais pixels (0 : inconnu) */
static void ecran_lire(void) {
#ifdef _WIN32
    /* EnumDisplaySettings donne le mode reel de l'ecran principal, sans la mise a l'echelle de Windows (125 %, 150 %) */
    DEVMODEA dm; memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm;
    if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) && dm.dmPelsWidth && dm.dmPelsHeight) {
        ecran_w = (int)dm.dmPelsWidth; ecran_h = (int)dm.dmPelsHeight;
        return;
    }
#endif
    const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if (m && m->w > 0 && m->h > 0) {
        const float d = m->pixel_density > 0 ? m->pixel_density : 1.0f;
        ecran_w = (int)(m->w * d + 0.5f); ecran_h = (int)(m->h * d + 0.5f);
    }
}
/* la plus grande taille qui tient dans l'ecran (720p au moins) ; toutes si l'ecran est inconnu */
static int res_max(void) {
    ecran_lire();
    if (ecran_w <= 0 || ecran_h <= 0) return N_RES - 1;
    int k = 0;
    for (int i = 1; i < N_RES; ++i) if (RES_W[i] <= ecran_w && RES_H[i] <= ecran_h) k = i;
    return k;
}
static int res_eff(void) { const int m = res_max(); return resol < m ? resol : m; }
/* 15 nov. 2026 : le lanceur en anglais. tr() rend la traduction anglaise d'un texte du joueur quand langue = 1 (le meme
 * reglage que la langue du jeu), sinon le texte francais tel quel. Table : lanceur_en.h (anglais/appliquer.py). */
#include "lanceur_en.h"
#include "lanceur_es.h"
static const char *tr(const char *fr) {
    if (!community_ui && !langue) return fr;
    const char *const (*table)[2] = community_ui ? TRAD_ES : TRAD;
    const size_t count = community_ui ? sizeof TRAD_ES / sizeof TRAD_ES[0] : sizeof TRAD / sizeof TRAD[0];
    for (size_t i = 0; i < count; ++i) if (!strcmp(table[i][0], fr)) return table[i][1];
    return fr;
}
static char ini_path[600];
static char maj_url[320] = "";                   /* ou lire version.txt (essais) ; vide : GitHub ; 0 : pas de mise a jour */
/* Epic : retire le 8 nov. 2026 (choix de l'auteur, plus de compte Epic). La cle epic= d'un ancien ini est ignoree. */
static int donnees_ok;                           /* donnees multi installees (donnees_pretes, mis a jour apres un telechargement) */

/* CHEMINS-UTF8 : une valeur qui n'est pas de l'UTF-8 vient d'un ancien lanceur, qui ecrivait les dossiers dans la page ANSI
 * (choisir_dossier) : relue en ANSI et rendue en UTF-8. L'ini se reecrit en UTF-8 a la prochaine sauvegarde. */
static const char *ini_u8(const char *v, char *tmp, size_t n) {
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, v, -1, NULL, 0) > 0) return v;
    wchar_t w[1100];
    if (MultiByteToWideChar(CP_ACP, 0, v, -1, w, 1100) <= 0 || WideCharToMultiByte(CP_UTF8, 0, w, -1, tmp, (int)n, NULL, NULL) <= 0)
        return v;
    return tmp;
}
static void ini_lire(void) {
    size_t n; char *t = (char *)file_read(ini_path, &n);
    if (!t) return;
    for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char v8[1600];
        char *e = strchr(l, '='); if (!e) continue; *e = 0; const char *v = ini_u8(e + 1, v8, sizeof v8);
        if (!strcmp(l, "jeu")) snprintf(jeu, sizeof jeu, "%s", v);
        else if (!strcmp(l, "pseudo")) snprintf(pseudo, sizeof pseudo, "%s", v);
        else if (!strcmp(l, "lancer")) snprintf(cmd, sizeof cmd, "%s", v);
        else if (!strcmp(l, "serveur")) snprintf(serveur, sizeof serveur, "%s", v);
        else if (!strcmp(l, "langue")) langue = atoi(v) & 1;
        else if (!strcmp(l, "arena5")) community_arena5 = !strcmp(v, "1");
        else if (!strcmp(l, "adventure4")) community_adventure4 = !strcmp(v, "1");
        else if (!strcmp(l, "voix")) { for (int i = 0; i < N_VOIX; ++i) if (!strcmp(v, VOIX_CODE[i])) voix = i; }   /* VOIX-LANGUES */
        else if (!strcmp(l, "images")) snprintf(ini_images, sizeof ini_images, "%s", v);       /* IMAGES-JEU : gardees, pas utilisees */
        else if (!strcmp(l, "images_s")) snprintf(ini_images_s, sizeof ini_images_s, "%s", v);
        else if (!strcmp(l, "plein")) plein = atoi(v) & 1;
        else if (!strcmp(l, "resolution")) {             /* RESOL : LxH, une des 4 tailles ; autre chose : 1080p */
            int w = 0, h = 0; resol = 1;
            if (sscanf(v, "%dx%d", &w, &h) == 2) for (int i = 0; i < N_RES; ++i) if (RES_W[i] == w && RES_H[i] == h) resol = i;
        }
        else if (!strcmp(l, "relais")) snprintf(relais, sizeof relais, "%s", v);
        else if (!strcmp(l, "moteur")) snprintf(moteur, sizeof moteur, "%s", v);
        else if (!strcmp(l, "reglages")) reglages = atoi(v) & 1;
        else if (!strcmp(l, "tous_friends")) tous_friends = atoi(v) & 1;
        else if (!strcmp(l, "flou")) flou = atoi(v) != 0;                          /* SANS-FLOU */
        else if (!strcmp(l, "apparence")) theme = atoi(v) & 1;                     /* APPARENCE */
        else if (!strcmp(l, "http")) snprintf(http_donnees, sizeof http_donnees, "%s", v);
        else if (!strcmp(l, "salon")) { const int p = atoi(v); if (p > 0 && p < 65536) salon = p; }
        else if (!strcmp(l, "amis")) snprintf(amis, sizeof amis, "%s", v);
        else if (!strcmp(l, "cle")) snprintf(cle, sizeof cle, "%s", v);
        else if (!strcmp(l, "cles_avant")) {             /* CODE-SECOURS : des cles separees par des virgules */
            int i = 0;
            for (const char *a = v; *a && i < N_CLES_AVANT;) {
                const char *f = strchr(a, ',');
                const size_t na = f ? (size_t)(f - a) : strlen(a);
                if (na >= 32 && na < sizeof cles_avant[0]) { memcpy(cles_avant[i], a, na); cles_avant[i][na] = 0; ++i; }
                a = f ? f + 1 : a + na;
            }
        }
        else if (!strcmp(l, "inscrit")) inscrit = atoi(v) & 1;
        else if (!strcmp(l, "discord")) snprintf(discord_nom, sizeof discord_nom, "%s", v);
        else if (!strcmp(l, "maj_url")) snprintf(maj_url, sizeof maj_url, "%s", v);
        else if (!strcmp(l, "maj")) snprintf(maj_choisie, sizeof maj_choisie, "%s", v);
        else if (!strcmp(l, "maj_trouvee")) snprintf(maj_trouvee, sizeof maj_trouvee, "%s", v);   /* MAJ-CHERCHE */
        else if (!strcmp(l, "journaux")) journaux = atoi(v) != 0;           /* JOURNAUX-AUTO */
        else if (!strcmp(l, "maj_controle")) maj_controle = atoi(v) != 0;   /* MAJ-DOSSIER : 0 = Jouer ne bloque pas */
        else if (!strcmp(l, "dossier_controle")) dossier_controle = atoi(v) != 0;   /* LANCEUR-DIAG : 0 = un dossier temporaire passe */
    }
    free(t);
}
/* Les amis tapes : espaces -> virgules, une seule virgule entre deux noms, rien au debut ni a la fin. */
/* Un pseudo valide (regles PSN) : 3 a 16 caracteres, lettres, chiffres, - et _, une lettre d'abord. Le serveur lit
 * 16 octets (0x012D) ; la virgule, le =, l'espace et le point casseraient les listes et les commandes. */
static int car_pseudo(int c) { return isalnum(c) || c == '-' || c == '_'; }
static int pseudo_valide(const char *p) {
    const size_t n = strlen(p);
    if (n < 3 || n > 16 || !isalpha((unsigned char)p[0])) return 0;
    for (size_t i = 0; i < n; ++i) if (!car_pseudo((unsigned char)p[i])) return 0;
    return 1;
}
static void amis_propre(void) {
    char t[sizeof amis]; size_t n = 0;
    for (const char *c = amis; *c && n < sizeof t - 1; ++c) {
        if (!car_pseudo((unsigned char)*c) && *c != ' ' && *c != ';' && *c != ',') continue;
        const char ch = (*c == ' ' || *c == ';') ? ',' : *c;
        if (ch == ',' && (n == 0 || t[n - 1] == ',')) continue;
        t[n++] = ch;
    }
    while (n && t[n - 1] == ',') --n;
    t[n] = 0;
    snprintf(amis, sizeof amis, "%s", t);
}
static int ini_fige;                             /* CODE-SECOURS : --capture n'ecrit jamais l'ini (ses exemples de pseudo et de code n'y vont pas) */
/* ---- LANCEUR-DIAG (1er dec. 2026) : le lanceur dit ce qui l'empeche de marcher -----------------------------------
 * Trois cas vus chez des joueurs le 30 nov. 2026, tous muets jusque-la :
 * 1. Le lanceur lance depuis le zip ou un dossier temporaire (%TEMP%, « Temp1_ »), ou son dossier ne s'ecrit
 *    pas : u3_lanceur.ini n'etait pas ecrit (fopen rate, sans un mot) et le pseudo etait perdu a chaque relance, avec
 *    une cle neuve chaque fois (un joueur a reserve trois pseudos de suite). Maintenant : un message clair, et aucune
 *    inscription de pseudo tant que l'ini ne s'ecrit pas (dossier_pb).
 * 2. Un jeu encore chiffre (dump dont les executables ne sont pas dechiffres) : le lanceur acceptait le dossier, puis
 *    Jouer le reduisait et rien ne venait. Maintenant : les drapeaux des segments SELF sont lus comme le fait
 *    gow3_pc\scripts\prepare.py (parse_self : flags & 0x800 et flags & 10), au choix du dossier et a Jouer.
 * 3. Le jeu ne demarre pas : jouer.cmd ecrit toute la sortie du script de demarrage dans moteur\analysis\demarrage.txt ;
 *    si le script finit sans qu'Uncharted.exe soit apparu (ou si rien ne vient), le lanceur revient, donne la raison
 *    (ecran 5) et envoie un rapport au VPS (JOURNAL-DEMARRAGE, masque comme JOURNAL-CRASH, jamais la cle). */
enum { DG_AUCUN, DG_TEMP, DG_FIGE, DG_CHIFFRE, DG_DEMARRAGE };
static int dossier_pb;                           /* DG_TEMP : dossier temporaire ou zip ; DG_FIGE : le dossier ou l'ini ne s'ecrit pas */
static int dg_quoi, dg_copie;                    /* l'ecran 5 : ce qu'il montre (DG_*) ; « Copie ! » */
/* les textes du dossier, communs a l'ecran 5 et a la boite du tout premier lancement (dossier_boite) */
#define DGT_TEMP1 "Le lanceur tourne depuis un dossier temporaire ou depuis le zip : rien n'y est gardé (pseudo, réglages, données du jeu)."
#define DGT_TEMP2 "Extrayez tout le zip dans un dossier normal (par exemple C:\\Games\\Uncharted Multiplayer), puis lancez le lanceur de là."
#define DGT_FIGE1 "Le lanceur ne peut pas écrire dans son dossier : votre pseudo et vos réglages seraient perdus à chaque fermeture."
#define DGT_FIGE2 "Déplacez tout le dossier du lanceur dans un dossier normal (par exemple C:\\Games\\Uncharted Multiplayer), puis relancez-le."
static int dg_deux(void) { return dg_quoi != DG_TEMP; }   /* un 2e bouton a gauche : Reessayer, Autre dossier, Copier */
static int chemin_long(const char *d, char *o, size_t n) {   /* le nom long (pas C:\USERS\GHIDRA~1\...), en minuscules, fini par \ */
    wchar_t w[1100], l[1100];
    size_t k = 0;
    if (!u8_vers_w(d, w, 1100)) return 0;
    const DWORD r = GetLongPathNameW(w, l, 1100);
    if (!w_vers_u8(r && r < 1100 ? l : w, o, (int)n - 2)) snprintf(o, n - 2, "%s", d);
    for (; o[k]; ++k) o[k] = o[k] == '/' ? '\\' : (char)tolower((unsigned char)o[k]);
    if (k && o[k - 1] != '\\') { o[k++] = '\\'; o[k] = 0; }
    return 1;
}
/* 1 : d est un dossier temporaire : sous %TEMP% (c'est la que Windows, 7-Zip et WinRAR extraient ce qu'on lance depuis
 * un zip ouvert), ou un dossier « Temp1_... » (le nom que l'Explorateur donne a cette extraction).
 * « .zip\ » seul n'est PAS pris : un programme ne tourne jamais dans un zip, il tourne dans le dossier ou le zip a ete
 * extrait. Hors de %TEMP%, un chemin avec « .zip\ » est donc un vrai dossier dont le nom finit par .zip, et l'ini s'y
 * garde tres bien : le refuser bloquerait un joueur pour rien. */
static int chemin_temporaire(const char *d) {
    char a[1400], t[1400], tb[MAX_PATH * 3 + 4] = "";
    if (!d[0] || !chemin_long(d, a, sizeof a)) return 0;
    if (strstr(a, "\\temp1_")) return 1;
    if (!GetTempPathA(sizeof tb, tb) || !chemin_long(tb, t, sizeof t)) return 0;
    return strlen(t) > 3 && !strncmp(a, t, strlen(t));
}
/* 1 : le lanceur peut ecrire dans son dossier (un fichier d'essai, efface aussitot) et dans son ini s'il existe */
static int dossier_inscriptible(void) {
    char p[700];
    snprintf(p, sizeof p, "%su3_lanceur.essai", base_dir);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    const int ecrit = fputs("essai\n", f) >= 0, ferme = fclose(f) == 0;
    DeleteFileA(p);
    if (!ecrit || !ferme) return 0;
    if (GetFileAttributesA(ini_path) != INVALID_FILE_ATTRIBUTES) {
        if (!(f = fopen(ini_path, "r+b"))) return 0;                  /* ini en lecture seule */
        fclose(f);
    }
    return 1;
}
static void dossier_controler(void) {
    if (ini_fige) { dossier_pb = DG_AUCUN; return; }                  /* --capture : les ecrans ne dependent pas du dossier de l'essai */
    /* dossier_controle=0 dans l'ini : le dossier temporaire passe (essais faits depuis un dossier de travail sous %TEMP%) ;
     * un dossier qui ne s'ecrit pas reste refuse */
    dossier_pb = dossier_controle && chemin_temporaire(base_dir) ? DG_TEMP : dossier_inscriptible() ? DG_AUCUN : DG_FIGE;
}
static void ini_ecrire(void) {
    if (ini_fige) return;
    FILE *f = fopen(ini_path, "w");
    if (!f && dossier_inscriptible()) { Sleep(150); f = fopen(ini_path, "w"); }   /* LANCEUR-DIAG : un fichier tenu un instant par un autre programme */
    if (!f) { if (!dossier_pb) dossier_pb = DG_FIGE; return; }                     /* LANCEUR-DIAG : dit a l'ecran, plus de silence */
    if (dossier_pb == DG_FIGE) dossier_pb = DG_AUCUN;
    amis_propre();
    fprintf(f, "jeu=%s\npseudo=%s\nlancer=%s\nserveur=%s\nlangue=%d\n", jeu, pseudo, cmd, serveur, langue);
    if (community_ui) fprintf(f, "arena5=%d\nadventure4=%d\n", community_arena5, community_adventure4);
    if (ini_images[0]) fprintf(f, "images=%s\n", ini_images);        /* IMAGES-JEU : l'ancienne ligne, a sa place, telle quelle */
    fprintf(f, "plein=%d\nrelais=%s\nmoteur=%s\nreglages=%d\nsalon=%d\namis=%s\ncle=%s\ninscrit=%d\ndiscord=%s\n",
            plein, relais, moteur, reglages, salon, amis, cle, inscrit, discord_nom);
    if (ini_images_s[0]) fprintf(f, "images_s=%s\n", ini_images_s);  /* IMAGES-JEU : de meme (ecrite par le lanceur du 1er dec.) */
    fprintf(f, "resolution=%dx%d\n", RES_W[resol], RES_H[resol]);   /* RESOL : le choix du joueur, meme au-dela de cet ecran */
    fprintf(f, "apparence=%d\n", theme);                                /* APPARENCE */
    fprintf(f, "tous_friends=%d\n", tous_friends);                     /* ENLIGNE */
    fprintf(f, "voix=%s\n", VOIX_CODE[voix_k()]);                      /* VOIX-LANGUES */
    if (maj_url[0]) fprintf(f, "maj_url=%s\n", maj_url);
    if (maj_choisie[0]) fprintf(f, "maj=%s\n", maj_choisie);
    if (maj_trouvee[0]) fprintf(f, "maj_trouvee=%s\n", maj_trouvee);   /* MAJ-CHERCHE */
    if (!journaux) fprintf(f, "journaux=0\n");                         /* JOURNAUX-AUTO */
    if (!maj_controle) fprintf(f, "maj_controle=0\n");                 /* MAJ-DOSSIER */
    if (!dossier_controle) fprintf(f, "dossier_controle=0\n");         /* LANCEUR-DIAG */
    if (!flou) fprintf(f, "flou=0\n");                                 /* SANS-FLOU */
    if (cles_avant[0][0]) {                                            /* CODE-SECOURS */
        fprintf(f, "cles_avant=");
        for (int i = 0, n = 0; i < N_CLES_AVANT; ++i) if (cles_avant[i][0]) fprintf(f, "%s%s", n++ ? "," : "", cles_avant[i]);
        fprintf(f, "\n");
    }
    const int erreur = ferror(f);
    if ((fclose(f) || erreur) && !dossier_pb) dossier_pb = DG_FIGE;    /* LANCEUR-DIAG : disque plein, fichier retire en cours d'ecriture */
}
static int charger(void) {
    char p[800]; size_t n; u8 *d; Psarc a;
    snprintf(p, sizeof p, "%s\\u3data\\build\\main\\uiextra.psarc", jeu);
    if (!psarc_open(&a, p)) return 0;
    if (!(d = psarc_get(&a, "gallery1/menu-high-res.dds", &n))) return 0;
    bg = dds_decode(d); free(d);
    snprintf(p, sizeof p, "%s\\u3data\\build\\main\\core.psarc", jeu);
    if (!psarc_open(&a, p)) return 0;
    static const char *const LOGOS[2] = {"vtex1/ps4/logo/Uncharted3-fr-logo-small-color.dds",
                                         "vtex1/ps4/logo/Uncharted3-logo-small-color.dds"};
    for (int k = 0; k < 2; ++k) {
        if (!(d = psarc_get(&a, LOGOS[k], &n))) return 0;
        Img L = dds_decode(d); free(d); img_flip(&L);
        int x0 = L.w, y0 = L.h, x1 = 0, y1 = 0;
        for (int y = 0; y < L.h; ++y) for (int x = 0; x < L.w; ++x) if (L.p[((size_t)y * L.w + x) * 4 + 3] > 8) {
            if (x < x0) x0 = x; if (y < y0) y0 = y; if (x > x1) x1 = x; if (y > y1) y1 = y;
        }
        free(logos[k].i.p);
        logos[k].i = L; logos[k].x0 = x0; logos[k].y0 = y0; logos[k].w = x1 - x0 + 1; logos[k].h = y1 - y0 + 1;
    }
    if (!(d = psarc_get(&a, "vtex1/ps4/frontend/mp-color.dds", &n))) return 0;
    vignette = dds_decode(d); free(d); img_flip(&vignette);
    snprintf(p, sizeof p, "%s\\u3data\\data.psarc", jeu);
    if (!psarc_open(&a, p)) return 0;
    if (!(d = psarc_get(&a, "data/fonts/ps4/main.fnt", &n))) return 0;
    fnt_parse((char *)d); free(d);
    if (!(d = psarc_get(&a, "data/fonts/ps4/main_00.tga", &n))) return 0;
    atlas = tga_decode(d); free(d);
    if (!(d = psarc_get(&a, "data/fonts/ps4/distress.tga", &n))) return 0;
    distress = tga_decode(d); free(d);
    int bon = 0;
    for (int k = maj[0] ? 0 : 1; k < 2 && !bon; ++k) {   /* celui de la 1.02, sinon celui du jeu (24 nov. : une 1.02 abimee ne bloque plus l'ouverture) */
        snprintf(p, sizeof p, "%s\\u3data\\build\\main\\pak23\\ps4\\hud.pak", k ? jeu : maj);
        if (!(d = file_read(p, &n))) continue;
        bon = pak_texture(d, n, "details/paper-fill", &pfill) && pak_texture(d, n, "details/paper-grime", &pgrime) &&
              pak_texture(d, n, "details/paper-edge", &pedge);
        free(d);
    }
    return bon;
}
/* ---- dossiers et reglages (8 nov. 2026, sortie) ---- */
static int existe(const char *d, const char *f) {
    char p[900]; snprintf(p, sizeof p, "%s\\%s", d, f);
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}
/* 12 nov. 2026 : le joueur choisit souvent le dossier au-dessus du jeu (D:\Nathan Drake PS4 Collection au lieu de
 * ...\CUSA02320-). Si le jeu n'y est pas mais dans un de ses sous-dossiers, on prend ce sous-dossier. La mise a jour
 * (dossier patch) n'est pas prise : elle n'a pas u3data\build\main\uiextra.psarc. 1 : jeu corrige. */
static int jeu_dans_sous_dossier(void) {
    static const char *TEMOIN = "u3data\\build\\main\\uiextra.psarc";
    char base[512], motif[600], p[900];
    if (!jeu[0] || existe(jeu, TEMOIN)) return 0;
    snprintf(base, sizeof base, "%s", jeu);
    size_t n = strlen(base);
    while (n && (base[n - 1] == '\\' || base[n - 1] == '/')) base[--n] = 0;
    snprintf(motif, sizeof motif, "%s\\*", base);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(motif, &f);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 0;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == '.') continue;
        snprintf(p, sizeof p, "%s\\%s", base, f.cFileName);
        if (strlen(p) < sizeof jeu && existe(p, "eboot.bin") && existe(p, TEMOIN)) { snprintf(jeu, sizeof jeu, "%s", p); ok = 1; }
    } while (!ok && FindNextFileA(h, &f));
    FindClose(h);
    return ok;
}
/* ---- MAJ-DOSSIER (23 nov. 2026, idee d'un joueur sur Discord) : le dossier de la 1.02 se choisit aussi a la main ----
 * Avant, la 1.02 devait etre un dossier voisin du jeu avec patch ou update dans son nom (ou la cle maj= de RecompLauncher),
 * et le lanceur ne disait que « Trouvee » ou « Absente ». Journaux des joueurs : jeu de base copie dans -patch (15 176
 * fichiers, DarkPiccolo666), 1.02 incomplete (210 fichiers, Hellknight), pas de 1.02 (Anyelo0511, Beatxen, jasonhr...) :
 * le jeu s'arretait au demarrage sans dire pourquoi. Maintenant : Reglages > Jeu > Mise a jour 1.02 ouvre l'Explorateur
 * (cle maj=, la meme que RecompLauncher), le dossier est controle (param.sfo : CATEGORY gp, APP_VER 01.02 ; pour la
 * CUSA02320, les 22 fichiers d'Uncharted 3 de la 1.02 a leur taille (MAJ-DIFF : sans le film du solo) ; au choix, le code de big3 = 1.02), la raison est
 * dite, et Jouer propose de choisir le dossier quand la 1.02 manque. Un jeu qui contient deja la 1.02 (dump fusionne,
 * PKJ le 20 nov.) est reconnu par le code de son big3. maj_controle=0 dans l'ini : Jouer ne bloque plus (secours). */
static int code_102(const char *dir, char *why, size_t nw);   /* plus bas, avec pc_cles : le code de big3 est celui de la 1.02 */
static int dossier_chiffres(const char *d, char *liste, size_t n);   /* LANCEUR-DIAG, plus bas : les executables encore chiffres d'un dossier */
static int code_102_origine(const char *dir);                 /* MAJ-CHERCHE : 0 si le programme a ete modifie (autre portage) */
/* Les fichiers d'Uncharted 3 de la 1.02 CUSA02320 et leur taille (reference : D:\Nathan Drake PS4 Collection\CUSA02320-patch-,
 * 216 fichiers ; les autres sont ceux d'Uncharted 1 et 2, sce_sys et sce_discmap). */
static const struct { const char *f; long long t; } MAJ_FICHIERS[] = {
    {"eboot.bin", 10368210}, {"big3-ps4_Shipping.elf", 25961642},
    {"u3data\\build\\main\\bin.psarc", 30065818}, {"u3data\\build\\main\\core.psarc", 96322688},
    {"u3data\\build\\main\\dc1\\ps4\\audio.bin", 659998}, {"u3data\\build\\main\\dc1\\ps4\\audio.dci", 356},
    {"u3data\\build\\main\\dc1\\ps4\\menu.bin", 98431}, {"u3data\\build\\main\\dc1\\ps4\\menu.dci", 221},
    {"u3data\\build\\main\\dc1\\ps4\\modules.bin", 234403}, {"u3data\\build\\main\\dc1\\ps4\\player-stat.bin", 2068},
    {"u3data\\build\\main\\dc1\\ps4\\ss-yemen.bin", 375168}, {"u3data\\build\\main\\dc1\\ps4\\ss-yemen.dci", 2648},
    {"u3data\\build\\main\\gameversion.txt", 578},
    {"u3data\\build\\main\\pak23\\ps4\\cha-entrance-fire.pak", 23082720}, {"u3data\\build\\main\\pak23\\ps4\\cha-entrance.pak", 33653296},
    {"u3data\\build\\main\\pak23\\ps4\\cha-floor-fire.pak", 25349456}, {"u3data\\build\\main\\pak23\\ps4\\cha-roof-fire.pak", 31538856},
    {"u3data\\build\\main\\pak23\\ps4\\cha-upper-fire.pak", 26176704}, {"u3data\\build\\main\\pak23\\ps4\\hud.pak", 29811360},
    {"u3data\\build\\main\\pak23\\ps4\\particle.pak", 5753680}, {"u3data\\build\\main\\pak23_ps4.txt", 601846},
    {"u3data\\data.psarc", 15818236},
};
#define TAILLE_BIG3_102 25961642LL
static long long taille_dans(const char *d, const char *f) {
    char p[900]; WIN32_FILE_ATTRIBUTE_DATA a;
    snprintf(p, sizeof p, "%s\\%s", d, f);
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return (long long)a.nFileSizeHigh << 32 | a.nFileSizeLow;
}
/* une valeur texte du sce_sys\param.sfo d'un dossier (APP_VER, CATEGORY, TITLE_ID) ; "" si absente */
static void sfo_valeur(const char *d, const char *cle, char *out, size_t n) {
    char p[900]; size_t z = 0;
    out[0] = 0;
    snprintf(p, sizeof p, "%s\\sce_sys\\param.sfo", d);
    u8 *s = file_read(p, &z);
    if (!s) return;
    if (z >= 20 && !memcmp(s, "\0PSF", 4)) {
        const u32 kt = le32(s + 8), dt = le32(s + 12), ne = le32(s + 16);
        for (u32 i = 0; i < ne && 20 + 16 * (size_t)i + 16 <= z; ++i) {
            const u8 *e = s + 20 + 16 * (size_t)i;
            const u32 ko = e[0] | e[1] << 8, fmt = e[2] | e[3] << 8, ln = le32(e + 4), d0 = le32(e + 12);
            if ((size_t)kt + ko >= z || !memchr(s + kt + ko, 0, z - kt - ko) || strcmp((const char *)s + kt + ko, cle)) continue;
            if ((fmt == 0x0204 || fmt == 0x0004) && (size_t)dt + d0 + ln <= z) {
                const size_t m = ln < n - 1 ? ln : n - 1;
                memcpy(out, s + dt + d0, m); out[m] = 0;
            }
            break;
        }
    }
    free(s);
}
/* le dossier d'une mise a jour : d lui-meme, ou son uroot, s'il a eboot.bin et sce_sys\param.sfo */
static int maj_racine(const char *d, char *out, size_t n) {
    char u[700];
    snprintf(u, sizeof u, "%s\\uroot", d);
    if (existe(d, "eboot.bin") && existe(d, "sce_sys\\param.sfo")) { snprintf(out, n, "%s", d); return 1; }
    if (existe(u, "eboot.bin") && existe(u, "sce_sys\\param.sfo")) { snprintf(out, n, "%s", u); return 1; }
    return 0;
}
/* Ce que vaut une mise a jour (le dossier qui a eboot.bin) : ME_OK, ME_INCOMPLETE ou ME_MAUVAISE, la raison dans why (en
 * entier) et court (une ligne). lire_code : aussi le code de big3-ps4_Shipping.elf (26 Mo lus : au choix du dossier). */
static int maj_essentiel(const char *d) {        /* le programme et les 3 archives sont la (toutes regions) */
    static const char *const A[] = {"big3-ps4_Shipping.elf", "u3data\\data.psarc", "u3data\\build\\main\\bin.psarc", "u3data\\build\\main\\core.psarc"};
    for (int k = 0; k < 4; ++k) if (taille_dans(d, A[k]) < 1 << 20) return 0;
    return 1;
}
static int maj_examiner(const char *d, int lire_code, char *why, size_t nw, char *court, size_t nc) {
    char cat[16], ver[16], tid[16];
    why[0] = court[0] = 0;
    if (!existe(d, "eboot.bin") || !existe(d, "sce_sys\\param.sfo")) {
        snprintf(why, nw, "%s", tr("Ce dossier n'est pas une mise à jour du jeu : il n'a pas eboot.bin et sce_sys\\param.sfo."));
        snprintf(court, nc, "%s", tr("Ce n'est pas un dossier de mise à jour."));
        return ME_MAUVAISE;
    }
    sfo_valeur(d, "CATEGORY", cat, sizeof cat);
    sfo_valeur(d, "APP_VER", ver, sizeof ver);
    sfo_valeur(d, "TITLE_ID", tid, sizeof tid);
    if (!strcmp(cat, "gd")) {
        snprintf(why, nw, "%s", tr("Ce dossier contient le jeu de base (version 1.00), pas la mise à jour 1.02."));
        snprintf(court, nc, "%s", tr("C'est le jeu de base, pas la 1.02."));
        return ME_MAUVAISE;
    }
    if (strcmp(ver, "01.02")) {
        snprintf(why, nw, tr("Cette mise à jour est la version %s du jeu : le multijoueur a besoin de la 1.02."), ver[0] ? ver : "?");
        snprintf(court, nc, tr("Version %s : il faut la 1.02."), ver[0] ? ver : "?");
        return ME_MAUVAISE;
    }
    if (!strcmp(tid, "CUSA02320")) {
        int manque = 0; const char *premier = NULL;
        const int refaite = existe(d, "maj102.txt");    /* MAJ-DIFF : refaite par le lanceur : seuls le programme et les archives comptent */
        for (size_t i = 0; i < sizeof MAJ_FICHIERS / sizeof MAJ_FICHIERS[0]; ++i)
            if (!(refaite && !strstr(MAJ_FICHIERS[i].f, ".psarc") && !strstr(MAJ_FICHIERS[i].f, "big3")) && taille_dans(d, MAJ_FICHIERS[i].f) != MAJ_FICHIERS[i].t && !manque++) premier = MAJ_FICHIERS[i].f;
        if (manque) {
            snprintf(why, nw, tr("La mise à jour 1.02 est incomplète : %d fichier(s) d'Uncharted 3 manquent ou n'ont pas la bonne "
                     "taille (par exemple %s). Extrayez-la à nouveau, en entier."), manque, premier);
            snprintf(court, nc, tr("Incomplète : %d fichier(s) manquent."), manque);
            return ME_INCOMPLETE;
        }
    }
    if (lire_code) {
        char w[200];
        {   /* LANCEUR-DIAG : les programmes d'une 1.02 encore chiffree ont exactement la taille des bons (prouve le 1er dec.
             * 2026 par un joueur : eboot 10 368 210, big2 18 351 602, big3 25 961 642). La taille ne dit donc rien : seuls
             * les drapeaux SELF comptent. Le dire, fichiers nommes, au lieu de « ce n'est pas la 1.02 ». */
            char liste[200];
            if (dossier_chiffres(d, liste, sizeof liste)) {
                snprintf(why, nw, tr("Cette mise à jour 1.02 est encore chiffrée : %s. Déchiffrez ces fichiers (leur taille ne change pas), "
                         "ou refaites son dump avec un outil qui déchiffre les exécutables."), liste);
                snprintf(court, nc, "%s", tr("Encore chiffrée."));
                return ME_MAUVAISE;
            }
        }
        if (!code_102(d, w, sizeof w)) {
            snprintf(why, nw, "%s", tr("Le jeu de cette mise à jour (big3-ps4_Shipping.elf) n'est pas celui de la 1.02. "
                     "Extrayez-la à nouveau, en entier."));
            snprintf(court, nc, "%s", tr("Son big3-ps4_Shipping.elf n'est pas la 1.02."));
            return ME_MAUVAISE;
        }
        if (!strcmp(tid, "CUSA02320") && !code_102_origine(d)) {     /* MAJ-CHERCHE : au choix du dossier et dans la recherche */
            snprintf(why, nw, "%s", tr("Le programme de cette mise à jour (big3-ps4_Shipping.elf) a été modifié, par exemple par un autre "
                     "portage. Le multijoueur a besoin du fichier d'origine : extrayez la 1.02 à nouveau, dans un dossier à part."));
            snprintf(court, nc, "%s", tr("Son big3-ps4_Shipping.elf est modifié."));
            return ME_INCOMPLETE;
        }
    }
    return ME_OK;
}
/* un jeu qui contient deja la 1.02 (dump avec la mise a jour fusionnee, param.sfo parfois reste en 1.00) : le code de son big3 */
static int jeu_a_la_102(void) {
    char tid[16], w[200];
    if (!jeu[0] || !existe(jeu, "big3-ps4_Shipping.elf")) return 0;
    sfo_valeur(jeu, "TITLE_ID", tid, sizeof tid);
    if (!strcmp(tid, "CUSA02320") && taille_dans(jeu, "big3-ps4_Shipping.elf") != TAILLE_BIG3_102) return 0;   /* sans lire 26 Mo */
    return code_102(jeu, w, sizeof w);
}
/* ---- LANCEUR-DIAG : un jeu encore chiffre ----
 * Un executable PS4 (SELF : 4F 15 3D 1D) a une table de segments a l'octet 32 : 32 octets chacun, le 1er mot de 64 bits
 * = ses drapeaux ; leur nombre est a l'octet 24. gow3_pc\scripts\prepare.py (parse_self) refuse le fichier des qu'un
 * segment garde (0x800) est chiffre ou compresse (& 10 : 2 ou 8) : « encrypted/compressed SELF segment is unsupported ».
 * Meme lecture ici. 1 : chiffre ; 0 : pas chiffre (ou pas un SELF) ; -1 : fichier absent ou trop court. */
static int self_chiffre(const char *chemin) {
    unsigned char t[32], s[32];
    FILE *f = fopen(chemin, "rb");
    if (!f) return -1;
    int r = fread(t, 1, 32, f) == 32 ? 0 : -1;
    if (!r && t[0] == 0x4f && t[1] == 0x15 && t[2] == 0x3d && t[3] == 0x1d) {
        const int n = t[24] | t[25] << 8;
        for (int i = 0; i < n && !r; ++i) {
            if (fread(s, 1, 32, f) != 32) break;
            unsigned long long fl = 0;
            for (int k = 7; k >= 0; --k) fl = fl << 8 | s[k];
            if ((fl & 0x800) && (fl & 10)) r = 1;
        }
    }
    fclose(f);
    return r;
}
/* Les cinq executables du jeu de base (CUSA02320 : tous des SELF). Les trois premiers sont lus par le script de demarrage
 * d'Uncharted 3 par parse_self (prepare.py : le programme et libc.prx ; link_modules.py : les modules) : chiffres, le
 * lancement echoue a coup sur, et Jouer est arrete. eboot.bin (Uncharted 1) et big2 (Uncharted 2) ne sont pas lus pour
 * le multijoueur : chiffres, ils sont nommes avec les autres, mais seuls ils n'arretent rien.
 * Pour chacun, celui que le jeu verra : celui de la mise a jour s'il y est, sinon celui du jeu. La 1.02 n'a pas de
 * sce_module : ces modules viennent toujours du jeu de base (le cas du 30 nov. : un joueur qui dechiffre ses fichiers un
 * par un avait fait eboot et big3, et oublie sce_module).
 * Autre cas : le programme d'Uncharted 3 (big3-ps4_Shipping.elf) n'est ni dans le jeu ni dans la mise a jour : une autre
 * edition, ou un mauvais dossier ; le lancement echoue aussi (prepare.py lit ce fichier d'abord). */
#define N_SELF 5
#define N_SELF_LUS 3
static const char *const SELF_FICHIERS[N_SELF] = {"big3-ps4_Shipping.elf", "sce_module\\libc.prx", "sce_module\\libSceFios2.prx",
                                                  "eboot.bin", "big2-ps4_Shipping.elf"};
static int jeu_chiffre, chiffre_ou;              /* le dernier examen : 0 rien ; 1 un fichier lu au demarrage est chiffre ; 2 pas de
                                                  * programme d'Uncharted 3. chiffre_ou : 0 dans le jeu, 1 dans la mise a jour */
static char chiffre_fichier[1000];               /* le 1er fichier en cause, chemin entier */
static char chiffre_liste[2][200];               /* les fichiers chiffres que le jeu verra, par leur nom : [0] ceux du jeu de base,
                                                  * [1] ceux de la mise a jour (chacun est dit avec son dossier) */
static char jeu_titre[16];                       /* TITLE_ID du jeu (sce_sys\param.sfo) */
static void liste_ajouter(char *l, size_t n, const char *nom) {
    const size_t k = strlen(l);
    if (k + strlen(nom) + 3 < n) snprintf(l + k, n - k, "%s%s", k ? ", " : "", nom);
}
/* les executables encore chiffres du dossier d (leurs noms dans liste) ; rend leur nombre. La taille n'est jamais regardee. */
static int dossier_chiffres(const char *d, char *liste, size_t n) {
    int nb = 0;
    liste[0] = 0;
    for (int k = 0; k < N_SELF; ++k) {
        char p[1000];
        snprintf(p, sizeof p, "%s\\%s", d, SELF_FICHIERS[k]);
        if (self_chiffre(p) == 1) { liste_ajouter(liste, n, SELF_FICHIERS[k]); ++nb; }
    }
    return nb;
}
static int jeu_chiffre_dans(const char *j, const char *m) {
    int res = 0;
    chiffre_fichier[0] = chiffre_liste[0][0] = chiffre_liste[1][0] = 0; chiffre_ou = 0;
    for (int k = 0; k < N_SELF; ++k) {
        char p[1000];
        int ou = 1, r = -1;
        if (m && m[0]) { snprintf(p, sizeof p, "%s\\%s", m, SELF_FICHIERS[k]); r = self_chiffre(p); }
        if (r < 0) { ou = 0; snprintf(p, sizeof p, "%s\\%s", j, SELF_FICHIERS[k]); r = self_chiffre(p); }
        if (!k && r < 0 && !existe(j, SELF_FICHIERS[0]) && !(m && m[0] && existe(m, SELF_FICHIERS[0]))) {
            res = 2; snprintf(chiffre_fichier, sizeof chiffre_fichier, "%s", p);
        }
        if (r != 1) continue;
        liste_ajouter(chiffre_liste[ou], sizeof chiffre_liste[0], SELF_FICHIERS[k]);
        if (k < N_SELF_LUS && !res) { res = 1; chiffre_ou = ou; snprintf(chiffre_fichier, sizeof chiffre_fichier, "%s", p); }
    }
    return res;
}
/* une edition que le portage connait ; une autre n'arrete rien, mais elle est dite a l'ecran et dans le rapport */
static int edition_inconnue(void) {
    return jeu_titre[0] && strcmp(jeu_titre, "CUSA02320") && strcmp(jeu_titre, "CUSA02343") && strcmp(jeu_titre, "CUSA02344");
}
static int jeu_chiffre_examiner(void) {
    jeu_titre[0] = 0;
    if (jeu[0]) sfo_valeur(jeu, "TITLE_ID", jeu_titre, sizeof jeu_titre);
    return jeu_chiffre = jeu[0] ? jeu_chiffre_dans(jeu, maj[0] ? maj : NULL) : 0;
}
/* La mise a jour 1.02 : le dossier choisi (maj=), sinon un dossier voisin du jeu dont le nom contient patch ou update, avec
 * eboot.bin et sce_sys\param.sfo (ou dans son uroot). Une 1.02 valable passe devant, puis un nom qui commence comme le jeu.
 * Rien a cote : le jeu lui-meme s'il contient deja la 1.02. maj_etat et maj_pb disent ce qu'elle vaut. */
static void trouver_maj_0(void) {
    maj[0] = 0; maj_pb[0] = maj_court[0] = 0; maj_etat = ME_ABSENTE;
    if (maj_choisie[0]) {                        /* la 1.02 choisie dans les reglages ou donnee par RecompLauncher */
        char r[600];
        if (maj_racine(maj_choisie, r, sizeof r) && strlen(r) < sizeof maj) {
            snprintf(maj, sizeof maj, "%s", r);
            maj_etat = maj_examiner(maj, 0, maj_pb, sizeof maj_pb, maj_court, sizeof maj_court);
            if (maj_etat == ME_OK && existe(maj, "maj102.txt") && !maj_essentiel(maj)) {      /* MAJ-DIFF : refaite, puis amputee : a refaire */
                maj_etat = ME_INCOMPLETE;
                snprintf(maj_pb, sizeof maj_pb, "%s", tr("La mise à jour 1.02 est introuvable.")); snprintf(maj_court, sizeof maj_court, "%s", tr("Mise à jour 1.02 introuvable."));
            }
            return;
        }
    }
    char parent[512], nom[260], motif[600];
    snprintf(parent, sizeof parent, "%s", jeu);
    size_t n = strlen(parent);
    while (n && (parent[n - 1] == '\\' || parent[n - 1] == '/')) parent[--n] = 0;
    char *cut = strrchr(parent, '\\');
    if (!cut) cut = strrchr(parent, '/');
    if (!cut) { if (jeu_a_la_102()) maj_etat = ME_DANS_JEU; return; }
    snprintf(nom, sizeof nom, "%s", cut + 1);
    *cut = 0;
    snprintf(motif, sizeof motif, "%s\\*", parent);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(motif, &f);
    if (h == INVALID_HANDLE_VALUE) { if (jeu_a_la_102()) maj_etat = ME_DANS_JEU; return; }
    int meilleur = 0;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !_stricmp(f.cFileName, nom)) continue;
        char bas[MAX_PATH]; size_t i = 0;
        for (; f.cFileName[i] && i < sizeof bas - 1; ++i) bas[i] = (char)tolower((unsigned char)f.cFileName[i]);
        bas[i] = 0;
        if (!strstr(bas, "patch") && !strstr(bas, "update")) continue;
        char d[900], r[900], pb[sizeof maj_pb], ct[sizeof maj_court];
        snprintf(d, sizeof d, "%s\\%s", parent, f.cFileName);
        if (!maj_racine(d, r, sizeof r) || strlen(r) >= sizeof maj) continue;
        const int e = maj_examiner(r, 0, pb, sizeof pb, ct, sizeof ct);   /* MAJ-DOSSIER : une 1.02 valable passe devant */
        const int score = (e == ME_OK ? 20 : e == ME_INCOMPLETE ? 10 : 0) + 1 + (_strnicmp(f.cFileName, nom, 9) == 0);
        if (score > meilleur) {
            meilleur = score; maj_etat = e;
            snprintf(maj, sizeof maj, "%s", r);
            snprintf(maj_pb, sizeof maj_pb, "%s", pb); snprintf(maj_court, sizeof maj_court, "%s", ct);
        }
    } while (FindNextFileA(h, &f));
    FindClose(h);
    if (!maj[0] && jeu_a_la_102()) maj_etat = ME_DANS_JEU;   /* MAJ-DOSSIER : rien a cote, la 1.02 deja dans le jeu */
}
/* MAJ-DIFF : rien de bon la ou c'est regle, mais une 1.02 refaite (donnees\\maj102) ou trouvee sur le PC (maj_trouvee=) avant est
 * toujours la et toujours bonne : on la prend, sans toucher au reglage */
static void trouver_maj(void) {
    trouver_maj_0();
    for (int k = 0; k < 2 && maj_etat != ME_OK && maj_etat != ME_DANS_JEU; ++k) {
        char d[700], why[sizeof maj_pb], ct[sizeof maj_court];
        if (k) snprintf(d, sizeof d, "%s", maj_trouvee); else snprintf(d, sizeof d, "%sdonnees\\maj102", base_dir);
        if (!d[0] || strlen(d) >= sizeof maj || (!k && !existe(d, "maj102.txt")) || !maj_essentiel(d) || maj_examiner(d, 0, why, sizeof why, ct, sizeof ct) != ME_OK) continue;
        snprintf(maj, sizeof maj, "%s", d);
        maj_etat = ME_OK; maj_pb[0] = maj_court[0] = 0;
    }
}
/* 12 nov. 2026 : la fenetre de l'Explorateur (FOS_PICKFOLDERS : tous les disques a gauche, chemin a taper en haut).
 * L'ancienne (SHBrowseForFolder) ne montrait que le dossier personnel sous Bureau sur le PC de l'auteur, sans
 * « Ce PC » ni D:. Elle reste en secours si la nouvelle ne peut pas s'ouvrir. Annuler = 0, comme avant. */
static int choisir_dossier_explorateur(const wchar_t *titre, const char *depart, char *out, size_t taille, int *ok) {
    IFileOpenDialog *d = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d)))
        return 0;
    DWORD o = 0;
    IFileOpenDialog_GetOptions(d, &o);
    IFileOpenDialog_SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    IFileOpenDialog_SetTitle(d, titre);
    if (depart[0]) {                                      /* le dossier deja choisi, s'il existe encore */
        wchar_t wd[MAX_PATH]; IShellItem *si = NULL;
        if (u8_vers_w(depart, wd, MAX_PATH) &&                         /* CHEMINS-UTF8 */
            SUCCEEDED(SHCreateItemFromParsingName(wd, NULL, &IID_IShellItem, (void **)&si))) {
            IFileOpenDialog_SetFolder(d, si);
            IShellItem_Release(si);
        }
    }
    *ok = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(d, NULL))) {
        IShellItem *r = NULL; PWSTR p = NULL;
        if (SUCCEEDED(IFileOpenDialog_GetResult(d, &r))) {
            if (SUCCEEDED(IShellItem_GetDisplayName(r, SIGDN_FILESYSPATH, &p))) {
                char tmp[MAX_PATH * 2];
                if (WideCharToMultiByte(CP_UTF8, 0, p, -1, tmp, (int)sizeof tmp, NULL, NULL) > 0 && strlen(tmp) < taille) {   /* CHEMINS-UTF8 */
                    snprintf(out, taille, "%s", tmp);
                    *ok = 1;
                }
                CoTaskMemFree(p);
            }
            IShellItem_Release(r);
        }
    }
    IFileOpenDialog_Release(d);
    return 1;
}
static int choisir_dossier(const char *titre, char *out, size_t taille) {
    wchar_t wt[256], w[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, titre, -1, wt, 256);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int choisi = 0;
    if (choisir_dossier_explorateur(wt, out, out, taille, &choisi)) return choisi;
    BROWSEINFOW bi; memset(&bi, 0, sizeof bi);
    bi.lpszTitle = wt;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
    if (!id) return 0;
    const int ok = SHGetPathFromIDListW(id, w);
    CoTaskMemFree(id);
    return ok && WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)taille, NULL, NULL) > 0;   /* CHEMINS-UTF8 */
}
static const char *dossier_moteur(void) {
    static char d[600];
    if (moteur[0]) return moteur;
    snprintf(d, sizeof d, "%smoteur", base_dir);
    return d;
}
/* Plein ecran : display_mode du fichier de reglages du moteur (le menu du jeu ecrit le meme).
 * IMAGES-JEU (1er dec. 2026) : fps_limit n'est plus ecrit ni retire : les images/s se reglent dans le jeu, et sa ligne
 * reste la ou elle est, telle quelle (absente : le moteur prend son defaut, 60). */
static void reglages_jeu(void) {
    char p[800], ligne[512], *out = NULL;
    size_t taille = 0, n;
    snprintf(p, sizeof p, "%s\\analysis\\uncharted-user\\probe-u3.ini", dossier_moteur());
    char *t = (char *)file_read(p, &n);
    out = malloc((t ? n : 0) + 128); if (!out) { free(t); return; }
    out[0] = 0;
    if (t) for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n"))
        if (strncmp(l, "display_mode=", 13)) { strcat(out, l); strcat(out, "\n"); }
    snprintf(ligne, sizeof ligne, "display_mode=%s\n", plein ? "borderless" : "windowed");
    strcat(out, ligne);
    taille = strlen(out);
    FILE *f = fopen(p, "wb");
    if (f) { fwrite(out, 1, taille, f); fclose(f); }
    free(out); free(t);
}
/* Le papier d'un panneau (w x h logiques) dans m, a la taille Q : alpha 255 la ou il y a du papier, 0 au bord dechire. */
static void papier_fabriquer(Img *m, int w, int h) {
    const int W = w * Q, H = h * Q;
    int ew = pedge.w, n = 2 * (W + H);
    float *prof = malloc(sizeof(float) * n), *col = malloc(sizeof(float) * ew), mx = 1;
    for (int x = 0; x < ew; ++x) {
        int y = 0;
        for (; y < pedge.h; ++y) { const u8 *p = pedge.p + ((size_t)y * ew + x) * 4; if ((p[0] + p[1] + p[2]) / 3 > 127) break; }
        col[x] = (float)(y < pedge.h ? y : 0); if (col[x] > mx) mx = col[x];
    }
    for (int i = 0; i < n; ++i) prof[i] = col[(long long)i * (ew - 1) / (n - 1)] / mx * 8 * Q;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        if (y < prof[x] || H - 1 - y < prof[W + x] || x < prof[2 * W + y] || W - 1 - x < prof[2 * W + H + y]) continue;
        float f = pfill.p[((size_t)(y * pfill.h / (1024 * Q) % pfill.h) * pfill.w + x * pfill.w / (1024 * Q) % pfill.w) * 4] / 255.f;
        float g = pgrime.p[((size_t)((y + 40 * Q) * pgrime.h / (1024 * Q) % pgrime.h) * pgrime.w + (x + 60 * Q) * pgrime.w / (1024 * Q) % pgrime.w) * 4] / 255.f;
        float v = (0.74f + 0.22f * f + 0.22f * (g - 0.6f)) * 1.25f;
        u8 *o = m->p + ((size_t)y * m->w + x) * 4;
        o[theme ? 2 : 0] = (u8)(46 * v); o[1] = (u8)(20 * v); o[theme ? 0 : 2] = (u8)(6 * v); o[3] = 255;   /* APPARENCE */
    }
    free(prof); free(col);
}
/* Le papier se fabrique une fois par taille de panneau, puis se recopie a chaque image. */
typedef struct { int w, h, q, th; Img m; } Papier;
static Papier papiers[8];                         /* 4 avant : la page Amis et l'apparence en demandent plus */
static void papier(Img *d, int X, int Y, int w, int h) {
    Papier *c = NULL;
    for (int i = 0; i < 8 && !c; ++i)
        if (papiers[i].m.p && papiers[i].w == w && papiers[i].h == h && papiers[i].q == Q && papiers[i].th == theme) c = &papiers[i];
    if (!c) {
        int k = 0; while (k < 7 && papiers[k].m.p) ++k;
        c = &papiers[k];
        free(c->m.p);
        c->w = w; c->h = h; c->q = Q; c->th = theme; c->m = img_new(w * Q, h * Q);
        papier_fabriquer(&c->m, w, h);
    }
    for (int y = 0; y < c->m.h; ++y) {
        const int py = Y * Q + y;
        if (py < 0 || py >= d->h) continue;
        const u8 *s = c->m.p + (size_t)y * c->m.w * 4;
        u8 *o = d->p + ((size_t)py * d->w + X * Q) * 4;
        for (int x = 0; x < c->m.w; ++x, s += 4, o += 4) if (s[3]) { o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; }
    }
}
#define RH 42                 /* hauteur d'une ligne */
static void ligne(Img *b, int x, int y, int w, const char *t, const char *val, int on) {
    if (on) rrect(b, x, y, w, RH, 9, presse ? 108 : 150, presse ? 80 : 118, presse ? 52 : 84, presse ? 0.95f : 0.84f);
    draw_text(b, x + 14, y + 5, t, 28, on ? 255 : 232, on ? 232 : 214, on ? 170 : 182);
    if (val) draw_text(b, x + w - text_width(val, 24) - 16, y + 8, val, 24, on ? 236 : 205, on ? 214 : 186, on ? 170 : 150);
}
/* un bouton : fond arrondi, texte centre ; le bouton principal est plus clair ; un bouton inactif est terne */
static void bouton(Img *b, int x, int y, int w, int h, const char *t, int on, int principal, int actif) {
    if (!actif) rrect(b, x, y, w, h, 10, 52, 34, 22, 0.70f);
    else if (principal) rrect(b, x, y, w, h, 10, on ? (presse ? 136 : 190) : 162, on ? (presse ? 102 : 150) : 124, on ? (presse ? 64 : 102) : 82, 0.95f);
    else rrect(b, x, y, w, h, 10, on ? (presse ? 108 : 150) : 74, on ? (presse ? 80 : 118) : 48, on ? (presse ? 52 : 84) : 28, on ? 0.92f : 0.82f);
    rcadre(b, x, y, w, h, 10, 255, 228, 180, actif ? 0.35f : 0.15f);
    const int tw = text_width(t, 26);
    draw_text(b, x + (w - tw) / 2, y + (h - 36) / 2, t, 26, actif ? 255 : 150, actif ? 240 : 132, actif ? 214 : 110);
}
#define PX 40
#define PY 124
#define PW 330
#define PH 428
#define OPT_W (PW + 40)       /* les reglages, un peu plus larges */
#define AW 470                /* l'assistant du 1er lancement */
#define N_ACC 5
#define FERMER 100            /* la croix en haut a droite */
#define RETOUR 101
#define ONGLET0 110           /* 110..112 : les onglets des reglages */
#define A_CHAMP 120           /* assistant : le champ */
#define A_SUIVANT 121
#define A_PASSER 122
#define A_DISCORD 123
/* CODE-SECOURS (30 nov. 2026) */
#define A_DEJA 124            /* assistant, etape du pseudo : « J'ai deja un pseudo » */
#define R_PSEUDO 125          /* reprise (assistant, etape 2) : le champ du pseudo */
#define R_CODE 126            /* ... le champ du code */
#define R_COLLER 127          /* ... Coller le code */
#define R_RETOUR 128          /* ... Retour */
#define C_COPIER 160          /* le code de secours (ecran 4) : Copier */
#define C_OK 161              /* ... Retour, ou Continuer */
#define D_OK 170              /* LANCEUR-DIAG (ecran 5) : Retour, ou Quitter */
#define D_AUTRE 171           /* ... le bouton de gauche : Reessayer, Autre dossier, Copier */
#define S_PSEUDO 130          /* accueil : la ligne du pseudo */
#define S_AMIS 131            /* accueil : la ligne des amis */
#define S_MAJ 132             /* accueil : le bandeau « mise a jour disponible » (MAJ-ANNONCE) */
static int maj_annonce(void);
static const int ACC_Y[N_ACC] = {PY + 18, PY + 62, PY + 106, PY + 150, PY + 194};
static int home_row_y(int row) { return ACC_Y[community_ui && row > 1 ? row - 1 : row]; }
#define VIGN_Y (PY + (community_ui ? 198 : 242))       /* accueil : l'image (bandeau), ou le telechargement */
/* Recuperer mon profil (ecran 3) */
#define IW 560
#define I_SERVEUR 140
#define I_CHAMP 141
#define I_PC 142
#define I_PS3 143
#define I_OK 144              /* Commencer, ou Termine */
#define I_RETOUR 145
#define I_ANNULER 146         /* annuler la demande, ou ne rien changer */
#define I_CARTE0 147          /* le profil de l'ancien serveur */
#define I_CARTE1 148          /* le profil d'ici */
#define I_UTILISER 149        /* reprendre avec le pseudo vu sur la console */
#define I_NOUVELLE 150
#define I_SERVEUR_Y (PY + 112)
#define I_CHAMP_Y (PY + 190)
#define I_PC_Y (PY + 262)
#define I_PS3_Y (PY + 306)
#define I_CARTE_Y (PY + 96)
#define I_CARTE_H 228
#define I_VU_Y (PY + 300)
#define I_BOUTON_Y (PY + PH - 52)
enum { V_FORM, V_ATTENTE, V_CHOIX, V_RESULTAT };
static int imp_v, imp_vu_ok;                          /* la vue de l'ecran 3, un pseudo vu sur la console (fil principal, d'apres imp) */
static int imp_serveur, imp_pc = 1, imp_ps3, imp_form;   /* imp_form : le formulaire, meme apres une demande finie */
static const char *IMP_ID[2] = {"reload", "38.60.209.38"}, *IMP_NOM[2] = {"Reload", "38.60.209.38"};
static char imp_ancien[20], imp_err[200];             /* le pseudo sur l'ancien serveur (saisie 3) ; une erreur a montrer */
static int imp_pseudo_ok(const char *s) {             /* comme le serveur : 3 a 16, lettres, chiffres, - et _ */
    const size_t n = strlen(s);
    if (n < 3 || n > 16) return 0;
    for (size_t i = 0; i < n; ++i) if (!isalnum((unsigned char)s[i]) && s[i] != '-' && s[i] != '_') return 0;
    return 1;
}
static int imp_pret(void) { return imp_pseudo_ok(imp_ancien) && (imp_pc || imp_ps3); }
#define ETAT_Y (PY + PH - 122)  /* accueil : le bloc d'etat */
/* Reglages : 3 onglets de 3 lignes ; Affichage en a 4 depuis RESOL (17 nov. 2026), un peu plus serrees, puis 5 depuis
 * SANS-FLOU (28 nov. 2026), encore plus serrees et un peu plus haut (l'aide tient au-dessus de Retour).
 * IMAGES-JEU (1er dec. 2026) : la ligne Images/s retiree (elle se regle dans le jeu) ; Affichage revient a 4 lignes. */
enum { O_PSEUDO, O_AMIS, O_DISCORD, O_DOSSIER, O_MAJ, O_LANGUE, O_AFF, O_MANETTE, O_RESOL, O_FRIENDS, O_THEME, O_FLOU, O_SECOURS,
       O_ARENA5, O_ADVENTURE4, O_SERVER_IP };
#define N_ONGLETS 3
#define EXPERIMENTS_TAB N_ONGLETS
static const char *ONGLETS[N_ONGLETS + 1] = {"Joueur", "Jeu", "Affichage", "Pruebas"};
static int option_tab_count(void) { return N_ONGLETS + (community_ui != 0); }
/* ENLIGNE (17 nov. 2026) : 4e ligne de l'onglet Jeu (l'onglet Joueur a deja 3 lignes d'aide sur Amis : une 4e ligne y
 * chevaucherait Retour). CODE-SECOURS (30 nov. 2026) : l'onglet Joueur a 4 lignes aussi (son aide n'en a plus que 2). */
static const int ONGLET_N[N_ONGLETS + 1] = {4, 4, 4, 2};
static const int ONGLET_O[N_ONGLETS + 1][5] = {
    {O_PSEUDO, O_DISCORD, O_THEME, O_SECOURS}, {O_DOSSIER, O_MAJ, O_LANGUE, O_FRIENDS},
    {O_AFF, O_MANETTE, O_RESOL, O_FLOU}, {O_ARENA5, O_ADVENTURE4}
};
static int option_count(int tab) { return community_ui && tab == 0 ? 2 : ONGLET_N[tab]; }
static int option_id(int tab, int row) {
    if (community_ui && tab == 0) return row == 0 ? O_PSEUDO : O_THEME;
    if (community_ui && tab == 1 && row == 3) return O_SERVER_IP;
    return ONGLET_O[tab][row];
}
static const char *OPT_NOM[] = {"Pseudo", "Amis", "Discord", "Dossier du jeu", "Mise à jour 1.02", "Langue", "Affichage", "Manette",
                                "Résolution", "Onglet Friends", "Apparence", "Flou de profondeur", "Code de secours",
                                "Arena para 5 jugadores", "Aventura Airport de 4", "IP del servidor"};
#define ONG_Y (PY + 64)
#define ONG_H 40
#define OPT_Y (PY + (option_count(onglet) > 4 ? 116 : 126))   /* SANS-FLOU : 5 lignes, un peu plus haut */
#define OPT_PAS (option_count(onglet) > 4 ? 42 : option_count(onglet) > 3 ? 47 : 52)   /* 4 lignes : l'aide tient encore au-dessus de Retour */
#define RETOUR_Y (PY + PH - 62)
#define A_CHAMP_Y (PY + 184)    /* CODE-SECOURS : 12 points plus haut (196 avant), pour « J'ai deja un pseudo » sous Discord */
#define A_DISCORD_Y (PY + 284)
#define A_DISCORD_H 38          /* 44 avant */
#define A_DEJA_Y (PY + 326)
#define A_DEJA_H 26
#define A_BOUTON_Y (PY + PH - 72)
#define R_PSEUDO_Y (PY + 146)   /* reprise : les deux champs, Coller, puis le message */
#define R_CODE_Y (PY + 218)
#define R_CHAMP_H 44
#define R_COLLER_Y (PY + 268)
#define R_COLLER_H 28
#define R_COLLER_W 190
#define C_CODE_Y (PY + 156)     /* le code de secours : le cadre du code, puis Copier */
#define C_CODE_H 92
#define C_COPIER_Y (PY + 256)
#define C_COPIER_H 40
static int manette, ecran, onglet, etape;   /* ecran : 0 accueil, 1 reglages, 2 assistant (etape 0 pseudo, 1 amis, 2 reprendre son
                                               pseudo), 3 recuperer mon profil, 4 le code de secours */
/* ---- CODE-SECOURS (30 nov. 2026) --------------------------------------------------------------------------------------
 * Le pseudo est reserve a l'annuaire avec la cle secrete de ce PC (cle= de l'ini). Un joueur qui change de PC, qui
 * retelecharge le paquet ailleurs ou qui perd son ini voyait son propre pseudo « deja pris », et seul Discord (un tiers
 * des joueurs) permettait de le reprendre. Le code de secours EST cette cle, montree en groupes de 4 (XXXX-XXXX-...) :
 *  - Reglages > Joueur > « Code de secours » (seulement une fois le pseudo inscrit) ouvre l'ecran 4 : le code, Copier, et
 *    l'avertissement. Rien n'est montre avant ce clic ;
 *  - le meme ecran sert de rappel juste apres la 1re inscription (assistant, ou fil de l'annuaire), sauf si Discord est lie ;
 *  - assistant, etape du pseudo : « J'ai deja un pseudo » ouvre l'etape 2 : pseudo + code. Le code est normalise (tirets
 *    et espaces enleves, minuscules, 32 a 64 chiffres hexa). Le lanceur cherche d'abord le pseudo (/chercher, sans cle) :
 *    il prend sa casse exacte (le profil du VPS en depend) et ne cree pas un pseudo neuf sur une faute de frappe. Puis
 *    /inscription avec ce code comme cle : « ok » = repris (inscrit = 1, la cle de ce PC devient ce code), « erreur pris »
 *    = « Pseudo ou code faux » et la cle d'avant est remise.
 * Aucun changement au serveur : /inscription accepte deja un pseudo connu avec une de ses cles.
 * Le code ne part dans aucun journal : jc_masquer le retire de tout ce que le lanceur envoie (ceinture et bretelles, les
 * journaux ne le contiennent pas). ---- */
static char sec_code[80];                          /* reprise : le code tape, chiffres hexa seulement (saisie 6) */
static char sec_msg[200];                          /* reprise : ce qui ne va pas */
static int sec_retour;                             /* ecran 4, ou revenir : 0 les reglages, 1 l'assistant (etape des amis), 2 l'accueil */
static int sec_copie;                              /* ecran 4 : le code vient d'etre copie */
static volatile LONG sec_rappel;                   /* le fil de l'annuaire vient d'inscrire le pseudo : le rappel, des que l'accueil est la */
static int sec_dispo(void) { return inscrit && strlen(cle) >= 32; }
/* le chiffre hexa (en minuscule) que vaut un caractere du code, ou 0. La police du jeu montre presque pareils 0 et O, 1 et I,
 * et un code n'a ni O, ni I, ni L : recopies a la main, ils valent 0 et 1. */
static int sec_chiffre(int c) {
    if (c == 'o' || c == 'O') return '0';
    if (c == 'i' || c == 'I' || c == 'l' || c == 'L') return '1';
    return c > 0 && c < 128 && isxdigit(c) ? tolower(c) : 0;
}
/* le texte tape ou colle -> la cle : tirets et espaces enleves, minuscules ; 1 si c'est 32 a 64 chiffres hexa et rien d'autre */
static int sec_normaliser(const char *s, char *o, size_t n) {
    size_t k = 0;
    for (; *s; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        const int x = sec_chiffre(c);
        if (!x || k + 1 >= n) { o[0] = 0; return 0; }
        o[k++] = (char)x;
    }
    o[k] = 0;
    return k >= 32 && k <= 64;
}
/* la cle -> le code montre : majuscules, par groupes de 4 separes par des tirets */
static void sec_formater(const char *k, char *o, size_t n) {
    size_t j = 0;
    for (size_t i = 0; k[i] && j + 2 < n; ++i) {
        if (i && i % 4 == 0) o[j++] = '-';
        o[j++] = (char)toupper((unsigned char)k[i]);
    }
    o[j] = 0;
}
static int sec_pret(void);                         /* reprise : un pseudo valide et un code complet */
static int opt_cliquable(int o) {                  /* MAJ-DOSSIER : O_MAJ aussi ; CODE-SECOURS : le code, une fois inscrit */
    return o != O_MANETTE && (o != O_DISCORD || discord_cid[0]) && (o != O_SECOURS || sec_dispo());
}
static int page_amis;                              /* la page Amis est ouverte, a droite du menu (bloc « la page Amis ») */
static int f_item_at(int x, int y);
/* ce que la souris survole : une zone de l'ecran courant, ou -1 (le reste sert a deplacer la fenetre) */
static int item_at(int x, int y) {
    if (x >= SW - 46 && x < SW - 10 && y >= 10 && y < 46) return FERMER;
    if (community_update_view) return -1;
    const int x0 = PX + 16;
    if (community_ui && ecran == COMMUNITY_ACCOUNT_PAGE) {
        const int local_x = x - x0;
        if (local_x < 0 || local_x >= CO_FORM_W) return -1;
        if (y >= 198 && y < 238) return CO_USER;
        if (y >= 266 && y < 306) return CO_PASSWORD;
        if (y >= CO_REMEMBER_Y && y < CO_REMEMBER_Y + CO_REMEMBER_H && local_x < CO_COLUMN_W) return CO_REMEMBER;
        if (local_x >= CO_COLUMN_W && local_x < CO_COLUMN_W + CO_COLUMN_GAP) return -1;
        if (y >= CO_ACTION_Y && y < CO_ACTION_Y + CO_BUTTON_H) {
            return local_x < CO_COLUMN_W ? CO_LOGIN : CO_CREATE;
        }
        if (y >= CO_OPTIONS_Y && y < CO_OPTIONS_Y + CO_BUTTON_H && local_x < CO_COLUMN_W) return CO_BACK;
        return -1;
    }
    if (ecran == 0) {
        if (page_amis) { const int f = f_item_at(x, y); if (f != -2) return f; }   /* la page Amis, a droite du menu */
        if (x < x0 || x >= x0 + PW - 32) return -1;
        for (int i = 0; i < N_ACC; ++i)
            if ((!community_ui || i != 1) && y >= home_row_y(i) && y < home_row_y(i) + RH) return i;
        if (y >= ETAT_Y + 4 && y < ETAT_Y + 36) return S_PSEUDO;
        if (!community_ui && y >= ETAT_Y + 36 && y < ETAT_Y + 68) return S_AMIS;
        if (y >= VIGN_Y && y < ETAT_Y - 8 && maj_annonce()) return S_MAJ;   /* MAJ-ANNONCE */
        return -1;
    }
    if (ecran == 1) {
        const int w = OPT_W - 32;
        if (x < x0 || x >= x0 + w) return -1;
        if (y >= ONG_Y && y < ONG_Y + ONG_H) return ONGLET0 + (x - x0) * option_tab_count() / w;
        for (int i = 0; i < option_count(onglet); ++i)
            if (y >= OPT_Y + i * OPT_PAS && y < OPT_Y + i * OPT_PAS + RH) return opt_cliquable(option_id(onglet,i)) ? i : -1;
        if (y >= RETOUR_Y && y < RETOUR_Y + RH) return RETOUR;
        return -1;
    }
    if (ecran == 3) {                            /* Recuperer mon profil */
        const int w = IW - 32;
        if (x < x0 || x >= x0 + w) return -1;
        if (y >= I_BOUTON_Y && y < I_BOUTON_Y + 44) {
            const int g = imp_v == V_FORM ? w / 3 : w / 2;            /* le bouton de gauche, puis celui de droite */
            if (x >= x0 + g - 6 && x < x0 + g + 6) return -1;
            const int gauche = x < x0 + g;
            if (imp_v == V_FORM) return gauche ? I_RETOUR : I_OK;
            if (imp_v == V_RESULTAT) return gauche ? I_NOUVELLE : I_OK;
            return gauche ? I_RETOUR : I_ANNULER;
        }
        if (imp_v == V_FORM) {
            if (y >= I_SERVEUR_Y && y < I_SERVEUR_Y + RH) return I_SERVEUR;
            if (y >= I_CHAMP_Y && y < I_CHAMP_Y + 46) return I_CHAMP;
            if (y >= I_PC_Y && y < I_PC_Y + RH) return I_PC;
            if (y >= I_PS3_Y && y < I_PS3_Y + RH) return I_PS3;
        } else if (imp_v == V_CHOIX) {
            const int cw = (w - 16) / 2;
            if (y >= I_CARTE_Y && y < I_CARTE_Y + I_CARTE_H) return x < x0 + cw ? I_CARTE0 : (x >= x0 + cw + 16 ? I_CARTE1 : -1);
        } else if (imp_v == V_ATTENTE && imp_vu_ok) {
            if (y >= I_VU_Y + 30 && y < I_VU_Y + 64 && x < x0 + 240) return I_UTILISER;
        }
        return -1;
    }
    const int w = AW - 32;                       /* assistant, et le code de secours (meme panneau) */
    if (x < x0 || x >= x0 + w) return -1;
    if (ecran == 4) {                            /* CODE-SECOURS : le code de ce PC */
        if (y >= C_COPIER_Y && y < C_COPIER_Y + C_COPIER_H) return C_COPIER;
        if (y >= A_BOUTON_Y && y < A_BOUTON_Y + 50) return C_OK;
        return -1;
    }
    if (ecran == 5) {                            /* LANCEUR-DIAG : un ou deux boutons en bas */
        if (y < A_BOUTON_Y || y >= A_BOUTON_Y + 50) return -1;
        if (!dg_deux()) return D_OK;
        const int g = w * 9 / 20;                /* le bouton de gauche, puis le principal a droite */
        if (x >= x0 + g - 6 && x < x0 + g + 6) return -1;
        return x < x0 + g ? D_AUTRE : D_OK;
    }
    if (etape == 2) {                            /* CODE-SECOURS : reprendre son pseudo */
        if (y >= R_PSEUDO_Y && y < R_PSEUDO_Y + R_CHAMP_H) return R_PSEUDO;
        if (y >= R_CODE_Y && y < R_CODE_Y + R_CHAMP_H) return R_CODE;
        if (y >= R_COLLER_Y && y < R_COLLER_Y + R_COLLER_H && x < x0 + R_COLLER_W) return R_COLLER;
        if (y >= A_BOUTON_Y && y < A_BOUTON_Y + 50) {
            const int g = w / 3;                 /* Retour a gauche, Reprendre a droite */
            if (x >= x0 + g - 6 && x < x0 + g + 6) return -1;
            return x < x0 + g ? R_RETOUR : A_SUIVANT;
        }
        return -1;
    }
    if (etape == 0 && y >= A_CHAMP_Y && y < A_CHAMP_Y + 50) return A_CHAMP;
    if (etape == 0 && discord_cid[0] && y >= A_DISCORD_Y && y < A_DISCORD_Y + A_DISCORD_H) return A_DISCORD;
    if (etape == 0 && y >= A_DEJA_Y && y < A_DEJA_Y + A_DEJA_H) return A_DEJA;   /* CODE-SECOURS */
    if (y >= A_BOUTON_Y && y < A_BOUTON_Y + 50) return A_SUIVANT;   /* AMIS-SRV : l'etape 2 n'a plus de saisie, un seul bouton */
    return -1;
}
/* ---- donnees multi au 1er lancement (8 nov. 2026, sortie) ----
 * La liste des morceaux (donnees.txt : version, puis "part <nom> <octets> <sha256>") est dans le paquet, a cote du
 * lanceur : seuls les morceaux viennent du serveur (http://<serveur>/u3mp-donnees/<version>/<nom>). Chaque morceau est
 * verifie (taille et SHA-256), extrait par le lanceur (EXTRAIRE-INTERNE, avant : tar.exe) dans donnees\u3online, puis
 * marque fait (donnees\fait\).
 * A la fin, donnees\u3online\VERSION recoit la version. Un morceau interrompu est repris au lancement suivant. */
#include <winhttp.h>
#include <bcrypt.h>
typedef struct { char nom[64]; long long taille; char sha[65]; } Morceau;
/* PAQUET-NEUF (30 nov. 2026). La chaine des morceaux (lignes « part ») s'allonge a chaque version de donnees : la base,
 * puis les deltas, ajoutes a la fin. Plus de la moitie y sont d'anciennes versions de paks, ecrasees par les suivantes.
 * Un « paquet neuf » (lignes « neuf <nom> <octets> <sha256> ») emballe une seule fois l'etat des K premieres lignes
 * « part » ; « neuf_jusqua <K> <nom du K-ieme part> » dit lesquelles. Le nom est controle : s'il ne correspond pas (lignes
 * inserees ou deplacees), le paquet neuf est ignore et la chaine reste.
 * Il ne sert qu'a une 1re installation : ni donnees\u3online\VERSION, ni aucun donnees\fait\<part>.ok d'une ligne part.
 * Alors on prend le paquet neuf (memes adresses, meme controle, meme EXTRAIRE-INTERNE, chaque morceau marque fait comme
 * les autres : une coupure reprend au bon endroit), puis on marque faites les K premieres lignes part, puis on continue
 * avec les parts restantes et la voix. Une installation commencee, ou deja faite, garde la chaine : rien ne change.
 * Les anciens lanceurs ignorent ces lignes (liste_lire ne lisait que version, url, part et voix). */
#define DL_MAX 256                      /* morceaux de la chaine et de la voix (64 avant PAQUET-NEUF) */
static Morceau dl_parts[DL_MAX];
static int dl_n;
static Morceau dl_neuf[64];            /* PAQUET-NEUF : les lignes « neuf » */
static int dl_nneuf, neuf_k;           /* neuf_k : le paquet neuf vaut les neuf_k premieres lignes part */
static char neuf_nom[64];              /* ... et la neuf_k-ieme s'appelle ainsi (controle) */
static Morceau dl_travail[DL_MAX + 64];/* ce que l'installation fait, dans l'ordre (dl_preparer) */
static int dl_nt, dl_fin_neuf;         /* dl_fin_neuf : les dl_fin_neuf premiers de dl_travail sont le paquet neuf */
static int dl_mode_neuf;               /* 1 : 1re installation par le paquet neuf ; 0 : la chaine */
static int dl_nvoix;                   /* VOIX-LANGUES : les dl_nvoix derniers morceaux sont le pack de voix de la langue choisie */
static char dl_version[64];
static volatile LONG64 dl_total, dl_fait;
static volatile LONG dl_etat;          /* 0 rien, 1 en cours, 2 fini, 3 erreur */
static char dl_msg[200];
static char dl_urls[5][320];           /* les adresses ou prendre les morceaux, dans l'ordre ; le VPS en dernier */
static int dl_nurls;
static volatile LONG dl_quoi;          /* ce que montre le panneau : 0 les donnees, 1 la mise a jour du paquet */
static int url_court;                  /* url_get : delais courts (recherche de mise a jour) */
static int maj_vite;                   /* MAJ-REVOIR : encore plus courts (le joueur attend de jouer) */

static int fait_marque(const char *nom) {             /* PAQUET-NEUF : donnees\fait\<nom>.ok existe */
    char p[800];
    snprintf(p, sizeof p, "%sdonnees\\fait\\%s.ok", base_dir, nom);
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}
/* PAQUET-NEUF : la liste de travail et son total. Le paquet neuf seulement pour une 1re installation, et seulement si la
 * neuf_k-ieme ligne part porte bien le nom annonce. */
static void dl_preparer(void) {
    const int nchaine = dl_n - dl_nvoix;
    dl_mode_neuf = 0;
    if (dl_nneuf > 0 && neuf_k >= 1 && neuf_k <= nchaine && !strcmp(dl_parts[neuf_k - 1].nom, neuf_nom)) {
        char p[800];
        snprintf(p, sizeof p, "%sdonnees\\u3online\\VERSION", base_dir);
        int commence = GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
        for (int i = 0; i < nchaine && !commence; ++i) commence = fait_marque(dl_parts[i].nom);
        dl_mode_neuf = !commence;
    }
    dl_nt = 0; dl_fin_neuf = 0; dl_total = 0;
    if (dl_mode_neuf) {
        for (int i = 0; i < dl_nneuf; ++i) dl_travail[dl_nt++] = dl_neuf[i];
        dl_fin_neuf = dl_nt;
    }
    for (int i = dl_mode_neuf ? neuf_k : 0; i < dl_n; ++i) dl_travail[dl_nt++] = dl_parts[i];
    for (int i = 0; i < dl_nt; ++i) dl_total += dl_travail[i].taille;
}
static int liste_lire(void) {
    char p[700]; size_t n;
    snprintf(p, sizeof p, "%sdonnees.txt", base_dir);
    char *t = (char *)file_read(p, &n);
    if (!t) return 0;
    dl_n = 0; dl_version[0] = 0; dl_total = 0; dl_nurls = 0; dl_nvoix = 0;
    dl_nneuf = 0; neuf_k = 0; neuf_nom[0] = 0;                                        /* PAQUET-NEUF */
    Morceau vx[8]; int nvx = 0;
    for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        Morceau m; char code[32];
        if (!strncmp(l, "version ", 8)) snprintf(dl_version, sizeof dl_version, "%s", l + 8);
        else if (!strncmp(l, "url ", 4) && dl_nurls < 4) snprintf(dl_urls[dl_nurls++], sizeof dl_urls[0], "%s", l + 4);
        else if (dl_n < DL_MAX - 8 && sscanf(l, "part %63s %lld %64s", m.nom, &m.taille, m.sha) == 3) dl_parts[dl_n++] = m;
        else if (nvx < 8 && sscanf(l, "voix %31s %63s %lld %64s", code, m.nom, &m.taille, m.sha) == 4 && !strcmp(code, VOIX_CODE[voix_k()]))
            vx[nvx++] = m;                       /* VOIX-LANGUES : le pack de la langue choisie seulement */
        else if (!strncmp(l, "neuf_jusqua ", 12)) {                              /* PAQUET-NEUF (avant « neuf ») */
            if (sscanf(l + 12, "%d %63s", &neuf_k, neuf_nom) != 2) { neuf_k = 0; neuf_nom[0] = 0; }
        } else if (!strncmp(l, "neuf ", 5) && dl_nneuf < 64 && sscanf(l + 5, "%63s %lld %64s", m.nom, &m.taille, m.sha) == 3)
            dl_neuf[dl_nneuf++] = m;
    }
    for (int i = 0; i < nvx && dl_n < DL_MAX; ++i) { dl_parts[dl_n++] = vx[i]; ++dl_nvoix; }   /* apres les donnees */
    free(t);
    /* en secours, toujours : le serveur web du VPS (ou http= pour les essais) */
    snprintf(dl_urls[dl_nurls++], sizeof dl_urls[0], "http://%s/u3mp-donnees/%s/", http_donnees[0] ? http_donnees : serveur, dl_version);
    dl_preparer();                                                                     /* PAQUET-NEUF */
    return dl_version[0] && dl_n;
}
/* 1 quand les donnees sont la (ou qu'il n'y a rien a telecharger : essais de l'auteur, sans donnees.txt) */
static int donnees_pretes(void) {
    if ((!community_ui && cmd[0]) || !liste_lire()) return 1;
    char p[700]; size_t n;
    snprintf(p, sizeof p, "%sdonnees\\u3online\\VERSION", base_dir);
    char *t = (char *)file_read(p, &n);
    int ok = t && !strncmp(t, dl_version, strlen(dl_version));
    free(t);
    for (int i = dl_n - dl_nvoix; ok && i < dl_n; ++i) {   /* VOIX-LANGUES : le pack de la langue choisie, une fois installe */
        snprintf(p, sizeof p, "%sdonnees\\fait\\%s.ok", base_dir, dl_parts[i].nom);
        ok = GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
    }
    return ok;
}
static int sha256_fichier(const char *chemin, char hex[65]) {
    BCRYPT_ALG_HANDLE alg; BCRYPT_HASH_HANDLE h; unsigned char d[32];
    FILE *f = fopen(chemin, "rb");
    if (!f) return 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)) { fclose(f); return 0; }
    BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0);
    static unsigned char buf[1 << 20];
    size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) BCryptHashData(h, buf, (ULONG)k, 0);
    fclose(f);
    BCryptFinishHash(h, d, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(alg, 0);
    for (int i = 0; i < 32; ++i) sprintf(hex + 2 * i, "%02x", d[i]);
    return 1;
}
static long long taille_fichier(const char *chemin) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(chemin, GetFileExInfoStandard, &a)) return -1;
    return ((long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
}
/* RAPPORT-INSTALL (15 nov. 2026) : ce qu'on sait du dernier essai, pour le rapport d'installation envoye au VPS quand
 * l'installation des donnees s'arrete ou ne bouge plus (bloc RAPPORT-INSTALL plus bas). */
static volatile long ri_code_http = -1;     /* code HTTP de la derniere reponse (url_get), -1 sans reponse */
static volatile DWORD ri_err_win;           /* erreur Windows (WinHTTP) quand il n'y a pas eu de reponse, 0 sinon */
static volatile int ri_ecriture_err;        /* errno quand le fichier du morceau n'a pas pu etre ecrit, 0 sinon */
static char ri_hote[128];                   /* hote de la derniere adresse essayee */
static volatile int ri_morceau = -1;        /* index du morceau en cours dans dl_travail (0..dl_nt-1, PAQUET-NEUF) */
static volatile long ri_tar_code = -1;      /* EXTRAIRE-INTERNE : 0 bon, 1 archive, 2 ecriture, 3 entree refusee ; -1 pas lance */
static const char *volatile ri_etape = "telechargement";   /* telechargement, verification, installation */
static ULONGLONG ri_debut;                  /* GetTickCount64 au debut de l'installation */
static void rapport_installation(const char *etape);
/* GET d'une adresse complete (http:// ou https://) vers le fichier ; dl_fait avance pendant la lecture. */
static int url_get(const char *adresse, const char *dest) {
    wchar_t w[700], hote[256], chemin[700], extra[300];
    MultiByteToWideChar(CP_UTF8, 0, adresse, -1, w, 700);
    URL_COMPONENTS u; memset(&u, 0, sizeof u);
    u.dwStructSize = sizeof u;
    u.lpszHostName = hote; u.dwHostNameLength = 256;
    u.lpszUrlPath = chemin; u.dwUrlPathLength = 700;
    u.lpszExtraInfo = extra; u.dwExtraInfoLength = 300;
    if (!WinHttpCrackUrl(w, 0, 0, &u)) { snprintf(dl_msg, sizeof dl_msg, "Adresse illisible : %.120s", adresse); return 0; }
    if (u.dwExtraInfoLength && wcslen(chemin) + wcslen(extra) < 700) wcscat(chemin, extra);
    const DWORD secure = u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    char h8[256];
    WideCharToMultiByte(CP_UTF8, 0, hote, -1, h8, sizeof h8, NULL, NULL);
    snprintf(ri_hote, sizeof ri_hote, "%s", h8);                         /* RAPPORT-INSTALL */
    ri_code_http = -1; ri_err_win = 0; ri_ecriture_err = 0;
    int ok = 0;
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (s && url_court) WinHttpSetTimeouts(s, maj_vite ? 3000 : 5000, maj_vite ? 3000 : 5000, maj_vite ? 3000 : 5000, maj_vite ? 5000 : 10000);   /* la recherche de mise a jour : pas d'attente longue */
    HINTERNET c = s ? WinHttpConnect(s, hote, u.nPort, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", chemin, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure) : NULL;
    if (r && WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        ri_code_http = (long)code;
        FILE *f = code == 200 ? fopen(dest, "wb") : NULL;
        if (code == 200 && !f) ri_ecriture_err = errno ? errno : -1;   /* le dossier du lanceur refuse l'ecriture */
        if (f) {
            static char buf[1 << 16];
            DWORD lu = 0;
            ok = 1;
            for (;;) {
                if (!WinHttpReadData(r, buf, sizeof buf, &lu)) { ri_err_win = GetLastError(); ok = 0; break; }
                if (!lu) break;
                if (fwrite(buf, 1, lu, f) != lu) { ri_ecriture_err = errno ? errno : -1; ok = 0; break; }
                InterlockedAdd64(&dl_fait, lu);
            }
            fclose(f);
        } else snprintf(dl_msg, sizeof dl_msg, tr("Le serveur ne donne pas les données (code %lu)."), (unsigned long)code);
    } else {
        ri_err_win = GetLastError();
        snprintf(dl_msg, sizeof dl_msg, tr("Serveur injoignable (%s)."), h8);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}
/* ---- EXTRAIRE-INTERNE (28 nov. 2026) : le lanceur extrait lui-meme ses archives, sans tar.exe ------------------------------
 * Avant : tar.exe de Windows (System32). Wine et Proton n'en ont pas (err0r sur Discord, 16 nov. : rien ne s'installait sous
 * Linux), ni Windows 7 et 8, ni Windows 10 avant la 1803. Nos outils ne font que deux formats :
 *  - .tar.gz USTAR (emballer_donnees.py : morceaux de donnees et packs de voix) : fichiers ordinaires, nom = prefixe/nom ;
 *  - .zip Deflate (assembler.py : le paquet de la mise a jour), lu par son repertoire central, CRC-32 verifie.
 * Memes effets que « tar -xf » : dossiers crees, fichiers ecrases, date d'ecriture reprise de l'archive. En-tetes pax et noms
 * longs GNU compris (nos outils n'en font pas). Refus : chemin absolu, lecteur, « .. », lien, type inconnu, somme d'en-tete ou
 * CRC faux, archive coupee ; ce qui est deja ecrit reste (comme tar), le morceau n'est pas marque fait.
 * Chemins de plus de 240 caracteres : prefixe \\?\ sous Windows, comme tar.exe. Hors des quelques #ifdef, que du C et zlib : le
 * bloc servira tel quel au lanceur Linux. ri_tar_code : 0 bon, 1 archive illisible ou abimee, 2 ecriture impossible, 3 entree
 * refusee ; le detail va dans donnees\tar_sortie.txt (la fin part dans RAPPORT-INSTALL, ligne « tar interne »). */
#ifdef _WIN32
#include <io.h>
#include <sys/utime.h>
#define EX_SEP '\\'
#else
#include <utime.h>
#include <sys/stat.h>
#define EX_SEP '/'
#endif
#define EX_BLOC (1 << 20)
typedef struct {
    FILE *journal;
    long long fichiers, octets;
    char dossier_fait[1100];               /* le dernier dossier cree : un seul essai par dossier, pas par fichier */
    unsigned char *buf, *zbuf;             /* EX_BLOC chacun */
} ExEtat;
static void ex_dire(ExEtat *e, const char *quoi, const char *nom) {
    if (e->journal) fprintf(e->journal, "%s : %.300s\n", quoi, nom ? nom : "");
}
#ifdef _WIN32
/* un chemin UTF-8 (CHEMINS-UTF8) en large, avec \\?\ (ou \\?\UNC\) des qu'il est long */
static int ex_large(const char *c, wchar_t *w, size_t n) {
    wchar_t t[1100];
    if (!u8_vers_w(c, t, 1100)) return 0;
    const size_t l = wcslen(t);
    if (l + 9 > n) return 0;
    if (l < 240) wcscpy(w, t);
    else if (t[0] == L'\\' && t[1] == L'\\') { wcscpy(w, L"\\\\?\\UNC\\"); wcscat(w, t + 2); }
    else { wcscpy(w, L"\\\\?\\"); wcscat(w, t); }
    return 1;
}
#endif
static FILE *ex_fopen(const char *c, const char *mode) {
#ifdef _WIN32
    if (strlen(c) >= 240) {
        wchar_t w[1200], m[8];
        if (!ex_large(c, w, 1200) || !u8_vers_w(mode, m, 8)) return NULL;
        return _wfopen(w, m);
    }
#endif
    return fopen(c, mode);
}
static int ex_mkdir(const char *c) {          /* 1 : le dossier est la (cree, ou deja la) */
#ifdef _WIN32
    wchar_t w[1200];
    if (!ex_large(c, w, 1200)) return 0;
    if (CreateDirectoryW(w, NULL)) return 1;
    const DWORD a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat s;
    return mkdir(c, 0755) == 0 || (stat(c, &s) == 0 && S_ISDIR(s.st_mode));
#endif
}
/* un fichier en lecture seule redevient ecrivable (tar l'ecrase aussi). CHEMINS-UTF8 : chmod de la CRT lisait le chemin
 * dans la page ANSI (un dossier a accents : le fichier restait en lecture seule, « ecriture impossible ») */
static void ex_ecrivable(const char *c) {
#ifdef _WIN32
    wchar_t w[1200];
    if (!ex_large(c, w, 1200)) return;
    const DWORD a = GetFileAttributesW(w);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY)) SetFileAttributesW(w, a & ~FILE_ATTRIBUTE_READONLY);
#else
    chmod(c, 0644);
#endif
}
/* les dossiers au-dessus d'un fichier, depuis la fin du dossier de destination (debut). Les niveaux du milieu sont
 * essayes sans juger (C:, \\serveur) ; seul le dernier doit etre la. */
static int ex_dossiers(ExEtat *e, char *c, size_t debut) {
    char *fin = strrchr(c + debut, EX_SEP);
    if (!fin) return 1;
    *fin = 0;
    int ok = !strcmp(c, e->dossier_fait);
    if (!ok) {
        for (char *p = c + debut + 1; *p; ++p) {
            if (*p != EX_SEP) continue;
            *p = 0; ex_mkdir(c); *p = EX_SEP;
        }
        ok = ex_mkdir(c);
        if (ok) snprintf(e->dossier_fait, sizeof e->dossier_fait, "%s", c);
    }
    *fin = EX_SEP;
    return ok;
}
static void ex_date(const char *c, long long t) {
    if (t <= 0) return;
#ifdef _WIN32
    struct _utimbuf u; u.actime = (time_t)t; u.modtime = (time_t)t;
    wchar_t w[1200];
    if (ex_large(c, w, 1200)) _wutime(w, &u);
#else
    struct utimbuf u; u.actime = (time_t)t; u.modtime = (time_t)t;
    utime(c, &u);
#endif
}
/* le chemin sur le disque d'un nom de l'archive ; 0 : refuse (absolu, lecteur, .., vide) */
static int ex_chemin(const char *dossier, const char *nom, char *out, size_t n) {
    size_t k = (size_t)snprintf(out, n, "%s", dossier);
    while (k && (out[k - 1] == '/' || out[k - 1] == '\\')) out[--k] = 0;
    if (!nom[0] || nom[0] == '/' || nom[0] == '\\' || strchr(nom, ':')) return 0;
    int parts = 0;
    for (const char *p = nom; *p;) {
        const char *q = p;
        while (*q && *q != '/' && *q != '\\') ++q;
        const size_t l = (size_t)(q - p);
        if (l == 2 && p[0] == '.' && p[1] == '.') return 0;
        if (l && !(l == 1 && p[0] == '.')) {
            if (k + 1 + l + 1 > n) return 0;
            out[k++] = EX_SEP; memcpy(out + k, p, l); k += l; out[k] = 0;
            ++parts;
        }
        p = *q ? q + 1 : q;
    }
    return parts > 0;
}
/* ecrit un fichier de l'archive : lire(ctx, buf, n) donne les octets un par un bloc ; 0 bon, 1 archive, 2 ecriture */
typedef long long (*ExLire)(void *ctx, unsigned char *b, size_t n);
static int ex_fichier(ExEtat *e, const char *c, size_t debut, long long taille, long long date, ExLire lire, void *ctx) {
    char p[1100];
    snprintf(p, sizeof p, "%s", c);
    if (!ex_dossiers(e, p, debut)) { ex_dire(e, "dossier impossible a creer", p); return 2; }
    FILE *f = ex_fopen(p, "wb");
    if (!f) { ex_ecrivable(p); f = ex_fopen(p, "wb"); }   /* un fichier en lecture seule : tar l'ecrase aussi */
    if (!f) { ex_dire(e, "ecriture impossible", p); return 2; }
    int r = 0;
    for (long long reste = taille; reste > 0 && !r;) {
        const size_t m = reste > EX_BLOC ? EX_BLOC : (size_t)reste;
        const long long lu = lire(ctx, e->buf, m);
        if (lu != (long long)m) { ex_dire(e, "archive coupee ou abimee dans", p); r = 1; break; }
        if (fwrite(e->buf, 1, m, f) != m) { ex_dire(e, "ecriture impossible (place disque ?)", p); r = 2; break; }
        reste -= (long long)m;
    }
    if (fclose(f) && !r) { ex_dire(e, "ecriture impossible (place disque ?)", p); r = 2; }
    if (!r) { ex_date(p, date); ++e->fichiers; e->octets += taille; }
    return r;
}
/* ---- .tar.gz : gzip en flux (zlib, plusieurs membres admis), blocs de 512 octets ---- */
typedef struct { FILE *f; z_stream z; unsigned char *in; int fini, abime; } ExGz;
static long long ex_gz_lire(void *ctx, unsigned char *b, size_t n) {
    ExGz *g = (ExGz *)ctx;
    if (g->fini || g->abime) return 0;
    g->z.next_out = b; g->z.avail_out = (uInt)n;
    while (g->z.avail_out) {
        if (!g->z.avail_in) {
            const size_t k = fread(g->in, 1, EX_BLOC, g->f);
            if (!k) { g->abime = 1; break; }                  /* fin du fichier avant la fin du flux gzip */
            g->z.next_in = g->in; g->z.avail_in = (uInt)k;
        }
        const int r = inflate(&g->z, Z_NO_FLUSH);
        if (r == Z_STREAM_END) {                              /* un membre fini (CRC verifie) : un autre peut suivre */
            unsigned char c = 0;
            if (!g->z.avail_in) { const size_t k = fread(g->in, 1, EX_BLOC, g->f); g->z.next_in = g->in; g->z.avail_in = (uInt)k; }
            if (g->z.avail_in) c = g->z.next_in[0];
            if (c != 0x1f) { g->fini = 1; break; }
            inflateReset(&g->z);
        } else if (r != Z_OK) { g->abime = 1; break; }
    }
    return (long long)(n - g->z.avail_out);
}
static long long ex_octal(const unsigned char *p, int n) {
    long long v = 0;
    if (p[0] & 0x80) {                                        /* base 256 (GNU, fichiers de plus de 8 Go) */
        v = p[0] & 0x3f;
        for (int i = 1; i < n && v < (1LL << 54); ++i) v = v << 8 | p[i];
        return v;
    }
    int i = 0;
    while (i < n && (p[i] == ' ' || p[i] == 0)) ++i;
    for (; i < n && p[i] >= '0' && p[i] <= '7' && v < (1LL << 60); ++i) v = v * 8 + (p[i] - '0');
    return v;
}
static long long ex_gz_sauter(ExGz *g, long long n, unsigned char *b) {
    while (n > 0) {
        const size_t m = n > EX_BLOC ? EX_BLOC : (size_t)n;
        if (ex_gz_lire(g, b, m) != (long long)m) return 0;
        n -= (long long)m;
    }
    return 1;
}
static int ex_tar(ExEtat *e, FILE *f, const char *dossier) {
    ExGz g; memset(&g, 0, sizeof g);
    g.f = f; g.in = e->zbuf;
    if (inflateInit2(&g.z, 15 + 16) != Z_OK) return 1;
    unsigned char h[512];
    char nom[1100], long_nom[1100] = "", c[1100];
    long long long_taille = -1;
    int r = 0, zeros = 0;
    const size_t debut = strlen(dossier);
    for (;;) {
        if (ex_gz_lire(&g, h, 512) != 512) { ex_dire(e, "archive coupee (en-tete)", dossier); r = 1; break; }
        int vide = 1;
        for (int i = 0; i < 512 && vide; ++i) vide = !h[i];
        if (vide) { if (++zeros == 2) break; continue; }      /* deux blocs nuls : la fin */
        zeros = 0;
        unsigned s = 0; int sg = 0;
        for (int i = 0; i < 512; ++i) { const unsigned char x = i >= 148 && i < 156 ? ' ' : h[i]; s += x; sg += (signed char)x; }
        const long long ck = ex_octal(h + 148, 8);
        if (ck != (long long)s && ck != (long long)sg) { ex_dire(e, "en-tete abime (somme)", dossier); r = 1; break; }
        long long taille = ex_octal(h + 124, 12);
        const long long date = ex_octal(h + 136, 12);
        const char type = (char)h[156];
        if (!memcmp(h + 257, "ustar", 5) && h[345]) snprintf(nom, sizeof nom, "%.155s/%.100s", (const char *)h + 345, (const char *)h);
        else snprintf(nom, sizeof nom, "%.100s", (const char *)h);
        if (long_nom[0]) { snprintf(nom, sizeof nom, "%s", long_nom); long_nom[0] = 0; }
        if (long_taille >= 0) { taille = long_taille; long_taille = -1; }
        const long long bourrage = (512 - taille % 512) % 512;
        if (type == 'x' || type == 'g' || type == 'L') {       /* pax (path=, size=) ou nom long GNU : pour l'entree suivante */
            if (taille > 65536) { ex_dire(e, "en-tete etendu trop grand", nom); r = 1; break; }
            unsigned char *x = malloc((size_t)taille + 1);
            if (!x || ex_gz_lire(&g, x, (size_t)taille) != taille || !ex_gz_sauter(&g, bourrage, e->buf)) { free(x); ex_dire(e, "archive coupee (en-tete etendu)", nom); r = 1; break; }
            x[taille] = 0;
            if (type == 'L') snprintf(long_nom, sizeof long_nom, "%s", (const char *)x);
            else if (type == 'x')
                for (size_t i = 0; i < (size_t)taille;) {          /* "<longueur> <cle>=<valeur>\n" */
                    char *fin_l = NULL; const long l = strtol((const char *)x + i, &fin_l, 10);
                    if (l <= 0 || i + (size_t)l > (size_t)taille || !fin_l || *fin_l != ' ') break;
                    char *cle = fin_l + 1, *eg = memchr(cle, '=', (size_t)((char *)x + i + l - cle));
                    if (eg) {
                        const size_t lv = (size_t)((char *)x + i + l - 1 - (eg + 1));
                        if (!strncmp(cle, "path=", 5) && lv < sizeof long_nom) { memcpy(long_nom, eg + 1, lv); long_nom[lv] = 0; }
                        else if (!strncmp(cle, "size=", 5)) long_taille = atoll(eg + 1);
                    }
                    i += (size_t)l;
                }
            free(x);
            continue;
        }
        if (!ex_chemin(dossier, nom, c, sizeof c)) { ex_dire(e, "nom refuse", nom); r = 3; break; }
        if (type == '5') {
            char d[1100]; snprintf(d, sizeof d, "%s%c.", c, EX_SEP);
            if (!ex_dossiers(e, d, debut)) { ex_dire(e, "dossier impossible a creer", c); r = 2; break; }
            if (!ex_gz_sauter(&g, taille + bourrage, e->buf)) { ex_dire(e, "archive coupee (dossier)", nom); r = 1; break; }
            continue;
        }
        if (type != '0' && type != 0 && type != '7') { ex_dire(e, "type d'entree refuse (lien ou special)", nom); r = 3; break; }
        if ((r = ex_fichier(e, c, debut, taille, date, ex_gz_lire, &g))) break;
        if (!ex_gz_sauter(&g, bourrage, e->buf)) { ex_dire(e, "archive coupee (bourrage)", nom); r = 1; break; }
    }
    if (!r) {                                                 /* le reste du flux : la fin du gzip et son CRC */
        while (!g.fini && !g.abime) ex_gz_lire(&g, e->buf, EX_BLOC);
        if (g.abime) { ex_dire(e, "fin du gzip abimee (CRC ou longueur)", dossier); r = 1; }
    }
    inflateEnd(&g.z);
    return r;
}
/* ---- .zip : repertoire central (zip64 compris), Deflate ou stocke, CRC-32 ---- */
#ifdef _WIN32
#define ex_seek _fseeki64
#define ex_tell _ftelli64
#else
#define ex_seek fseeko
#define ex_tell ftello
#endif
static unsigned ex_u16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned long long ex_u64(const unsigned char *p) { return (unsigned long long)le32(p) | (unsigned long long)le32(p + 4) << 32; }
typedef struct { FILE *f; z_stream z; unsigned char *in; long long reste_in; int methode, fin, abime; uLong crc; } ExZip;
static long long ex_zip_lire(void *ctx, unsigned char *b, size_t n) {
    ExZip *s = (ExZip *)ctx;
    size_t pris = 0;
    if (s->methode == 0) {
        if ((long long)n > s->reste_in) return 0;
        pris = fread(b, 1, n, s->f);
        s->reste_in -= (long long)pris;
    } else {
        if (s->fin || s->abime) return 0;
        s->z.next_out = b; s->z.avail_out = (uInt)n;
        while (s->z.avail_out) {
            if (!s->z.avail_in && s->reste_in > 0) {
                const size_t m = s->reste_in > EX_BLOC ? EX_BLOC : (size_t)s->reste_in;
                const size_t k = fread(s->in, 1, m, s->f);
                if (!k) { s->abime = 1; break; }
                s->reste_in -= (long long)k; s->z.next_in = s->in; s->z.avail_in = (uInt)k;
            }
            const int r = inflate(&s->z, Z_NO_FLUSH);
            if (r == Z_STREAM_END) { s->fin = 1; break; }
            if (r != Z_OK) { s->abime = 1; break; }
        }
        pris = n - s->z.avail_out;
    }
    s->crc = crc32(s->crc, b, (uInt)pris);
    return (long long)pris;
}
static long long ex_dos_date(unsigned d, unsigned t) {      /* heure locale, comme tar.exe */
    struct tm m; memset(&m, 0, sizeof m);
    m.tm_year = (int)((d >> 9) & 0x7f) + 80; m.tm_mon = (int)((d >> 5) & 0xf) - 1; m.tm_mday = (int)(d & 0x1f);
    m.tm_hour = (int)((t >> 11) & 0x1f); m.tm_min = (int)((t >> 5) & 0x3f); m.tm_sec = (int)(t & 0x1f) * 2; m.tm_isdst = -1;
    const time_t v = mktime(&m);
    return v == (time_t)-1 ? 0 : (long long)v;
}
static int ex_zip(ExEtat *e, FILE *f, const char *dossier) {
    if (ex_seek(f, 0, SEEK_END)) return 1;
    const long long z = ex_tell(f);
    const long long q = z < 65557 ? z : 65557;               /* la fin du zip : EOCD (22 octets) + commentaire (64 Ko au plus) */
    unsigned char *t = e->buf;
    if (q < 22 || ex_seek(f, z - q, SEEK_SET) || fread(t, 1, (size_t)q, f) != (size_t)q) { ex_dire(e, "zip trop court", dossier); return 1; }
    long long fin = -1;
    for (long long i = q - 22; i >= 0 && fin < 0; --i) if (le32(t + i) == 0x06054b50) fin = i;
    if (fin < 0) { ex_dire(e, "zip sans repertoire central", dossier); return 1; }
    unsigned long long n = ex_u16(t + fin + 10), cd_taille = le32(t + fin + 12), cd_pos = le32(t + fin + 16);
    if ((n == 0xffff || cd_pos == 0xffffffffu || cd_taille == 0xffffffffu) && fin >= 20 && le32(t + fin - 20) == 0x07064b50) {
        unsigned char z64[56];                                /* zip64 : le localisateur donne l'EOCD zip64 */
        const unsigned long long o = ex_u64(t + fin - 20 + 8);
        if (ex_seek(f, (long long)o, SEEK_SET) || fread(z64, 1, 56, f) != 56 || le32(z64) != 0x06064b50) { ex_dire(e, "zip64 abime", dossier); return 1; }
        n = ex_u64(z64 + 32); cd_taille = ex_u64(z64 + 40); cd_pos = ex_u64(z64 + 48);
    }
    if (cd_taille > (64ull << 20) || cd_pos + cd_taille > (unsigned long long)z) { ex_dire(e, "repertoire central hors du zip", dossier); return 1; }
    unsigned char *cd = malloc((size_t)cd_taille + 1);
    if (!cd || ex_seek(f, (long long)cd_pos, SEEK_SET) || fread(cd, 1, (size_t)cd_taille, f) != (size_t)cd_taille) { free(cd); ex_dire(e, "repertoire central illisible", dossier); return 1; }
    const size_t debut = strlen(dossier);
    int r = 0;
    size_t i = 0;
    for (unsigned long long k = 0; k < n && !r; ++k) {
        if (i + 46 > cd_taille || le32(cd + i) != 0x02014b50) { ex_dire(e, "repertoire central abime", dossier); r = 1; break; }
        const unsigned drap = ex_u16(cd + i + 8), meth = ex_u16(cd + i + 10), heure = ex_u16(cd + i + 12), jour = ex_u16(cd + i + 14);
        const uLong crc = le32(cd + i + 16);
        unsigned long long ct = le32(cd + i + 20), ut = le32(cd + i + 24), lh = le32(cd + i + 42);
        const unsigned ln = ex_u16(cd + i + 28), lx = ex_u16(cd + i + 30), lc = ex_u16(cd + i + 32);
        if (i + 46 + ln + lx + lc > cd_taille || ln >= 1000) { ex_dire(e, "repertoire central abime", dossier); r = 1; break; }
        char nom[1001]; memcpy(nom, cd + i + 46, ln); nom[ln] = 0;
        for (size_t x = i + 46 + ln; x + 4 <= i + 46 + ln + lx;) {    /* zip64 : les champs a 0xffffffff, dans l'ordre */
            const unsigned id = ex_u16(cd + x), lz = ex_u16(cd + x + 2);
            if (x + 4 + lz > i + 46 + ln + lx) break;
            if (id == 1) {
                size_t y = x + 4;
                if (ut == 0xffffffffu && y + 8 <= x + 4 + lz) { ut = ex_u64(cd + y); y += 8; }
                if (ct == 0xffffffffu && y + 8 <= x + 4 + lz) { ct = ex_u64(cd + y); y += 8; }
                if (lh == 0xffffffffu && y + 8 <= x + 4 + lz) { lh = ex_u64(cd + y); }
            }
            x += 4 + lz;
        }
        i += 46 + ln + lx + lc;
        char c[1100];
        if (!ex_chemin(dossier, nom, c, sizeof c)) { ex_dire(e, "nom refuse", nom); r = 3; break; }
        if (ln && (nom[ln - 1] == '/' || nom[ln - 1] == '\\')) {      /* un dossier */
            char d[1100]; snprintf(d, sizeof d, "%s%c.", c, EX_SEP);
            if (!ex_dossiers(e, d, debut)) { ex_dire(e, "dossier impossible a creer", c); r = 2; }
            continue;
        }
        if (drap & 1) { ex_dire(e, "entree chiffree refusee", nom); r = 3; break; }
        if (meth != 0 && meth != 8) { ex_dire(e, "methode de compression inconnue", nom); r = 3; break; }
        unsigned char l[30];
        if (ex_seek(f, (long long)lh, SEEK_SET) || fread(l, 1, 30, f) != 30 || le32(l) != 0x04034b50 ||
            ex_seek(f, (long long)lh + 30 + ex_u16(l + 26) + ex_u16(l + 28), SEEK_SET) || lh + 30 + ct > (unsigned long long)z) {
            ex_dire(e, "en-tete local abime", nom); r = 1; break;
        }
        ExZip s; memset(&s, 0, sizeof s);
        s.f = f; s.in = e->zbuf; s.reste_in = (long long)ct; s.methode = (int)meth; s.crc = crc32(0, NULL, 0);
        if (meth == 8 && inflateInit2(&s.z, -15) != Z_OK) { r = 1; break; }
        r = ex_fichier(e, c, debut, (long long)ut, ex_dos_date(jour, heure), ex_zip_lire, &s);
        if (meth == 8) inflateEnd(&s.z);
        if (!r && s.crc != crc) { ex_dire(e, "CRC faux", nom); r = 1; }
    }
    free(cd);
    return r;
}
static int extraire(const char *archive, const char *dossier) {
    char sortie[800];
    snprintf(sortie, sizeof sortie, "%sdonnees%ctar_sortie.txt", base_dir, EX_SEP);
    ExEtat e; memset(&e, 0, sizeof e);
    e.journal = fopen(sortie, "wb");
    e.buf = malloc(EX_BLOC); e.zbuf = malloc(EX_BLOC);
    int r = 1;
    FILE *f = ex_fopen(archive, "rb");
    unsigned char m[4] = {0};
    char d[1100];
    snprintf(d, sizeof d, "%s%c.", dossier, EX_SEP);          /* la destination et ses parents, comme mkdir -p */
    if (!e.buf || !e.zbuf) ex_dire(&e, "memoire insuffisante", archive);
    else if (!f || fread(m, 1, 4, f) != 4) ex_dire(&e, "archive illisible", archive);
    else if (!ex_dossiers(&e, d, 0)) { ex_dire(&e, "dossier impossible a creer", dossier); r = 2; }
    else if (m[0] == 0x1f && m[1] == 0x8b) { rewind(f); r = ex_tar(&e, f, dossier); }
    else if (le32(m) == 0x04034b50 || le32(m) == 0x06054b50) r = ex_zip(&e, f, dossier);
    else ex_dire(&e, "format inconnu (ni .tar.gz ni .zip)", archive);
    if (f) fclose(f);
    if (e.journal) {
        fprintf(e.journal, "extraction interne %s : %lld fichiers, %lld octets, code %d\n", r ? "arretee" : "finie", e.fichiers, e.octets, r);
        fclose(e.journal);
    }
    free(e.buf); free(e.zbuf);
    ri_tar_code = r;
    return r == 0;
}
static DWORD WINAPI telecharger(LPVOID x) {
    (void)x;
    char d[700], tmp[700], out[700], fait[700], p[900], m[900], sha[65];
    snprintf(d, sizeof d, "%sdonnees", base_dir);
    snprintf(tmp, sizeof tmp, "%s\\tmp", d);
    snprintf(out, sizeof out, "%s\\u3online", d);
    snprintf(fait, sizeof fait, "%s\\fait", d);
    CreateDirectoryA(d, NULL); CreateDirectoryA(tmp, NULL); CreateDirectoryA(out, NULL); CreateDirectoryA(fait, NULL);
    dl_fait = 0;
    ri_debut = GetTickCount64(); ri_tar_code = -1; ri_morceau = -1; ri_etape = "telechargement";   /* RAPPORT-INSTALL */
    for (int i = 0; i <= dl_nt; ++i) {
        if (dl_mode_neuf && i == dl_fin_neuf)          /* PAQUET-NEUF : le paquet neuf est en place = les neuf_k premiers parts */
            for (int j = 0; j < neuf_k; ++j) {
                snprintf(m, sizeof m, "%s\\%s.ok", fait, dl_parts[j].nom);
                FILE *f = fopen(m, "wb"); if (f) fclose(f);
            }
        if (i == dl_nt) break;
        const Morceau *k = &dl_travail[i];
        snprintf(m, sizeof m, "%s\\%s.ok", fait, k->nom);
        if (GetFileAttributesA(m) != INVALID_FILE_ATTRIBUTES) { InterlockedAdd64(&dl_fait, k->taille); continue; }
        ri_morceau = i; ri_etape = "telechargement"; ri_tar_code = -1;
        snprintf(p, sizeof p, "%s\\%s", tmp, k->nom);
        snprintf(dl_msg, sizeof dl_msg, tr("Morceau %d sur %d"), i + 1, dl_nt);
        const LONG64 avant = dl_fait;
        if (taille_fichier(p) != k->taille || !sha256_fichier(p, sha) || strcmp(sha, k->sha)) {
            int bon = 0;                                       /* les adresses dans l'ordre : stockage, puis le VPS */
            for (int s = 0; s < dl_nurls && !bon; ++s) {
                char adr[700];
                snprintf(adr, sizeof adr, "%s%s", dl_urls[s], k->nom);
                dl_fait = avant;
                ri_etape = "telechargement";
                snprintf(dl_msg, sizeof dl_msg, tr("Morceau %d sur %d"), i + 1, dl_nt);
                if (url_get(adr, p)) {
                    ri_etape = "verification";
                    snprintf(dl_msg, sizeof dl_msg, tr("Vérification du morceau %d sur %d"), i + 1, dl_nt);
                    bon = taille_fichier(p) == k->taille && sha256_fichier(p, sha) && !strcmp(sha, k->sha);
                    if (!bon) snprintf(dl_msg, sizeof dl_msg, tr("Le morceau %d est abîmé : cliquez sur Jouer pour réessayer."), i + 1);
                }
                if (!bon) DeleteFileA(p);
            }
            if (!bon) { rapport_installation(ri_etape); dl_etat = 3; return 0; }   /* RAPPORT-INSTALL avant l'etat 3 */
        }
        dl_fait = avant + k->taille;
        ri_etape = "installation";
        snprintf(dl_msg, sizeof dl_msg, tr("Installation du morceau %d sur %d"), i + 1, dl_nt);
        if (!extraire(p, out)) {
            snprintf(dl_msg, sizeof dl_msg, tr("Impossible d'extraire le morceau %d (place disque ?)."), i + 1);
            rapport_installation("installation");                                   /* RAPPORT-INSTALL */
            dl_etat = 3;
            return 0;
        }
        FILE *f = fopen(m, "wb"); if (f) fclose(f);
        DeleteFileA(p);
    }
    snprintf(p, sizeof p, "%s\\VERSION", out);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(dl_version, f); fclose(f); }
    RemoveDirectoryA(tmp);
    dl_etat = 2;
    return 0;
}
static void telechargement_demarrer(void) {
    if (dl_etat == 1 || !liste_lire()) return;
    dl_quoi = 0;
    dl_etat = 1; dl_msg[0] = 0;
    HANDLE h = CreateThread(NULL, 0, telecharger, NULL, 0, NULL);
    if (h) CloseHandle(h); else dl_etat = 3;
}
/* ---- pieces PC : les armes et personnages ajoutes, avant le jeu (12 nov. 2026) ----
 * Le moteur les prend sur le VPS a « Jouer en ligne » (PIECES-PC-1 : pc_fetch de runtime_u3mp_net18.h), derriere
 * « Connecting... », sans barre : 72 Mo, une demi-minute a la 1re partie. Le lanceur fait le meme travail juste avant de
 * lancer le jeu, avec sa barre : memes adresses (u3port/pc/ sur le serveur, port 80), memes fichiers (dans
 * <moteur>\analysis\uncharted-user\download0\CUSA02320\u3port), memes controles (HMAC, taille donnee par pieces.txt) et
 * memes dates (Last-Modified). Le jeu les trouve alors a jour et ne telecharge plus rien.
 * Les cles sont celles du moteur, lues au meme endroit de la 1.02 du joueur (big3-ps4_Shipping.elf de la mise a jour),
 * apres les memes controles du code (pd_keys_from_image) : rien n'est embarque dans le lanceur.
 * Un echec ne bloque rien : le jeu se lance et fait comme avant. Une fois par ouverture du lanceur ; le resultat est note
 * dans donnees\pieces.txt. */
#define PC_FICHES_URL "u3port/pc/fiches.psarc.crypt"
#define PC_PAK_URL    "u3port/pc/actor33/%s.pak.psarc.crypt"
#define PC_PAK_DIR    "app0\\u3data\\build\\main\\actor33\\ps4"
#define PC_BNK_URL    "u3port/pc/sound1/%s.bnk.psarc.crypt"
#define PC_BNK_DIR    "app0\\u3data\\build\\main\\sound1\\banks\\ps4"
#define PC_MAX        32
static int jeu_ouvert(void);
static int pieces_faites;              /* 1 : deja fait (ou pas possible) depuis l'ouverture du lanceur */
static int pieces_ok;                  /* le dernier passage a tout trouve ou pose (essais --pieces) */
typedef struct { u32 p[18]; u32 s[4][256]; } Blowfish;
static Blowfish pc_bf;
static u8 pc_hmac[64];
static u64 le64(const u8 *p) { return (u64)le32(p) | (u64)le32(p + 4) << 32; }
static void put_be32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 bf_f(const Blowfish *b, u32 x) {
    return ((b->s[0][x >> 24] + b->s[1][x >> 16 & 0xff]) ^ b->s[2][x >> 8 & 0xff]) + b->s[3][x & 0xff];
}
static void bf_chiffrer(const Blowfish *b, u32 *l, u32 *r) {     /* pd_bf_encrypt */
    u32 xl = *l, xr = *r;
    for (int i = 0; i < 16; ++i) { xl ^= b->p[i]; xr ^= bf_f(b, xl); const u32 t = xl; xl = xr; xr = t; }
    *l = xr ^ b->p[17]; *r = xl ^ b->p[16];
}
static void bf_dechiffrer(const Blowfish *b, u32 *l, u32 *r) {   /* pd_bf_decrypt */
    u32 xl = *l, xr = *r;
    for (int i = 17; i > 1; --i) { xl ^= b->p[i]; xr ^= bf_f(b, xl); const u32 t = xl; xl = xr; xr = t; }
    *l = xr ^ b->p[0]; *r = xl ^ b->p[1];
}
/* va (adresse de la 1.02) -> ses n octets dans le SELF du jeu (segments en clair, comme prepare.py parse_self), ou NULL */
static const u8 *self_va(const u8 *d, size_t z, u32 nseg, size_t ph0, u32 nph, u64 va, u64 n) {
    for (u32 i = 0; i < nseg; ++i) {
        const u8 *e = d + 32 + (size_t)i * 32;
        const u64 fl = le64(e), off = le64(e + 8), sz = le64(e + 16), mem = le64(e + 24);
        const u32 k = (u32)(fl >> 20) & 4095;
        if (!(fl & 0x800) || (fl & 10) || k >= nph) continue;
        const u8 *ph = d + ph0 + (size_t)k * 56;
        const u64 pva = le64(ph + 16), pfs = le64(ph + 32);
        if (le32(ph) != 1 || sz != pfs || sz != mem || off + pfs > z) continue;
        if (va >= pva && va + n <= pva + pfs) return d + off + (va - pva);
    }
    return NULL;
}
/* Les cles du moteur (pd_keys_from_image) dans la 1.02 du joueur : 1, ou 0 avec pourquoi. */
/* MAJ-DOSSIER (23 nov. 2026) : le dossier est donne (la 1.02, ou le jeu qui la contient deja), et cles = 0 s'arrete au
 * controle du code (code_102 : le choix d'un dossier de mise a jour). Avant : toujours maj, et rien pour un jeu fusionne. */
static int pc_cles_de(const char *dir, int cles, char *why, size_t nw) {
    static const struct { u32 at, n; u8 code[16]; } refs[] = {
        {0xdf435c, 12, {0x48, 0x8d, 0x35, 0x22, 0x0d, 0x69, 0x00, 0xba, 0x14, 0x00, 0x00, 0x00}},
        {0xdf43e1, 16, {0x48, 0x8d, 0x3d, 0xb2, 0x0c, 0x69, 0x00, 0x4c, 0x8d, 0x45, 0xb0, 0xbe, 0x40, 0x00, 0x00, 0x00}},
        {0xf46f0b, 7, {0x48, 0x8d, 0x35, 0x2e, 0x20, 0x46, 0x00}},
        {0xf46f67, 12, {0x48, 0x8d, 0x35, 0xd2, 0x2f, 0x46, 0x00, 0xb9, 0x12, 0x00, 0x00, 0x00}},
        {0x1188e2e, 7, {0x48, 0x8d, 0x15, 0x2d, 0x0c, 0x32, 0x00}},
    };
    char p[700];
    size_t z = 0;
    if (!dir || !dir[0]) { snprintf(why, nw, "mise a jour 1.02 introuvable"); return 0; }
    snprintf(p, sizeof p, "%s\\big3-ps4_Shipping.elf", dir);
    u8 *d = file_read(p, &z);
    int ok = 0;
    if (!d || z < 128 || memcmp(d, "\x4f\x15\x3d\x1d", 4)) { snprintf(why, nw, "%s : pas un SELF lisible", p); goto fin; }
    const u32 nseg = d[24] | d[25] << 8;
    const size_t base = 32 + (size_t)nseg * 32;
    if (base + 64 > z || memcmp(d + base, "\x7f" "ELF\x02\x01\x01", 7) || (d[base + 18] | d[base + 19] << 8) != 62 ||
        (d[base + 0x36] | d[base + 0x37] << 8) != 56) { snprintf(why, nw, "%s : en-tete ELF inattendu", p); goto fin; }
    const u32 nph = d[base + 0x38] | d[base + 0x39] << 8;
    const size_t ph0 = base + (size_t)le64(d + base + 0x20);
    if (!nph || ph0 + (size_t)nph * 56 > z) { snprintf(why, nw, "%s : en-tetes de segments", p); goto fin; }
    for (size_t i = 0; i < sizeof refs / sizeof refs[0]; ++i) {
        const u8 *c = self_va(d, z, nseg, ph0, nph, refs[i].at, refs[i].n);
        if (!c || memcmp(c, refs[i].code, refs[i].n)) { snprintf(why, nw, "le code de la 1.02 differe en %#x", (unsigned)refs[i].at); goto fin; }
    }
    if (!cles) { ok = 1; goto fin; }                /* MAJ-DOSSIER : code_102, le code suffit */
    const u8 *bk =self_va(d, z, nseg, ph0, nph, 0x1485085, 21), *hk = self_va(d, z, nseg, ph0, nph, 0x148509a, 65);
    const u8 *sb = self_va(d, z, nseg, ph0, nph, 0x13a8f40, 4096), *pa = self_va(d, z, nseg, ph0, nph, 0x13a9f40, 72);
    if (!bk || !hk || !sb || !pa || memchr(bk, 0, 21) != bk + 20 || memchr(hk, 0, 65) != hk + 64) {
        snprintf(why, nw, "les cles de la 1.02 sont introuvables");
        goto fin;
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 256; ++j) pc_bf.s[i][j] = le32(sb + 4 * (256 * i + j));
    u32 k = 0;
    for (int i = 0; i < 18; ++i) {
        u32 w = 0;
        for (int b = 0; b < 4; ++b) { w = w << 8 | bk[k]; if (++k == 20) k = 0; }
        pc_bf.p[i] = le32(pa + 4 * i) ^ w;
    }
    u32 l = 0, r = 0;
    for (int i = 0; i < 18; i += 2) { bf_chiffrer(&pc_bf, &l, &r); pc_bf.p[i] = l; pc_bf.p[i + 1] = r; }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 256; j += 2) { bf_chiffrer(&pc_bf, &l, &r); pc_bf.s[i][j] = l; pc_bf.s[i][j + 1] = r; }
    memcpy(pc_hmac, hk, 64);
    ok = 1;
fin:
    free(d);
    return ok;
}
static int code_102(const char *dir, char *why, size_t nw) { return pc_cles_de(dir, 0, why, nw); }
/* MAJ-CHERCHE (24 nov. 2026) : le code entier de big3 (segment 0, 0x16488f0 octets), par son empreinte. L'en-tete du SELF
 * n'y est pas : il change selon l'outil d'extraction. Reference : D:\\Nathan Drake PS4 Collection\\CUSA02320-patch-. */
static int code_102_origine(const char *dir) {
    static const u8 attendu[32] = {0xfe, 0xf7, 0x75, 0x22, 0x6b, 0x8a, 0x9f, 0x57, 0x1e, 0x82, 0x8f, 0xee, 0xdc, 0x02, 0xea, 0x2e, 0x06, 0x60, 0xd3, 0xc6, 0xe2, 0xc8, 0x7d, 0xe8, 0xd6, 0xec, 0x4b, 0xa0, 0x84, 0xf1, 0x6f, 0x01};
    char p[700]; size_t z = 0; int ok = 0;
    snprintf(p, sizeof p, "%s\\big3-ps4_Shipping.elf", dir);
    u8 *d = file_read(p, &z), o[32];
    if (!d || z < 128) { free(d); return 0; }
    const u32 nseg = d[24] | d[25] << 8;
    const size_t base = 32 + (size_t)nseg * 32;
    if (base + 64 <= z) {
        const u32 nph = d[base + 0x38] | d[base + 0x39] << 8;
        const size_t ph0 = base + (size_t)le64(d + base + 0x20);
        const u8 *c = nph && ph0 + (size_t)nph * 56 <= z ? self_va(d, z, nseg, ph0, nph, 0, 0x16488f0) : NULL;
        BCRYPT_ALG_HANDLE alg; BCRYPT_HASH_HANDLE h = NULL;
        if (c && !BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)) {   /* pas BCryptHash : Windows 10 et plus seulement */
            ok = !BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) && !BCryptHashData(h, (PUCHAR)c, 0x16488f0, 0) &&
                 !BCryptFinishHash(h, o, 32, 0) && !memcmp(o, attendu, 32);
            if (h) BCryptDestroyHash(h);
            BCryptCloseAlgorithmProvider(alg, 0);
        }
    }
    free(d);
    return ok;
}
/* les cles : dans la 1.02 trouvee, ou dans le jeu quand il la contient deja (MAJ-DOSSIER) */
static int pc_cles(char *why, size_t nw) { return pc_cles_de(maj[0] ? maj : maj_etat == ME_DANS_JEU ? jeu : "", 1, why, nw); }
static int hmac_sha1(const u8 *k, ULONG nk, const u8 *p, size_t n, u8 out[20]) {
    BCRYPT_ALG_HANDLE alg;
    BCRYPT_HASH_HANDLE h;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG)) return 0;
    int ok = !BCryptCreateHash(alg, &h, NULL, 0, (PUCHAR)k, nk, 0);
    if (ok) { ok = !BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0) && !BCryptFinishHash(h, out, 20, 0); BCryptDestroyHash(h); }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
/* [u32 BE taille][HMAC-SHA1 20][blocs Blowfish] -> les octets clairs (malloc), comme pc_decrypt : 1 bon, 0 HMAC faux,
 * -1 malforme */
static int pc_dechiffrer(const u8 *c, size_t n, u8 **clair, size_t *taille) {
    *clair = NULL; *taille = 0;
    if (n < 24 || (n - 24) % 8) return -1;
    const u32 s = be32(c);
    if (s > n - 24) return -1;
    u8 *p = malloc(n - 24 + 1), mac[20];
    if (!p) return -1;
    memcpy(p, c + 24, n - 24);
    for (size_t i = 0; i < (n - 24) / 8; ++i) {
        u32 l = be32(p + 8 * i), r = be32(p + 8 * i + 4);
        bf_dechiffrer(&pc_bf, &l, &r);
        put_be32(p + 8 * i, l); put_be32(p + 8 * i + 4, r);
    }
    if (!hmac_sha1(pc_hmac, 64, p, n - 24, mac) || memcmp(mac, c + 4, 20)) { free(p); return 0; }
    *clair = p; *taille = s;
    return 1;
}
/* Un PSARC en memoire (blocs zlib), comme n18_psarc_read / n18_psarc_extract : l'entree nommee want. 1, ou 0. */
static int pc_psarc_lire(const u8 *a, size_t n, u32 entree, u8 **out, size_t *taille) {
    const u32 toc = be32(a + 12), es = be32(a + 16), cnt = be32(a + 20), bloc = be32(a + 24);
    const u8 *e = a + 32 + (size_t)entree * es;
    const u32 premier = be32(e + 16);
    const u64 lg = be40(e + 20), off = be40(e + 25);
    const u32 zb = bloc <= 0x10000 ? 2 : bloc <= 0x1000000 ? 3 : 4;
    const u8 *zs = a + 32 + (size_t)cnt * es;
    const u32 nzs = (toc - (32 + cnt * es)) / zb;
    if (!bloc || lg > (256u << 20) || off > n) return 0;
    u8 *o = malloc((size_t)lg + 1);
    if (!o) return 0;
    u64 at = off, fait = 0;
    for (u32 b = premier; fait < lg; ++b) {
        if (b >= nzs) { free(o); return 0; }
        u32 z = 0;
        for (u32 k = 0; k < zb; ++k) z = z << 8 | zs[(size_t)b * zb + k];
        const u64 veut = lg - fait < bloc ? lg - fait : bloc;
        if (!z) z = (u32)veut;                                     /* 0 : le bloc tel quel, de toute sa taille */
        if (at + z > n) { free(o); return 0; }
        uLongf eu = 0;
        if (z < veut || (z >= 2 && a[at] == 0x78 && (a[at] * 256u + a[at + 1]) % 31 == 0)) {
            eu = (uLongf)veut;
            if (uncompress(o + fait, &eu, a + at, z) != Z_OK) eu = 0;
        }
        if (eu != veut) {                                          /* pas du zlib : le bloc tel quel */
            if (z != veut) { free(o); return 0; }
            memcpy(o + fait, a + at, (size_t)veut);
        }
        at += z; fait += veut;
    }
    *out = o; *taille = (size_t)lg;
    return 1;
}
static int pc_psarc_extraire(const u8 *a, size_t n, const char *want, u8 **out, size_t *taille) {
    if (n < 32 || memcmp(a, "PSAR", 4) || memcmp(a + 8, "zlib", 4)) return 0;
    const u32 toc = be32(a + 12), es = be32(a + 16), cnt = be32(a + 20);
    if (es < 30 || !cnt || toc > n || 32 + (u64)cnt * es > toc) return 0;
    u8 *man = NULL;
    size_t nman = 0;
    if (!pc_psarc_lire(a, n, 0, &man, &nman)) return 0;
    u32 index = 1;
    int trouve = 0;
    for (size_t i = 0; i < nman && !trouve;) {                    /* le manifeste : les noms des entrees 1.., un par ligne */
        size_t j = i;
        while (j < nman && man[j] != '\n' && man[j] != '\r') ++j;
        const char *nom = (const char *)man + i;
        size_t lg = j - i;
        while (lg && (*nom == '/' || *nom == '\\')) { ++nom; --lg; }
        if (lg == strlen(want) && !_strnicmp(nom, want, lg)) trouve = 1;
        else ++index;
        i = j;
        while (i < nman && (man[i] == '\n' || man[i] == '\r')) ++i;
    }
    free(man);
    return trouve && index < cnt && pc_psarc_lire(a, n, index, out, taille);
}
/* "Thu, 29 Oct 2026 17:08:46 GMT" -> secondes depuis 1970 (n18_http_date) ; -1 illisible */
static long long http_date(const char *v) {
    static const char mois[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char m[4] = {0};
    unsigned j, a, hh, mm, ss;
    while (*v == ' ') ++v;
    if (sscanf(v, "%*3s, %u %3s %u %u:%u:%u", &j, m, &a, &hh, &mm, &ss) != 6) return -1;
    const char *k = strstr(mois, m);
    if (!k || !*m) return -1;
    SYSTEMTIME st; memset(&st, 0, sizeof st);
    st.wYear = (WORD)a; st.wMonth = (WORD)((k - mois) / 3 + 1); st.wDay = (WORD)j;
    st.wHour = (WORD)hh; st.wMinute = (WORD)mm; st.wSecond = (WORD)ss;
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return -1;
    return (long long)(((u64)ft.dwHighDateTime << 32 | ft.dwLowDateTime) / 10000000ull) - 11644473600ll;
}
static long long fichier_date(const char *p) {                    /* n18_file_time : -1 sans le fichier */
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return -1;
    return (long long)(((u64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) / 10000000ull) - 11644473600ll;
}
/* le fichier ecrit en <p>.dl puis renomme (comme le moteur), puis date de t (n18_set_file_time) si t >= 0 */
static int ecrire_date(const char *p, const u8 *d, size_t n, long long t) {
    char dl[800], q[800];
    snprintf(q, sizeof q, "%s", p);
    for (char *c = q + 3; *c; ++c)                                 /* les dossiers, un par un (n18_mkdirs) */
        if (*c == '\\' || *c == '/') { const char k = *c; *c = 0; CreateDirectoryA(q, NULL); *c = k; }
    snprintf(dl, sizeof dl, "%s.dl", p);
    FILE *f = fopen(dl, "wb");
    if (!f) return 0;
    const size_t w = n ? fwrite(d, 1, n, f) : 0;
    if (fclose(f) || w != n || !MoveFileExA(dl, p, MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(dl); return 0; }
    if (t >= 0) {
        const u64 v = (u64)(t + 11644473600ll) * 10000000ull;
        FILETIME ft = {(DWORD)v, (DWORD)(v >> 32)};
        HANDLE h = CreateFileA(p, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) { SetFileTime(h, NULL, &ft, &ft); CloseHandle(h); }
    }
    return 1;
}
/* Un GET sur le serveur (port 80, comme le moteur) : corps 0 = les en-tetes seulement (date, taille), comme le GET de
 * date du moteur ; 1 = le corps en memoire, dl_fait avance. 1 sur un 200, 0 sinon (pourquoi). */
static int pc_get(const char *chemin, int corps, long long *lm, long long *taille, u8 **data, char *why, size_t nw) {
    wchar_t w[400], hote[128];
    *lm = -1; *taille = -1;
    if (data) *data = NULL;
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, hote, 128);
    wchar_t *x = w; *x++ = L'/';
    MultiByteToWideChar(CP_UTF8, 0, chemin, -1, x, 399);
    int ok = 0;
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 15000, 30000);
    HINTERNET c = s ? WinHttpConnect(s, hote, 80, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", w, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    if (r && WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        wchar_t v[128]; char a[128];
        sz = sizeof v;
        if (WinHttpQueryHeaders(r, WINHTTP_QUERY_LAST_MODIFIED, NULL, v, &sz, NULL)) {
            WideCharToMultiByte(CP_ACP, 0, v, -1, a, sizeof a, NULL, NULL);
            *lm = http_date(a);
        }
        sz = sizeof v;
        if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, NULL, v, &sz, NULL)) *taille = _wtoi64(v);
        if (code != 200) snprintf(why, nw, "/%s : code %lu", chemin, (unsigned long)code);
        else if (!corps) ok = 1;
        else if (*taille > (64 << 20)) snprintf(why, nw, "/%s : plus de 64 Mo", chemin);
        else {
            size_t cap = *taille > 0 ? (size_t)*taille : (size_t)1 << 20, n = 0;
            u8 *b = malloc(cap + 1);
            ok = b != NULL;
            while (ok) {
                if (n == cap) {
                    u8 *nb = cap < ((size_t)64 << 20) ? realloc(b, cap * 2 + 1) : NULL;
                    if (!nb) { ok = 0; snprintf(why, nw, "/%s : trop gros", chemin); break; }
                    b = nb; cap *= 2;
                }
                DWORD lu = 0;
                if (!WinHttpReadData(r, b + n, (DWORD)(cap - n), &lu)) { ok = 0; snprintf(why, nw, "/%s : lecture coupee", chemin); break; }
                if (!lu) break;
                n += lu;
                InterlockedAdd64(&dl_fait, lu);
            }
            if (ok && *taille >= 0 && (long long)n != *taille) { ok = 0; snprintf(why, nw, "/%s : %zu octets sur %lld", chemin, n, *taille); }
            if (ok) { *data = b; *taille = (long long)n; } else free(b);
        }
    } else snprintf(why, nw, "/%s : %s injoignable (%lu)", chemin, serveur, (unsigned long)GetLastError());
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}
static int pc_nom_ok(const char *s) {                              /* pc_name_ok */
    if (!*s) return 0;
    for (; *s; ++s) if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')) return 0;
    return 1;
}
typedef struct { char nom[64]; u64 taille; int bnk; long long lm, octets; } Piece;   /* octets < 0 : deja a jour */
static DWORD WINAPI pieces_fil(LPVOID x) {
    (void)x;
    static Piece ps[PC_MAX];
    char why[300] = "", u3port[760], fiches[800], fic[900], url[200], interne[80];
    u8 *corps = NULL, *clair = NULL, *liste = NULL, *pk = NULL;
    size_t nc = 0, ncl = 0, nl = 0, npk = 0;
    int np = 0, a_jour = 0, recues = 0, a_prendre = 0;
    long long lm, cl, octets = 0;
    LARGE_INTEGER f0, t0, t1;
    QueryPerformanceFrequency(&f0); QueryPerformanceCounter(&t0);
    pieces_ok = 0;
    dl_total = 0; dl_fait = 0;
    snprintf(dl_msg, sizeof dl_msg, "%s", tr("Vérification des ajouts"));
    snprintf(u3port, sizeof u3port, "%s\\analysis\\uncharted-user\\download0\\CUSA02320\\u3port", dossier_moteur());
    snprintf(fiches, sizeof fiches, "%s\\fiches.psarc.crypt", u3port);
    if (!pc_cles(why, sizeof why)) goto fin;
    /* les fiches : gardees chiffrees, datees du serveur ; reprises quand la date change */
    if (!pc_get(PC_FICHES_URL, 0, &lm, &cl, NULL, why, sizeof why)) goto fin;
    if (lm < 0 || fichier_date(fiches) != lm) {
        const long long date = lm;
        if (!pc_get(PC_FICHES_URL, 1, &lm, &cl, &corps, why, sizeof why)) goto fin;
        if (lm < 0) lm = date;
        if (!ecrire_date(fiches, corps, (size_t)cl, lm)) { snprintf(why, sizeof why, "impossible d'ecrire %s", fiches); goto fin; }
        octets += cl;
        free(corps); corps = NULL;
    }
    corps = file_read(fiches, &nc);
    if (!corps) { snprintf(why, sizeof why, "%s illisible", fiches); goto fin; }
    const int h = pc_dechiffrer(corps, nc, &clair, &ncl);
    free(corps); corps = NULL;
    if (h != 1) { DeleteFileA(fiches); snprintf(why, sizeof why, "fiches : %s (effacees)", h ? "mal formees" : "HMAC faux"); goto fin; }
    if (!pc_psarc_extraire(clair, ncl, "pieces.txt", &liste, &nl)) { snprintf(why, sizeof why, "fiches : pas de pieces.txt"); goto fin; }
    free(clair); clair = NULL;
    liste[nl] = 0;
    int ligne = 0;
    for (char *s = (char *)liste; s && *s;) {                      /* "pak|bnk <nom> <taille>", '#' : rien */
        char *e = strchr(s, '\n');
        if (e) *e = 0;
        ++ligne;
        while (*s == ' ' || *s == '\t') ++s;
        char *fn = s + strlen(s);
        while (fn > s && (fn[-1] == '\r' || fn[-1] == ' ' || fn[-1] == '\t')) *--fn = 0;
        if (*s && *s != '#') {
            char nm[80], sorte[8];
            unsigned long long t = 0;
            if (np == PC_MAX || sscanf(s, "%7s %79s %llu", sorte, nm, &t) != 3 || (strcmp(sorte, "pak") && strcmp(sorte, "bnk")) ||
                strlen(nm) >= sizeof ps[0].nom || !pc_nom_ok(nm) || !t) {
                snprintf(why, sizeof why, "pieces.txt ligne %d illisible", ligne);
                goto fin;
            }
            snprintf(ps[np].nom, sizeof ps[np].nom, "%s", nm);
            ps[np].bnk = sorte[0] == 'b';
            ps[np++].taille = t;
        }
        s = e ? e + 1 : NULL;
    }
    /* les dates : ce qui manque (taille de la fiche et date du serveur, comme le moteur) */
    for (int i = 0; i < np; ++i) {
        snprintf(fic, sizeof fic, "%s\\%s\\%s.%s", u3port, ps[i].bnk ? PC_BNK_DIR : PC_PAK_DIR, ps[i].nom, ps[i].bnk ? "bnk" : "pak");
        snprintf(url, sizeof url, ps[i].bnk ? PC_BNK_URL : PC_PAK_URL, ps[i].nom);
        const long long a = taille_fichier(fic) == (long long)ps[i].taille ? fichier_date(fic) : -1;
        if (!pc_get(url, 0, &lm, &cl, NULL, why, sizeof why)) goto fin;
        ps[i].lm = lm;
        if (lm >= 0 && a == lm) { ps[i].octets = -1; ++a_jour; continue; }
        ps[i].octets = cl > 0 ? cl : 0;
        dl_total += ps[i].octets;
        ++a_prendre;
    }
    /* les pieces qui manquent : recues, dechiffrees (HMAC), sorties de leur PSARC, de la taille de la fiche, datees */
    for (int i = 0; i < np; ++i) {
        if (ps[i].octets < 0) continue;
        snprintf(dl_msg, sizeof dl_msg, tr("Pièce %d sur %d"), recues + 1, a_prendre);
        snprintf(fic, sizeof fic, "%s\\%s\\%s.%s", u3port, ps[i].bnk ? PC_BNK_DIR : PC_PAK_DIR, ps[i].nom, ps[i].bnk ? "bnk" : "pak");
        snprintf(url, sizeof url, ps[i].bnk ? PC_BNK_URL : PC_PAK_URL, ps[i].nom);
        snprintf(interne, sizeof interne, "%s.%s", ps[i].nom, ps[i].bnk ? "bnk" : "pak");
        const LONG64 avant = dl_fait;
        if (!pc_get(url, 1, &lm, &cl, &corps, why, sizeof why)) goto fin;
        if (lm < 0) lm = ps[i].lm;
        const int hk = pc_dechiffrer(corps, (size_t)cl, &clair, &ncl);
        free(corps); corps = NULL;
        if (hk != 1) { snprintf(why, sizeof why, "%s : %s", url, hk ? "mal forme" : "HMAC faux"); goto fin; }
        if (!pc_psarc_extraire(clair, ncl, interne, &pk, &npk)) { snprintf(why, sizeof why, "%s : pas de %s", url, interne); goto fin; }
        free(clair); clair = NULL;
        if ((u64)npk != ps[i].taille) { snprintf(why, sizeof why, "%s : %zu octets, la fiche dit %llu", interne, npk, (unsigned long long)ps[i].taille); goto fin; }
        if (!ecrire_date(fic, pk, npk, lm)) { snprintf(why, sizeof why, "impossible d'ecrire %s", fic); goto fin; }
        free(pk); pk = NULL;
        octets += cl;
        ++recues;
        dl_fait = avant + ps[i].octets;
    }
    pieces_ok = 1;
    snprintf(why, sizeof why, "%d piece(s), %d deja a jour, %d recue(s)", np, a_jour, recues);
fin:
    free(corps); free(clair); free(liste); free(pk);
    QueryPerformanceCounter(&t1);
    {
        char p[700];
        SYSTEMTIME st; GetLocalTime(&st);
        snprintf(p, sizeof p, "%sdonnees\\pieces.txt", base_dir);
        FILE *f = fopen(p, "w");
        if (f) {
            fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d %s : %s ; %lld octets recus en %.0f ms\n", st.wYear, st.wMonth, st.wDay,
                    st.wHour, st.wMinute, st.wSecond, pieces_ok ? "ok" : "echec (le jeu les prendra)", why, octets,
                    (t1.QuadPart - t0.QuadPart) * 1000.0 / f0.QuadPart);
            fclose(f);
        }
    }
    dl_etat = 2;
    return 0;
}
/* Jouer : les pieces d'abord, une fois par ouverture du lanceur ; 0 si rien n'est lance (le jeu se lance tout de suite).
 * Pas pour les essais de l'auteur (lancer=), ni jeu ouvert (ses fichiers sont en service ; lancer() le dira). */
static int pieces_demarrer(void) {
    if (pieces_faites || cmd[0] || dl_etat == 1 || jeu_ouvert()) return 0;
    dl_quoi = 2; dl_total = 0; dl_fait = 0; dl_msg[0] = 0;
    dl_etat = 1;
    HANDLE h = CreateThread(NULL, 0, pieces_fil, NULL, 0, NULL);
    if (h) { CloseHandle(h); return 1; }
    dl_etat = 0; dl_quoi = 0; pieces_faites = 1;
    return 0;
}
/* ---- mise a jour automatique du paquet (12 nov. 2026) ----
 * Le paquet porte sa version dans version_paquet.txt ("version <v>"). A chaque ouverture, le lanceur lit le version.txt
 * de la derniere version publiee (GitHub ; maj_url= dans u3_lanceur.ini pour les essais, maj_url=0 pour ne rien faire) :
 *   version <v>
 *   zip <adresse> <octets> <sha256>      (une ou plusieurs adresses, essayees dans l'ordre)
 * Si <v> n'est pas la sienne, il telecharge le zip du paquet, le verifie (taille, SHA-256), l'extrait (EXTRAIRE-INTERNE) dans
 * donnees\maj et copie ses fichiers par-dessus le paquet, sauf u3_lanceur.ini (les reglages et la cle du joueur).
 * Un fichier ouvert (le lanceur lui-meme, SDL3.dll) est d'abord renomme en .ancien, efface au lancement suivant.
 * Puis le lanceur se relance : le nouveau donnees.txt fait telecharger les morceaux de donnees qui manquent.
 * Sans reseau ou sans reponse, on garde la version installee. */
#define MAJ_URL "https://github.com/Sasiraj123/Uncharted-Multiplayer-on-PC/releases/latest/download/version.txt"
static char paquet_version[64];        /* version_paquet.txt ; vide (essais de l'auteur) : pas de mise a jour */
static char maj_dossier[700];          /* le zip extrait, pret a poser (dl_etat 4) */
static LONG64 maj_total_donnees;       /* dl_total des donnees (montre avant Jouer), remis apres la recherche */
static void paquet_version_lire(void) {
    char p[700]; size_t n;
    snprintf(p, sizeof p, "%sversion_paquet.txt", base_dir);
    char *t = (char *)file_read(p, &n);
    paquet_version[0] = 0;
    if (!t) return;
    for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n"))
        if (!strncmp(l, "version ", 8)) snprintf(paquet_version, sizeof paquet_version, "%s", l + 8);
    free(t);
}
static void effacer_arbre(const char *d) {
    char m[1000]; snprintf(m, sizeof m, "%s\\*", d);
    WIN32_FIND_DATAA f; HANDLE h = FindFirstFileA(m, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..")) continue;
            char a[1000]; snprintf(a, sizeof a, "%s\\%s", d, f.cFileName);
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) effacer_arbre(a);
            else { SetFileAttributesA(a, FILE_ATTRIBUTE_NORMAL); DeleteFileA(a); }
        } while (FindNextFileA(h, &f));
        FindClose(h);
    }
    RemoveDirectoryA(d);
}
/* le zip extrait va dans %TEMP%\u3maj (court), pas sous le paquet : sinon les chemins longs du moteur depassent MAX_PATH */
static void maj_dossier_nom(void) {
    char t[MAX_PATH];
    const DWORD n = GetTempPathA(sizeof t, t);
    if (n && n < 200) snprintf(maj_dossier, sizeof maj_dossier, "%su3maj", t);
    else snprintf(maj_dossier, sizeof maj_dossier, "%sdonnees\\maj", base_dir);
}
/* un autre processus du meme nom (le lanceur ouvert deux fois, ou l'ancien qui se ferme apres une mise a jour) */
static int autre_lanceur(void) {
    char moi[MAX_PATH]; PROCESSENTRY32 e; int n = 0;
    if (!GetModuleFileNameA(NULL, moi, sizeof moi)) return 0;
    const char *nom = strrchr(moi, '\\'); nom = nom ? nom + 1 : moi;
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    e.dwSize = sizeof e;
    for (BOOL ok = Process32First(h, &e); ok; ok = Process32Next(h, &e)) n += !_stricmp(e.szExeFile, nom);
    CloseHandle(h);
    return n > 1;
}
/* au lancement : les restes d'une mise a jour (fichiers .ancien, zip, dossier extrait) */
static void maj_nettoyer(void) {
    maj_dossier_nom();
    if (!autre_lanceur()) effacer_arbre(maj_dossier);
    char p[700], l[1100]; FILE *f;
    snprintf(p, sizeof p, "%sdonnees\\anciens.txt", base_dir);
    if ((f = fopen(p, "r"))) {                     /* un fichier encore ouvert (l'ancien lanceur qui se ferme) : au prochain */
        char reste[4096] = ""; size_t r = 0;
        while (fgets(l, sizeof l, f)) {
            l[strcspn(l, "\r\n")] = 0;
            if (!l[0] || DeleteFileA(l) || GetFileAttributesA(l) == INVALID_FILE_ATTRIBUTES) continue;
            r += (size_t)snprintf(reste + r, r < sizeof reste ? sizeof reste - r : 0, "%s\n", l);
        }
        fclose(f);
        if (r && r < sizeof reste && (f = fopen(p, "w"))) { fputs(reste, f); fclose(f); } else DeleteFileA(p);
    }
    snprintf(p, sizeof p, "%sdonnees\\maj", base_dir); effacer_arbre(p);
    snprintf(p, sizeof p, "%sdonnees\\tmp\\paquet.zip", base_dir); DeleteFileA(p);
    snprintf(p, sizeof p, "%sdonnees\\tmp\\version.txt", base_dir); DeleteFileA(p);
}
static DWORD WINAPI maj_fil(LPVOID x) {
    (void)x;
    char d[700], tmp[700], vt[700], zip[700], sha[65];
    snprintf(d, sizeof d, "%sdonnees", base_dir); CreateDirectoryA(d, NULL);
    snprintf(tmp, sizeof tmp, "%s\\tmp", d); CreateDirectoryA(tmp, NULL);
    snprintf(vt, sizeof vt, "%s\\version.txt", tmp);
    snprintf(zip, sizeof zip, "%s\\paquet.zip", tmp);
    snprintf(dl_msg, sizeof dl_msg, "%s", tr("Recherche de mise à jour"));
    url_court = 1;
    const int lu = url_get(maj_url[0] ? maj_url : MAJ_URL, vt);
    url_court = 0; maj_vite = 0;
    size_t n; char *t = lu ? (char *)file_read(vt, &n) : NULL;
    DeleteFileA(vt);
    char version[64] = "", urls[4][400]; long long taille = 0; char attendu[65] = ""; int nu = 0;
    if (t) {                                       /* lignes coupees a la main : strtok n'est pas sur dans un fil */
        for (char *l = t, *fin; l && *l; l = fin) {
            fin = strpbrk(l, "\r\n");
            if (fin) { *fin++ = 0; while (*fin == '\r' || *fin == '\n') ++fin; }
            char u[400], s[65]; long long o;
            if (!strncmp(l, "version ", 8)) snprintf(version, sizeof version, "%s", l + 8);
            else if (nu < 4 && sscanf(l, "zip %399s %lld %64s", u, &o, s) == 3) {
                snprintf(urls[nu++], sizeof urls[0], "%s", u); taille = o; snprintf(attendu, sizeof attendu, "%s", s);
            }
        }
        free(t);
    }
    if (!version[0] || !nu || !strcmp(version, paquet_version)) {   /* a jour, ou pas de reponse : on garde */
        dl_fait = 0; dl_total = maj_total_donnees; dl_msg[0] = 0; dl_quoi = 0; dl_etat = 0;
        return 0;
    }
    dl_total = taille;
    int bon = 0;
    for (int s = 0; s < nu && !bon; ++s) {
        dl_fait = 0;
        snprintf(dl_msg, sizeof dl_msg, "Version %s", version);
        if (url_get(urls[s], zip))
            bon = taille_fichier(zip) == taille && sha256_fichier(zip, sha) && !strcmp(sha, attendu);
        if (!bon) DeleteFileA(zip);
    }
    if (!bon) { snprintf(dl_msg, sizeof dl_msg, "%s", tr("Mise à jour impossible : cliquez sur Jouer pour réessayer.")); dl_etat = 3; return 0; }
    snprintf(dl_msg, sizeof dl_msg, tr("Installation de la version %s"), version);
    maj_dossier_nom();                             /* un chemin court : les chemins du paquet tiennent sous MAX_PATH */
    effacer_arbre(maj_dossier);
    CreateDirectoryA(maj_dossier, NULL);
    if (!extraire(zip, maj_dossier)) { snprintf(dl_msg, sizeof dl_msg, "%s", tr("Mise à jour : extraction impossible (place disque ?).")); dl_etat = 3; return 0; }
    DeleteFileA(zip);
    dl_etat = 4;
    return 0;
}
/* MAJ-REVOIR (24 nov. 2026) : la mise a jour n'etait cherchee qu'a l'ouverture du lanceur, qui reste ouvert entre les
 * parties : le 24 nov., 2 h apres la 2026.11.24-1, 4 joueurs sur 8 d'un salon jouaient encore la 2026.11.19-1 et ont
 * plante ensemble sur Sanctuary (garde SANCT absente). Elle est cherchee aussi a la fin d'une partie (1 min au moins
 * apres la derniere recherche) et au clic sur Jouer (10 min) ; sans reponse (5 s), le jeu part comme avant. */
#ifndef MAJ_REVOIR_MS
#define MAJ_REVOIR_MS 600000u
#endif
static Uint64 maj_vue;                           /* heure de la derniere recherche */
static int maj_avant_jeu;                        /* Jouer attend la fin de la recherche */
static int clic_maj, clic_m102;                  /* par clic sur Jouer : la recherche de version, et l'annuaire pour la 1.02, deja faits */
static void maj_demarrer(void) {
    if (!paquet_version[0] || cmd[0] || !strcmp(maj_url, "0") || dl_etat == 1) return;
    maj_vue = SDL_GetTicks();
    if (!dl_quoi) maj_total_donnees = dl_total;
    dl_quoi = 1; dl_total = 0; dl_fait = 0;
    dl_etat = 1;
    HANDLE h = CreateThread(NULL, 0, maj_fil, NULL, 0, NULL);
    if (h) CloseHandle(h); else { dl_etat = 0; dl_quoi = 0; }
}
static int maj_revoir(Uint64 delai) {                /* 1 : une recherche vient de partir */
    if (dl_etat != 0 || SDL_GetTicks() - maj_vue < delai || jeu_ouvert()) return 0;
    maj_vite = 1;
    maj_demarrer();
    return dl_etat == 1 && dl_quoi == 1;
}
/* ---- MAJ-ANNONCE (24 nov. 2026) : « une mise a jour est disponible » quand le lanceur est reste ouvert ----
 * Demande de l'auteur : des joueurs gardent la fenetre ouverte des heures et ne savent pas qu'une version est sortie. Un fil
 * lit version.txt toutes les 10 min (en memoire, sans rien telecharger), jamais pendant une partie ni un telechargement.
 * Version plus recente : le bandeau de l'accueil le dit et se clique, le titre de la fenetre aussi, et le bouton de la barre
 * des taches clignote. Le clic (ou Jouer) l'installe par le chemin habituel (maj_demarrer). Sans reponse, rien ne change. */
#ifndef MAJ_VEILLE_MS
#define MAJ_VEILLE_MS 600000u
#endif
static char maj_dispo[64];                       /* la version plus recente vue, "" sinon (sous verrou) */
static CRITICAL_SECTION maj_verrou;
static volatile LONG jeu_actif;
static Uint32 ev_annuaire;
static int maj_lire_version(char *v, size_t n) { /* version.txt -> la version publiee : 1, ou 0 (pas de reponse, pas un version.txt) */
    wchar_t w[700], hote[256], chemin[700], extra[300];
    char t[4096]; size_t z = 0;
    v[0] = 0;
    MultiByteToWideChar(CP_UTF8, 0, maj_url[0] ? maj_url : MAJ_URL, -1, w, 700);
    URL_COMPONENTS u; memset(&u, 0, sizeof u);
    u.dwStructSize = sizeof u;
    u.lpszHostName = hote; u.dwHostNameLength = 256;
    u.lpszUrlPath = chemin; u.dwUrlPathLength = 700;
    u.lpszExtraInfo = extra; u.dwExtraInfoLength = 300;
    if (!WinHttpCrackUrl(w, 0, 0, &u)) return 0;
    if (u.dwExtraInfoLength && wcslen(chemin) + wcslen(extra) < 700) wcscat(chemin, extra);
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (s) WinHttpSetTimeouts(s, 5000, 5000, 5000, 10000);
    HINTERNET c = s ? WinHttpConnect(s, hote, u.nPort, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", chemin, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
    int ok = 0;
    if (r && WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code, lu = 0;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        ok = code == 200;
        while (ok && z < sizeof t - 1) {
            if (!WinHttpReadData(r, t + z, (DWORD)(sizeof t - 1 - z), &lu)) { ok = 0; break; }
            if (!lu) break;
            z += lu;
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    if (!ok) return 0;
    t[z] = 0;
    int zip = 0;
    for (char *l = t, *fin; l && *l; l = fin) {  /* comme maj_fil : les lignes coupees a la main */
        fin = strpbrk(l, "\r\n");
        if (fin) { *fin++ = 0; while (*fin == '\r' || *fin == '\n') ++fin; }
        if (!strncmp(l, "version ", 8)) snprintf(v, n, "%s", l + 8);
        else if (!strncmp(l, "zip ", 4)) zip = 1;
    }
    for (const char *k = v; *k; ++k) if (!isalnum((unsigned char)*k) && *k != '.' && *k != '-') { v[0] = 0; break; }
    return v[0] && zip;
}
static DWORD WINAPI maj_veille_fil(LPVOID x) {
    (void)x;
    for (;;) {
        Sleep(MAJ_VEILLE_MS);
        if (dl_etat != 0 || InterlockedCompareExchange(&jeu_actif, 0, 0)) continue;
        char v[64];
        if (!maj_lire_version(v, sizeof v)) continue;
        EnterCriticalSection(&maj_verrou);
        snprintf(maj_dispo, sizeof maj_dispo, "%s", strcmp(v, paquet_version) ? v : "");
        LeaveCriticalSection(&maj_verrou);
        SDL_Event e; SDL_zero(e); e.type = ev_annuaire; SDL_PushEvent(&e);
    }
    return 0;
}
static void maj_veiller(void) {                  /* comme maj_demarrer : rien dans les essais de l'auteur (pas de version_paquet.txt) */
    if (!paquet_version[0] || cmd[0] || !strcmp(maj_url, "0")) return;
    HANDLE h = CreateThread(NULL, 0, maj_veille_fil, NULL, 0, NULL);
    if (h) CloseHandle(h);
}
static void maj_dispo_lire(char *v, size_t n) {
    EnterCriticalSection(&maj_verrou);
    snprintf(v, n, "%s", maj_dispo);
    LeaveCriticalSection(&maj_verrou);
}
static int maj_annonce(void) { char v[64]; if (dl_etat != 0) return 0; maj_dispo_lire(v, sizeof v); return v[0] != 0; }
/* le jeu est ferme (lu toutes les 1,5 s) : une version telechargee pendant qu'il demarrait attend sa fin pour etre posee */
static int jeu_ouvert(void);
static int maj_attend;                           /* une mise a jour prete attend la fin du jeu */
static int maj_pose_libre(void) {
    static Uint64 vu, ferme; static int libre, etait_ouvert;
    const Uint64 t = SDL_GetTicks();
    if (!vu || t - vu > 1500) {
        vu = t ? t : 1;
        const int o = jeu_ouvert();
        if (o) { etait_ouvert = 1; ferme = 0; }
        else if (etait_ouvert && !ferme) ferme = vu;
        libre = !o && (!etait_ouvert || vu - ferme >= 5000);
        maj_attend = !libre;
    }
    return libre;
}
static FILE *maj_anciens;
static int maj_copier(const char *s, const char *d, int racine) {
    char m[1000]; snprintf(m, sizeof m, "%s\\*", s);
    WIN32_FIND_DATAA f; HANDLE h = FindFirstFileA(m, &f);
    if (h == INVALID_HANDLE_VALUE) return 0;
    CreateDirectoryA(d, NULL);
    int ok = 1;
    do {
        if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..")) continue;
        char a[1000], b[1000], vieux[1010];
        snprintf(a, sizeof a, "%s\\%s", s, f.cFileName);
        snprintf(b, sizeof b, "%s\\%s", d, f.cFileName);
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ok &= maj_copier(a, b, 0); continue; }
        if (racine && !_stricmp(f.cFileName, "u3_lanceur.ini")) continue;      /* les reglages du joueur */
        if (CopyFileA(a, b, FALSE)) continue;
        snprintf(vieux, sizeof vieux, "%s.ancien", b);                          /* ouvert : on le renomme d'abord */
        DeleteFileA(vieux);
        if (MoveFileExA(b, vieux, MOVEFILE_REPLACE_EXISTING) && CopyFileA(a, b, FALSE)) {
            if (maj_anciens) fprintf(maj_anciens, "%s\n", vieux);
            continue;
        }
        ok = 0;
    } while (FindNextFileA(h, &f));
    FindClose(h);
    return ok;
}
/* dl_etat 4 : pose le paquet extrait par-dessus celui-ci. 1 si c'est fait (il reste a se relancer). */
static int maj_poser(void) {
    char src[800], dst[700], p[700];
    snprintf(src, sizeof src, "%s\\Uncharted Multiplayer", maj_dossier);
    if (GetFileAttributesA(src) == INVALID_FILE_ATTRIBUTES) snprintf(src, sizeof src, "%s", maj_dossier);
    snprintf(dst, sizeof dst, "%s", base_dir);
    size_t n = strlen(dst);
    while (n && (dst[n - 1] == '\\' || dst[n - 1] == '/')) dst[--n] = 0;
    snprintf(p, sizeof p, "%sdonnees\\anciens.txt", base_dir);
    maj_anciens = fopen(p, "a");
    const int ok = maj_copier(src, dst, 1);
    if (maj_anciens) { fclose(maj_anciens); maj_anciens = NULL; }
    effacer_arbre(maj_dossier);
    return ok;
}
static void se_relancer(void) {
    char exe[MAX_PATH];
    if (!GetModuleFileNameA(NULL, exe, sizeof exe)) return;
    const size_t n = strlen(exe);
    if (n > 7 && !_stricmp(exe + n - 7, ".ancien")) exe[n - 7] = 0;
    STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (CreateProcessA(exe, NULL, NULL, NULL, FALSE, 0, NULL, base_dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
/* ---- annuaire des joueurs, messages, Discord (8 nov. 2026 soir) ----
 * Le VPS (salon PC, TCP 7302, annuaire.py) garde les pseudos reserves, l'etat des joueurs et les messages. Le lanceur
 * parle en HTTP texte : requete = lignes cle=valeur (%XX), reponse = "ok" ou "erreur <code>", puis des lignes a
 * tabulations. Un fil a part interroge l'annuaire ; l'interface lit ses resultats sous verrou. */
#define ANNUAIRE_PORT 7302
#define DISCORD_PORT 53682
/* rel (AMIS-SRV) : a un ami, r il me demande en ami, s je l'ai demande, e en ligne sans etre ami, m un message non lu
 * d'un autre, c trouve par Chercher ; pour r et s, vu est l'age de la demande */
typedef struct { char pseudo[17]; char etat, rel; int vu, non_lus; char pres[0xc1]; } JoueurL;   /* pres : PRESENCE (hex) */
typedef struct { int id, age; char de[17]; char texte[304]; } MsgL;
#define JL_MAX 1024                              /* JL-1024 (23 nov. 2026) : 256 avant, et l annuaire comptait deja 225 inscrits */
static JoueurL jl[JL_MAX];
static int jl_n, non_lus_total;
static MsgL fil[100];
static int fil_n;
static char fil_avec[17];                          /* la conversation ouverte dans la fenetre Joueurs */
static int annuaire_ok = -1;                       /* -1 pas encore de reponse, 0 injoignable, 1 repond */
static CRITICAL_SECTION verrou;
static HANDLE reveil;                              /* reveille le fil de l'annuaire */
static Uint32 ev_annuaire;                         /* evenement SDL : des nouvelles de l'annuaire */
static volatile LONG fenetre_joueurs_ouverte, ini_a_ecrire;
static char inscription_erreur[96];
static int inscription_pris;                       /* CODE-SECOURS : ce refus est « pris » (pas « refusé par le serveur ») */
static void court(char *o, size_t n, const char *s, size_t vu) {   /* la fin d'un texte trop long : ...fin */
    const size_t l = strlen(s);
    if (l <= vu) snprintf(o, n, "%s", s); else snprintf(o, n, "...%s", s + l - (vu - 3));
}
static void enc(char *o, size_t n, const char *s) {                 /* %XX pour une valeur de requete */
    static const char *hx = "0123456789ABCDEF";
    size_t k = 0;
    for (; *s && k + 4 < n; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o[k++] = (char)c;
        else { o[k++] = '%'; o[k++] = hx[c >> 4]; o[k++] = hx[c & 15]; }
    }
    o[k] = 0;
}
static int champs(char *l, char **f, int max) {                    /* une ligne -> ses champs (tabulations) */
    int n = 0;
    f[n++] = l;
    for (; *l && n < max; ++l) if (*l == '\t') { *l = 0; f[n++] = l + 1; }
    return n;
}
/* ---- Recuperer mon profil (9 nov. 2026) : un joueur venu d'un autre serveur (Reload, 38.60.209.38) ecrit son
 * ancien pseudo, puis lance une fois le multi sur sa PS3 ou RPCS3 reglee sur notre DNS ; le VPS relaie la demande
 * de profil de SA console a l'ancien serveur, controle le fichier, et le range pour ce PC et/ou sa PS3. S'il a deja
 * un profil ici, il choisit (pseudo, niveau, badge des deux). Annuaire : /import_demander, /import_etat,
 * /import_choisir, /import_abandonner (reponse : E etat, M message, V pseudo vu, P profils, C cibles). ---- */
typedef struct { char pseudo[20]; int niveau, rang, prestige, patte, vide, ok, etoile; } ImpProfil;
typedef struct { char cible[8], statut[16], pseudo[20]; int commun; } ImpChoix;
typedef struct {
    char etat[16], ancien[20], serveur[24], message[240], vu[20];
    int reste, nc;
    ImpProfil p[3];                                   /* 0 l'ancien serveur, 1 ce PC, 2 la PS3 ici */
    ImpChoix c[2];
} ImpEtat;
static ImpEtat imp;                                   /* sous verrou : ecrit par le fil de l'annuaire */
static volatile LONG imp_suivi = 1;                   /* l'etat est relu toutes les 3 s (ecran ouvert, demande en cours) */
static void imp_lire(char *rep) {                     /* sous verrou : une reponse "ok" de /import_* */
    memset(&imp, 0, sizeof imp);
    for (char *l = rep; l && *l;) {
        char *nl = strchr(l, '\n'); if (nl) *nl = 0;
        char *f[10]; const int n = champs(l, f, 10);
        if (f[0][1]) { l = nl ? nl + 1 : NULL; continue; }
        if (f[0][0] == 'E' && n >= 5) {
            snprintf(imp.etat, sizeof imp.etat, "%s", f[1]); imp.reste = atoi(f[2]);
            snprintf(imp.ancien, sizeof imp.ancien, "%s", f[3]); snprintf(imp.serveur, sizeof imp.serveur, "%s", f[4]);
        } else if (f[0][0] == 'M' && n >= 2) snprintf(imp.message, sizeof imp.message, "%s", f[1]);
        else if (f[0][0] == 'V' && n >= 2) snprintf(imp.vu, sizeof imp.vu, "%s", f[1]);
        else if (f[0][0] == 'P' && n >= 8) {
            const int k = !strcmp(f[1], "ancien") ? 0 : !strcmp(f[1], "pc") ? 1 : !strcmp(f[1], "ps3") ? 2 : -1;
            if (k >= 0) {
                ImpProfil *p = &imp.p[k];
                snprintf(p->pseudo, sizeof p->pseudo, "%s", f[2]);
                p->niveau = atoi(f[3]); p->rang = atoi(f[4]); p->prestige = atoi(f[5]); p->patte = atoi(f[6]);
                p->vide = atoi(f[7]); p->ok = 1; p->etoile = n >= 9 ? atoi(f[8]) : 0;
            }
        } else if (f[0][0] == 'C' && n >= 5 && imp.nc < 2) {
            ImpChoix *c = &imp.c[imp.nc++];
            snprintf(c->cible, sizeof c->cible, "%s", f[1]); snprintf(c->statut, sizeof c->statut, "%s", f[2]);
            snprintf(c->pseudo, sizeof c->pseudo, "%s", f[3]); c->commun = atoi(f[4]);
        }
        l = nl ? nl + 1 : NULL;
    }
}
/* POST http://<serveur>:7302<chemin> ; 1 si le serveur a repondu 200 (rep : le texte, termine par 0) */
static int api(const char *chemin, const char *corps, char *rep, size_t taille) {
    wchar_t hote[96], ch[64];
    rep[0] = 0;
    if (community_ui) return 0;  /* Account and social requests use the Community session in-game. */
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, hote, 96);
    MultiByteToWideChar(CP_UTF8, 0, chemin, -1, ch, 64);
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 3000, 3000, 5000, 6000);
    HINTERNET c = WinHttpConnect(s, hote, ANNUAIRE_PORT, 0);
    HINTERNET q = c ? WinHttpOpenRequest(c, L"POST", ch, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    int ok = 0;
    const DWORD n = (DWORD)strlen(corps);
    if (q && WinHttpSendRequest(q, L"Content-Type: text/plain; charset=utf-8\r\n", (DWORD)-1L, (LPVOID)corps, n, n, 0)
          && WinHttpReceiveResponse(q, NULL)) {
        DWORD code = 0, l = sizeof code, lu = 0;
        WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &l, WINHTTP_NO_HEADER_INDEX);
        size_t pris = 0;
        while (pris + 1 < taille && WinHttpReadData(q, rep + pris, (DWORD)(taille - 1 - pris), &lu) && lu) pris += lu;
        rep[pris] = 0;
        ok = code == 200;
    }
    if (q) WinHttpCloseHandle(q);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

static DWORD community_api(const wchar_t *path, char *body, char *reply, DWORD capacity) {
    wchar_t host[64];
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, host, 64);
    HINTERNET connection = NULL, request = NULL;
    DWORD status = 0, used = 0;
    HINTERNET http = WinHttpOpen(L"ComunidadObesa/1", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
    if (!http) return 0;
    WinHttpSetTimeouts(http, 2500, 2500, 2500, 2500);
    connection = WinHttpConnect(http, host, 7302, 0);
    if (connection) request = WinHttpOpenRequest(connection, L"POST", path, NULL, NULL, NULL, 0);
    if (request) {
        DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        const DWORD size = (DWORD)strlen(body);
        if (WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof redirect) &&
            WinHttpSendRequest(request, L"Content-Type: text/plain\r\n", (DWORD)-1, body, size, size, 0) &&
            WinHttpReceiveResponse(request, NULL)) {
            DWORD bytes = sizeof status, got;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &bytes, NULL);
            while (used + 1 < capacity && WinHttpReadData(request, reply + used, capacity - used - 1, &got) && got)
                used += got;
        }
        WinHttpCloseHandle(request);
    }
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(http);
    reply[used] = 0;
    return status;
}
static void hasard_hex(char *o, int octets) {
    unsigned char r[32];
    if (octets > 32) octets = 32;
    if (BCryptGenRandom(NULL, r, (ULONG)octets, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) {
        srand((unsigned)GetTickCount());
        for (int i = 0; i < octets; ++i) r[i] = (unsigned char)rand();
    }
    for (int i = 0; i < octets; ++i) sprintf(o + 2 * i, "%02x", r[i]);
}
/* ---- JOURNAL-CRASH (15 nov. 2026) --------------------------------------------------------------------------------
 * Au demarrage du lanceur, si la derniere partie s'est mal finie (boot.json du moteur : exit_code different de 0), le
 * debut et la fin de son journal (boot.log) partent au VPS pour qu'on puisse chercher la cause sans le demander au joueur :
 * PUT http://<serveur>/journaux/<pseudo>/<date>-<code>-<hasard>.txt (le serveur HTTP range tout PUT dans uploads/).
 * Avant l'envoi, les adresses IPv4 (sauf celle du serveur et 127.0.0.1) deviennent x.x.x.x et le nom d'utilisateur
 * Windows des chemins (\Users\<nom>) devient *. Une seule fois par partie : journal_envoye.txt garde la cle de la partie
 * envoyee (process_id et duree de boot.json). Rien en mode essai (lancer=), rien sans boot.json.
 * JC-PARTIE (15 nov. 2026, soir) : le journal part a l'ouverture SUIVANTE du lanceur, souvent juste apres une mise a
 * jour ; l'en-tete donnait alors la version du lanceur a l'envoi (journal de Raidon arrive marque 2026.11.15-3 pour un
 * plantage d'avant la -3). Au clic sur Jouer, le lanceur note donc sa version et l'heure dans partie_lancee.txt (a cote
 * de boot.json) ; a l'envoi, cette version n'est reprise que si le moteur de la partie plantee (boot.running.json :
 * pid et started_unix_ns) est parti 0 a 15 min apres ce clic, sinon « ? ». L'en-tete donne aussi le debut exact de la
 * partie et l'heure de la derniere ecriture de boot.log (la fin). */
#define JC_TETE  250            /* lignes du debut (version, crochets installes, reglages) */
#define JC_QUEUE 3000           /* lignes de la fin (le crash) */
static int jc_octet(const char *p, int *v, int *n) {       /* 1 a 3 chiffres, 0..255 */
    int k = 0, x = 0;
    while (k < 3 && p[k] >= '0' && p[k] <= '9') x = x * 10 + (p[k++] - '0');
    if (!k || x > 255) return 0;
    *v = x; *n = k;
    return 1;
}
/* Copie s (n octets) dans un tampon neuf en masquant IPv4 et nom d'utilisateur Windows. */
static char *jc_masquer(const char *s, size_t n, size_t *taille) {
    char *o = malloc(n + 1), *q = o;
    if (!o) return NULL;
    /* CODE-SECOURS : la cle de ce PC et ses cles d'avant ne partent jamais (majuscules ou non) */
    char k[1 + N_CLES_AVANT][sizeof cle]; size_t lk[1 + N_CLES_AVANT];
    snprintf(k[0], sizeof k[0], "%s", cle);
    for (int j = 0; j < N_CLES_AVANT; ++j) snprintf(k[1 + j], sizeof k[0], "%s", cles_avant[j]);
    for (int j = 0; j <= N_CLES_AVANT; ++j) lk[j] = strlen(k[j]);
    for (size_t i = 0; i < n;) {
        const char c = s[i];
        if (isxdigit((unsigned char)c)) {
            int j = 0;
            while (j <= N_CLES_AVANT && !(lk[j] >= 32 && i + lk[j] <= n && !_strnicmp(s + i, k[j], lk[j]))) ++j;
            if (j <= N_CLES_AVANT) { memcpy(q, "<cle>", 5); q += 5; i += lk[j]; continue; }
        }
        if (c >= '0' && c <= '9' && (i == 0 || !(isdigit((unsigned char)s[i - 1]) || s[i - 1] == '.'))) {
            size_t j = i; int v, l, ok = 1;
            for (int part = 0; part < 4 && ok; ++part) {
                if (part) { if (j < n && s[j] == '.') ++j; else ok = 0; }
                if (ok && !(j < n && jc_octet(s + j, &v, &l))) ok = 0;
                if (ok) j += (size_t)l;
            }
            if (ok && j < n && (isdigit((unsigned char)s[j]) || (s[j] == '.' && j + 1 < n && isdigit((unsigned char)s[j + 1])))) ok = 0;
            if (ok) {
                const size_t l4 = j - i;
                const int garde = (l4 == strlen(serveur) && !strncmp(s + i, serveur, l4)) || (l4 == 9 && !strncmp(s + i, "127.0.0.1", 9));
                if (garde) memcpy(q, s + i, l4), q += l4;
                else { const size_t m = l4 < 7 ? l4 : 7; memcpy(q, "x.x.x.x", m); q += m; }
                i = j;
                continue;
            }
        }
        if ((c == '\\' || c == '/') && i + 7 <= n && !_strnicmp(s + i + 1, "Users", 5) && s[i + 6] == c) {
            memcpy(q, s + i, 7); q += 7;                                  /* \Users\ */
            size_t j = i + 7;
            while (j < n && (s[j] == '\\' || s[j] == '/')) *q++ = s[j++];   /* barres doublees */
            const size_t nom = j;
            while (j < n && s[j] != '\\' && s[j] != '/' && s[j] != '"' && s[j] != '\'' && s[j] != '\n' && s[j] != '\r') ++j;   /* le nom entier, espaces compris */
            if (j > nom) *q++ = '*';
            i = j;
            continue;
        }
        *q++ = c; ++i;
    }
    *q = 0;
    *taille = (size_t)(q - o);
    return o;
}
static long long jc_nombre(const char *json, const char *cle_json, char *texte, size_t nt) {
    char motif[64]; snprintf(motif, sizeof motif, "\"%s\":", cle_json);
    const char *p = strstr(json, motif);
    if (texte && nt) texte[0] = 0;
    if (!p) return -1;
    p += strlen(motif);
    while (*p == ' ') ++p;
    if (texte && nt) { size_t k = 0; while (k + 1 < nt && (isdigit((unsigned char)p[k]) || p[k] == '.' || p[k] == '-')) { texte[k] = p[k]; ++k; } texte[k] = 0; }
    return strtoll(p, NULL, 10);
}
static int jc_put(const char *chemin, const char *corps, size_t n) {
    wchar_t hote[96], ch[300];
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, hote, 96);
    MultiByteToWideChar(CP_UTF8, 0, chemin, -1, ch, 300);
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 5000, 5000, 20000, 20000);
    HINTERNET c = WinHttpConnect(s, hote, 80, 0);
    HINTERNET q = c ? WinHttpOpenRequest(c, L"PUT", ch, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    int ok = 0;
    if (q && WinHttpSendRequest(q, L"Content-Type: text/plain; charset=utf-8\r\n", (DWORD)-1L, (LPVOID)corps, (DWORD)n, (DWORD)n, 0)
          && WinHttpReceiveResponse(q, NULL)) {
        DWORD code = 0, l = sizeof code;
        WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &l, WINHTTP_NO_HEADER_INDEX);
        ok = code == 200 || code == 201;
    }
    if (q) WinHttpCloseHandle(q);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
/* JC-PARTIE : temps Windows <-> secondes Unix, date lisible (UTC) */
static long long jc_unix_de(const FILETIME *ft) {
    ULARGE_INTEGER u; u.LowPart = ft->dwLowDateTime; u.HighPart = ft->dwHighDateTime;
    return u.QuadPart < 116444736000000000ULL ? -1 : (long long)((u.QuadPart - 116444736000000000ULL) / 10000000ULL);
}
static void jc_date_texte(long long unix_s, char *o, size_t n) {
    ULARGE_INTEGER u; FILETIME ft; SYSTEMTIME t;
    u.QuadPart = (ULONGLONG)unix_s * 10000000ULL + 116444736000000000ULL;
    ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    if (unix_s <= 0 || !FileTimeToSystemTime(&ft, &t)) { snprintf(o, n, "?"); return; }
    snprintf(o, n, "%04d-%02d-%02d %02d:%02d:%02d UTC", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}
/* JC-PARTIE : au clic sur Jouer, juste avant de lancer le jeu */
static void partie_noter(void) {
    char p[800];
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    snprintf(p, sizeof p, "%s\\analysis\\big3-ps4_Shipping\\partie_lancee.txt", dossier_moteur());
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "paquet %s\nlancee %lld\n", paquet_version[0] ? paquet_version : "?", jc_unix_de(&ft));
    fclose(f);
}
/* ---- JOURNAUX-AUTO (24 nov. 2026) --------------------------------------------------------------------------------
 * Tout ce qu'il faut pour etudier un probleme part au VPS tout seul, des qu'il existe (JOURNAL-CRASH, inchange, n'envoie
 * que la fin d'une partie finie avec un code different de 0) :
 * - JOURNAL-GEL : apres 30 s sans image, tools/probe_uncharted.py ecrit analysis\big3-ps4_Shipping\hang-<date>.txt (la
 *   pile de chaque fil). Il part tout de suite, meme jeu encore fige : /journaux/<pseudo>/<date>-gel-<hasard>.txt.
 * - JOURNAL-COUPE : la partie n'a jamais fini (PC eteint, tout ferme d'un coup) : boot.running.json dit encore « active »
 *   et le jeu n'est plus la. A l'ouverture suivante : /journaux/<pseudo>/<date>-coupe-<hasard>.txt.
 * - JOURNAL-PARTIE : a la fin de chaque partie ou un match a ete joue (ou dont le journal montre un probleme), le journal
 *   entier sans les mesures graphiques : /parties/<pseudo>/<date>-<code>-<hasard>.txt. Dossier a part : le centre de
 *   gestion ne montre que /journaux/.
 * Meme masquage que JOURNAL-CRASH (IPv4, \Users\<nom>). Une seule fois chacun (gel_envoye.txt, coupe_envoyee.txt,
 * partie_envoyee.txt). Trois essais a 15 s si le VPS ne repond pas. Rien en mode essai (lancer=) ; journaux=0 dans
 * l'ini coupe tous les envois. */
#define JG_TETE  60             /* boot.log joint a un gel : lignes du debut */
#define JG_QUEUE 600            /* et de la fin */
#define JG_MAX   (256u << 10)   /* un rapport de gel fait 20 Ko ; au-dela, il est coupe */
#define JP_DEBUT (100u << 10)   /* journal d'une partie, plus long que debut + fin : le milieu saute */
#define JP_FIN   (140u << 10)
#define JP_LOG   (64u << 20)    /* un journal plus gros (diagnostics) n'est pas lu */
enum { JA_GEL = 1, JA_COUPE = 2, JA_PARTIE = 4 };
static volatile LONG ja_actif, ja_voulu;
static int jeu_ouvert(void);
static int jc_put(const char *chemin, const char *corps, size_t n);
static int jc_put_insister(const char *chemin, const char *corps, size_t n) {
    for (int i = 0; i < 3; ++i) {
        if (i) Sleep(15000);
        if (jc_put(chemin, corps, n)) return 1;
    }
    return 0;
}
static void ja_dossier(char *d, size_t n) { snprintf(d, n, "%s\\analysis\\big3-ps4_Shipping", dossier_moteur()); }
static char *ja_lire(const char *d, const char *nom, size_t *n) {
    char p[1100]; snprintf(p, sizeof p, "%s\\%s", d, nom);
    return (char *)file_read(p, n);
}
static long long ja_ecrit(const char *d, const char *nom, unsigned long long *taille) {   /* derniere ecriture (Unix), -1 */
    char p[1100]; WIN32_FILE_ATTRIBUTE_DATA fa;
    snprintf(p, sizeof p, "%s\\%s", d, nom);
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) return -1;
    if (taille) *taille = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    return jc_unix_de(&fa.ftLastWriteTime);
}
static int ja_deja(const char *d, const char *fichier, const char *cle_envoi) {
    char marque[300] = "", p[1100];
    snprintf(p, sizeof p, "%s\\%s", d, fichier);
    FILE *f = fopen(p, "rb");
    if (f) { if (!fgets(marque, sizeof marque, f)) marque[0] = 0; fclose(f); }
    marque[strcspn(marque, "\r\n")] = 0;
    return !strcmp(marque, cle_envoi);
}
static void ja_marquer(const char *d, const char *fichier, const char *cle_envoi) {
    char p[1100]; snprintf(p, sizeof p, "%s\\%s", d, fichier);
    FILE *f = fopen(p, "wb");
    if (f) { fprintf(f, "%s\n", cle_envoi); fclose(f); }
}
static long long ja_maintenant(void) { FILETIME ft; GetSystemTimeAsFileTime(&ft); return jc_unix_de(&ft); }
/* Masque b (k octets, libere ici) et l'envoie ; 1 si le VPS l'a pris. */
static int ja_envoyer(char *b, size_t k, const char *dossier, const char *genre) {
    size_t nm; char *m = jc_masquer(b, k, &nm);
    free(b);
    if (!m) return 0;
    char hh[17], chemin[200];
    hasard_hex(hh, 8);
    SYSTEMTIME t; GetSystemTime(&t);
    snprintf(chemin, sizeof chemin, "/%s/%s/%04d%02d%02d-%02d%02d%02d-%s-%s.txt", dossier, pseudo_valide(pseudo) ? pseudo : "inconnu",
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, genre, hh);
    const int ok = jc_put_insister(chemin, m, nm);
    free(m);
    return ok;
}
static size_t ja_entete(char *b, size_t place, const char *titre, const char *reste) {
    SYSTEMTIME t; GetSystemTime(&t);
    return (size_t)snprintf(b, place, "%s Uncharted Multiplayer\npseudo %s\npaquet a l'envoi %s\n%s"
                            "envoye %04d-%02d-%02d %02d:%02d:%02d UTC\n----\n", titre, pseudo[0] ? pseudo : "?",
                            paquet_version[0] ? paquet_version : "?", reste, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}
static void ja_bornes(const char *log, size_t n, int tete, int queue, size_t *fin_tete, size_t *debut_queue) {
    size_t a = 0, b = n; int l = 0;
    while (a < n && l < tete) if (log[a++] == '\n') ++l;
    l = 0;
    while (b > a && l <= queue) if (log[--b] == '\n') ++l;
    if (b < n && log[b] == '\n') ++b;
    *fin_tete = a; *debut_queue = b;
}
/* Les 12 dernieres lignes « U3MP: PARTIE: » (carte et mode), 4096 octets au plus. log finit par un 0. */
static size_t ja_parties(const char *log, char *b) {
    const char *lignes[12]; int nl = 0;
    size_t k = 0;
    for (const char *q = log; (q = strstr(q, "U3MP: PARTIE: ")) != NULL; ++q) lignes[nl++ % 12] = q;
    for (int i = nl > 12 ? nl - 12 : 0; i < nl; ++i) {
        const size_t m = strcspn(lignes[i % 12], "\r\n");
        if (k + m + 1 > 4096) break;
        memcpy(b + k, lignes[i % 12], m); k += m; b[k++] = '\n';
    }
    return k;
}
/* ---- le gel */
static void jg_gel(void) {
    char d[700], p[1100], nom[MAX_PATH] = "";
    ja_dossier(d, sizeof d);
    snprintf(p, sizeof p, "%s\\hang-*.txt", d);
    WIN32_FIND_DATAA e;
    HANDLE h = FindFirstFileA(p, &e);
    if (h == INVALID_HANDLE_VALUE) return;
    long long vu = -1;
    do {                                                                      /* le plus recent */
        const long long t = jc_unix_de(&e.ftLastWriteTime);
        if (!(e.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && t > vu) { vu = t; snprintf(nom, sizeof nom, "%s", e.cFileName); }
    } while (FindNextFileA(h, &e));
    FindClose(h);
    const long long age = ja_maintenant() - vu;
    if (!nom[0] || age > 3 * 86400 || (age >= 0 && age < 5) || ja_deja(d, "gel_envoye.txt", nom)) return;   /* < 5 s : il s'ecrit peut-etre encore */
    size_t ng; char *gel = ja_lire(d, nom, &ng);
    if (!gel) return;
    if (ng > JG_MAX) ng = JG_MAX;
    /* boot.log : celui de cette partie (elle commence avant le gel ; derniere ecriture apres le gel moins 10 min) ? */
    size_t n = 0, tete = 0, queue = 0; char *log = NULL;
    long long debut = -1;
    unsigned long long taille = 0;
    char *rj = ja_lire(d, "boot.running.json", NULL);
    if (rj) { const long long ns = jc_nombre(rj, "started_unix_ns", NULL, 0); if (ns > 0) debut = ns / 1000000000LL; free(rj); }
    if (debut > 0 && debut <= vu && ja_ecrit(d, "boot.log", &taille) >= vu - 600 && taille <= JP_LOG) log = ja_lire(d, "boot.log", &n);
    if (log) ja_bornes(log, n, JG_TETE, JG_QUEUE, &tete, &queue);
    char date[40], code[32] = "?", reste[500];
    jc_date_texte(vu, date, sizeof date);
    const int ouvert = jeu_ouvert();
    char *bj = ouvert ? NULL : ja_lire(d, "boot.json", NULL);
    if (bj) { jc_nombre(bj, "exit_code", code, sizeof code); free(bj); }
    snprintf(reste, sizeof reste, "rapport %s\necrit %s\njeu %s\ndernier code de sortie (boot.json) %s\n", nom, date, ouvert ? "encore ouvert" : "ferme", code);
    const size_t place = ng + (log ? tete + (n - queue) : 0) + 8192;
    char *b = malloc(place);
    if (!b) { free(gel); free(log); return; }
    size_t k = ja_entete(b, place, "JOURNAL-GEL", reste);
    memcpy(b + k, gel, ng); k += ng;
    free(gel);
    if (log) {
        k += (size_t)snprintf(b + k, place - k, "\n---- parties du journal\n");
        k += ja_parties(log, b + k);
        k += (size_t)snprintf(b + k, place - k, "---- debut du journal\n");
        memcpy(b + k, log, tete); k += tete;
        k += (size_t)snprintf(b + k, place - k, "---- fin du journal\n");
        memcpy(b + k, log + queue, n - queue); k += n - queue;
        free(log);
    } else k += (size_t)snprintf(b + k, place - k, "\n---- pas de journal de cette partie\n");
    if (ja_envoyer(b, k, "journaux", "gel")) ja_marquer(d, "gel_envoye.txt", nom);
}
/* ---- la partie jamais finie */
static void jg_coupe(void) {
    char d[700], cle_envoi[80], debut_t[40], fin_t[40], reste[300];
    if (jeu_ouvert()) return;
    ja_dossier(d, sizeof d);
    char *rj = ja_lire(d, "boot.running.json", NULL);
    if (!rj) return;
    const int active = strstr(rj, "\"active\": true") != NULL || strstr(rj, "\"active\":true") != NULL;
    const long long pid = jc_nombre(rj, "pid", NULL, 0), ns = jc_nombre(rj, "started_unix_ns", NULL, 0);
    free(rj);
    if (!active || pid <= 0 || ns <= 0) return;
    unsigned long long taille = 0;
    const long long fin = ja_ecrit(d, "boot.log", &taille), debut = ns / 1000000000LL;
    if (fin < debut || ja_maintenant() - fin < 60 || ja_maintenant() - fin > 7 * 86400 || taille > JP_LOG) return;   /* < 60 s : elle finit peut-etre */
    snprintf(cle_envoi, sizeof cle_envoi, "%lld-%lld", pid, ns);
    if (ja_deja(d, "coupe_envoyee.txt", cle_envoi)) return;
    size_t n, tete, queue; char *log = ja_lire(d, "boot.log", &n);
    if (!log) return;
    ja_bornes(log, n, JC_TETE, JC_QUEUE, &tete, &queue);
    jc_date_texte(debut, debut_t, sizeof debut_t); jc_date_texte(fin, fin_t, sizeof fin_t);
    snprintf(reste, sizeof reste, "partie lancee %s\nfin du journal %s\ncode de sortie aucun (la partie n'a pas fini)\n", debut_t, fin_t);
    const size_t place = tete + (n - queue) + 8192;
    char *b = malloc(place);
    if (!b) { free(log); return; }
    size_t k = ja_entete(b, place, "JOURNAL-COUPE", reste);
    k += ja_parties(log, b + k);
    k += (size_t)snprintf(b + k, place - k, "---- journal\n");
    memcpy(b + k, log, tete); k += tete;
    if (queue > tete) k += (size_t)snprintf(b + k, place - k, "\n---- [milieu du journal non envoye] ----\n");
    memcpy(b + k, log + queue, n - queue); k += n - queue;
    free(log);
    if (ja_envoyer(b, k, "journaux", "coupe")) ja_marquer(d, "coupe_envoyee.txt", cle_envoi);
}
/* ---- la partie finie */
static int jp_contient(const char *l, size_t n, const char *m) {
    const size_t k = strlen(m);
    for (size_t i = 0; i + k <= n; ++i) if (l[i] == m[0] && !memcmp(l + i, m, k)) return 1;
    return 0;
}
static int jp_grave(const char *l, size_t n) {
    static const char *const mots[] = { "ASSERTION", "Fault: ", "STOP: ", "Device lost", "device lost", "Hang watchdog",
                                        "ut of memory", "<Critical>", "(0x0137)", "silent for", "STACK OVERFLOW" };
    for (size_t i = 0; i < sizeof mots / sizeof mots[0]; ++i) if (jp_contient(l, n, mots[i])) return 1;
    return 0;
}
#define JP_COMMENCE(m) (n >= sizeof(m) - 1 && !memcmp(l, m, sizeof(m) - 1))
/* Le journal sans les mesures (elles font les neuf dixiemes) : 120 lignes du debut, U3MP, Runtime (chaque ouverture ratee
 * une fois), GPU, les arrets longs, une mesure d'images et de memoire par minute, et 60 lignes apres une faute. */
static char *jp_compact(const char *log, size_t n_log, size_t *taille, int *match, int *grave) {
    char *o = malloc(n_log + n_log / 8 + 4096);
    static unsigned long long vues[8192];
    if (!o) return NULL;
    memset(vues, 0, sizeof vues);
    size_t k = 0;
    int ligne = 0, images = 0, memoire = 0, suite = 0;
    *match = *grave = 0;
    for (size_t i = 0; i < n_log; ++ligne) {
        const char *l = log + i;
        const char *fin = memchr(l, '\n', n_log - i);
        const size_t n = fin ? (size_t)(fin - l) : n_log - i;
        i += n + 1;
        int garde = ligne < 120, coupe = 400;
        const int important = jp_grave(l, n);
        if (important) { garde = 1; *grave = 1; }
        if (JP_COMMENCE("Fault: ") || JP_COMMENCE("*** ASSERTION")) suite = 60;
        if (suite > 0) { --suite; garde = 1; }
        if (JP_COMMENCE("U3MP:")) {
            garde = 1;
            if (JP_COMMENCE("U3MP: PARTIE: match")) *match = 1;
        } else if (JP_COMMENCE("Runtime: open(")) {
            unsigned long long h = 1469598103934665603ULL;
            for (size_t j = 0; j < n; ++j) h = (h ^ (unsigned char)l[j]) * 1099511628211ULL;
            unsigned c = (unsigned)(h % 8192), tours = 0;
            while (vues[c] && vues[c] != h && ++tours < 8192) c = (c + 1) % 8192;
            if (vues[c] != h) { garde = 1; if (!vues[c]) vues[c] = h; }
        } else if (JP_COMMENCE("Runtime:") || JP_COMMENCE("GPU") || JP_COMMENCE("Overlay:") || JP_COMMENCE("Window:") || JP_COMMENCE("Input:")
                   || JP_COMMENCE("Audio:") || JP_COMMENCE("VideoOut:")) garde = 1;
        else if (JP_COMMENCE("Stall: ")) { if (atof(l + 7) >= 250) garde = 1; }
        else if (JP_COMMENCE("Memory: RAM")) { if (memoire++ % 12 == 0) garde = 1; }
        else if (JP_COMMENCE("Frame stats: ")) {
            if (images % 12 == 0) {                                           /* une par minute, avec l'heure dans la partie */
                k += (size_t)snprintf(o + k, 64, "[~%d s] ", images * 5);
                garde = 1; coupe = 60;
            }
            ++images;
        }
        if (!garde) continue;
        const size_t m = n < (size_t)coupe ? n : (size_t)coupe;
        memcpy(o + k, l, m); k += m;
        if (k && o[k - 1] == '\r') --k;
        o[k++] = '\n';
    }
    if (k > JP_DEBUT + JP_FIN) {
        static const char trou[] = "\n---- [milieu non envoye] ----\n";
        size_t a = JP_DEBUT, b = k - JP_FIN;
        while (a > 0 && o[a - 1] != '\n') --a;
        while (b < k && o[b - 1] != '\n') ++b;
        memmove(o + a + sizeof trou - 1, o + b, k - b);
        memcpy(o + a, trou, sizeof trou - 1);
        k = a + sizeof trou - 1 + (k - b);
    }
    *taille = k;
    return o;
}
#undef JP_COMMENCE
static void jg_partie(void) {
    char d[700], cle_envoi[80], duree[32], debut_t[40], fin_t[40], genre[32], reste[400];
    if (jeu_ouvert()) return;
    ja_dossier(d, sizeof d);
    char *bj = ja_lire(d, "boot.json", NULL);
    if (!bj) return;
    const long long code = jc_nombre(bj, "exit_code", NULL, 0), pid = jc_nombre(bj, "process_id", NULL, 0);
    jc_nombre(bj, "elapsed_seconds", duree, sizeof duree);
    free(bj);
    if (pid <= 0) return;
    snprintf(cle_envoi, sizeof cle_envoi, "%lld-%s", pid, duree);
    if (ja_deja(d, "partie_envoyee.txt", cle_envoi)) return;
    char *rj = ja_lire(d, "boot.running.json", NULL);                         /* boot.log est-il bien celui de cette partie ? */
    if (!rj) return;
    const long long rpid = jc_nombre(rj, "pid", NULL, 0), ns = jc_nombre(rj, "started_unix_ns", NULL, 0);
    free(rj);
    unsigned long long taille = 0;
    const long long fin = ja_ecrit(d, "boot.log", &taille);
    if (rpid != pid || ns <= 0 || taille > JP_LOG || ja_maintenant() - fin > 3 * 86400) return;
    size_t n, nc; int match, grave;
    char *log = ja_lire(d, "boot.log", &n);
    if (!log) return;
    char *c = jp_compact(log, n, &nc, &match, &grave);
    if (!c) { free(log); return; }
    if (!match && !grave && code == 0) { free(c); free(log); return; }        /* menus seulement, rien a etudier */
    jc_date_texte(ns / 1000000000LL, debut_t, sizeof debut_t); jc_date_texte(fin, fin_t, sizeof fin_t);
    snprintf(reste, sizeof reste, "partie lancee %s\nfin du journal %s\ncode de sortie %lld\nduree %s s\nprobleme dans le journal %s\njournal entier %zu octets\n",
             debut_t, fin_t, code, duree, grave ? "oui" : "non", n);
    const size_t place = nc + 8192;
    char *b = malloc(place);
    if (!b) { free(c); free(log); return; }
    size_t k = ja_entete(b, place, "JOURNAL-PARTIE", reste);
    k += ja_parties(log, b + k);
    k += (size_t)snprintf(b + k, place - k, "---- journal sans les mesures\n");
    memcpy(b + k, c, nc); k += nc;
    free(c); free(log);
    snprintf(genre, sizeof genre, "%lld", code);
    if (ja_envoyer(b, k, "parties", genre)) ja_marquer(d, "partie_envoyee.txt", cle_envoi);
}
static DWORD WINAPI journaux_fil(LPVOID arg) {
    (void)arg;
    for (;;) {
        const LONG v = InterlockedExchange(&ja_voulu, 0);
        if (!v) {
            InterlockedExchange(&ja_actif, 0);
            if (!ja_voulu || InterlockedCompareExchange(&ja_actif, 1, 0)) return 0;   /* une demande arrivee entre les deux ? */
            continue;
        }
        if (v & JA_GEL) jg_gel();
        if (v & JA_COUPE) jg_coupe();
        if (v & JA_PARTIE) jg_partie();
    }
}
static void journaux_demarrer(int quoi) {
    if (cmd[0] || !journaux) return;                                          /* mode essai de l'auteur, ou envois coupes */
    InterlockedOr(&ja_voulu, quoi);
    if (InterlockedCompareExchange(&ja_actif, 1, 0)) return;                  /* le fil en cours la prendra */
    HANDLE h = CreateThread(NULL, 0, journaux_fil, NULL, 0, NULL);
    if (h) CloseHandle(h); else InterlockedExchange(&ja_actif, 0);
}
static void journaux_surveiller(void) {                                       /* pendant la partie : un gel, des qu'il est ecrit */
    static Uint64 vu;
    const Uint64 t = SDL_GetTicks();
    if (t - vu < 10000) return;
    vu = t;
    journaux_demarrer(JA_GEL);
}
/* ---- JOURNAUX-AUTO : fin ----------------------------------------------------------------------------------------- */
/* ---- LANCEUR-DIAG : le jeu demarre-t-il vraiment ? ---------------------------------------------------------------
 * jouer.cmd ecrit dans moteur\analysis\demarrage.txt : « [debut <numero>] » (le numero que le lanceur lui donne dans
 * U3M_LANCE : le fichier d'un autre lancement n'est jamais pris pour celui-ci), puis toute la sortie de
 * tools\probe_uncharted.py, puis « [fin] » quand le script s'arrete. Tant qu'Uncharted.exe n'est pas apparu :
 *   - « [fin] » est la : le script a fini sans lancer le jeu : echec tout de suite (4 s de marge) ;
 *   - rien apres 3 min (le delai d'avant ce lot) : echec, sauf si le script ecrit encore (60 s), 10 min au plus.
 * Mesure du 1er dec. 2026 (PC de l'auteur, fichiers deja en memoire) : prepare.py 0,7 s, link_modules.py 0,6 s,
 * content_profile.py 0,4 s. Le 1er lancement copie en plus 90 Mo (boot_view) : pas mesure, d'ou la marge.
 * A l'echec : l'ecran 5 dit la raison (les erreurs connues, sinon les dernieres lignes) et un rapport part au VPS :
 * PUT /journaux/<pseudo>/<date>-demarrage-<hasard>.txt, en-tete JOURNAL-DEMARRAGE, masque par jc_masquer (IPv4,
 * \Users\<nom>, la cle). Une fois par jour pour une meme raison (analysis\demarrage_envoye.txt). Rien en mode essai
 * (lancer=) ni avec journaux=0. Le jeu chiffre et le dossier qui ne s'ecrit pas, vus avant tout lancement, envoient
 * le meme rapport (genres « chiffre » et « dossier ») : sans lui, plus personne ne saurait que ces cas arrivent. */
#define DEM_ATTENTE_MS 180000
#define DEM_SILENCE_MS 60000
#define DEM_MAX_MS 600000
#define DEM_LIGNES 5
enum { DR_INCONNUE, DR_CHIFFRE, DR_COMBINER, DR_MANQUE, DR_PREPARE, DR_DELAI };
static const char *const DR_NOM[] = {"inconnue", "chiffre", "combiner", "fichier manquant", "preparation", "delai"};
static char dem_id[24];                          /* le numero de ce lancement (U3M_LANCE) */
static int dem_raison, dem_verdict_vu, dem_attente_s;   /* pour l'ecran 5 : la raison ; 1 script fini sans jeu, 2 rien apres le delai */
static char dem_lignes[DEM_LIGNES][200];         /* les dernieres lignes du script */
static int dem_nl;
static char dem_detail[300];                     /* la ligne de l'erreur reconnue */
static char *dem_copie;                          /* le rapport masque, pour le bouton Copier */
static volatile LONG diag_envoi;                 /* le rapport : 0 rien, 1 en route, 2 parti, 3 pas parti */
static void dem_chemin(char *p, size_t n) { snprintf(p, n, "%s\\analysis\\demarrage.txt", dossier_moteur()); }
/* Le journal de CE lancement (1re ligne « [debut <dem_id>] »), fini par un 0 ; NULL s'il manque ou vient d'un autre
 * lancement. *fin : « [fin] » est sa derniere ligne ; *silence : ms depuis sa derniere ecriture (-1 : inconnu). */
static char *dem_lire(size_t *n, int *fin, long long *silence) {
    char p[900], tete[64];
    size_t k = 0;
    *fin = 0; *silence = -1; *n = 0;
    dem_chemin(p, sizeof p);
    char *t = (char *)file_read(p, &k);
    if (!t) return NULL;
    char *z = realloc(t, k + 1);
    if (!z) { free(t); return NULL; }
    t = z; t[k] = 0;
    const int nt = snprintf(tete, sizeof tete, "[debut %s]", dem_id);
    if (!dem_id[0] || strncmp(t, tete, (size_t)nt)) { free(t); return NULL; }
    size_t e = k;
    while (e && (t[e - 1] == '\n' || t[e - 1] == '\r' || t[e - 1] == ' ')) --e;
    *fin = e >= 5 && !strncmp(t + e - 5, "[fin]", 5) && (e == 5 || t[e - 6] == '\n');
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) {
        const long long ec = jc_unix_de(&fa.ftLastWriteTime);
        if (ec > 0) *silence = (ja_maintenant() - ec) * 1000;
    }
    *n = k;
    return t;
}
/* 0 : attendre encore ; 1 : le script a fini sans que le jeu apparaisse ; 2 : rien n'est venu dans le delai */
static int dem_verdict(Uint64 attente, int fin, long long silence) {
    if (fin) return attente >= 4000 ? 1 : 0;
    if (attente < DEM_ATTENTE_MS) return 0;
    if (silence >= 0 && silence < DEM_SILENCE_MS && attente < DEM_MAX_MS) return 0;
    return 2;
}
static const char *dem_cherche(const char *t, const char *motif) {     /* strstr sans la casse */
    const size_t m = strlen(motif);
    for (; *t; ++t) if (!_strnicmp(t, motif, m)) return t;
    return NULL;
}
/* La raison, d'apres le journal du script (t, peut manquer) : la 1re erreur connue et sa ligne, puis les dernieres lignes. */
static void dem_classer(const char *t, int verdict) {
    static const struct { const char *m; int r; } M[] = {
        {"encrypted/compressed SELF", DR_CHIFFRE}, {"Could not combine the game and its update", DR_COMBINER},
        {"FileNotFoundError", DR_MANQUE}, {"No such file or directory", DR_MANQUE}, {"can't open file", DR_MANQUE},
        {"cannot find the path", DR_MANQUE}, {"cannot find the file", DR_MANQUE}, {"prepare failed:", DR_PREPARE}};
    dem_raison = verdict == 2 ? DR_DELAI : DR_INCONNUE; dem_detail[0] = 0; dem_nl = 0;
    if (!t) return;
    for (size_t i = 0; i < sizeof M / sizeof M[0]; ++i) {
        const char *q = dem_cherche(t, M[i].m);
        if (!q) continue;
        while (q > t && q[-1] != '\n') --q;
        snprintf(dem_detail, sizeof dem_detail, "%.*s", (int)strcspn(q, "\r\n"), q);
        dem_raison = M[i].r;
        break;
    }
    const char *l[DEM_LIGNES]; int nl = 0;
    for (const char *q = t; *q;) {
        const size_t m = strcspn(q, "\r\n");
        size_t v = 0;
        while (v < m && (q[v] == ' ' || q[v] == '\t')) ++v;
        if (v < m && strncmp(q, "[debut ", 7) && strncmp(q, "[fin]", 5)) l[nl++ % DEM_LIGNES] = q;
        q += m; while (*q == '\r' || *q == '\n') ++q;
    }
    for (int i = nl > DEM_LIGNES ? nl - DEM_LIGNES : 0; i < nl; ++i)
        snprintf(dem_lignes[dem_nl++], sizeof dem_lignes[0], "%.*s", (int)strcspn(l[i % DEM_LIGNES], "\r\n"), l[i % DEM_LIGNES]);
}
typedef struct { char *b; size_t k; char genre[16], cle[160], d[900]; } DiagEnvoi;
static DWORD WINAPI diag_fil(LPVOID x) {
    DiagEnvoi *e = (DiagEnvoi *)x;
    const int ok = ja_envoyer(e->b, e->k, "journaux", e->genre);      /* masque, envoie, libere e->b */
    if (ok) ja_marquer(e->d, "demarrage_envoye.txt", e->cle);
    InterlockedExchange(&diag_envoi, ok ? 2 : 3);
    free(e);
    if (ev_annuaire) { SDL_Event ev; SDL_zero(ev); ev.type = ev_annuaire; SDL_PushEvent(&ev); }   /* l'ecran dit « Rapport envoye » */
    return 0;
}
static long long diag_taille(const char *d, const char *f) {
    char p[1000]; WIN32_FILE_ATTRIBUTE_DATA fa;
    snprintf(p, sizeof p, "%s\\%s", d, f);
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) return -1;
    return (long long)(((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow);
}
/* Le rapport : en-tete, ce que valent les trois executables (taille, chiffre ou non) dans le jeu et dans la mise a jour,
 * puis le journal du script (debut et fin). Garde sa copie masquee pour Copier ; l'envoi part dans un fil. */
static void diag_rapport(const char *genre, const char *raison, const char *journal, size_t nj) {
    char reste[5200], win[48] = "?", d[900], cle_envoi[160];
    int k = 0;
    {
        typedef LONG (WINAPI *RtlGV)(OSVERSIONINFOW *);
        HMODULE nt = GetModuleHandleA("ntdll.dll");
        RtlGV f_rgv = nt ? (RtlGV)(void (*)(void))GetProcAddress(nt, "RtlGetVersion") : NULL;
        OSVERSIONINFOW v; memset(&v, 0, sizeof v); v.dwOSVersionInfoSize = sizeof v;
        if (f_rgv && !f_rgv(&v)) snprintf(win, sizeof win, "%lu.%lu.%lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    }
    k += snprintf(reste + k, sizeof reste - (size_t)k, "genre %s\nraison %s\n", genre, raison);
    if (!strcmp(genre, "demarrage"))
        k += snprintf(reste + k, sizeof reste - (size_t)k, "verdict %s\nattente %d s\nligne %s\n",
                      dem_verdict_vu == 1 ? "le script a fini sans lancer le jeu" : "rien apres le delai", dem_attente_s,
                      dem_detail[0] ? dem_detail : "-");
    {
        char tid[16] = "", ver[16] = "";
        if (jeu[0]) { sfo_valeur(jeu, "TITLE_ID", tid, sizeof tid); sfo_valeur(jeu, "APP_VER", ver, sizeof ver); }
        k += snprintf(reste + k, sizeof reste - (size_t)k, "lanceur %s\njeu %s\ntitre du jeu %s, version %s\nmise a jour %s (etat %d)\nmoteur %s\nwindows %s\n",
                      base_dir, jeu[0] ? jeu : "-", tid[0] ? tid : "?", ver[0] ? ver : "?", maj[0] ? maj : "-", maj_etat, dossier_moteur(), win);
    }
    for (int o = 0; o < 2; ++o) {
        const char *dd = o ? maj : jeu;
        if (!dd[0]) continue;
        for (int i = 0; i < N_SELF && k < (int)sizeof reste - 400; ++i) {
            char p[1000]; snprintf(p, sizeof p, "%s\\%s", dd, SELF_FICHIERS[i]);
            const int c = self_chiffre(p);
            k += snprintf(reste + k, sizeof reste - (size_t)k, "%s %s : %lld octets, %s\n", o ? "mise a jour" : "jeu", SELF_FICHIERS[i],
                          diag_taille(dd, SELF_FICHIERS[i]), c == 1 ? "CHIFFRE" : c == 0 ? "pas chiffre" : "absent");
        }
    }
    if (k >= (int)sizeof reste) k = (int)sizeof reste - 1;
    size_t ft = 0, dq = nj;
    if (journal && nj) ja_bornes(journal, nj, 120, 300, &ft, &dq);
    const size_t place = (size_t)k + nj + 1024;
    char *b = malloc(place);
    if (!b) return;
    size_t n = ja_entete(b, place, "JOURNAL-DEMARRAGE", reste);
    if (journal && nj) {
        memcpy(b + n, journal, ft); n += ft;
        if (dq > ft) n += (size_t)snprintf(b + n, place - n, "[... %zu octets sautes ...]\n", dq - ft);
        memcpy(b + n, journal + dq, nj - dq); n += nj - dq;
    } else n += (size_t)snprintf(b + n, place - n, "(pas de journal du script de demarrage)\n");
    {   /* la copie masquee, pour le bouton Copier (meme en mode essai) */
        size_t nm = 0;
        free(dem_copie);
        dem_copie = jc_masquer(b, n, &nm);
    }
    InterlockedExchange(&diag_envoi, 0);
    if (cmd[0] || !journaux) { free(b); return; }                             /* mode essai de l'auteur, ou envois coupes */
    SYSTEMTIME t; GetSystemTime(&t);
    snprintf(d, sizeof d, "%s\\analysis", dossier_moteur());
    snprintf(cle_envoi, sizeof cle_envoi, "%s|%s|%04d%02d%02d", genre, raison, t.wYear, t.wMonth, t.wDay);
    if (ja_deja(d, "demarrage_envoye.txt", cle_envoi)) { free(b); InterlockedExchange(&diag_envoi, 2); return; }   /* deja parti aujourd'hui */
    DiagEnvoi *e = (DiagEnvoi *)calloc(1, sizeof *e);
    if (!e) { free(b); return; }
    e->b = b; e->k = n;
    snprintf(e->genre, sizeof e->genre, "%s", genre);
    snprintf(e->cle, sizeof e->cle, "%s", cle_envoi);
    snprintf(e->d, sizeof e->d, "%s", d);
    InterlockedExchange(&diag_envoi, 1);
    HANDLE th = CreateThread(NULL, 0, diag_fil, e, 0, NULL);
    if (th) CloseHandle(th); else { free(e->b); free(e); InterlockedExchange(&diag_envoi, 3); }
}
/* Le tout premier lancement depuis le zip ou un dossier qui ne s'ecrit pas, le jeu pas encore choisi : une boite de
 * Windows (les images du lanceur viennent du jeu), puis le lanceur se ferme. Le rapport part pendant que le joueur lit. */
static void dossier_boite(void) {
    char m[1900];
    diag_rapport("dossier", dossier_pb == DG_TEMP ? "dossier temporaire" : "dossier non inscriptible", NULL, 0);
    snprintf(m, sizeof m, "%s\n\n%s\n\n%s", dossier_pb == DG_TEMP ? tr(DGT_TEMP1) : tr(DGT_FIGE1),
             dossier_pb == DG_TEMP ? tr(DGT_TEMP2) : tr(DGT_FIGE2), base_dir);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer", m, NULL);
}
/* ---- LANCEUR-DIAG : fin du suivi ---- */
static DWORD WINAPI journal_crash_fil(LPVOID arg) {
    (void)arg;
    char d[700], p[800], cle_partie[96], duree[32], marque[128] = "";
    snprintf(d, sizeof d, "%s\\analysis\\big3-ps4_Shipping", dossier_moteur());
    snprintf(p, sizeof p, "%s\\boot.json", d);
    size_t nj; char *json = (char *)file_read(p, &nj);
    if (!json) return 0;
    char *json0 = realloc(json, nj + 1); if (!json0) { free(json); return 0; } json = json0; json[nj] = 0;
    const long long code = jc_nombre(json, "exit_code", NULL, 0), pid = jc_nombre(json, "process_id", NULL, 0);
    jc_nombre(json, "elapsed_seconds", duree, sizeof duree);
    free(json);
    if (code == 0 || (code == -1 && pid == -1)) return 0;                      /* partie finie normalement, ou rien de lisible */
    snprintf(cle_partie, sizeof cle_partie, "%lld-%s", pid, duree);
    snprintf(p, sizeof p, "%s\\journal_envoye.txt", d);
    FILE *f = fopen(p, "rb");
    if (f) { if (!fgets(marque, sizeof marque, f)) marque[0] = 0; fclose(f); }
    marque[strcspn(marque, "\r\n")] = 0;
    if (!strcmp(marque, cle_partie)) return 0;                              /* deja envoye */
    snprintf(p, sizeof p, "%s\\boot.log", d);
    size_t n; char *log = (char *)file_read(p, &n);
    if (!log) return 0;
    /* debut (JC_TETE lignes) + fin (JC_QUEUE lignes) ; tout si c'est court */
    size_t fin_tete = 0; int l = 0;
    while (fin_tete < n && l < JC_TETE) if (log[fin_tete++] == '\n') ++l;
    size_t debut_queue = n; l = 0;
    while (debut_queue > fin_tete && l <= JC_QUEUE) if (log[--debut_queue] == '\n') ++l;
    if (debut_queue < n && log[debut_queue] == '\n') ++debut_queue;
    /* JC-PARTIE : debut de la partie plantee, fin du journal, version du paquet de cette partie */
    long long debut = -1, fin_s = -1;
    char lancee[40], fin[40], paquet_partie[64] = "?";
    snprintf(p, sizeof p, "%s\\boot.running.json", d);
    char *rj = (char *)file_read(p, NULL);                                    /* file_read finit par un 0 */
    if (rj) {
        if (jc_nombre(rj, "pid", NULL, 0) == pid) {
            const long long ns = jc_nombre(rj, "started_unix_ns", NULL, 0);
            if (ns > 0) debut = ns / 1000000000LL;
        }
        free(rj);
    }
    WIN32_FILE_ATTRIBUTE_DATA fa;
    snprintf(p, sizeof p, "%s\\boot.log", d);
    if (GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) fin_s = jc_unix_de(&fa.ftLastWriteTime);
    jc_date_texte(debut, lancee, sizeof lancee);
    jc_date_texte(fin_s, fin, sizeof fin);
    snprintf(p, sizeof p, "%s\\partie_lancee.txt", d);
    if ((f = fopen(p, "rb"))) {
        char l[160], v[64] = ""; long long clic = -1;
        while (fgets(l, sizeof l, f)) {
            l[strcspn(l, "\r\n")] = 0;
            if (!strncmp(l, "paquet ", 7)) snprintf(v, sizeof v, "%s", l + 7);
            else if (!strncmp(l, "lancee ", 7)) clic = strtoll(l + 7, NULL, 10);
        }
        fclose(f);
        if (v[0] && clic > 0 && debut > 0 && debut >= clic - 5 && debut - clic <= 900)    /* c'est bien cette partie */
            snprintf(paquet_partie, sizeof paquet_partie, "%s", v);
    }
    char entete[1000];
    SYSTEMTIME t; GetSystemTime(&t);
    const int coupe = debut_queue > fin_tete;
    snprintf(entete, sizeof entete,
             "JOURNAL-CRASH Uncharted Multiplayer\npseudo %s\npaquet de la partie %s\npaquet a l'envoi %s\npartie lancee %s\n"
             "fin du journal %s\ncode de sortie %lld\nduree %s s\nenvoye %04d-%02d-%02d %02d:%02d:%02d UTC\n"
             "journal : %zu octets%s\n----\n",
             pseudo[0] ? pseudo : "?", paquet_partie, paquet_version[0] ? paquet_version : "?", lancee, fin, code, duree,
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, n, coupe ? " (debut et fin seulement)" : "");
    const char *trou = "\n---- [milieu du journal non envoye] ----\n";
    /* JC-TAILLE (16 nov. 2026) : sans coupe, c'est tout le journal (n octets) qui est copie plus bas, pas fin_tete.
     * Avant, un journal de 251 a ~3250 lignes debordait du tampon : tas corrompu, le lanceur plantait a chaque
     * ouverture (journal jamais marque envoye). Signale par Terry209 le 16 nov. ; reproduit avec la -4 (0xC0000374). */
    const size_t brut = strlen(entete) + (coupe ? fin_tete + strlen(trou) + (n - debut_queue) : n);
    char *b = malloc(brut + 1);
    if (!b) { free(log); return 0; }
    size_t k = 0;
    memcpy(b + k, entete, strlen(entete)); k += strlen(entete);
    if (coupe) {
        memcpy(b + k, log, fin_tete); k += fin_tete;
        memcpy(b + k, trou, strlen(trou)); k += strlen(trou);
        memcpy(b + k, log + debut_queue, n - debut_queue); k += n - debut_queue;
    } else { memcpy(b + k, log, n); k += n; }
    free(log);
    size_t nm; char *m = jc_masquer(b, k, &nm);
    free(b);
    if (!m) return 0;
    char h[17]; hasard_hex(h, 8);
    char chemin[200];
    snprintf(chemin, sizeof chemin, "/journaux/%s/%04d%02d%02d-%02d%02d%02d-%lld-%s.txt", pseudo_valide(pseudo) ? pseudo : "inconnu",
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, code, h);
    const int ok = jc_put_insister(chemin, m, nm);
    free(m);
    if (ok) {
        snprintf(p, sizeof p, "%s\\journal_envoye.txt", d);
        if ((f = fopen(p, "wb"))) { fprintf(f, "%s\n", cle_partie); fclose(f); }
    }
    return 0;
}
static void journal_crash_demarrer(void) {
    if (cmd[0] || !journaux) return;                                                       /* mode essai de l'auteur */
    HANDLE h = CreateThread(NULL, 0, journal_crash_fil, NULL, 0, NULL);
    if (h) CloseHandle(h);
}
/* ---- JOURNAL-CRASH : fin ----------------------------------------------------------------------------------------- */
/* ---- RAPPORT-INSTALL (15 nov. 2026, soir) -------------------------------------------------------------------------
 * Un joueur restait bloque a 5 % (fin du morceau 1 sur 23) sans qu'on sache si c'etait l'installation ou le morceau 2.
 * Quand l'installation des donnees s'arrete (etat 3) ou ne bouge plus depuis 5 min, le lanceur envoie au VPS un court
 * rapport : PUT /journaux/<pseudo>/<date>-install-<hasard>.txt (en-tete JOURNAL-INSTALLATION, format dans
 * C:\UC3_PS4_MP\atelier\2026-11-15_rapport_installation\FORMAT.md ; le centre le lit dans l'onglet Plantages).
 * Masque comme JOURNAL-CRASH (IPv4, \Users\<nom>). Une seule fois par jour pour un meme probleme
 * (donnees\rapport_envoye.txt). Le texte est fait tout de suite, l'envoi part dans un fil : l'ecran n'attend pas. */
#define RI_QUEUE 60                     /* lignes de la fin de donnees\tar_sortie.txt (EXTRAIRE-INTERNE) */
typedef struct { char *texte; size_t n; char chemin[200], cle[400], marque[800]; } RiEnvoi;
static DWORD WINAPI rapport_installation_fil(LPVOID x) {
    RiEnvoi *e = (RiEnvoi *)x;
    if (jc_put(e->chemin, e->texte, e->n)) {
        FILE *f = fopen(e->marque, "wb");
        if (f) { fprintf(f, "%s\n", e->cle); fclose(f); }
    }
    free(e->texte); free(e);
    return 0;
}
static void rapport_installation(const char *etape) {
    if (cmd[0] || !etape || !journaux) return;                                             /* mode essai de l'auteur */
    SYSTEMTIME t; GetSystemTime(&t);
    const int i = ri_morceau;
    char msg[200], cle[400], marque[400] = "", p[800];
    snprintf(msg, sizeof msg, "%s", dl_msg);
    msg[strcspn(msg, "\r\n")] = 0;
    snprintf(cle, sizeof cle, "%s|%s|%d|%s|%04d%02d%02d", dl_version, etape, i, msg, t.wYear, t.wMonth, t.wDay);
    snprintf(p, sizeof p, "%sdonnees\\rapport_envoye.txt", base_dir);
    FILE *f = fopen(p, "rb");
    if (f) { if (!fgets(marque, sizeof marque, f)) marque[0] = 0; fclose(f); }
    marque[strcspn(marque, "\r\n")] = 0;
    if (!strcmp(marque, cle)) return;                                         /* deja envoye aujourd'hui */
    /* Windows (RtlGetVersion : la vraie version, sans manifeste), place libre, dossier */
    char win[48] = "?";
    {
        typedef LONG (WINAPI *RtlGV)(OSVERSIONINFOW *);
        HMODULE nt = GetModuleHandleA("ntdll.dll");
        RtlGV f_rgv = nt ? (RtlGV)(void (*)(void))GetProcAddress(nt, "RtlGetVersion") : NULL;
        OSVERSIONINFOW v; memset(&v, 0, sizeof v); v.dwOSVersionInfoSize = sizeof v;
        if (f_rgv && !f_rgv(&v)) snprintf(win, sizeof win, "%lu.%lu.%lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    }
    char place[48] = "?";
    ULARGE_INTEGER libre;
    if (base_dir[0] && GetDiskFreeSpaceExA(base_dir, &libre, NULL, NULL))
        snprintf(place, sizeof place, "%.1f Go sur %c:", (double)libre.QuadPart / 1e9, base_dir[1] == ':' ? base_dir[0] : '?');
    char morceau[120] = "-", code_http[16] = "-", err_win[16] = "-", tar_code[32] = "-";
    if (i >= 0 && i < dl_nt) snprintf(morceau, sizeof morceau, "%d sur %d : %s", i + 1, dl_nt, dl_travail[i].nom);   /* PAQUET-NEUF */
    if (ri_code_http >= 0) snprintf(code_http, sizeof code_http, "%ld", (long)ri_code_http);
    if (ri_err_win) snprintf(err_win, sizeof err_win, "%lu", (unsigned long)ri_err_win);
    if (ri_tar_code >= 0) snprintf(tar_code, sizeof tar_code, "%ld", (long)ri_tar_code);
    const double secondes = ri_debut ? (double)(GetTickCount64() - ri_debut) / 1000.0 : 0;
    const int bloque = !strcmp(etape, "bloque");
    char ecrit[48] = "", en_cours[48] = "";
    if (ri_ecriture_err) snprintf(ecrit, sizeof ecrit, "ecriture impossible errno %d\n", ri_ecriture_err);
    if (bloque) snprintf(en_cours, sizeof en_cours, " [en cours : %s]", ri_etape);
    char tete[2600];
    int nt = snprintf(tete, sizeof tete,
        "JOURNAL-INSTALLATION Uncharted Multiplayer\npseudo %s\npaquet %s\ndonnees %s\ninstallation %s\netape %s\nmorceau %s\nmessage %s%s\n"
        "adresse %s\ncode http %s\nerreur windows %s\nwindows %s\ntar %s, code de sortie %s\nplace libre %s\n"
        "dossier %s (%u caracteres)\n%srecu %lld octets en %.0f s\nenvoye %04d-%02d-%02d %02d:%02d:%02d UTC\n----\n",
        pseudo[0] ? pseudo : "?", paquet_version[0] ? paquet_version : "?", dl_version[0] ? dl_version : "?",
        dl_mode_neuf ? "neuf" : "chaine", etape,                                           /* PAQUET-NEUF */
        morceau, msg[0] ? msg : "-", en_cours, ri_hote[0] ? ri_hote : "-", code_http, err_win, win,
        "interne", tar_code, place, base_dir, (unsigned)strlen(base_dir), ecrit,
        (long long)dl_fait, secondes, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (nt < 0 || nt >= (int)sizeof tete) nt = (int)strlen(tete);
    /* la fin de donnees\tar_sortie.txt, si l'extraction a tourne pour ce morceau */
    size_t ns = 0; char *so = NULL;
    if (ri_tar_code != -1) {
        snprintf(p, sizeof p, "%sdonnees\\tar_sortie.txt", base_dir);
        so = (char *)file_read(p, &ns);
    }
    size_t debut = 0;
    if (so) {
        int l = 0; debut = ns;
        while (debut > 0 && l <= RI_QUEUE) if (so[--debut] == '\n') ++l;
        if (debut < ns && so[debut] == '\n') ++debut;
        if (ns - debut > 16000) debut = ns - 16000;
    }
    const size_t brut = (size_t)nt + (so ? ns - debut : 0);
    char *b = malloc(brut + 1);
    if (!b) { free(so); return; }
    memcpy(b, tete, (size_t)nt);
    if (so) memcpy(b + nt, so + debut, ns - debut);
    free(so);
    size_t nm; char *m = jc_masquer(b, brut, &nm);
    free(b);
    if (!m) return;
    RiEnvoi *e = (RiEnvoi *)calloc(1, sizeof *e);
    if (!e) { free(m); return; }
    e->texte = m; e->n = nm;
    char h[17]; hasard_hex(h, 8);
    snprintf(e->chemin, sizeof e->chemin, "/journaux/%s/%04d%02d%02d-%02d%02d%02d-install-%s.txt",
             pseudo_valide(pseudo) ? pseudo : "inconnu", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, h);
    snprintf(e->cle, sizeof e->cle, "%s", cle);
    snprintf(e->marque, sizeof e->marque, "%sdonnees\\rapport_envoye.txt", base_dir);
    HANDLE th = CreateThread(NULL, 0, rapport_installation_fil, e, 0, NULL);
    if (th) CloseHandle(th); else { free(e->texte); free(e); }
}
/* Chaque tour de la boucle : l'installation des donnees ne bouge plus depuis 5 min (ni octet ni message) ? */
static void rapport_installation_surveiller(void) {
    static LONG64 vu_fait = -1;
    static char vu_msg[200];
    static ULONGLONG depuis;
    static int envoye;
    if (dl_etat != 1 || dl_quoi != 0) { vu_fait = -1; envoye = 0; return; }
    const ULONGLONG maintenant = GetTickCount64();
    if (dl_fait != vu_fait || strcmp(dl_msg, vu_msg)) {
        vu_fait = dl_fait; snprintf(vu_msg, sizeof vu_msg, "%s", dl_msg); depuis = maintenant; envoye = 0;
        return;
    }
    if (!envoye && maintenant - depuis > 300000) { envoye = 1; rapport_installation("bloque"); }
}
/* ---- RAPPORT-INSTALL : fin ---------------------------------------------------------------------------------------- */
/* reserve le pseudo de ce PC : 1 inscrit, 0 refuse (inscription_erreur), -1 annuaire injoignable */
/* une demande d'inscription du pseudo avec la cle k : 1 ok, 0 refuse (rep dit pourquoi), -1 annuaire injoignable */
static int inscrire_avec(const char *k, char *rep, size_t n) {
    char p[64], c[96], j[96], corps[400];
    enc(p, sizeof p, pseudo); enc(c, sizeof c, k); enc(j, sizeof j, discord_jeton);
    snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\ndiscord=%s\n", p, c, j);
    if (!api("/inscription", corps, rep, n)) return -1;
    return !strncmp(rep, "ok", 2);
}
/* avec_avant (CODE-SECOURS) : sur « pris », les cles d'avant de ce PC sont essayees ; celle qui marche redevient la cle */
static int inscrire2(int avec_avant) {
    char rep[512];
    if (strlen(cle) < 32) { hasard_hex(cle, 16); inscrit = 0; }
    int r = inscrire_avec(cle, rep, sizeof rep);
    if (r < 0) return -1;
    if (!r && avec_avant && strstr(rep, "pris"))
        for (int i = 0; i < N_CLES_AVANT && !r; ++i) {
            char rep2[512], t[sizeof cle];
            if (strlen(cles_avant[i]) < 32 || inscrire_avec(cles_avant[i], rep2, sizeof rep2) != 1) continue;
            snprintf(t, sizeof t, "%s", cle);
            snprintf(cle, sizeof cle, "%s", cles_avant[i]);
            snprintf(cles_avant[i], sizeof cles_avant[i], "%s", t);
            memcpy(rep, rep2, sizeof rep);
            r = 1;
        }
    inscription_pris = 0;
    if (r) {
        inscrit = 1;
        discord_jeton[0] = 0;
        inscription_erreur[0] = 0;
        char *d = strstr(rep, "\nD\t");
        if (d) {
            d += 3;
            char *fin = strchr(d, '\n'); if (fin) *fin = 0;
            if (strcmp(d, "-")) snprintf(discord_nom, sizeof discord_nom, "%s", d);
        }
        return 1;
    }
    inscription_pris = strstr(rep, "pris") != NULL;     /* CODE-SECOURS : l'assistant propose alors le code de secours */
    snprintf(inscription_erreur, sizeof inscription_erreur, "%s", inscription_pris ?
             tr("Ce pseudo est déjà pris : choisissez-en un autre.") : tr("Ce pseudo est refusé par le serveur."));
    return 0;
}
static int inscrire(void) { return inscrire2(1); }
/* ---- PRESENCE (15 nov. 2026, PR-2) ----------------------------------------------------------------------------------
 * Comme la PS3 (psn_rich_presence_builder 0x300538, porte dans le moteur, bloc PR de runtime_u3mp.c) : le jeu ecrit son
 * etat (0x60 octets, toutes les 5 s) dans presence.txt du dossier que le lanceur lui donne (GOW3_U3MP_PRESENCE, celui de
 * boot.json). Le lanceur reste ouvert, reduit, pendant la partie : son fil de l'annuaire envoie cet etat au VPS
 * (/presence, pseudo + cle) et ecrit pour le jeu amis_presence.txt (pseudo, 0 hors ligne / 1 en ligne / 2 dans le jeu,
 * les 0x60 octets ou -) depuis /joueurs. La fenetre Amis et messages lit les memes octets : salon, recherche de partie,
 * en partie, cinema, groupe. Un ancien annuaire (sans /presence ni 6e colonne) laisse « Dans le jeu » sans detail. */
static char pres_dossier[800];
static volatile LONG jeu_actif;                    /* 1 : Uncharted.exe tourne, lance par ce lanceur */
static void pres_dossier_fixer(void) {
    snprintf(pres_dossier, sizeof pres_dossier, "%s\\analysis\\big3-ps4_Shipping", dossier_moteur());
}
/* presence.txt du jeu, s'il a moins de 20 s : les 0x60 octets en hex (192 caracteres) ; 0 sinon. */
static int pres_lire(char *hex, size_t n) {
    char p[900], l[512];
    snprintf(p, sizeof p, "%s\\presence.txt", pres_dossier);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return 0;
    FILETIME mt; GetSystemTimeAsFileTime(&mt);
    ULARGE_INTEGER u0, u1;
    u0.LowPart = a.ftLastWriteTime.dwLowDateTime; u0.HighPart = a.ftLastWriteTime.dwHighDateTime;
    u1.LowPart = mt.dwLowDateTime; u1.HighPart = mt.dwHighDateTime;
    if (u1.QuadPart > u0.QuadPart + 20ULL * 10000000ULL) return 0;                    /* plus de 20 s : perime */
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    int ok = 0;
    while (!ok && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!strncmp(l, "data ", 5) && strlen(l + 5) == 0xc0 && n > 0xc0) {
            ok = 1;
            for (int i = 0; i < 0xc0 && ok; ++i) ok = isxdigit((unsigned char)l[5 + i]) != 0;
            if (ok) snprintf(hex, n, "%s", l + 5);
        }
    }
    fclose(f);
    return ok;
}
/* amis_presence.txt pour le jeu (sous verrou) : tous les joueurs de /joueurs, sauf soi. Ecrit en entier puis renomme. */
static void pres_amis_ecrire(void) {
    char t[900], p[900];
    snprintf(t, sizeof t, "%s\\amis_presence.tmp", pres_dossier);
    snprintf(p, sizeof p, "%s\\amis_presence.txt", pres_dossier);
    FILE *f = fopen(t, "wb");
    if (!f) return;
    for (int i = 0; i < jl_n; ++i) {
        const JoueurL *j = &jl[i];
        if (!_stricmp(j->pseudo, pseudo)) continue;
        int etat = j->etat == 'j' ? 2 : j->etat == 'l' ? 1 : 0;
        if (etat == 2 && !strcmp(j->pres, "salon")) etat = 3;     /* connecte au salon, sans octets (ancien lanceur) */
        fprintf(f, "%s\t%d\t%s\n", j->pseudo, etat, etat == 2 && strlen(j->pres) == 0xc0 ? j->pres : "-");
    }
    if (fclose(f)) return;
    MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING);
}
/* AMIS-DIRECT (16 nov. 2026) : la liste d'amis pour le jeu (sous verrou), amis.txt, un pseudo par ligne, reecrit quand
 * elle change pendant la partie. Le jeu (bloc AMIS-DIRECT du moteur) ajoute a l'onglet Friends un ami qu'il n'a pas,
 * comme la PS3 ajoute un ami a son evenement de presence du PSN (0x295480 -> 0x2ff548). Vide au lancement (lancer). */
static char amis_donnes[sizeof amis] = "\x01";
static void pres_amis_liste(void) {
    if (!strcmp(amis_donnes, amis)) return;
    char t[900], p[900];
    snprintf(t, sizeof t, "%s\\amis.tmp", pres_dossier);
    snprintf(p, sizeof p, "%s\\amis.txt", pres_dossier);
    FILE *f = fopen(t, "wb");
    if (!f) return;
    for (const char *x = amis; *x;) {
        const size_t n = strcspn(x, ",");
        if (n) fprintf(f, "%.*s\n", (int)n, x);
        x += n;
        if (*x == ',') ++x;
    }
    if (fclose(f) || !MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING)) return;
    snprintf(amis_donnes, sizeof amis_donnes, "%s", amis);
}
/* ENLIGNE (17 nov. 2026, demande de l'auteur) : avec le reglage « Onglet Friends : tous en ligne » (actif par defaut), les
 * joueurs dans le jeu (etat « jeu » de l'annuaire) qui ne sont pas des amis, pour le jeu (sous verrou), en_ligne.txt, un
 * pseudo par ligne, 100 au plus. Le jeu (bloc ENLIGNE du moteur) les montre dans Friends tant qu'ils sont en ligne, apres
 * les amis. Reglage coupe : fichier vide, le jeu les retire. Reecrit quand la liste change ; vide au lancement (lancer). */
static int est_ami(const char *p);
static char en_ligne_donnes[17 * 100 + 2] = "\x01";
static void pres_en_ligne_liste(void) {
    char liste[sizeof en_ligne_donnes] = "";
    size_t n = 0;
    for (int i = 0; tous_friends && i < jl_n; ++i) {
        const JoueurL *j = &jl[i];
        const size_t l = strlen(j->pseudo);
        if (j->etat != 'j' || !l || !_stricmp(j->pseudo, pseudo) || est_ami(j->pseudo)) continue;
        if (n + l + 2 >= sizeof liste) break;
        memcpy(liste + n, j->pseudo, l);
        n += l;
        liste[n++] = '\n';
        liste[n] = 0;
    }
    if (!strcmp(en_ligne_donnes, liste)) return;
    char t[900], p[900];
    snprintf(t, sizeof t, "%s\\en_ligne.tmp", pres_dossier);
    snprintf(p, sizeof p, "%s\\en_ligne.txt", pres_dossier);
    FILE *f = fopen(t, "wb");
    if (!f) return;
    fputs(liste, f);
    if (fclose(f) || !MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING)) return;
    snprintf(en_ligne_donnes, sizeof en_ligne_donnes, "%s", liste);
}
/* L'etat d'un joueur pour la fenetre Amis et messages (activite +4, groupe +5, mode +8 des octets du jeu). */
static int pres_octet(const char *hex, int i) {
    int v = 0;
    for (int k = 0; k < 2; ++k) {
        const char c = hex[2 * i + k];
        v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
    }
    return v;
}
static void pres_texte(const JoueurL *j, char *t, size_t n) {
    if (j->etat != 'j') { snprintf(t, n, "%s", tr("En ligne")); return; }
    if (strlen(j->pres) != 0xc0) { snprintf(t, n, "%s", tr("Dans le jeu")); return; }
    const int act = pres_octet(j->pres, 4), groupe = pres_octet(j->pres, 5), mode = pres_octet(j->pres, 8);
    const char *quoi = act == 0 ? tr("Dans le salon") : act == 1 ? tr("En recherche")
                     : act == 2 ? (mode == 2 ? tr("En partie perso") : tr("En partie")) : act == 3 ? tr("Cinéma") : tr("Dans le jeu");
    if (groupe > 1) { char g[48]; snprintf(g, sizeof g, tr(" - groupe de %d"), groupe); snprintf(t, n, "%s%s", quoi, g); }
    else snprintf(t, n, "%s", quoi);
}
/* ---- PRESENCE : fin -------------------------------------------------------------------------------------------------- */
/* ---- AMIS-SRV (23 nov. 2026, nouveau lanceur) : la liste d'amis est a l'annuaire ---------------------------------------
 * Avant : les amis etaient les pseudos de la cle amis= de l'ini, ajoutes d'un clic sans l'accord de l'autre, et le fil
 * lisait tous les inscrits (/joueurs). Maintenant l'annuaire (annuaire.py v2) garde la liste : une demande, puis l'accord
 * de l'autre, comme sur le PSN. /amis rend mes amis (A), mes demandes recues (R) et envoyees (S), les joueurs en ligne
 * qui ne sont pas mes amis (E), les expediteurs de messages non lus hors de ces lignes (M), puis N (non lus, Discord,
 * demandes recues, liste de l'ini reprise). La cle amis= de l'ini devient une copie de la liste du serveur : elle sert
 * au lancement du jeu (GOW3_U3MP_FRIENDS) et quand l'annuaire ne repond pas.
 * Reprise : tant que N dit 0, l'ancienne liste de l'ini part une fois a /amis_reprendre (chaque nom devient une demande,
 * ou un ami tout de suite si l'autre l'avait aussi).
 * Un annuaire d'avant (pas de /amis : 404) : /joueurs comme avant, les amis de l'ini, sans demandes ni recherche.
 * Le jeu parle aussi a l'annuaire lui-meme (bloc AMIS-SRV du moteur) : tant que son fichier annuaire_moteur.txt est
 * frais, ce fil n'envoie plus la presence et n'ecrit plus les fichiers du jeu. */
static int dem_recues, amis_en_ligne;              /* demandes d'ami recues ; amis en jeu ou en ligne */
static int annuaire_v2 = -1;                       /* -1 pas encore su, 1 l'annuaire a /amis, 0 un annuaire d'avant */
static int repris_srv;                             /* la liste de l'ini est reprise par l'annuaire (N) */
static JoueurL trouves[24];                        /* Chercher : les pseudos trouves */
static int trouves_n;
static char cherche[20], cherche_fait[20] = "\x01";   /* le texte tape ; celui de la derniere recherche faite */
static int moteur_fait(void) {                     /* annuaire_moteur.txt du jeu a moins de 20 s */
    char p[900];
    snprintf(p, sizeof p, "%s\\annuaire_moteur.txt", pres_dossier);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!pres_dossier[0] || !GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return 0;
    FILETIME mt; GetSystemTimeAsFileTime(&mt);
    ULARGE_INTEGER u0, u1;
    u0.LowPart = a.ftLastWriteTime.dwLowDateTime; u0.HighPart = a.ftLastWriteTime.dwHighDateTime;
    u1.LowPart = mt.dwLowDateTime; u1.HighPart = mt.dwHighDateTime;
    return u1.QuadPart <= u0.QuadPart + 20ULL * 10000000ULL;
}
/* sous verrou : la reponse de /amis (ou de /joueurs pour un annuaire d'avant) dans jl */
static void amis_lire(char *rep) {
    static char nouveaux[sizeof amis];
    size_t na = 0;
    int v2 = 0;
    nouveaux[0] = 0;
    jl_n = 0; dem_recues = 0; amis_en_ligne = 0;
    for (char *l = rep; l && *l;) {
        char *nl = strchr(l, '\n'); if (nl) *nl = 0;
        char *f[7]; const int n = champs(l, f, 7);
        const char t = f[0][1] ? 0 : f[0][0];
        if ((t == 'A' || t == 'E' || t == 'J') && n >= 5 && jl_n < JL_MAX) {
            JoueurL *j = &jl[jl_n++];
            memset(j, 0, sizeof *j);
            snprintf(j->pseudo, sizeof j->pseudo, "%s", f[3]);
            j->etat = f[1][0]; j->vu = atoi(f[2]); j->non_lus = atoi(f[4]);
            if (n >= 6 && (strlen(f[5]) == 0xc0 || !strcmp(f[5], "salon"))) snprintf(j->pres, sizeof j->pres, "%s", f[5]);
            j->rel = t == 'A' ? 'a' : t == 'E' ? 'e' : est_ami(j->pseudo) ? 'a' : 'e';
            if (j->rel == 'a') {
                amis_en_ligne += j->etat == 'j' || j->etat == 'l';
                const size_t lp = strlen(j->pseudo);
                if (t == 'A' && na + lp + 2 < sizeof nouveaux) {
                    if (na) nouveaux[na++] = ',';
                    memcpy(nouveaux + na, j->pseudo, lp + 1); na += lp;
                }
            }
        } else if ((t == 'R' || t == 'S' || t == 'M') && n >= 3 && jl_n < JL_MAX) {
            JoueurL *j = &jl[jl_n++];
            memset(j, 0, sizeof *j);
            snprintf(j->pseudo, sizeof j->pseudo, "%s", f[1]);
            j->etat = 'h';
            j->rel = t == 'R' ? 'r' : t == 'S' ? 's' : 'm';
            if (t == 'M') { j->non_lus = atoi(f[2]); j->vu = n >= 4 ? atoi(f[3]) : 0; }
            else j->vu = atoi(f[2]);                       /* l'age de la demande */
            dem_recues += t == 'R';
        } else if (t == 'N' && n >= 2) {
            non_lus_total = atoi(f[1]);
            if (n >= 3 && strcmp(f[2], "-")) snprintf(discord_nom, sizeof discord_nom, "%s", f[2]);
            if (n >= 5) { dem_recues = atoi(f[3]); repris_srv = atoi(f[4]); v2 = 1; }
        }
        l = nl ? nl + 1 : NULL;
    }
    /* la liste du serveur fait foi une fois l'ancienne liste de l'ini reprise ; la cle amis= en garde la copie */
    if (v2 && repris_srv && strcmp(amis, nouveaux)) {
        snprintf(amis, sizeof amis, "%s", nouveaux);
        InterlockedExchange(&ini_a_ecrire, 1);
    }
}
static DWORD WINAPI annuaire_fil(LPVOID x) {
    (void)x;
    static char rep[262144];                           /* JL-1024 : 32 Ko avant (environ 1 000 joueurs hors ligne au plus) */
    static char corps[3 * sizeof amis + 400];
    char p[64], c[96];
    int config_lue = 0;
    for (;;) {
        if (!config_lue && api("/config", "x=1\n", rep, sizeof rep) && !strncmp(rep, "ok", 2)) {
            char *l = strstr(rep, "\nC\t");
            if (l) {
                l += 3; char *fin = strchr(l, '\n'); if (fin) *fin = 0;
                EnterCriticalSection(&verrou);
                snprintf(discord_cid, sizeof discord_cid, "%s", strcmp(l, "-") ? l : "");
                LeaveCriticalSection(&verrou);
            }
            config_lue = 1;
        }
        const int pret = pseudo_valide(pseudo) && saisie != 1 && ecran != 2;
        if (pret && !inscrit && !dossier_pb) {             /* LANCEUR-DIAG : pas d'inscription tant que l'ini ne s'ecrit pas */
            EnterCriticalSection(&verrou);
            const int r = inscrire();
            LeaveCriticalSection(&verrou);
            if (r == 1) { InterlockedExchange(&ini_a_ecrire, 1); InterlockedExchange(&sec_rappel, 1); }   /* CODE-SECOURS : le rappel */
        }
        enc(p, sizeof p, pseudo); enc(c, sizeof c, cle);
        const LONG actif = InterlockedCompareExchange(&jeu_actif, 0, 0);
        const int moteur = actif && moteur_fait();     /* AMIS-SRV : le jeu envoie sa presence et lit ses amis lui-meme */
        {   /* PRESENCE : l'etat du jeu au VPS tant qu'il tourne, puis une fois « plus en jeu » */
            static LONG avant;
            if (inscrit && (actif || avant) && !moteur) {
                char hex[0xc1] = "-";
                if (!actif || !pres_lire(hex, sizeof hex)) snprintf(hex, sizeof hex, "-");
                snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\njeu=%d\ndata=%s\n", p, c, actif ? 1 : 0, hex);
                api("/presence", corps, rep, sizeof rep);   /* un ancien annuaire repond « erreur » : sans effet */
            }
            avant = actif;
        }
        int ok = 0, reprendre = 0;
        if (inscrit && annuaire_v2 != 0) {
            snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\n", p, c);
            ok = api("/amis", corps, rep, sizeof rep);
            EnterCriticalSection(&verrou);
            if (ok && !strncmp(rep, "ok", 2)) {
                annuaire_v2 = 1;
                amis_lire(rep);
                reprendre = !repris_srv;
            } else if (ok && strstr(rep, "erreur cle")) {      /* cette cle n'est pas (ou plus) celle du pseudo : on reinscrit */
                inscrit = 0;
                InterlockedExchange(&ini_a_ecrire, 1);
            } else if (!ok && strstr(rep, "erreur requete")) annuaire_v2 = 0;   /* un annuaire d'avant */
            else ok = 0;
            LeaveCriticalSection(&verrou);
        }
        if (inscrit && annuaire_v2 == 0) {                      /* comme avant : tous les joueurs, les amis de l'ini */
            snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\n", p, c);
            ok = api("/joueurs", corps, rep, sizeof rep) && !strncmp(rep, "ok", 2);
            EnterCriticalSection(&verrou);
            if (ok) amis_lire(rep);
            LeaveCriticalSection(&verrou);
        }
        if (!inscrit) ok = api("/config", "x=1\n", rep, sizeof rep) && !strncmp(rep, "ok", 2);
        if (reprendre) {                                        /* l'ancienne liste de l'ini, une fois */
            static char noms[3 * sizeof amis];
            EnterCriticalSection(&verrou);
            amis_propre();
            enc(noms, sizeof noms, amis);
            LeaveCriticalSection(&verrou);
            snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\nnoms=%s\n", p, c, noms);
            if (api("/amis_reprendre", corps, rep, sizeof rep) && (!strncmp(rep, "ok", 2) || strstr(rep, "erreur deja")))
                SetEvent(reveil);                               /* la liste du serveur tout de suite */
        }
        {   /* Chercher : le texte tape a change */
            char q[20] = "";
            int a_faire = 0;
            EnterCriticalSection(&verrou);
            if (strcmp(cherche, cherche_fait)) { snprintf(q, sizeof q, "%s", cherche); a_faire = 1; }
            LeaveCriticalSection(&verrou);
            if (a_faire) {
                static JoueurL r[24];
                int n = 0;
                if (strlen(q) >= 2 && annuaire_v2 == 1) {
                    char e[64];
                    enc(e, sizeof e, q);
                    if (inscrit) snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\nq=%s\n", p, c, e);
                    else snprintf(corps, sizeof corps, "q=%s\n", e);
                    if (api("/chercher", corps, rep, sizeof rep) && !strncmp(rep, "ok", 2))
                        for (char *l = rep; l && *l;) {
                            char *nl = strchr(l, '\n'); if (nl) *nl = 0;
                            char *f[7]; const int nf = champs(l, f, 7);
                            if (f[0][0] == 'C' && !f[0][1] && nf >= 4 && n < 24) {
                                memset(&r[n], 0, sizeof r[n]);
                                snprintf(r[n].pseudo, sizeof r[n].pseudo, "%s", f[3]);
                                r[n].etat = f[1][0]; r[n].vu = atoi(f[2]); r[n].rel = 'c';
                                ++n;
                            }
                            l = nl ? nl + 1 : NULL;
                        }
                }
                EnterCriticalSection(&verrou);
                memcpy(trouves, r, sizeof trouves);
                trouves_n = n;
                snprintf(cherche_fait, sizeof cherche_fait, "%s", q);
                LeaveCriticalSection(&verrou);
            }
        }
        EnterCriticalSection(&verrou);
        annuaire_ok = ok;
        char avec[17];
        snprintf(avec, sizeof avec, "%s", fil_avec);
        if (ok && actif && !moteur) { pres_amis_ecrire(); pres_en_ligne_liste(); }   /* PRESENCE, ENLIGNE : pour le jeu */
        if (actif && !moteur) pres_amis_liste();                                    /* AMIS-DIRECT : meme sans annuaire */
        LeaveCriticalSection(&verrou);
        if (ok && avec[0] && inscrit) {
            char a[64];
            enc(a, sizeof a, avec);
            snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\navec=%s\n", p, c, a);
            if (api("/conversation", corps, rep, sizeof rep) && !strncmp(rep, "ok", 2)) {
                EnterCriticalSection(&verrou);
                if (!strcmp(avec, fil_avec)) {
                    fil_n = 0;
                    for (char *l = rep; l && *l;) {
                        char *nl = strchr(l, '\n'); if (nl) *nl = 0;
                        char *f[7]; const int n = champs(l, f, 7);
                        if (f[0][0] == 'M' && n >= 6 && fil_n < 100) {
                            MsgL *m = &fil[fil_n++];
                            m->id = atoi(f[1]); m->age = atoi(f[2]);
                            snprintf(m->de, sizeof m->de, "%s", f[3]);
                            snprintf(m->texte, sizeof m->texte, "%s", f[5]);
                        }
                        l = nl ? nl + 1 : NULL;
                    }
                }
                LeaveCriticalSection(&verrou);
            }
        }
        if (ok && imp_suivi && inscrit) {                /* Recuperer mon profil : ou en est la demande */
            snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\n", p, c);
            if (api("/import_etat", corps, rep, sizeof rep) && !strncmp(rep, "ok", 2)) {
                EnterCriticalSection(&verrou);
                imp_lire(rep);
                LeaveCriticalSection(&verrou);
            }
        }
        SDL_Event e; SDL_zero(e); e.type = ev_annuaire; SDL_PushEvent(&e);
        /* la page Amis ouverte : 3 s ; en jeu : 5 s tant que ce fil fait le pont, 15 s quand le jeu s'en charge */
        WaitForSingleObject(reveil, (fenetre_joueurs_ouverte || imp_suivi) ? 3000 : (actif && !moteur) ? 5000 : 15000);
    }
}
/* ---- Discord (facultatif) : le navigateur ouvre la page officielle de Discord, qui revient sur
 * http://127.0.0.1:53682/discord avec un code ; le lanceur le passe au VPS, seul a connaitre le secret. ---- */
static volatile LONG discord_etat;                 /* 0 rien, 1 attente du navigateur, 2 reponse a traiter, 3 echec */
static char discord_res[512], discord_msg[128], discord_state[40];
static DWORD WINAPI discord_fil(LPVOID x) {
    (void)x;
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    BOOL un = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&un, sizeof un);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(DISCORD_PORT); inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    char code[512] = "", req[4096];
    int raison = 0;                                   /* 0 ok, 1 port occupe, 2 annule ou trop long */
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 2)) raison = 1;
    for (int t = 0; !raison && !code[0] && t < 240; ++t) {        /* 4 minutes au plus */
        fd_set f; FD_ZERO(&f); FD_SET(s, &f);
        struct timeval tv = {1, 0};
        if (select(0, &f, NULL, NULL, &tv) <= 0) continue;
        SOCKET c = accept(s, NULL, NULL);
        if (c == INVALID_SOCKET) continue;
        const int n = recv(c, req, sizeof req - 1, 0);
        req[n > 0 ? n : 0] = 0;
        const char *q = strncmp(req, "GET /discord?", 13) ? NULL : req + 13;
        char etat[64] = "";
        for (const char *p = q; p && *p && *p != ' ';) {           /* code=...&state=... */
            const char *amp = strpbrk(p, "& "); const size_t l = amp ? (size_t)(amp - p) : strlen(p);
            if (!strncmp(p, "code=", 5) && l - 5 < sizeof code) { memcpy(code, p + 5, l - 5); code[l - 5] = 0; }
            else if (!strncmp(p, "state=", 6) && l - 6 < sizeof etat) { memcpy(etat, p + 6, l - 6); etat[l - 6] = 0; }
            p = amp && *amp == '&' ? amp + 1 : NULL;
        }
        const int bon = q && code[0] && !strcmp(etat, discord_state);
        if (!bon) code[0] = 0;
        char page[700];
        const char *corps = bon ? tr("<h2>Connexion r&eacute;ussie</h2><p>Vous pouvez fermer cette page et revenir au lanceur.</p>")
                                : tr("<h2>Connexion annul&eacute;e</h2><p>Vous pouvez fermer cette page et r&eacute;essayer depuis le lanceur.</p>");
        const int lp = snprintf(page, sizeof page, "<!doctype html><meta charset=utf-8><title>Uncharted Multiplayer</title>"
            "<body style=\"font-family:sans-serif;background:#2a1408;color:#f0e6d0;text-align:center;padding-top:80px\">%s</body>", corps);
        char tete[200];
        const int lt = snprintf(tete, sizeof tete, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", lp);
        send(c, tete, lt, 0); send(c, page, lp, 0);
        closesocket(c);
        if (q && !bon) raison = 2;
        if (!q) continue;                             /* une autre demande (favicon...) : on attend encore */
    }
    closesocket(s);
    if (!raison && !code[0]) raison = 2;
    if (raison) {
        snprintf(discord_msg, sizeof discord_msg, "%s", raison == 1 ? tr("Le port 53682 est occupé : fermez l'autre lanceur.")
                                                                    : tr("Connexion Discord annulée."));
        InterlockedExchange(&discord_etat, 3);
    } else {
        char corps2[1200], c1[600], p[64], k[96];
        enc(c1, sizeof c1, code); enc(p, sizeof p, inscrit ? pseudo : ""); enc(k, sizeof k, inscrit ? cle : "");
        snprintf(corps2, sizeof corps2, "code=%s\nredirect=http://127.0.0.1:%d/discord\npseudo=%s\ncle=%s\n", c1, DISCORD_PORT, p, k);
        if (api("/discord", corps2, discord_res, sizeof discord_res) && !strncmp(discord_res, "ok", 2)) InterlockedExchange(&discord_etat, 2);
        else {
            snprintf(discord_msg, sizeof discord_msg, "%s", strstr(discord_res, "discord_off") ? tr("Discord n'est pas encore disponible.")
                                                                                              : tr("La connexion Discord a échoué."));
            InterlockedExchange(&discord_etat, 3);
        }
    }
    SDL_Event e; SDL_zero(e); e.type = ev_annuaire; SDL_PushEvent(&e);
    return 0;
}
static int discord_dispo(void) { return discord_cid[0] != 0; }
static void discord_demarrer(void) {
    if (discord_etat == 1 || !discord_dispo()) return;
    char url[400];
    hasard_hex(discord_state, 16);
    snprintf(url, sizeof url, "https://discord.com/oauth2/authorize?client_id=%s&response_type=code&scope=identify"
             "&redirect_uri=http%%3A%%2F%%2F127.0.0.1%%3A%d%%2Fdiscord&state=%s", discord_cid, DISCORD_PORT, discord_state);
    discord_msg[0] = 0;
    InterlockedExchange(&discord_etat, 1);
    HANDLE h = CreateThread(NULL, 0, discord_fil, NULL, 0, NULL);
    if (h) CloseHandle(h); else { InterlockedExchange(&discord_etat, 3); return; }
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}
static int nb_amis(void);
/* ---- la page Amis (23 nov. 2026, nouveau lanceur, AMIS-SRV) -------------------------------------------------------------
 * Avant : une 2e fenetre « Amis et messages » avec tous les inscrits et un bouton Ajouter sur chacun. Maintenant : une
 * page dans la fenetre du lanceur, a droite du menu, comme la page Friends du jeu. Onglets : Amis (la liste gardee par
 * l'annuaire), Demandes (recues : Accepter ou Refuser ; envoyees : Annuler), En ligne (les joueurs en ligne qui ne sont
 * pas des amis), Rencontres (joueurs_rencontres.txt du jeu : les joueurs croises en partie), Chercher (un pseudo).
 * Ajouter envoie une demande : l'autre doit l'accepter. Retirer demande un 2e appui. Les messages s'ouvrent dans la
 * meme page. Tout se fait aussi a la manette (bloc MANETTE plus bas). */
static void saisie_debut(int s);
static void saisie_fin(void);
#define FX 386                 /* le panneau de la page */
#define FY 12
#define FW 590
#define FH 552
#define F_ONGLET0 210          /* 210..214 : les onglets */
#define F_N_ONGLETS 5
#define F_CHAMP 216            /* Chercher : le champ */
#define F_RETOUR 220           /* une conversation : Retour, le champ, Envoyer */
#define F_MSG 221
#define F_ENVOYER 222
#define F_FERMER 223
#define F_LIGNE0 300           /* 300 + 4 x rang + 0 la ligne, 1 le bouton de gauche, 2 celui de droite */
#define F_LISTE_Y (FY + 112)
#define F_RANG_H 46
enum { T_AMIS, T_DEMANDES, T_EN_LIGNE, T_RENCONTRES, T_CHERCHER };
static int f_onglet, f_defile, f_conv;             /* f_conv : 1 une conversation est ouverte */
static char jtexte[304], jmsg_erreur[96];
static char f_msg[200];                            /* le resultat de la derniere action, en bas de la page */
static int f_msg_err;
static char f_confirme[17];                        /* Retirer : l'ami dont on attend le 2e appui */
static char renc[50][17];                          /* les joueurs rencontres (joueurs_rencontres.txt du jeu) */
static int renc_n;
static int nav_manette;                            /* la zone active vient de la manette ou du clavier, pas de la souris */
static int egal_nom(const char *a, const char *b) { return !_stricmp(a, b); }
static void petit_bouton(Img *b, int x, int y, int w, int h, const char *t, int on, int principal) {
    if (principal) rrect(b, x, y, w, h, 8, on ? (presse ? 136 : 190) : 162, on ? (presse ? 102 : 150) : 124, on ? (presse ? 64 : 102) : 82, 0.95f);
    else rrect(b, x, y, w, h, 8, on ? (presse ? 108 : 150) : 74, on ? (presse ? 80 : 118) : 48, on ? (presse ? 52 : 84) : 28, on ? 0.92f : 0.82f);
    rcadre(b, x, y, w, h, 8, 255, 228, 180, on ? 0.60f : 0.30f);
    int z = 20;
    while (z > 15 && text_width(t, z) > w - 10) --z;      /* un texte long (anglais, compteur) se rapetisse */
    draw_text(b, x + (w - text_width(t, z)) / 2, y + (h - z * 7 / 5) / 2, t, z, 255, 240, 214);
}
static int est_ami(const char *p) {
    char t[sizeof amis]; snprintf(t, sizeof t, "%s", amis);
    for (char *x = strtok(t, ","); x; x = strtok(NULL, ",")) if (egal_nom(x, p)) return 1;
    return 0;
}
static void j_quand(char *o, size_t n, int s) {
    if (s < 60) snprintf(o, n, "%s", tr("à l'instant"));
    else if (s < 3600) snprintf(o, n, tr("il y a %d min"), s / 60);
    else if (s < 86400) snprintf(o, n, tr("il y a %d h"), s / 3600);
    else snprintf(o, n, tr("il y a %d j"), s / 86400);
}
/* coupe t en lignes de largeur l (taille de police z) ; renvoie le nombre de lignes */
static int couper(const char *t, int z, int l, char out[][160], int max) {
    int n = 0;
    char cur[160] = "";
    const char *p = t;
    while (*p && n < max) {
        while (*p == ' ') ++p;
        const char *e = p; while (*e && *e != ' ') ++e;
        char mot[160]; size_t lm = (size_t)(e - p); if (lm >= sizeof mot) lm = sizeof mot - 1;
        memcpy(mot, p, lm); mot[lm] = 0;
        char essai[320]; snprintf(essai, sizeof essai, "%s%s%s", cur, cur[0] ? " " : "", mot);
        if (cur[0] && text_width(essai, z) > l) { snprintf(out[n++], 160, "%s", cur); snprintf(cur, sizeof cur, "%s", mot); }
        else snprintf(cur, sizeof cur, "%.159s", essai);
        p = e;
    }
    if (cur[0] && n < max) snprintf(out[n++], 160, "%s", cur);
    return n;
}
/* ---- les aides de la manette : les signes des touches, dessines (la police du jeu ne les a pas) ---- */
static void trait(Img *d, float x0, float y0, float x1, float y1, float ep, int r, int g, int b, float a) {
    const int c[3] = {r, g, b};
    const float X0 = x0 * Q, Y0 = y0 * Q, X1 = x1 * Q, Y1 = y1 * Q, E = ep * Q / 2;
    const float dx = X1 - X0, dy = Y1 - Y0, l2 = dx * dx + dy * dy;
    const int xa = (int)((X0 < X1 ? X0 : X1) - E - 2), xb = (int)((X0 > X1 ? X0 : X1) + E + 2);
    const int ya = (int)((Y0 < Y1 ? Y0 : Y1) - E - 2), yb = (int)((Y0 > Y1 ? Y0 : Y1) + E + 2);
    for (int y = ya; y <= yb; ++y) for (int x = xa; x <= xb; ++x) {
        if (x < 0 || y < 0 || x >= d->w || y >= d->h) continue;
        const float px = x + .5f - X0, py = y + .5f - Y0;
        float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
        if (t < 0) t = 0; else if (t > 1) t = 1;
        const float ex = px - t * dx, ey = py - t * dy;
        float cov = E + .5f - sqrtf(ex * ex + ey * ey);
        if (cov <= 0) continue;
        if (cov > 1) cov = 1;
        blend(d->p + ((size_t)y * d->w + x) * 4, c, a * cov);
    }
}
enum { G_CROIX, G_ROND, G_CARRE, G_TRIANGLE, G_L1R1 };
/* un signe de 20 points puis son texte ; renvoie le x suivant */
static int astuce(Img *b, int x, int y, int quoi, const char *texte) {
    if (quoi == G_L1R1) {
        for (int k = 0; k < 2; ++k) {
            rrect(b, x + k * 30, y + 2, 27, 17, 5, 40, 44, 52, 0.92f);
            rcadre(b, x + k * 30, y + 2, 27, 17, 5, 225, 225, 225, 0.80f);
            draw_text(b, x + k * 30 + 5, y + 1, k ? "R1" : "L1", 14, 235, 235, 235);
        }
        x += 64;
    } else {
        rrect(b, x, y, 20, 20, 10, 40, 44, 52, 0.92f);
        rcadre(b, x, y, 20, 20, 10, 225, 225, 225, 0.80f);
        if (quoi == G_CROIX) {
            trait(b, x + 6.5f, y + 6.5f, x + 13.5f, y + 13.5f, 1.6f, 124, 178, 232, 1.0f);
            trait(b, x + 13.5f, y + 6.5f, x + 6.5f, y + 13.5f, 1.6f, 124, 178, 232, 1.0f);
        } else if (quoi == G_ROND) rcadre(b, x + 5, y + 5, 10, 10, 5, 255, 102, 102, 1.0f);
        else if (quoi == G_CARRE) rcadre(b, x + 6, y + 6, 8, 8, 1, 255, 105, 248, 1.0f);
        else {
            trait(b, x + 10, y + 5.5f, x + 14.5f, y + 13.5f, 1.4f, 64, 226, 160, 1.0f);
            trait(b, x + 14.5f, y + 13.5f, x + 5.5f, y + 13.5f, 1.4f, 64, 226, 160, 1.0f);
            trait(b, x + 5.5f, y + 13.5f, x + 10, y + 5.5f, 1.4f, 64, 226, 160, 1.0f);
        }
        x += 26;
    }
    draw_text(b, x, y - 2, texte, 18, 240, 232, 214);
    return x + text_width(texte, 18) + 18;
}
/* ---- la liste montree ---- */
static FILETIME renc_date;                         /* RENC-SUIVI : la date du fichier a sa derniere lecture (0 : absent) */
static void renc_date_de(FILETIME *d) {
    char p[900];
    WIN32_FILE_ATTRIBUTE_DATA a;
    memset(d, 0, sizeof *d);
    pres_dossier_fixer();
    snprintf(p, sizeof p, "%s\\joueurs_rencontres.txt", pres_dossier);
    if (GetFileAttributesExA(p, GetFileExInfoStandard, &a)) *d = a.ftLastWriteTime;
}
static void renc_lire(void) {
    char p[900], l[64];
    renc_n = 0;
    renc_date_de(&renc_date);                       /* avant la lecture : un changement pendant la lecture sera revu */
    snprintf(p, sizeof p, "%s\\joueurs_rencontres.txt", pres_dossier);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    while (renc_n < 50 && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (imp_pseudo_ok(l) && !egal_nom(l, pseudo)) snprintf(renc[renc_n++], 17, "%s", l);
    }
    fclose(f);
}
/* RENC-SUIVI (23 nov. 2026, sa question « c'est synchronise avec le lanceur ? ») : le jeu reecrit
 * joueurs_rencontres.txt au debut de chaque match, alors que la page ne le lisait qu'a son ouverture et au clic sur
 * l'onglet : apres une partie, la liste restait celle d'avant. Ici, tant que l'onglet Rencontres est a l'ecran, la date
 * du fichier est regardee (toutes les 2 s au plus : la boucle se reveille a chaque reponse de l'annuaire, 3 s page
 * ouverte, et chaque seconde pendant la partie) ; si elle a change, la liste est relue. 1 : a redessiner. */
static int renc_suivre(void) {
    static Uint64 vu;
    if (!page_amis || f_onglet != T_RENCONTRES) return 0;
    const Uint64 t = SDL_GetTicks();
    if (vu && t - vu < 2000) return 0;
    vu = t;
    FILETIME d;
    renc_date_de(&d);
    if (!CompareFileTime(&d, &renc_date)) return 0;
    renc_lire();
    return 1;
}
static char rel_de(const char *p) {                 /* sous verrou : a ami, r il me demande, s je l'ai demande, - rien */
    char r = '-';
    for (int i = 0; i < jl_n; ++i) if (egal_nom(jl[i].pseudo, p)) {
        if (jl[i].rel == 'a') return 'a';
        if (jl[i].rel == 'r' || jl[i].rel == 's') r = jl[i].rel;
    }
    return r;
}
static const JoueurL *etat_de(const char *p) {      /* sous verrou : la ligne qui donne son etat (ami ou en ligne) */
    for (int i = 0; i < jl_n; ++i) if ((jl[i].rel == 'a' || jl[i].rel == 'e') && egal_nom(jl[i].pseudo, p)) return &jl[i];
    return NULL;
}
static JoueurL f_vue[JL_MAX];                       /* les lignes de l'onglet courant (fil principal) */
static int f_vue_n;
static void f_vue_faire(void) {                     /* sous verrou */
    int n = 0;
    if (f_onglet == T_AMIS) {                       /* un message non lu d'un non-ami d'abord, puis les amis */
        for (int i = 0; i < jl_n && n < JL_MAX; ++i) if (jl[i].rel == 'm') f_vue[n++] = jl[i];
        for (int i = 0; i < jl_n && n < JL_MAX; ++i) if (jl[i].rel == 'a') f_vue[n++] = jl[i];
    } else if (f_onglet == T_DEMANDES) {            /* les recues d'abord */
        for (int i = 0; i < jl_n && n < JL_MAX; ++i) if (jl[i].rel == 'r') f_vue[n++] = jl[i];
        for (int i = 0; i < jl_n && n < JL_MAX; ++i) if (jl[i].rel == 's') f_vue[n++] = jl[i];
    } else if (f_onglet == T_EN_LIGNE) {
        for (int i = 0; i < jl_n && n < JL_MAX; ++i)
            if (jl[i].rel == 'e' && (jl[i].etat == 'j' || jl[i].etat == 'l') && !egal_nom(jl[i].pseudo, pseudo)) f_vue[n++] = jl[i];
    } else if (f_onglet == T_RENCONTRES) {
        for (int k = 0; k < renc_n && n < JL_MAX; ++k) {
            const JoueurL *e = etat_de(renc[k]);
            if (e) f_vue[n] = *e;
            else { memset(&f_vue[n], 0, sizeof f_vue[n]); snprintf(f_vue[n].pseudo, 17, "%s", renc[k]); f_vue[n].etat = '?'; }
            ++n;
        }
    } else {
        for (int i = 0; i < trouves_n && n < JL_MAX; ++i) {
            const JoueurL *e = etat_de(trouves[i].pseudo);
            f_vue[n++] = e ? *e : trouves[i];
        }
    }
    if (f_onglet != T_DEMANDES) for (int i = 0; i < n; ++i) f_vue[i].rel = rel_de(f_vue[i].pseudo);
    f_vue_n = n;
}
static int f_rangs(void) { return f_onglet == T_CHERCHER ? 7 : 8; }
static int f_liste_y(void) { return F_LISTE_Y + (f_onglet == T_CHERCHER ? F_RANG_H : 0); }
/* la zone de la page sous (x, y) ; -2 hors du panneau */
static int f_item_at(int x, int y) {
    if (x < FX || x >= FX + FW || y < FY || y >= FY + FH) return -2;
    const int x0 = FX + 16, w = FW - 32;
    if (y >= FY + FH - 42 && y < FY + FH - 10 && x >= x0 + w - 96 && x < x0 + w) return F_FERMER;
    if (x < x0 || x >= x0 + w) return -1;
    if (f_conv) {
        if (y >= FY + 60 && y < FY + 96 && x < x0 + 100) return F_RETOUR;
        if (y >= FY + FH - 90 && y < FY + FH - 46) return x < x0 + w - 112 ? F_MSG : F_ENVOYER;
        return -1;
    }
    if (y >= FY + 60 && y < FY + 100) return F_ONGLET0 + (x - x0) * F_N_ONGLETS / w;
    if (f_onglet == T_CHERCHER && y >= F_LISTE_Y && y < F_LISTE_Y + 40) return F_CHAMP;
    const int ly = f_liste_y(), rangs = f_rangs();
    if (y >= ly && y < ly + rangs * F_RANG_H) {
        const int k = (y - ly) / F_RANG_H, yy = (y - ly) % F_RANG_H;
        if (f_defile + k >= f_vue_n) return -1;
        if (yy >= 7 && yy < 39 && x >= x0 + w - 104) return F_LIGNE0 + 4 * k + 2;
        if (yy >= 7 && yy < 39 && x >= x0 + w - 216 && x < x0 + w - 112) return F_LIGNE0 + 4 * k + 1;
        return F_LIGNE0 + 4 * k;
    }
    return -1;
}
static void dessiner_amis(Img *b, int sur) {
    papier(b, FX, FY, FW, FH);
    const int x = FX + 16, w = FW - 32;
    char t[240];
    EnterCriticalSection(&verrou);
    if (f_conv) {
        draw_text(b, x + 8, FY + 10, "Messages", 34, 245, 228, 190);
        bouton(b, x, FY + 60, 100, 36, tr("Retour"), sur == F_RETOUR, 0, 1);
        snprintf(t, sizeof t, tr("Avec %s"), fil_avec);
        draw_text(b, x + 114, FY + 62, t, 24, 240, 232, 214);
        const int cy = FY + FH - 90, haut = FY + 106, bas = cy - 30, lb = w - 110;
        int y = bas;
        if (!fil_n) draw_text(b, x + 10, haut + 20, tr("Aucun message pour le moment."), 20, 205, 186, 150);
        for (int i = fil_n - 1; i >= 0 && y > haut; --i) {
            const MsgL *m = &fil[i];
            char lignes[10][160];
            const int nl = couper(m->texte, 20, lb - 24, lignes, 10);
            const int h = 30 + nl * 22, moi = egal_nom(m->de, pseudo);
            y -= h + 8;
            if (y < haut) break;
            int lw2 = 0;
            for (int k = 0; k < nl; ++k) { const int v = text_width(lignes[k], 20); if (v > lw2) lw2 = v; }
            char q[48]; j_quand(q, sizeof q, m->age);
            snprintf(t, sizeof t, "%s, %s", moi ? tr("Vous") : m->de, q);
            const int tw = text_width(t, 16), bw = (lw2 > tw ? lw2 : tw) + 28, bx = moi ? x + w - bw : x;
            rrect(b, bx, y, bw, h, 10, moi ? 120 : 44, moi ? 88 : 22, moi ? 56 : 8, 0.92f);
            draw_text(b, bx + 14, y + 4, t, 16, 214, 196, 160);
            for (int k = 0; k < nl; ++k) draw_text(b, bx + 14, y + 24 + k * 22, lignes[k], 20, 250, 242, 222);
        }
        if (jmsg_erreur[0]) draw_text(b, x + 6, cy - 26, jmsg_erreur, 18, 255, 170, 120);
        const int cw = w - 112;
        rrect(b, x, cy, cw, 44, 10, 16, 6, 2, 0.92f);
        rcadre(b, x, cy, cw, 44, 10, 255, 228, 180, saisie == 5 ? 0.75f : sur == F_MSG ? 0.45f : 0.25f);
        if (jtexte[0] || saisie == 5) {
            char c2[100]; court(c2, sizeof c2, jtexte, 40);
            snprintf(t, sizeof t, "%s%s", c2, saisie == 5 ? "_" : "");
            draw_text(b, x + 14, cy + 6, t, 22, 250, 242, 222);
        } else draw_text(b, x + 14, cy + 8, tr("Écrivez un message..."), 20, 150, 132, 104);
        bouton(b, x + w - 100, cy, 100, 44, tr("Envoyer"), sur == F_ENVOYER, 1, jtexte[0] != 0);
    } else {
        draw_text(b, x + 8, FY + 10, tr("Amis et messages"), 34, 245, 228, 190);
        static const char *O[F_N_ONGLETS] = {"Amis", "Demandes", "En ligne", "Rencontrés", "Chercher"};
        const int tw = w / F_N_ONGLETS;
        rrect(b, x, FY + 60, w, 40, 10, 24, 10, 3, 0.80f);
        for (int k = 0; k < F_N_ONGLETS; ++k) {
            const int on = k == f_onglet, sv = sur == F_ONGLET0 + k;
            if (on) rrect(b, x + k * tw + 3, FY + 63, tw - 6, 34, 8, 162, 124, 82, 0.95f);
            else if (sv) rrect(b, x + k * tw + 3, FY + 63, tw - 6, 34, 8, 110, 80, 52, 0.70f);
            const char *nom = tr(O[k]);
            int z = 22;
            while (z > 16 && text_width(nom, z) > tw - 12) --z;
            draw_text(b, x + k * tw + (tw - text_width(nom, z)) / 2, FY + 64 + (22 - z), nom, z, on ? 255 : 220, on ? 240 : 204, on ? 214 : 170);
            if (k == T_DEMANDES && dem_recues > 0) {       /* les demandes recues : une pastille, comme les messages */
                snprintf(t, sizeof t, "%d", dem_recues);
                const int bw = text_width(t, 16) + 14;
                rrect(b, x + (k + 1) * tw - bw + 6, FY + 51, bw, 20, 10, 214, 96, 60, 1.0f);
                draw_text(b, x + (k + 1) * tw - bw + 13, FY + 51, t, 16, 255, 246, 236);
            }
        }
        f_vue_faire();
        const int n = f_vue_n, rangs = f_rangs(), ly = f_liste_y();
        if (f_defile > n - rangs) f_defile = n - rangs;
        if (f_defile < 0) f_defile = 0;
        if (f_onglet == T_CHERCHER) {
            rrect(b, x, F_LISTE_Y, w, 40, 10, 16, 6, 2, 0.92f);
            rcadre(b, x, F_LISTE_Y, w, 40, 10, 255, 228, 180, saisie == 4 ? 0.75f : sur == F_CHAMP ? 0.45f : 0.25f);
            if (cherche[0] || saisie == 4) {
                snprintf(t, sizeof t, "%s%s", cherche, saisie == 4 ? "_" : "");
                draw_text(b, x + 14, F_LISTE_Y + 4, t, 22, 250, 242, 222);
            } else draw_text(b, x + 14, F_LISTE_Y + 6, tr("Tapez un pseudo..."), 20, 150, 132, 104);
        }
        const char *vide1 = NULL, *vide2 = NULL;
        int alerte = 0;
        if (!pseudo_valide(pseudo)) vide1 = tr("Choisissez d'abord un pseudo dans le lanceur.");
        else if (annuaire_ok < 0) vide1 = tr("Chargement...");
        else if (!annuaire_ok) { vide1 = tr("L'annuaire ne répond pas pour le moment."); alerte = 1; }
        else if (f_onglet == T_CHERCHER) {
            if (strlen(cherche) < 2) vide1 = tr("Tapez au moins 2 caractères du pseudo.");
            else if (strcmp(cherche, cherche_fait)) vide1 = tr("Recherche...");
            else if (!n) vide1 = tr("Aucun pseudo trouvé.");
        } else if (!n) {
            vide1 = f_onglet == T_AMIS ? tr("Aucun ami pour le moment.") : f_onglet == T_DEMANDES ? tr("Aucune demande en attente.")
                  : f_onglet == T_EN_LIGNE ? tr("Personne d'autre en ligne pour le moment.") : tr("Les joueurs croisés en partie s'affichent ici.");
            if (f_onglet == T_AMIS) vide2 = tr("Cherchez un pseudo, ou ajoutez un joueur en ligne.");
        }
        if (vide1) draw_text(b, x + 10, ly + 14, vide1, 20, alerte ? 255 : 220, alerte ? 170 : 204, alerte ? 120 : 172);
        if (vide2) draw_text(b, x + 10, ly + 40, vide2, 20, 220, 204, 172);
        for (int k = 0; !vide1 && k < rangs && f_defile + k < n; ++k) {
            const JoueurL *j = &f_vue[f_defile + k];
            const int y = ly + k * F_RANG_H, base = F_LIGNE0 + 4 * k;
            if (sur >= base && sur < base + 4) rrect(b, x, y + 2, w, F_RANG_H - 4, 9, 110, 80, 52, 0.45f);
            const int vert = j->etat == 'j' || j->etat == 'l';
            rrect(b, x + 10, y + 12, 12, 12, 6, vert ? 126 : 120, vert ? 214 : 104, vert ? 96 : 88, 1.0f);
            draw_text(b, x + 30, y + 1, j->pseudo, 24, 245, 238, 220);
            char q[48];
            if (f_onglet == T_DEMANDES) {
                j_quand(q, sizeof q, j->vu);
                snprintf(t, sizeof t, j->rel == 'r' ? tr("Vous demande en ami, %s") : tr("Demande envoyée %s"), q);
            } else if (vert) pres_texte(j, t, sizeof t);    /* PRESENCE : salon, recherche, partie... */
            else if (j->rel == 's') snprintf(t, sizeof t, "%s", tr("Demande envoyée, en attente"));
            else if (j->etat == '?') snprintf(t, sizeof t, "%s", tr("Rencontré en partie"));
            else { j_quand(q, sizeof q, j->vu); snprintf(t, sizeof t, tr("Hors ligne, vu %s"), q); }
            draw_text(b, x + 30, y + 25, t, 16, vert ? 150 : 190, vert ? 214 : 170, vert ? 130 : 136);
            /* les deux boutons : celui de droite est l'action attendue */
            char lm[32]; snprintf(lm, sizeof lm, j->non_lus ? "Message (%d)" : "Message", j->non_lus);
            const char *g, *d;
            int gp = 0, dp = 0;
            if (j->rel == 'a') { g = !strcmp(f_confirme, j->pseudo) ? tr("Confirmer ?") : tr("Retirer"); d = lm; dp = j->non_lus != 0; }
            else if (j->rel == 'r') { g = tr("Refuser"); d = tr("Accepter"); dp = 1; }
            else if (j->rel == 's') { g = tr("Annuler"); d = lm; dp = j->non_lus != 0; }
            else { g = lm; d = tr("Ajouter"); gp = j->non_lus != 0; dp = !gp; }
            petit_bouton(b, x + w - 216, y + 7, 104, 32, g, sur == base + 1, gp);
            petit_bouton(b, x + w - 104, y + 7, 104, 32, d, sur == base + 2, dp);
        }
        /* sous la liste : le resultat de la derniere action, sinon ou on en est */
        t[0] = 0;
        if (f_msg[0]) snprintf(t, sizeof t, "%s", f_msg);
        else if (!vide1 && n > rangs) snprintf(t, sizeof t, tr("%d-%d sur %d"), f_defile + 1, f_defile + (n < f_defile + rangs ? n - f_defile : rangs), n);
        else if (!vide1 && f_onglet == T_AMIS) snprintf(t, sizeof t, tr("%d ami(s), %d en ligne"), nb_amis(), amis_en_ligne);
        if (t[0]) draw_text(b, x + 6, FY + 482, t, 18, f_msg[0] ? (f_msg_err ? 255 : 150) : 190, f_msg[0] ? (f_msg_err ? 190 : 214) : 170,
                            f_msg[0] ? (f_msg_err ? 96 : 130) : 136);
    }
    LeaveCriticalSection(&verrou);
    /* le bas : les touches de la manette, et Fermer */
    if (manette) {
        int ax = astuce(b, x + 4, FY + FH - 36, G_CROIX, tr("Choisir"));
        ax = astuce(b, ax, FY + FH - 36, G_ROND, tr("Retour"));
        if (!f_conv) astuce(b, ax, FY + FH - 36, G_L1R1, tr("Onglets"));
    }
    petit_bouton(b, x + w - 96, FY + FH - 42, 96, 32, tr("Fermer"), sur == F_FERMER, 0);
}
static void j_ouvrir_conversation(const char *p) {
    EnterCriticalSection(&verrou);
    snprintf(fil_avec, sizeof fil_avec, "%s", p);
    fil_n = 0;
    LeaveCriticalSection(&verrou);
    f_conv = 1; jtexte[0] = 0; jmsg_erreur[0] = 0; f_msg[0] = 0;
    if (!nav_manette) saisie_debut(5);                   /* a la souris : on ecrit tout de suite */
    SetEvent(reveil);
}
static void j_envoyer(void) {
    if (!jtexte[0] || !fil_avec[0]) return;
    if (!inscrit) { snprintf(jmsg_erreur, sizeof jmsg_erreur, "%s", tr("Votre pseudo n'est pas encore enregistré.")); return; }
    char p[64], c[96], a[64], t[1000], corps[1300], rep[256];
    enc(p, sizeof p, pseudo); enc(c, sizeof c, cle); enc(a, sizeof a, fil_avec); enc(t, sizeof t, jtexte);
    snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\na=%s\ntexte=%s\n", p, c, a, t);
    if (api("/envoyer", corps, rep, sizeof rep) && !strncmp(rep, "ok", 2)) { jtexte[0] = 0; jmsg_erreur[0] = 0; SetEvent(reveil); }
    else snprintf(jmsg_erreur, sizeof jmsg_erreur, "%s", strstr(rep, "trop") ? tr("Trop de messages : patientez une minute.")
                                                      : tr("Le message n'a pas pu être envoyé."));
}
/* une action sur un ami (fil principal) : la reponse de l'annuaire dit quoi ecrire en bas de la page */
static void ami_action(const char *chemin, const char *a, const char *plus, const char *bon) {
    char p[64], c[96], e[64], corps[400], rep[256] = "";
    const char *m;
    f_msg_err = 1;
    f_confirme[0] = 0;
    if (!inscrit) { snprintf(f_msg, sizeof f_msg, "%s", tr("Votre pseudo n'est pas encore enregistré.")); return; }
    enc(p, sizeof p, pseudo); enc(c, sizeof c, cle); enc(e, sizeof e, a);
    snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\na=%s\n%s", p, c, e, plus);
    const int r = api(chemin, corps, rep, sizeof rep);
    if (r && !strncmp(rep, "ok", 2)) {
        f_msg_err = 0;
        snprintf(f_msg, sizeof f_msg, strstr(rep, "\nX\tami") ? tr("%s et vous êtes maintenant amis.") : bon, a);
        SetEvent(reveil);
        return;
    }
    if (strstr(rep, "trop")) m = tr("30 demandes par jour au plus : réessayez demain.");
    else if (strstr(rep, "plein_autre")) m = tr("La liste d'amis de ce joueur est pleine.");
    else if (strstr(rep, "plein")) m = tr("Votre liste d'amis est pleine (256).");
    else if (strstr(rep, "deja")) m = tr("Vous êtes déjà amis.");
    else if (strstr(rep, "attente")) m = tr("Demande déjà envoyée.");
    else if (strstr(rep, "requete")) m = tr("Ce serveur ne gère pas encore les demandes d'ami.");
    else m = tr("L'annuaire ne répond pas pour le moment.");
    snprintf(f_msg, sizeof f_msg, "%s", m);
    SetEvent(reveil);
}
static void f_ouvrir(int onglet) {
    page_amis = 1; f_conv = 0; f_onglet = onglet; f_defile = 0; f_msg[0] = 0; f_confirme[0] = 0;
    renc_lire();
    InterlockedExchange(&fenetre_joueurs_ouverte, 1);
    SetEvent(reveil);
}
static void f_fermer(void) {
    if (saisie == 4 || saisie == 5) saisie_fin();
    page_amis = 0; f_conv = 0; f_confirme[0] = 0;
    InterlockedExchange(&fenetre_joueurs_ouverte, 0);
    EnterCriticalSection(&verrou); fil_avec[0] = 0; LeaveCriticalSection(&verrou);
}
static void f_clic(int i) {
    if (!(i >= F_LIGNE0 && (i - F_LIGNE0) % 4 == 1)) f_confirme[0] = 0;
    if (i == F_FERMER) { f_fermer(); return; }
    if (f_conv) {
        if (i == F_RETOUR) {
            if (saisie == 5) saisie_fin();
            f_conv = 0;
            EnterCriticalSection(&verrou); fil_avec[0] = 0; LeaveCriticalSection(&verrou);
            SetEvent(reveil);
        } else if (i == F_MSG) saisie_debut(5);
        else if (i == F_ENVOYER) j_envoyer();
        return;
    }
    if (i >= F_ONGLET0 && i < F_ONGLET0 + F_N_ONGLETS) {
        if (saisie == 4) saisie_fin();
        f_onglet = i - F_ONGLET0; f_defile = 0; f_msg[0] = 0;
        if (f_onglet == T_RENCONTRES) renc_lire();
        if (f_onglet == T_CHERCHER && !nav_manette) saisie_debut(4);   /* a la souris : on tape tout de suite */
        EnterCriticalSection(&verrou); f_vue_faire(); LeaveCriticalSection(&verrou);
        return;
    }
    if (i == F_CHAMP) { saisie_debut(4); return; }
    if (i < F_LIGNE0) return;
    const int k = (i - F_LIGNE0) / 4, a = (i - F_LIGNE0) % 4;
    if (!a) return;
    JoueurL j;
    int ok = 0;
    EnterCriticalSection(&verrou);
    f_vue_faire();
    if (f_defile + k < f_vue_n) { j = f_vue[f_defile + k]; ok = 1; }
    LeaveCriticalSection(&verrou);
    if (!ok || egal_nom(j.pseudo, pseudo)) return;
    const int droite = a == 2;
    if (saisie == 4) saisie_fin();
    f_msg[0] = 0;
    if (j.rel == 'a') {
        if (droite) j_ouvrir_conversation(j.pseudo);
        else if (!strcmp(f_confirme, j.pseudo)) ami_action("/ami_retirer", j.pseudo, "", tr("%s n'est plus dans vos amis."));
        else {
            snprintf(f_confirme, sizeof f_confirme, "%s", j.pseudo);
            snprintf(f_msg, sizeof f_msg, tr("Retirer %s de vos amis ? Appuyez encore pour confirmer."), j.pseudo);
            f_msg_err = 1;
        }
    } else if (j.rel == 'r') ami_action("/ami_repondre", j.pseudo, droite ? "oui=1\n" : "oui=0\n",
                                        droite ? tr("%s et vous êtes maintenant amis.") : tr("Demande de %s refusée."));
    else if (j.rel == 's') { if (droite) j_ouvrir_conversation(j.pseudo); else ami_action("/ami_retirer", j.pseudo, "", tr("Demande à %s annulée.")); }
    else if (droite) ami_action("/ami_demander", j.pseudo, "", tr("Demande d'ami envoyée à %s."));
    else j_ouvrir_conversation(j.pseudo);
}
/* le telechargement, dans le bandeau de l'accueil (56 de haut depuis le bouton Recuperer mon profil) */
static volatile LONG mc_vus;
static void dessiner_telechargement(Img *b) {
    const int x = PX + 16, w = PW - 32, y = VIGN_Y, h = ETAT_Y - 8 - VIGN_Y;
    rrect(b, x, y, w, h, 10, 28, 12, 4, 0.92f);
    if (dl_quoi == 3) {                                  /* MAJ-CHERCHE */
        char m[128];
        const char *ti = tr("Recherche de la mise à jour 1.02...");
        snprintf(m, sizeof m, tr("%ld dossiers lus. Jouer l'arrête."), (long)mc_vus);
        int z1 = 18, z2 = 16;
        while (z1 > 13 && text_width(ti, z1) > w - 24) --z1;
        while (z2 > 12 && text_width(m, z2) > w - 24) --z2;
        draw_text(b, x + 12, y + 3, ti, z1, 245, 240, 228);
        draw_text(b, x + 12, y + 28, m, z2, 240, 232, 214);
        return;
    }
    const int att = dl_etat == 4 && maj_attend;          /* la mise a jour attend la fin du jeu */
    const char *titre = att ? tr("Fermez le jeu pour installer") : dl_etat == 3 ? (dl_quoi ? tr("Mise à jour arrêtée : cliquez sur Jouer") : tr("Arrêté : cliquez sur Jouer"))
                      : dl_quoi == 4 ? tr("Mise à jour 1.02")            /* MAJ-DIFF */
                      : dl_quoi == 2 ? (dl_total > 0 ? tr("Armes et personnages ajoutés") : tr("Vérification des ajouts..."))
                      : !dl_quoi ? tr("Données multijoueur") : dl_total > 0 ? tr("Mise à jour du jeu") : tr("Recherche de mise à jour...");
    const double tot = dl_total > 0 ? (double)dl_total : 1.0, f = (double)dl_fait;
    const double part = f / tot > 1 ? 1 : f / tot;
    char t[96];
    const int fd = (int)(f / 1e8), td = (int)(tot / 1e8 + 0.5);     /* en dixiemes de Go */
    if (att || (dl_quoi && dl_total <= 0)) t[0] = 0;
    else if (dl_quoi) snprintf(t, sizeof t, community_ui || langue ? "%d / %d MB" : "%d / %d Mo", (int)(f / 1e6), (int)(tot / 1e6 + 0.5));
    else snprintf(t, sizeof t, community_ui ? "%d,%d / %d,%d GB" : langue ? "%d.%d / %d.%d GB" : "%d,%d / %d,%d Go", fd / 10, fd % 10, td / 10, td % 10);
    /* 15 nov. 2026 : le titre se rapetisse s'il toucherait la taille (textes anglais plus longs) */
    int tz = 18;
    while (tz > 14 && 12 + text_width(titre, tz) + 8 + (t[0] ? text_width(t, 16) : 0) + 12 > w) --tz;
    draw_text(b, x + 12, y + 1 + (18 - tz) / 2, titre, tz, 245, 240, 228);
    draw_text(b, x + w - 12 - text_width(t, 16), y + 3, t, 16, 240, 232, 214);
    snprintf(t, sizeof t, "%d %%", (int)(part * 100));
    const int bw = w - 24 - text_width(t, 16) - 10;
    rrect(b, x + 12, y + 30, bw, 12, 6, 60, 40, 24, 1.0f);
    if (part > 0) rrect(b, x + 12, y + 30, 12 + (int)((bw - 12) * part), 12, 6, 126, 214, 96, 1.0f);
    draw_text(b, x + w - 12 - text_width(t, 16), y + 24, t, 16, 240, 232, 214);
}
static int nb_amis(void) {
    int n = 0;
    for (const char *c = amis; *c; ++c) n += *c == ',' || *c == ' ';
    return amis[0] ? n + 1 : 0;
}
static void valeur_option(int o, char *v, size_t n) {
    switch (o) {
    case O_PSEUDO: snprintf(v, n, "%s%s", pseudo, saisie == 1 ? "_" : (pseudo[0] ? "" : tr("À choisir"))); break;
    case O_THEME: snprintf(v, n, "%s", theme ? tr("Bleu multijoueur") : tr("Papier")); break;   /* APPARENCE */
    case O_DISCORD:
        if (discord_etat == 1) snprintf(v, n, "%s", tr("Attente..."));
        else if (discord_nom[0]) { court(v, n, discord_nom, 16); }
        else snprintf(v, n, "%s", discord_cid[0] ? tr("Se connecter") : tr("Bientôt"));
        break;
    case O_DOSSIER: {
        char d[512]; snprintf(d, sizeof d, "%s", jeu);
        size_t l = strlen(d); while (l && (d[l - 1] == '\\' || d[l - 1] == '/')) d[--l] = 0;
        const char *s = strrchr(d, '\\'); court(v, n, s ? s + 1 : d, 16);
        break;
    }
    case O_MAJ:                                   /* MAJ-DOSSIER : le nom du dossier, ou ce qui ne va pas */
        if (maj_etat == ME_DANS_JEU) snprintf(v, n, "%s", tr("Dans le jeu"));
        else if (!maj[0]) snprintf(v, n, "%s", tr("Absente"));
        else if (maj_etat != ME_OK) snprintf(v, n, "%s", tr("À corriger"));
        else snprintf(v, n, "%s", tr("Trouvée"));   /* le nom du dossier chevauchait le libelle : il va dans l'aide au survol */
        break;
    case O_LANGUE:
        snprintf(v, n, "%s", community_ui ? VOIX_NOM_ES[voix_k()] : voix_k() >= 2 ? VOIX_NOM[voix_k()] : LANGUES[langue]);
        break;
    case O_AFF: snprintf(v, n, "%s", tr(AFF[plein])); break;
    case O_RESOL: snprintf(v, n, "%s", RES_NOM[res_eff()]); break;
    case O_FRIENDS: snprintf(v, n, "%s", tous_friends ? tr("Tous en ligne") : tr("Amis seulement")); break;
    case O_FLOU: snprintf(v, n, "%s", flou ? tr("Oui") : tr("Non")); break;                       /* SANS-FLOU */
    case O_ARENA5: snprintf(v, n, "%s", community_arena5 ? "Sí" : "No"); break;
    case O_ADVENTURE4: snprintf(v, n, "%s", community_adventure4 ? "Sí" : "No"); break;
    case O_SERVER_IP: snprintf(v, n, "%s", saisie == COMMUNITY_HOST_EDIT ? community_host_input : serveur); break;
    case O_SECOURS: snprintf(v, n, "%s", sec_dispo() ? tr("Afficher") : tr("Non inscrit")); break;   /* CODE-SECOURS : jamais le code ici */
    default: snprintf(v, n, "%s", manette ? tr("Détectée") : tr("Aucune")); break;
    }
}
/* l'aide sous le champ du pseudo : l'erreur du serveur, ce qui manque, sinon comment continuer */
static const char *aide_pseudo(void) {
    const size_t n = strlen(pseudo);
    if (inscription_erreur[0]) return inscription_erreur;
    if (!n || pseudo_valide(pseudo)) return tr("Appuyez sur Entrée ou sur Suivant pour continuer.");
    if (!isalpha((unsigned char)pseudo[0])) return tr("Le pseudo doit commencer par une lettre.");
    return tr("Au moins 3 caractères.");
}
/* un etat lisible d'un coup d'oeil : une pastille de couleur puis le texte de la meme couleur, cale a droite en xd */
static void etat_point(Img *b, int xd, int y, const char *t, int size, int r, int g, int bl) {
    const int tw = text_width(t, size), d = size / 2 - 1;
    rrect(b, xd - tw - d - 8, y + size * 2 / 3 - d / 2, d, d, d / 2, r, g, bl, 1.0f);
    draw_text(b, xd - tw, y, t, size, r, g, bl);
}
/* la valeur de la ligne Discord des Reglages : Connecte (vert), En attente (ambre), Se connecter (bouton Discord) */
static void discord_valeur(Img *b, int x, int y, int w, int on) {
    const int xd = x + w - 16;
    if (discord_etat == 1) etat_point(b, xd, y + 8, tr("En attente..."), 24, 236, 182, 84);
    else if (discord_nom[0]) etat_point(b, xd, y + 8, tr("Connecté"), 24, 126, 214, 96);
    else if (discord_cid[0]) {
        const char *t = tr("Se connecter");
        const int pw = text_width(t, 22) + 30, px = xd - pw + 8;
        rrect(b, px, y + 7, pw, 28, 14, on ? (presse ? 70 : 112) : 88, on ? (presse ? 80 : 124) : 101, on ? (presse ? 200 : 255) : 242, 1.0f);
        draw_text(b, px + 15, y + 7, t, 22, 255, 255, 255);
    } else draw_text(b, xd - text_width(tr("Bientôt"), 24), y + 8, tr("Bientôt"), 24, 150, 132, 110);
}
/* le debut d'un texte trop long : debut... */
static void debut(char *o, size_t n, const char *s, size_t vu) {
    const size_t l = strlen(s);
    if (l <= vu) snprintf(o, n, "%s", s); else snprintf(o, n, "%.*s...", (int)(vu - 3), s);
}
/* ---- Recuperer mon profil : le dessin ---- */
/* Les badges de rang du jeu : fichiers DDS (DXT5 128x128, ranges a l'envers) des donnees multi du joueur,
 * u3data\build\main\vtex1\ps4\ranks\<nom>.dds (donnees\u3online du lanceur ; ..\overlays\u3online en developpement).
 * Rien n'est embarque dans le lanceur. Charges a la demande, gardes en memoire. */
typedef struct { char nom[24]; Img m; int ok; } BadgeTex;
static BadgeTex badges_tex[32];
static int nb_badges_tex;
static const Img *badge_tex(const char *nom) {
    for (int i = 0; i < nb_badges_tex; ++i) if (!strcmp(badges_tex[i].nom, nom)) return badges_tex[i].ok ? &badges_tex[i].m : NULL;
    if (nb_badges_tex >= 32) return NULL;
    BadgeTex *t = &badges_tex[nb_badges_tex++];
    snprintf(t->nom, sizeof t->nom, "%s", nom);
    static const char *RACINES[2] = {"donnees\\u3online", "..\\overlays\\u3online"};
    for (int r = 0; r < 2 && !t->ok; ++r) {
        char p[800]; size_t n = 0;
        snprintf(p, sizeof p, "%s%s\\u3data\\build\\main\\vtex1\\ps4\\ranks\\%s.dds", base_dir, RACINES[r], nom);
        u8 *d = file_read(p, &n);
        if (d && n > 128 && !memcmp(d, "DDS ", 4) && n >= 128 + (size_t)(*(const int *)(d + 12)) * (*(const int *)(d + 16))) {
            t->m = dds_decode(d); img_flip(&t->m); t->ok = 1;
        }
        free(d);
    }
    return t->ok ? &t->m : NULL;
}
/* Le badge comme le jeu (PS3 0x263418) : le niveau 1..75 (ranks/<n>), ou en Legacy le fond prestige-back-<L> puis le
 * chiffre prestige-<n> ; l'etoile coop dans le quart en bas a droite (rank-star : l'etoile coop du jeu n'est pas lisible
 * dans les donnees du port, INFERE proche), la patte ND (ndpaw-icon) dans le quart en bas a gauche, en dernier.
 * Sans les fichiers : un disque avec le niveau. */
static void badge(Img *b, int x, int y, int t, int rang, int prestige, int patte, int etoile) {
    char n1[24], n2[24];
    if (prestige >= 1 && prestige <= 5) { snprintf(n1, sizeof n1, "prestige-back-%d", prestige); snprintf(n2, sizeof n2, "prestige-%d", rang); }
    else { snprintf(n1, sizeof n1, "%d", rang); n2[0] = 0; }
    const Img *a = badge_tex(n1), *c = n2[0] ? badge_tex(n2) : NULL;
    if (a && (!n2[0] || c)) {
        blit(b, a, x, y, t, t, 0, 0, a->w, a->h);
        if (c) blit(b, c, x, y, t, t, 0, 0, c->w, c->h);
    } else {
        static const int COUL[6][3] = {{176, 132, 78}, {120, 170, 220}, {196, 200, 214}, {232, 192, 84}, {226, 128, 84}, {178, 112, 222}};
        const int *k = COUL[prestige < 0 ? 0 : prestige > 5 ? 5 : prestige];
        rrect(b, x, y, t, t, t / 2, k[0], k[1], k[2], 0.95f);
        rcadre(b, x, y, t, t, t / 2, 255, 240, 214, 0.65f);
        char s[12]; snprintf(s, sizeof s, "%d", rang);
        const int z = t * 9 / 20;
        draw_text(b, x + (t - text_width(s, z)) / 2, y + (t - z * 3 / 2) / 2, s, z, 40, 20, 8);
    }
    const Img *e = etoile ? badge_tex("rank-star") : NULL, *p = patte ? badge_tex("ndpaw-icon") : NULL;
    if (e) blit(b, e, x + t / 2, y + t / 2, t / 2, t / 2, 0, 0, e->w, e->h);
    if (p) blit(b, p, x, y + t / 2, t / 2, t / 2, 0, 0, p->w, p->h);
}
static void niveau_texte(char *o, size_t n, const ImpProfil *p) { snprintf(o, n, tr("Niveau %d"), p->niveau); }
static void carte(Img *b, int x, int y, int w, int h, const char *titre, const ImpProfil *p, int on) {
    rrect(b, x, y, w, h, 12, on ? (presse ? 108 : 150) : 34, on ? (presse ? 80 : 118) : 14, on ? (presse ? 52 : 84) : 4, on ? 0.92f : 0.86f);
    rcadre(b, x, y, w, h, 12, 255, 228, 180, on ? 0.65f : 0.30f);
    draw_text(b, x + (w - text_width(titre, 20)) / 2, y + 8, titre, 20, 236, 214, 170);
    badge(b, x + (w - 100) / 2, y + 40, 100, p->rang, p->prestige, p->patte, p->etoile);
    draw_text(b, x + (w - text_width(p->pseudo, 26)) / 2, y + 146, p->pseudo, 26, 255, 244, 224);
    char t[48]; niveau_texte(t, sizeof t, p);
    draw_text(b, x + (w - text_width(t, 24)) / 2, y + 178, t, 24, 240, 214, 150);
    if (p->prestige > 0) { snprintf(t, sizeof t, "Legacy %d", p->prestige); draw_text(b, x + (w - text_width(t, 18)) / 2, y + 204, t, 18, 214, 196, 160); }
}
static const char *imp_nom(const char *id) { return !strcmp(id, "38.60.209.38") ? "38.60.209.38" : "Reload"; }
static const char *imp_cible(const ImpChoix *c) { return !strcmp(c->cible, "pc") ? tr("ce PC") : c->commun ? tr("ce PC et votre PS3") : tr("votre PS3"); }
static int imp_a_choisir(const ImpEtat *e) { for (int k = 0; k < e->nc; ++k) if (!strcmp(e->c[k].statut, "a_choisir")) return k; return -1; }
/* un texte coupe en lignes ; renvoie le y sous la derniere */
static int paragraphe(Img *b, int x, int y, int w, const char *s, int z, int pas, int r, int g, int bl) {
    char l[6][160];
    const int n = couper(s, z, w, l, 6);
    for (int k = 0; k < n; ++k) draw_text(b, x, y + k * pas, l[k], z, r, g, bl);
    return y + n * pas;
}
/* 15 nov. 2026 : les messages d'echec du serveur d'import (import_profil.py sur le VPS, en francais) traduits ici en
 * anglais, sans toucher au serveur. Les noms (serveur, pseudo) sont repris tels quels ; un message inconnu reste en francais. */
static void tr_serveur(char *m, size_t n) {
    if (!langue || !m[0]) return;
    static const char *const FIXES[][2] = {
        {"Aucune demande de profil reçue de votre console pendant 30 minutes.",
         "No profile request came from your console in 30 minutes."},
        {"Votre console n'a pas la même adresse Internet que ce PC : lancez-la depuis la même box.",
         "Your console does not have the same Internet address as this PC: start it on the same home network."},
        {"Votre console a demandé son profil sans passer par le salon de notre serveur. Vérifiez son DNS (89.168.33.77) et relancez le multijoueur.",
         "Your console asked for its profile without going through our server's lobby. Check its DNS (89.168.33.77) and restart multiplayer."},
    };
    for (size_t i = 0; i < sizeof FIXES / sizeof FIXES[0]; ++i)
        if (!strcmp(m, FIXES[i][0])) { snprintf(m, n, "%s", FIXES[i][1]); return; }
    char o[512];
    const char *p, *q, *r;
    static const char A1[] = " n'a pas de profil pour « ", A2[] = " ». ", B1[] = " ne répond pas pour le moment.",
                      C0[] = "Le profil envoyé par ", C1[] = " n'est pas utilisable (";
    if ((p = strstr(m, A1)) && (r = strstr(q = p + sizeof A1 - 1, A2)))
        snprintf(o, sizeof o, "%.*s has no profile for \"%.*s\". Check the exact spelling (capitals included).",
                 (int)(p - m), m, (int)(r - q), q);
    else if ((p = strstr(m, B1)))
        snprintf(o, sizeof o, "%.*s is not answering right now. Restart multiplayer to try again.", (int)(p - m), m);
    else if (!strncmp(m, C0, sizeof C0 - 1) && (p = strstr(m, C1)))
        snprintf(o, sizeof o, "The profile sent by %.*s cannot be used (%s", (int)(p - m - (sizeof C0 - 1)), m + sizeof C0 - 1,
                 p + sizeof C1 - 1);
    else return;
    snprintf(m, n, "%s", o);
}
static void dessiner_import(Img *b, int sur) {
    ImpEtat e;
    EnterCriticalSection(&verrou); e = imp; LeaveCriticalSection(&verrou);
    tr_serveur(e.message, sizeof e.message);
    papier(b, PX, PY, IW, PH);
    const int x = PX + 16, w = IW - 32;
    char t[320];
    const char *srv = imp_nom(e.serveur[0] && strcmp(e.serveur, "-") ? e.serveur : IMP_ID[imp_serveur]);
    if (imp_v == V_FORM) {
        draw_text(b, x + 8, PY + 14, tr("Récupérer mon profil"), 34, 245, 228, 190);
        paragraphe(b, x + 10, PY + 58, w - 20, tr("Vous jouiez sur un autre serveur ? Récupérez votre profil : niveau, argent, "
                   "déblocages et tenues."), 20, 22, 220, 204, 172);
        ligne(b, x, I_SERVEUR_Y, w, tr("Ancien serveur"), IMP_NOM[imp_serveur], sur == I_SERVEUR);
        draw_text(b, x + 10, I_CHAMP_Y - 30, tr("Votre pseudo sur cet ancien serveur"), 20, 240, 232, 214);
        const int edite = saisie == 3;
        rrect(b, x, I_CHAMP_Y, w, 46, 10, 16, 6, 2, 0.92f);
        rcadre(b, x, I_CHAMP_Y, w, 46, 10, 255, 228, 180, edite ? 0.75f : sur == I_CHAMP ? 0.45f : 0.25f);
        if (imp_ancien[0] || edite) {
            snprintf(t, sizeof t, "%s%s", imp_ancien, edite ? "_" : "");
            draw_text(b, x + 16, I_CHAMP_Y + 6, t, 26, 250, 242, 222);
        } else draw_text(b, x + 16, I_CHAMP_Y + 9, tr("Exactement comme dans le jeu"), 22, 150, 132, 104);
        draw_text(b, x + 10, I_CHAMP_Y + 48, tr("Pseudo PSN (PS3) ou RPCN (RPCS3), majuscules comprises."), 16, 205, 186, 150);
        snprintf(t, sizeof t, tr("Pour ce PC (%s)"), pseudo_valide(pseudo) ? pseudo : tr("votre pseudo"));
        ligne(b, x, I_PC_Y, w, t, imp_pc ? tr("Oui") : tr("Non"), sur == I_PC);
        ligne(b, x, I_PS3_Y, w, tr("Pour ma PS3 sur ce serveur"), imp_ps3 ? tr("Oui") : tr("Non"), sur == I_PS3);
        if (imp_err[0]) draw_text(b, x + 10, I_PS3_Y + RH + 2, imp_err, 18, 255, 170, 120);
        const int g = w / 3;
        bouton(b, x, I_BOUTON_Y, g - 6, 44, tr("Retour"), sur == I_RETOUR, 0, 1);
        bouton(b, x + g + 6, I_BOUTON_Y, w - g - 6, 44, tr("Commencer"), sur == I_OK, 1, imp_pret());
    } else if (imp_v == V_ATTENTE) {
        draw_text(b, x + 8, PY + 14, tr("Récupérer mon profil"), 34, 245, 228, 190);
        snprintf(t, sizeof t, tr("Demande en cours : « %s » sur %s."), e.ancien, srv);
        draw_text(b, x + 10, PY + 58, t, 22, 245, 238, 220);
        snprintf(t, sizeof t, tr("1. Réglez le DNS de votre PS3 ou de RPCS3 sur %s."), serveur);
        draw_text(b, x + 10, PY + 96, t, 20, 232, 218, 186);
        snprintf(t, sizeof t, tr("2. Lancez le multijoueur avec le pseudo « %s »."), e.ancien);
        draw_text(b, x + 10, PY + 124, t, 20, 232, 218, 186);
        draw_text(b, x + 10, PY + 152, tr("3. La suite s'affiche ici toute seule."), 20, 232, 218, 186);
        snprintf(t, sizeof t, tr("Temps restant : %d min"), (e.reste + 59) / 60);
        draw_text(b, x + 10, PY + 188, t, 20, 205, 186, 150);
        if (e.message[0]) paragraphe(b, x + 10, PY + 220, w - 20, e.message, 18, 22, 255, 170, 120);
        else if (imp_err[0]) draw_text(b, x + 10, PY + 220, imp_err, 18, 255, 170, 120);
        if (e.vu[0]) {
            snprintf(t, sizeof t, tr("Votre console a demandé le profil « %s »."), e.vu);
            draw_text(b, x + 10, I_VU_Y, t, 20, 245, 214, 150);
            snprintf(t, sizeof t, tr("Utiliser « %s »"), e.vu);
            petit_bouton(b, x, I_VU_Y + 30, 240, 34, t, sur == I_UTILISER, 1);
        }
        bouton(b, x, I_BOUTON_Y, w / 2 - 6, 44, tr("Retour"), sur == I_RETOUR, 0, 1);
        bouton(b, x + w / 2 + 6, I_BOUTON_Y, w / 2 - 6, 44, tr("Annuler la demande"), sur == I_ANNULER, 0, 1);
    } else if (imp_v == V_CHOIX) {
        const int k = imp_a_choisir(&e), cw = (w - 16) / 2;
        draw_text(b, x + 8, PY + 14, tr("Vous avez deux profils"), 34, 245, 228, 190);
        if (k >= 0) {
            const int ici = !strcmp(e.c[k].cible, "pc") ? 1 : 2;
            snprintf(t, sizeof t, tr("Pour %s : lequel voulez-vous garder ?"), imp_cible(&e.c[k]));
            draw_text(b, x + 10, PY + 58, t, 22, 245, 238, 220);
            snprintf(t, sizeof t, tr("Sur %s"), srv);
            carte(b, x, I_CARTE_Y, cw, I_CARTE_H, t, &e.p[0], sur == I_CARTE0);
            carte(b, x + cw + 16, I_CARTE_Y, cw, I_CARTE_H, tr("Ici (actuel)"), &e.p[ici], sur == I_CARTE1);
        }
        draw_text(b, x + 10, I_CARTE_Y + I_CARTE_H + 8, tr("Cliquez sur le profil à garder. L'autre est sauvegardé."), 18, 205, 186, 150);
        if (imp_err[0]) draw_text(b, x + 10, I_CARTE_Y + I_CARTE_H + 32, imp_err, 18, 255, 170, 120);
        bouton(b, x, I_BOUTON_Y, w / 2 - 6, 44, tr("Plus tard"), sur == I_RETOUR, 0, 1);
        bouton(b, x + w / 2 + 6, I_BOUTON_Y, w / 2 - 6, 44, tr("Ne rien changer"), sur == I_ANNULER, 0, 1);
    } else {
        int y = PY + 62, recu = 0;
        for (int k = 0; k < e.nc; ++k) recu |= !strcmp(e.c[k].statut, "place") || !strcmp(e.c[k].statut, "ancien_garde");
        const int fini = !strcmp(e.etat, "fini"), vide = !strcmp(e.etat, "vide");
        draw_text(b, x + 8, PY + 14, fini ? (recu ? tr("Profil récupéré") : tr("Rien n'a changé")) : vide ? tr("Aucun profil à récupérer")
                  : tr("La récupération n'a pas abouti"), 34, 245, 228, 190);
        if (fini && recu && e.p[0].ok) {             /* le profil recupere : badge, pseudo, niveau */
            badge(b, x + 6, y, 72, e.p[0].rang, e.p[0].prestige, e.p[0].patte, e.p[0].etoile);
            draw_text(b, x + 94, y + 4, e.p[0].pseudo, 28, 255, 244, 224);
            niveau_texte(t, sizeof t, &e.p[0]);
            if (e.p[0].prestige > 0) { const size_t l = strlen(t); snprintf(t + l, sizeof t - l, ", Legacy %d", e.p[0].prestige); }
            const size_t l = strlen(t); snprintf(t + l, sizeof t - l, " (%s)", srv);
            draw_text(b, x + 94, y + 40, t, 20, 240, 214, 150);
            y += 92;
        }
        if (fini) for (int k = 0; k < e.nc; ++k) {
            const ImpChoix *c = &e.c[k];
            const int pc = !strcmp(c->cible, "pc");
            char qui[64]; snprintf(qui, sizeof qui, pc ? tr("Ce PC (%s)") : c->commun ? tr("Ce PC et votre PS3 (%s)") : tr("Votre PS3 (%s)"), c->pseudo);
            if (!strcmp(c->statut, "place") || !strcmp(c->statut, "ancien_garde"))
                snprintf(t, sizeof t, tr("%s : profil %s installé. %s"), qui, srv,
                         pc ? tr("Il sera chargé au prochain lancement du jeu.")
                            : !strcmp(c->statut, "place") ? tr("Votre PS3 l'a déjà reçu.") : tr("Sur la PS3, quittez le multijoueur puis revenez-y."));
            else if (!strcmp(c->statut, "ici_garde")) snprintf(t, sizeof t, tr("%s : votre profil actuel est gardé."), qui);
            else snprintf(t, sizeof t, tr("%s : l'installation a échoué. Prévenez un administrateur."), qui);
            y = paragraphe(b, x + 10, y, w - 20, t, 20, 24, 232, 218, 186) + 10;
        }
        else if (vide) {
            snprintf(t, sizeof t, tr("%s n'a aucune progression pour « %s ». Rien n'a été changé."), srv, e.ancien);
            y = paragraphe(b, x + 10, y, w - 20, t, 20, 24, 232, 218, 186);
        } else {
            y = paragraphe(b, x + 10, y, w - 20, e.message[0] ? e.message : tr("La demande s'est arrêtée."), 20, 24, 255, 190, 140) + 10;
            paragraphe(b, x + 10, y, w - 20, tr("Vérifiez le pseudo et le DNS de la console, puis faites une nouvelle demande."), 20, 24, 220, 204, 172);
        }
        bouton(b, x, I_BOUTON_Y, w / 2 - 6, 44, tr("Nouvelle demande"), sur == I_NOUVELLE, 0, 1);
        bouton(b, x + w / 2 + 6, I_BOUTON_Y, w / 2 - 6, 44, tr("Terminé"), sur == I_OK, 1, 1);
    }
}
/* le fond fixe (image, logo, credit) : dessine une fois, recopie a chaque image */
static Img fond;
static int fond_q, fond_lg, fond_th = -1;
/* ---- CODE-SECOURS : le dessin ---- */
/* reprise : un pseudo valide et un code complet (32 a 64 chiffres hexa) */
static int sec_pret(void) { const size_t n = strlen(sec_code); return pseudo_valide(pseudo) && n >= 32 && n <= 64; }
/* un texte sur une ligne, rapetisse jusqu'a tenir dans l (z au plus, zmin au moins), centre en hauteur sur la taille z */
static void texte_ajuste(Img *b, int x, int y, int l, const char *t, int z, int zmin, int r, int g, int bl) {
    int k = z;
    while (k > zmin && text_width(t, k) > l) --k;
    draw_text(b, x, y + (z - k) * 7 / 10, t, k, r, g, bl);
}
/* ecran 4 : le code de secours de ce PC (la cle de l'ini), Copier, l'avertissement. Depuis les reglages, ou en rappel
 * juste apres la 1re inscription (sec_retour 1 ou 2). */
static void dessiner_secours(Img *b, int sur) {
    const int x = PX + 16, w = AW - 32;
    char t[200], code[140];
    papier(b, PX, PY, AW, PH);
    draw_text(b, x + 8, PY + 14, tr("Code de secours"), 34, 245, 228, 190);
    snprintf(t, sizeof t, tr("Pseudo : %s"), pseudo);
    draw_text(b, x + 10, PY + 60, t, 24, 240, 232, 214);
    paragraphe(b, x + 10, PY + 96, w - 20, sec_retour ? tr("Notez ce code, ou liez Discord, pour garder votre pseudo sur un autre PC.")
                                                      : tr("Avec votre pseudo et ce code, vous reprenez votre profil sur un autre PC."),
               20, 24, 220, 204, 172);
    rrect(b, x, C_CODE_Y, w, C_CODE_H, 10, 16, 6, 2, 0.92f);
    rcadre(b, x, C_CODE_Y, w, C_CODE_H, 10, 255, 228, 180, 0.35f);
    sec_formater(cle, code, sizeof code);
    {   /* 4 groupes par rangee, chacun centre dans sa case (la police du jeu n'est pas a chasse fixe) */
        const int ng = (int)(strlen(cle) + 3) / 4, nr = (ng + 3) / 4, z = nr <= 2 ? 30 : 17;
        const int pas = nr <= 2 ? 40 : (C_CODE_H - 8) / (nr > 0 ? nr : 1), y0 = C_CODE_Y + (C_CODE_H - nr * pas) / 2 + (nr <= 2 ? 1 : 0);
        for (int k = 0; k < ng; ++k) {
            char gp[8]; snprintf(gp, sizeof gp, "%.4s", code + k * 5);
            const int cw = w / 4, gx = x + (k % 4) * cw + (cw - text_width(gp, z)) / 2;
            draw_text(b, gx, y0 + (k / 4) * pas, gp, z, 255, 240, 200);
        }
    }
    bouton(b, x, C_COPIER_Y, w, C_COPIER_H, sec_copie ? tr("Copié !") : tr("Copier le code"), sur == C_COPIER, 0, 1);
    paragraphe(b, x + 10, C_COPIER_Y + C_COPIER_H + 6, w - 20,
               tr("Ne le donnez à personne : avec ce code, on prend votre pseudo et votre profil."), 18, 21, 255, 190, 96);
    bouton(b, x, A_BOUTON_Y, w, 50, sec_retour == 1 ? tr("Continuer") : sec_retour ? tr("C'est noté") : tr("Retour"), sur == C_OK, 1, 1);
}
/* assistant, etape 2 : « J'ai deja un pseudo ». Le pseudo et son code de secours, puis Reprendre. */
static void dessiner_reprise(Img *b, int sur) {
    const int x = PX + 16, w = AW - 32, g = w / 3;
    const int ep = saisie == 1, ec = saisie == 6;
    char t[200], c[140];
    papier(b, PX, PY, AW, PH);
    draw_text(b, x + 8, PY + 14, tr("Reprendre mon pseudo"), 34, 245, 228, 190);
    paragraphe(b, x + 10, PY + 60, w - 20, tr("Tapez votre pseudo et son code de secours : Réglages > Joueur, sur votre autre PC."),
               20, 24, 220, 204, 172);
    draw_text(b, x + 10, R_PSEUDO_Y - 24, tr("Pseudo"), 18, 190, 170, 136);
    rrect(b, x, R_PSEUDO_Y, w, R_CHAMP_H, 10, 16, 6, 2, 0.92f);
    rcadre(b, x, R_PSEUDO_Y, w, R_CHAMP_H, 10, 255, 228, 180, ep ? 0.75f : sur == R_PSEUDO ? 0.45f : 0.25f);
    if (pseudo[0] || ep) {
        snprintf(t, sizeof t, "%.20s%s", pseudo, ep ? "_" : "");
        draw_text(b, x + 16, R_PSEUDO_Y + 6, t, 24, 250, 242, 222);
    } else draw_text(b, x + 16, R_PSEUDO_Y + 9, tr("Votre pseudo"), 20, 150, 132, 104);
    draw_text(b, x + 10, R_CODE_Y - 24, tr("Code de secours"), 18, 190, 170, 136);
    rrect(b, x, R_CODE_Y, w, R_CHAMP_H, 10, 16, 6, 2, 0.92f);
    rcadre(b, x, R_CODE_Y, w, R_CHAMP_H, 10, 255, 228, 180, ec ? 0.75f : sur == R_CODE ? 0.45f : 0.25f);
    sec_formater(sec_code, c, sizeof c);
    if (c[0] || ec) {
        snprintf(t, sizeof t, "%s%s", c, ec ? "_" : "");
        texte_ajuste(b, x + 14, R_CODE_Y + 6, w - 28, t, 24, 11, 250, 242, 222);
    } else texte_ajuste(b, x + 14, R_CODE_Y + 6, w - 28, "XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX", 24, 11, 150, 132, 104);
    petit_bouton(b, x, R_COLLER_Y, R_COLLER_W, R_COLLER_H, tr("Coller le code"), sur == R_COLLER, 0);
    if (sec_msg[0]) paragraphe(b, x + 10, R_COLLER_Y + R_COLLER_H + 8, w - 20, sec_msg, 18, 21, 255, 170, 120);
    bouton(b, x, A_BOUTON_Y, g - 6, 50, tr("Retour"), sur == R_RETOUR, 0, 1);
    bouton(b, x + g + 6, A_BOUTON_Y, w - g - 6, 50, tr("Reprendre"), sur == A_SUIVANT, 1, sec_pret());
}
/* ---- CODE-SECOURS : fin du dessin ---- */
/* ---- LANCEUR-DIAG : le dessin de l'ecran 5 ---- */
/* plie s en rangees de largeur l au plus (taille z), sans couper un caractere UTF-8 ; rend le nombre de rangees */
static int dg_plier(const char *s, int z, int l, char out[][200], int max) {
    int n = 0;
    while (*s && n < max) {
        size_t k = 0, bon = 0;
        char c[200];
        while (s[k] && k < sizeof c - 5) {
            size_t pas = 1;
            while ((s[k + pas] & 0xc0) == 0x80) ++pas;
            if (k + pas >= sizeof c - 1) break;
            memcpy(c, s, k + pas); c[k + pas] = 0;
            if (k && text_width(c, z) > l) break;
            k += pas; bon = k;
        }
        if (!bon) break;
        memcpy(out[n], s, bon); out[n][bon] = 0;
        ++n; s += bon;
    }
    return n;
}
static void dessiner_diag(Img *b, int sur) {
    const int x = PX + 16, w = AW - 32, g = w * 9 / 20;
    const char *titre = "", *p1 = "", *p2 = "", *gauche = "", *ok = tr("Retour"), *chemin = NULL;
    char t1[300], l[8][200];
    int nl = 0;
    papier(b, PX, PY, AW, PH);
    switch (dg_quoi) {
    case DG_TEMP:
        titre = tr("Dossier temporaire");
        p1 = tr(DGT_TEMP1); p2 = tr(DGT_TEMP2);
        ok = tr("Quitter"); chemin = base_dir;
        break;
    case DG_FIGE:
        titre = tr("Dossier protégé");
        p1 = tr(DGT_FIGE1); p2 = tr(DGT_FIGE2);
        gauche = tr("Réessayer"); ok = tr("Quitter"); chemin = base_dir;
        break;
    case DG_CHIFFRE:
        gauche = tr("Autre dossier");
        if (jeu_chiffre == 2) {                        /* pas de programme d'Uncharted 3 : une autre edition, ou un mauvais dossier */
            titre = tr("Programme du jeu introuvable");
            p1 = tr("Le dossier du jeu n'a pas le programme d'Uncharted 3 (big3-ps4_Shipping.elf) : le jeu ne peut pas démarrer.");
            p2 = tr("Choisissez le dossier de la Collection : celui qui contient big3-ps4_Shipping.elf, eboot.bin et sce_module.");
            chemin = jeu;
            break;
        }
        titre = tr("Jeu encore chiffré");
        p1 = chiffre_liste[0][0] && chiffre_liste[1][0] ? tr("Des fichiers de votre jeu et de sa mise à jour 1.02 sont encore chiffrés : le jeu ne peut pas démarrer.")
           : chiffre_liste[1][0] ? tr("Des fichiers de votre mise à jour 1.02 sont encore chiffrés : le jeu ne peut pas démarrer.")
                                 : tr("Des fichiers de votre jeu sont encore chiffrés : le jeu ne peut pas démarrer.");
        p2 = tr("Déchiffrez ces fichiers, ou refaites le dump avec un outil qui déchiffre tous les exécutables.");
        break;
    default:
        titre = tr("Le jeu n'a pas démarré");
        gauche = dg_copie ? tr("Copié !") : tr("Copier");
        if (dem_raison == DR_CHIFFRE) {
            p1 = tr("Des fichiers du jeu sont encore chiffrés : le jeu ne peut pas démarrer.");
            p2 = tr("Refaites le dump de votre jeu avec un outil qui déchiffre les exécutables (eboot.bin, .elf, sce_module).");
        } else if (dem_raison == DR_COMBINER) p1 = tr("Le jeu et sa mise à jour 1.02 n'ont pas pu être réunis.");
        else if (dem_raison == DR_MANQUE) {
            p1 = tr("Un fichier manque : le jeu ne peut pas démarrer.");
            if (!_strnicmp(dem_detail, dossier_moteur(), strlen(dossier_moteur())))      /* un fichier du lanceur lui-meme */
                p2 = tr("Extrayez de nouveau tout le zip du lanceur, par-dessus ce dossier.");
        } else if (dem_raison == DR_PREPARE) p1 = tr("Le jeu n'a pas pu être préparé.");
        else if (dem_raison == DR_DELAI) {
            snprintf(t1, sizeof t1, tr("Le jeu n'est pas apparu après %d minutes."), dem_attente_s / 60);
            p1 = t1;
        } else p1 = tr("Le script de démarrage s'est arrêté avant de lancer le jeu.");
        break;
    }
    texte_ajuste(b, x + 8, PY + 14, w - 16, titre, 34, 22, 245, 228, 190);
    int y = paragraphe(b, x + 10, PY + 62, w - 20, p1, 20, 24, 240, 232, 214);
    if (p2[0]) y = paragraphe(b, x + 10, y + 6, w - 20, p2, 20, 24, 255, 204, 130);
    /* la boite : le dossier, le fichier, ou ce que le script a dit (l'erreur reconnue, sinon ses dernieres lignes) */
    const int liste = dg_quoi == DG_CHIFFRE && jeu_chiffre == 1;   /* l'ecran nomme des fichiers chiffres */
    /* les lignes sous la boite : la taille ne prouve rien, l'edition, le rapport, le Discord ; la boite prend le reste */
    const int apres = liste + (dg_quoi >= DG_CHIFFRE && edition_inconnue()) + (diag_envoi == 2) + (dg_quoi == DG_DEMARRAGE);
    const int yb = y + 10, pas = 18, bas = A_BOUTON_Y - 8 - apres * 20;
    int max = (bas - yb - 12) / pas;
    if (max > 8) max = 8;
    if (max < 1) max = 1;
    if (chemin) nl = dg_plier(chemin, 15, w - 24, l, max < 3 ? max : 3);
    else if (dg_quoi == DG_CHIFFRE) {                  /* chaque fichier encore chiffre, par son nom, sous le dossier exact ou il est */
        for (int o = 0; o < 2 && nl < max; ++o) {
            char t2[900];
            if (!chiffre_liste[o][0]) continue;
            snprintf(t2, sizeof t2, "%s %s", o ? tr("Mise à jour 1.02 :") : tr("Jeu de base :"), o ? maj : jeu);
            nl += dg_plier(t2, 15, w - 24, l + nl, max - nl < 2 ? max - nl : 2);
            if (nl < max) nl += dg_plier(chiffre_liste[o], 15, w - 24, l + nl, max - nl < 2 ? max - nl : 2);
        }
    }
    else if (dem_detail[0] && dem_raison != DR_COMBINER) nl = dg_plier(dem_detail, 15, w - 24, l, max < 4 ? max : 4);   /* reunir : la cause est dans les lignes d'avant */
    else {                                             /* les dernieres lignes ; une ligne longue se plie sur 2 rangees (lisible) */
        char tous[DEM_LIGNES * 2][200];
        int nt = 0;
        for (int i = 0; i < dem_nl; ++i) nt += dg_plier(dem_lignes[i], 15, w - 24, tous + nt, 2);
        for (int i = nt > max ? nt - max : 0; i < nt; ++i) snprintf(l[nl++], sizeof l[0], "%s", tous[i]);
    }
    if (nl) {
        rrect(b, x, yb, w, nl * pas + 12, 10, 16, 6, 2, 0.92f);
        rcadre(b, x, yb, w, nl * pas + 12, 10, 255, 228, 180, 0.30f);
        for (int i = 0; i < nl; ++i) texte_ajuste(b, x + 12, yb + 5 + i * pas, w - 24, l[i], 15, 12, 232, 220, 196);
    }
    int ys = yb + (nl ? nl * pas + 18 : 0);
    if (liste) {                                       /* un fichier chiffre peut avoir la taille du bon (prouve pour la 1.02) */
        texte_ajuste(b, x + 10, ys, w - 20, tr("La taille d'un fichier ne prouve rien : chiffré, il peut avoir la même."), 17, 12, 205, 186, 150);
        ys += 20;
    }
    if (dg_quoi >= DG_CHIFFRE && edition_inconnue()) {  /* une edition que le portage ne connait pas : dite, sans rien arreter */
        char t3[200];
        snprintf(t3, sizeof t3, tr("Édition du jeu : %s. Connues : CUSA02320, CUSA02343, CUSA02344."), jeu_titre);
        texte_ajuste(b, x + 10, ys, w - 20, t3, 17, 12, 255, 204, 130);
        ys += 20;
    }
    if (diag_envoi == 2) { draw_text(b, x + 10, ys, tr("Un rapport a été envoyé."), 17, 150, 214, 120); ys += 20; }
    if (dg_quoi == DG_DEMARRAGE) draw_text(b, x + 10, ys, tr("Besoin d'aide ? Copiez ce rapport sur le Discord."), 17, 205, 186, 150);
    if (dg_deux()) {
        bouton(b, x, A_BOUTON_Y, g - 6, 50, gauche, sur == D_AUTRE, 0, 1);
        bouton(b, x + g + 6, A_BOUTON_Y, w - g - 6, 50, ok, sur == D_OK, 1, 1);
    } else bouton(b, x, A_BOUTON_Y, w, 50, ok, sur == D_OK, 1, 1);
}
/* ---- LANCEUR-DIAG : fin du dessin ---- */
static void dessiner(Img *b, int sur) {
    if (!fond.p || fond_q != Q || fond_lg != langue || fond_th != theme) {
        free(fond.p);
        fond = img_new(SW * Q, SH * Q); fond_q = Q; fond_lg = langue; fond_th = theme;
        for (size_t i = 3; i < (size_t)fond.w * fond.h * 4; i += 4) fond.p[i] = 255;
        blit(&fond, &bg, 0, 0, SW, SH, 0, 0, bg.w, bg.h);
        const int lg = langue ? 1 : 0;
        blit(&fond, &logos[lg].i, PX, 16, 300, 300 * logos[lg].h / logos[lg].w, logos[lg].x0, logos[lg].y0, logos[lg].w, logos[lg].h);
    }
    memcpy(b->p, fond.p, (size_t)fond.w * fond.h * 4);
    if (!(ecran == 0 && page_amis)) {             /* le credit, sauf sous la page Amis (son panneau descend jusque-la) */
        const char *credit = community_ui ? community_footer : tr("Uncharted Multiplayer - par Sasi_Slk");
        draw_text(b, SW - text_width(credit, 20) - 18, SH - 30, credit, 20, 240, 232, 214);
    }
    if (sur == FERMER) rrect(b, SW - 46, 10, 36, 36, 8, 150, 118, 84, 0.84f);
    draw_text(b, SW - 36, 13, "X", 26, 240, 232, 214);
    if (community_update_view) {
        const int w = 420, h = 150, x = (SW - w) / 2, y = (SH - h) / 2;
        const int installing = community_update_view == CO_UPDATE_INSTALLING;
        const char *title = installing ? "Instalando actualización" : "Actualizando";
        const char *detail = installing ? "El launcher se va a volver a abrir." : "Buscando la última versión en GitHub.";
        papier(b, x, y, w, h);
        draw_text(b, x + (w - text_width(title, 30)) / 2, y + 25, title, 30, 245, 228, 190);
        draw_text(b, x + (w - text_width(detail, 19)) / 2, y + 68, detail, 19, 240, 220, 190);
        const int bar_x = x + 44, bar_w = w - 88, bar_y = y + 108, segment = 78;
        const int travel = bar_w - segment;
        const int tick = (int)((SDL_GetTicks() / 6) % (2 * travel));
        const int offset = tick <= travel ? tick : 2 * travel - tick;
        rrect(b, bar_x, bar_y, bar_w, 10, 5, 60, 40, 24, 1.0f);
        rrect(b, bar_x + (installing ? 0 : offset), bar_y, installing ? bar_w : segment, 10, 5, 222, 170, 100, 1.0f);
        return;
    }
    const int x = PX + 16;
    char t[160];
    if (community_ui && ecran == COMMUNITY_ACCOUNT_PAGE) {
        static const char *const labels[] = {"Usuario", "Contraseña"};
        const char *const values[] = {community_user, community_password};
        papier(b, PX, PY, CO_FORM_W + 32, PH);
        draw_text(b, x, PY + 13, "Comunidad Obesa", 32, 245, 228, 190);
        for (int field = 0; field < 2; ++field) {
            const int top = 172 + field * 68;
            char masked[33];
            const size_t n = strlen(values[field]) < sizeof masked - 1 ? strlen(values[field]) : sizeof masked - 1;
            memset(masked, '*', n);
            masked[n] = 0;
            draw_text(b, x, top, labels[field], 20, 240, 220, 190);
            bouton(b, x, top + 26, CO_FORM_W, 40, field ? masked : values[field],
                   sur == CO_USER + field || community_focus == CO_USER + field, 0, 1);
        }
        if (sur == CO_REMEMBER)
            rrect(b, x, CO_REMEMBER_Y, CO_COLUMN_W, CO_REMEMBER_H, 8, 150, 118, 84, 0.55f);
        const int box_x = x + 11, box_y = CO_REMEMBER_Y + 7;
        rrect(b, box_x, box_y, 18, 18, 4, 48, 31, 18, 0.95f);
        rcadre(b, box_x, box_y, 18, 18, 4, 255, 228, 180, 0.60f);
        if (community_remember) {
            trait(b, box_x + 4, box_y + 9, box_x + 8, box_y + 13, 2, 255, 223, 160, 1.0f);
            trait(b, box_x + 8, box_y + 13, box_x + 14, box_y + 5, 2, 255, 223, 160, 1.0f);
        }
        draw_text(b, x + 39, CO_REMEMBER_Y + 3, "Recordar contraseña", 19, 245, 228, 190);
        const int right = x + CO_COLUMN_W + CO_COLUMN_GAP;
        bouton(b, x, CO_ACTION_Y, CO_COLUMN_W, CO_BUTTON_H, "Iniciar sesión", sur == CO_LOGIN, 1, 1);
        bouton(b, right, CO_ACTION_Y, CO_COLUMN_W, CO_BUTTON_H, "Crear cuenta", sur == CO_CREATE, 0, 1);
        bouton(b, x, CO_OPTIONS_Y, CO_COLUMN_W, CO_BUTTON_H, "Volver", sur == CO_BACK, 0, 1);
        texte_ajuste(b, x, 459, CO_FORM_W, community_error, 17, 12, 255, 205, 156);
    } else if (ecran == 0) {
        papier(b, PX, PY, PW, PH);
        const int w = PW - 32;
        static const char *T[N_ACC] = {"Jouer", "Amis et messages", "Récupérer mon profil", "Réglages", "Quitter"};
        for (int i = 0; i < N_ACC; ++i) {
            if (community_ui && i == 1) continue;
            const char *name = community_ui && i == 2 ? "Cuenta" : tr(T[i]);
            ligne(b, x, home_row_y(i), w, name, NULL, sur == i || (i == 1 && page_amis));
        }
        if (imp_v == V_ATTENTE)                       /* une demande en cours : pastille ambre */
            rrect(b, x + w - 26, ACC_Y[2] + 15, 12, 12, 6, 236, 182, 84, 1.0f);
        else if (imp_v == V_CHOIX) {                  /* un profil a choisir : pastille orange, comme les messages */
            rrect(b, x + w - 36, ACC_Y[2] + 9, 24, 24, 12, 214, 96, 60, 1.0f);
            draw_text(b, x + w - 28, ACC_Y[2] + 9, "!", 20, 255, 246, 236);
        }
        if (non_lus_total + dem_recues > 0) {     /* les messages non lus et les demandes d'ami recues */
            snprintf(t, sizeof t, "%d", non_lus_total + dem_recues);
            const int bw = text_width(t, 20) + 20;
            rrect(b, x + w - bw - 12, ACC_Y[1] + 9, bw, 24, 12, 214, 96, 60, 1.0f);
            draw_text(b, x + w - bw - 2, ACC_Y[1] + 9, t, 20, 255, 246, 236);
        }
        if (dl_etat == 1 || dl_etat == 3 || dl_etat == 4) dessiner_telechargement(b);
        else if (maj_annonce()) {                     /* MAJ-ANNONCE : le bandeau se clique */
            const int vh = ETAT_Y - 8 - VIGN_Y, on = sur == S_MAJ;
            char v[64], l[128];
            maj_dispo_lire(v, sizeof v);
            rrect(b, x, VIGN_Y, w, vh, 10, on ? 226 : 196, on ? 112 : 84, on ? 66 : 44, 0.96f);
            rcadre(b, x, VIGN_Y, w, vh, 2, 255, 228, 180, on ? 0.9f : 0.5f);
            snprintf(l, sizeof l, tr("%s : cliquez pour l'installer"), v);
            int tz = 22, lz = 17;
            while (tz > 14 && text_width(tr("Mise à jour disponible"), tz) > w - 24) --tz;
            while (lz > 12 && text_width(l, lz) > w - 24) --lz;
            draw_text(b, x + 12, VIGN_Y + 2 + (22 - tz) / 2, tr("Mise à jour disponible"), tz, 255, 248, 236);
            draw_text(b, x + 12, VIGN_Y + 29 + (17 - lz) / 2, l, lz, 255, 236, 206);
        } else {
            const int vh = ETAT_Y - 8 - VIGN_Y;       /* l'image, recadree en bandeau */
            blit(b, &vignette, x, VIGN_Y, w, vh, 0, vignette.h * (w / 2 - vh) / (w), vignette.w, vignette.h * vh / (w / 2));
            rcadre(b, x, VIGN_Y, w, vh, 2, 255, 228, 180, 0.25f);
            if (!donnees_ok) {          /* 1er lancement : ce que fera Jouer */
                const double go = dl_total > 0 ? (double)dl_total / 1e9 : 3.0;
                const int dix = (int)(go * 10 + 0.5);    /* en dixiemes de Go, arrondi */
                rrect(b, x + 6, VIGN_Y + vh - 50, w - 12, 44, 8, 16, 6, 2, 0.80f);
                if (community_ui) snprintf(t, sizeof t, "Revisá los datos o el idioma.");
                else snprintf(t, sizeof t, tr("les données multijoueur (%d,%d Go)."), dix / 10, dix % 10);
                draw_text(b, x + 14, VIGN_Y + vh - 48, community_ui ? "Faltan datos multijugador" : tr("1re fois : Jouer télécharge"), 20, 245, 240, 228);
                draw_text(b, x + 14, VIGN_Y + vh - 28, t, 20, 245, 240, 228);
            } else draw_text(b, x + 12, VIGN_Y + vh - 36, tr("Multijoueur"), 26, 245, 240, 228);
        }
        rrect(b, x, ETAT_Y, w, 106, 10, 28, 12, 4, 0.88f);
        if (sur == S_PSEUDO) rrect(b, x + 4, ETAT_Y + 4, w - 8, 32, 7, 150, 118, 84, 0.55f);
        if (!community_ui && sur == S_AMIS) rrect(b, x + 4, ETAT_Y + 36, w - 8, 32, 7, 150, 118, 84, 0.55f);
        const int pris = !inscrit && inscription_erreur[0], pv = pseudo_valide(pseudo) && !pris;
        if (pv) snprintf(t, sizeof t, tr("Pseudo : %s"), pseudo);
        else if (pris) snprintf(t, sizeof t, "%s", tr("Pseudo déjà pris (cliquez ici)"));
        else snprintf(t, sizeof t, "%s", tr("Pseudo : à choisir (cliquez ici)"));
        draw_text(b, x + 12, ETAT_Y + 6, t, 22, pv ? 240 : 255, pv ? 232 : 190, pv ? 214 : 96);
        const int na = nb_amis(), dem = dem_recues;   /* AMIS-SRV : une demande recue d'abord, sinon les amis en ligne */
        if (dem > 0) snprintf(t, sizeof t, tr("Demandes d'ami : %d (cliquez ici)"), dem);
        else if (na) snprintf(t, sizeof t, tr("Amis en ligne : %d sur %d"), amis_en_ligne, na);
        else snprintf(t, sizeof t, "%s", tr("Amis : aucun (en ajouter)"));
        if (!community_ui) draw_text(b, x + 12, ETAT_Y + 38, t, 22, dem > 0 ? 255 : 240, dem > 0 ? 190 : 232, dem > 0 ? 96 : 214);
        const int status_y = ETAT_Y + (community_ui ? 38 : 70);
        rrect(b, x + 14, status_y + 9, 10, 10, 5, en_ligne ? 126 : 232, en_ligne ? 214 : 96, en_ligne ? 96 : 80, 1.0f);
        draw_text(b, x + 32, status_y, en_ligne ? tr("Serveur en ligne") : tr("Serveur hors ligne"), 22, en_ligne ? 126 : 232, en_ligne ? 214 : 120, en_ligne ? 96 : 90);
        if (!community_ui && discord_nom[0]) etat_point(b, x + w - 12, status_y, "Discord", 22, 126, 214, 96);
        if (page_amis) dessiner_amis(b, sur);              /* la page Amis, a droite du menu */
    } else if (ecran == 1) {
        papier(b, PX, PY, OPT_W, PH);
        const int w = OPT_W - 32;
        texte_ajuste(b, x + 8, PY + 14, w - 16,
                    onglet == EXPERIMENTS_TAB ? "Funciones experimentales" : tr("Réglages"), 34, 22, 245, 228, 190);
        const int tabs = option_tab_count(), tw = w / tabs, tab_font = community_ui ? 21 : 24;
        rrect(b, x, ONG_Y, w, ONG_H, 10, 24, 10, 3, 0.80f);
        for (int k = 0; k < tabs; ++k) {
            const int on = k == onglet, sv = sur == ONGLET0 + k;
            if (on) rrect(b, x + k * tw + 3, ONG_Y + 3, tw - 6, ONG_H - 6, 8, 162, 124, 82, 0.95f);
            else if (sv) rrect(b, x + k * tw + 3, ONG_Y + 3, tw - 6, ONG_H - 6, 8, 110, 80, 52, 0.70f);
            const int lw2 = text_width(tr(ONGLETS[k]), tab_font);
            draw_text(b, x + k * tw + (tw - lw2) / 2, ONG_Y + 6, tr(ONGLETS[k]), tab_font, on ? 255 : 220, on ? 240 : 204, on ? 214 : 170);
        }
        for (int i = 0; i < option_count(onglet); ++i) {
            const int o = option_id(onglet,i);
            char v[96];
            valeur_option(o, v, sizeof v);
            if ((o == O_PSEUDO && saisie == 1) || (o == O_SERVER_IP && saisie == COMMUNITY_HOST_EDIT))
                rcadre(b, x, OPT_Y + i * OPT_PAS, w, RH, 9, 255, 228, 180, 0.6f);
            ligne(b, x, OPT_Y + i * OPT_PAS, w, tr(OPT_NOM[o]), o == O_DISCORD ? NULL : v, sur == i);
            if (o == O_DISCORD) discord_valeur(b, x, OPT_Y + i * OPT_PAS, w, sur == i);
        }
        static const char *AIDE[N_ONGLETS + 1][2] = {
            {"Le pseudo est lié à votre profil (progression).", "Discord retrouve votre pseudo sur un autre PC."},
            {"Le dossier du jeu PS4 (CUSA02320).", "La mise à jour 1.02 : trouvée à côté, ou choisie ici."},
            {"Pris en compte au prochain lancement du jeu.", ""},
            {"Se aplica al volver a abrir el juego.", "Con todo apagado, Arena admite 4."}};
        const int ya = OPT_Y + option_count(onglet) * OPT_PAS + 4;
        /* onglet Joueur : l'aide suit la ligne survolee (a quoi servent les amis, le pseudo), sinon ou en est Discord */
        const char *aide1 = tr(AIDE[onglet][0]), *aide2 = tr(AIDE[onglet][1]), *aide3 = NULL;
        int erreur = 0, vert = 0;
        if (onglet == EXPERIMENTS_TAB && sur == 0) {
            aide1 = "Hasta 5 en Arena Survival privada.";
            aide2 = "Requiere un servidor de pruebas compatible.";
        } else if (onglet == EXPERIMENTS_TAB && sur == 1) {
            aide1 = "Los cuatro jugadores deben activarla.";
            aide2 = "Se aplica al volver a abrir el juego.";
        } else if (community_ui && onglet == 1 && (sur == 3 || saisie == COMMUNITY_HOST_EDIT)) {
            aide1 = community_host_error[0] ? community_host_error : "Ingresá la IPv4 de Hamachi del anfitrión.";
            aide2 = saisie == COMMUNITY_HOST_EDIT ? "Enter guarda. Esc cancela." : "Volvé a iniciar sesión al cambiar de IP.";
            erreur = community_host_error[0] != 0;
        } else if (onglet == 0 && community_ui) {
            aide1 = sur == 1 ? tr("Papier : les menus d'Uncharted 3.") : tr("Le pseudo est lié à votre profil (progression).");
            aide2 = sur == 1 ? tr("Bleu : les menus multijoueur du jeu.") : "";
        } else if (onglet == 0) {
            if (saisie == 1 || sur == 0) aide2 = tr("En changer, c'est repartir d'un profil neuf.");
            else if (sur == 2) {                          /* APPARENCE */
                aide1 = tr("Papier : les menus d'Uncharted 3.");
                aide2 = tr("Bleu : les menus multijoueur du jeu.");
            }
            else if (sur == 3) {                          /* CODE-SECOURS */
                aide1 = tr("Pour reprendre votre pseudo sur un autre PC.");
                aide2 = tr("Gardez-le pour vous : ne le donnez à personne.");
            }
            else if (discord_etat == 3 && discord_msg[0]) { aide1 = discord_msg; erreur = 1; }
            else if (discord_etat == 1) aide2 = tr("Terminez la connexion dans le navigateur.");
            else if (discord_nom[0] && sur == 1) aide2 = tr("Cliquez pour changer de compte Discord.");
            else if (discord_nom[0]) {
                char nm[40]; debut(nm, sizeof nm, discord_nom, 28);
                snprintf(t, sizeof t, tr("Compte Discord : %s"), nm);
                aide2 = t; vert = 1;
            }
        } else if (onglet == 1 && (sur == 1 || (sur != 0 && sur != 3 && maj_etat != ME_OK && maj_etat != ME_DANS_JEU))) {
            /* MAJ-DOSSIER : au survol de la ligne, ou tant que la 1.02 ne va pas, ce qu'elle vaut et quoi faire */
            if (maj_etat == ME_OK) {                  /* le nom du dossier (celui du dessus pour ...\uroot) */
                char d[512], nm[40]; snprintf(d, sizeof d, "%s", maj);
                size_t l = strlen(d); while (l && (d[l - 1] == '\\' || d[l - 1] == '/')) d[--l] = 0;
                char *s = strrchr(d, '\\');
                if (s && !_stricmp(s + 1, "uroot")) { *s = 0; s = strrchr(d, '\\'); }
                court(nm, sizeof nm, s ? s + 1 : d, 30);
                snprintf(t, sizeof t, tr("Dossier : %s"), nm);
                aide1 = t; aide2 = tr("Cliquez pour choisir un autre dossier.");
            }
            else if (maj_etat == ME_DANS_JEU) { aide1 = tr("La 1.02 est déjà dans le dossier du jeu."); aide2 = tr("Rien à faire. Cliquez pour en choisir une autre."); }
            else {
                aide1 = maj[0] ? maj_court : tr("Mise à jour 1.02 introuvable.");
                aide2 = tr("Cliquez sur la ligne pour choisir son dossier.");
                erreur = 1;
            }
        } else if (onglet == 1 && sur == 2) {  /* VOIX-LANGUES : la langue du jeu ; le pack de voix s'il manque */
            aide1 = tr("Langue du jeu et des voix des personnages.");
            aide2 = voix_k() >= 2 && !donnees_ok
                ? (community_ui ? "Falta el paquete de voces local." : tr("Ses voix (environ 400 Mo) arrivent au prochain Jouer."))
                : tr("Cliquez pour changer de langue.");
        } else if (onglet == 1 && sur == 3) {  /* ENLIGNE : a quoi sert la ligne Onglet Friends */
            aide1 = tous_friends ? tr("Les joueurs en jeu sont aussi dans Friends :") : tr("Seuls vos amis du lanceur sont dans Friends.");
            aide2 = tous_friends ? tr("invitez-les sans les ajouter en ami.") : tr("Effet en quelques secondes, même en partie.");
        } else if (onglet == 2) {             /* RESOL : jusqu'ou va la resolution sur cet ecran ; au survol, ce qu'elle coute */
            if (sur == 2) aide1 = tr("Plus haut : plus net, mais plus lourd pour le PC.");   /* IMAGES-JEU : ligne 2 (3 avant) */
            if (ecran_w > 0) {
                snprintf(t, sizeof t, tr("Jusqu'à la taille de votre écran : %d x %d."), ecran_w, ecran_h);
                aide2 = t;
            }
            if (sur == 3) {                   /* SANS-FLOU : ce que fait la ligne (IMAGES-JEU : ligne 3, 4 avant) */
                aide1 = tr("Le flou des objets loin ou près de la vue.");
                aide2 = tr("Non : image nette partout. Oui : comme la PS3.");
            }
        }
        draw_text(b, x + 14, ya, aide1, 18, erreur ? 255 : 205, erreur ? 170 : 186, erreur ? 120 : 150);
        draw_text(b, x + 14, ya + 22, aide2, 18, vert ? 150 : 205, vert ? 214 : 186, vert ? 120 : 150);
        if (aide3) draw_text(b, x + 14, ya + 44, aide3, 18, 205, 186, 150);
        ligne(b, x, RETOUR_Y, w, tr("Retour"), NULL, sur == RETOUR);
    } else if (ecran == 3) {
        dessiner_import(b, sur);
    } else if (ecran == 5) {                           /* LANCEUR-DIAG : un probleme qui empeche de jouer */
        dessiner_diag(b, sur);
    } else if (ecran == 4) {                           /* CODE-SECOURS : le code de ce PC */
        dessiner_secours(b, sur);
    } else if (etape == 2) {                           /* CODE-SECOURS : reprendre son pseudo */
        dessiner_reprise(b, sur);
    } else {
        papier(b, PX, PY, AW, PH);
        const int w = AW - 32;
        draw_text(b, x + 8, PY + 14, tr("Bienvenue !"), 34, 245, 228, 190);
        for (int k = 0; k < 2; ++k)          /* les etapes : deux pastilles en haut a droite */
            rrect(b, x + w - 46 + k * 26, PY + 30, 16, 16, 8, k <= etape ? 214 : 90, k <= etape ? 176 : 66, k <= etape ? 120 : 44, 1.0f);
        draw_text(b, x + 8, PY + 62, etape == 0 ? tr("Étape 1 sur 2 : votre pseudo") : tr("Étape 2 sur 2 : vos amis"), 26, 240, 232, 214);
        static const char *TXT[2][3] = {
            {"C'est le nom que les autres joueurs verront. Il est", "lié à votre profil : choisissez-le avec soin.", "3 à 16 caractères : lettres, chiffres, - et _."},
            {"Dans « Amis et messages », cherchez le pseudo d'un", "ami et envoyez-lui une demande. Quand il accepte,", "il apparaît dans l'onglet Friends du jeu."}};
        for (int k = 0; k < 3; ++k) draw_text(b, x + 10, PY + 102 + k * 24, tr(TXT[etape][k]), 20, 220, 204, 172);
        if (etape == 0) {
            const int edite = saisie == 1;
            rrect(b, x, A_CHAMP_Y, w, 50, 10, 16, 6, 2, 0.92f);
            rcadre(b, x, A_CHAMP_Y, w, 50, 10, 255, 228, 180, edite ? 0.75f : sur == A_CHAMP ? 0.45f : 0.25f);
            if (pseudo[0] || edite) {
                char c[80]; court(c, sizeof c, pseudo, 34);
                snprintf(t, sizeof t, "%s%s", c, edite ? "_" : "");
                draw_text(b, x + 16, A_CHAMP_Y + 8, t, 26, 250, 242, 222);
            } else draw_text(b, x + 16, A_CHAMP_Y + 10, tr("Cliquez ici pour saisir votre pseudo"), 22, 150, 132, 104);
            const int err = inscription_erreur[0] || (pseudo[0] && !pseudo_valide(pseudo));
            draw_text(b, x + 10, A_CHAMP_Y + 53, aide_pseudo(), 18, err ? 255 : 190, err ? 170 : 170, err ? 120 : 136);
            if (inscription_erreur[0] && inscription_pris) {   /* CODE-SECOURS : ce pseudo est peut-etre le sien */
                const char *s = discord_cid[0] ? tr("C'est le vôtre ? Entrez votre code de secours, ou connectez Discord.")
                                               : tr("C'est le vôtre ? Entrez votre code de secours.");
                int z = 18;
                while (z > 13 && text_width(s, z) > w - 20) --z;
                draw_text(b, x + 10, A_CHAMP_Y + 74, s, z, 255, 214, 150);
            }
            if (discord_cid[0]) {                      /* Discord, facultatif */
                if (discord_etat == 1) snprintf(t, sizeof t, "%s", tr("Discord : terminez dans le navigateur..."));
                else if (discord_nom[0]) snprintf(t, sizeof t, "Discord : %s", discord_nom);
                else if (discord_etat == 3 && discord_msg[0]) snprintf(t, sizeof t, "%s", discord_msg);
                else snprintf(t, sizeof t, "%s", tr("Se connecter avec Discord"));
                bouton(b, x, A_DISCORD_Y, w, A_DISCORD_H, t, sur == A_DISCORD, 0, discord_etat != 1);
            }
            petit_bouton(b, x, A_DEJA_Y, w, A_DEJA_H, tr("J'ai déjà un pseudo"), sur == A_DEJA, 0);   /* CODE-SECOURS */
            bouton(b, x, A_BOUTON_Y, w, 50, tr("Suivant"), sur == A_SUIVANT, 1, pseudo_valide(pseudo));
        } else {                                       /* AMIS-SRV : plus de pseudos a taper ici, les amis se demandent dans la page Amis */
            draw_text(b, x + 10, A_CHAMP_Y + 4, tr("Les joueurs en ligne y sont aussi :"), 20, 220, 204, 172);
            draw_text(b, x + 10, A_CHAMP_Y + 28, tr("ajoutez-les, ou invitez-les depuis le jeu."), 20, 220, 204, 172);
            bouton(b, x, A_BOUTON_Y, w, 50, tr("Terminer"), sur == A_SUIVANT, 1, 1);
        }
    }
    if (manette && !(ecran == 0 && page_amis)) {       /* MANETTE : les touches, sous le panneau */
        int ax = astuce(b, PX + 20, PY + PH + 2, G_CROIX, tr("Choisir"));
        if (ecran == 1 || ecran == 3 || (ecran == 4 && sec_retour != 1) || (ecran == 2 && etape == 2)   /* CODE-SECOURS */
            || (ecran == 5 && dg_quoi >= DG_CHIFFRE))                                                    /* LANCEUR-DIAG */
            ax = astuce(b, ax, PY + PH + 2, G_ROND, tr("Retour"));
        if (ecran == 1) astuce(b, ax, PY + PH + 2, G_L1R1, tr("Onglets"));
    }
}
static SDL_HitTestResult SDLCALL zone(SDL_Window *win, const SDL_Point *p, void *d) {
    (void)d;
    int ww = SW, wh = SH;
    SDL_GetWindowSize(win, &ww, &wh);
    return item_at(p->x * SW / ww, p->y * SH / wh) >= 0 ? SDL_HITTEST_NORMAL : SDL_HITTEST_DRAGGABLE;
}
static void serveur_test(void) {
#ifdef _WIN32
    WSADATA w;
    en_ligne = 0;
    if (WSAStartup(0x202, &w)) return;
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) { WSACleanup(); return; }
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((u_short)salon); inet_pton(AF_INET, serveur, &a.sin_addr);
    connect(s, (struct sockaddr *)&a, sizeof a);
    fd_set f; FD_ZERO(&f); FD_SET(s, &f);
    struct timeval t = {0, 700000};
    en_ligne = select(0, NULL, &f, NULL, &t) > 0;
    closesocket(s);
    WSACleanup();
#endif
}
/* deux jeux ouverts se disputent le port UDP 3233 : le second n'a plus de P2P et ne peut rejoindre personne */
static int jeu_ouvert(void) {
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    int oui = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    e.dwSize = sizeof e;
    for (BOOL ok = Process32First(h, &e); ok && !oui; ok = Process32Next(h, &e))
        oui = !_stricmp(e.szExeFile, "Uncharted.exe");
    CloseHandle(h);
    return oui;
}
static void saisie_debut(int s);
/* 12 nov. 2026 : le pseudo a ete refuse par l'annuaire (pris par un autre PC, ou nom d'un profil deja sur le VPS, PS3
 * compris) : pas de partie avec ce pseudo, sinon le jeu lirait ce profil et le renverrait par-dessus. L'assistant
 * s'ouvre sur le pseudo, avec la raison sous le champ. Sans reponse de l'annuaire (pas d'erreur), on joue comme avant. */
static int pseudo_refuse(void) {
    if (inscrit || !inscription_erreur[0]) return 0;
    ecran = 2; etape = 0; saisie_debut(1);
    return 1;
}
static int maj_demander(int au_jeu);   /* MAJ-DOSSIER, plus bas */
static int lancer(void) {
#ifdef _WIN32
    if (pseudo_refuse()) return 0;
    if (jeu_ouvert()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer", tr("Le jeu est déjà ouvert. Fermez-le avant de le relancer."), NULL);
        return 0;
    }
    if (maj_controle && !maj_demander(1)) return 0;   /* MAJ-DOSSIER : sans 1.02 valable, le jeu s'arretait au demarrage */
    char v[700], defcmd[700];
    SetEnvironmentVariableA("GOW3_U3MP_NAME", pseudo);
    amis_propre();
    SetEnvironmentVariableA("GOW3_U3MP_FRIENDS", amis[0] ? amis : NULL);   /* l'onglet Amis du jeu (f1_load_friends) */
    {   /* AMIS-SRV : le jeu envoie sa presence et lit ses amis lui-meme a l'annuaire (bloc AMIS-SRV du moteur), avec le
         * pseudo et la cle de ce PC ; sans pseudo inscrit, le lanceur garde ce role (PR-2). La cle n'est jamais ecrite
         * dans un journal. */
        char a[96];
        const int ok = inscrit && strlen(cle) >= 32;
        snprintf(a, sizeof a, "%s:%d", serveur, ANNUAIRE_PORT);
        SetEnvironmentVariableA("GOW3_U3MP_ANNUAIRE", ok ? a : NULL);
        SetEnvironmentVariableA("GOW3_U3MP_CLE", ok ? cle : NULL);
        SetEnvironmentVariableA("GOW3_U3MP_TOUS_FRIENDS", tous_friends ? "1" : "0");
        SetEnvironmentVariableA("GOW3_U3MP_LANG", langue ? "en" : "fr");   /* MENU-PS : la langue du menu du bouton PS (celle du lanceur) */
    }
    snprintf(v, sizeof v, "%s:%d", serveur, salon);
    SetEnvironmentVariableA("GOW3_U3MP_SERVER", v);
    if (!strcmp(relais, "0")) SetEnvironmentVariableA("GOW3_U3MP_RELAY", NULL);
    else {
        if (relais[0]) snprintf(v, sizeof v, "%s", relais); else snprintf(v, sizeof v, "%s:7305", serveur);
        SetEnvironmentVariableA("GOW3_U3MP_RELAY", v);
    }
    SetEnvironmentVariableA("U3M_JEU", jeu);
    SetEnvironmentVariableA("U3M_MOTEUR", dossier_moteur());
    SetEnvironmentVariableA("UNCHARTED_UPDATE", maj[0] ? maj : NULL);
    SetEnvironmentVariableA("GOW3_U3MP_SANS_FLOU", flou ? NULL : "1");   /* SANS-FLOU : toujours donne (pas un reglage du menu du jeu) */
    {   /* RESOL : la taille choisie, bornee a l'ecran principal. Toujours donnee, meme avec reglages=0 : ce n'est pas un
         * reglage du menu du jeu. tools/probe_uncharted.py patche la taille d'image d'Uncharted 3 et donne la fenetre */
        char r[24]; const int k = res_eff();
        snprintf(r, sizeof r, "%dx%d", RES_W[k], RES_H[k]);
        SetEnvironmentVariableA("UNCHARTED_RESOLUTION_U3", r);
        SetEnvironmentVariableA("UNCHARTED_OUTPUT_RES_U3", NULL);   /* pas de mise a l'echelle : le jeu dessine a cette taille */
    }
    if (reglages) {
        char nl[8]; snprintf(nl, sizeof nl, "%d", VOIX_PS4[voix_k()]);   /* VOIX-LANGUES : langue du systeme PS4 (2 francais, 1 anglais...) */
        SetEnvironmentVariableA("UNCHARTED_LANGUAGE", nl);
        reglages_jeu();
    } else SetEnvironmentVariableA("UNCHARTED_LANGUAGE", NULL);
    if (!cmd[0]) snprintf(defcmd, sizeof defcmd, "%sjouer.cmd", base_dir);
    char c[800]; snprintf(c, sizeof c, "cmd.exe /c \"\"%s\" < nul\"", cmd[0] ? cmd : defcmd);
    {   /* PRESENCE : le dossier des deux fichiers, vides au depart (pas d'etat d'une partie d'avant) */
        char p[900];
        pres_dossier_fixer();
        SetEnvironmentVariableA("GOW3_U3MP_PRESENCE", pres_dossier);
        snprintf(p, sizeof p, "%s\\presence.txt", pres_dossier); DeleteFileA(p);
        snprintf(p, sizeof p, "%s\\amis_presence.txt", pres_dossier); DeleteFileA(p);
        snprintf(p, sizeof p, "%s\\amis.txt", pres_dossier); DeleteFileA(p);   /* AMIS-DIRECT */
        snprintf(p, sizeof p, "%s\\en_ligne.txt", pres_dossier); DeleteFileA(p);   /* ENLIGNE */
        snprintf(p, sizeof p, "%s\\annuaire_moteur.txt", pres_dossier); DeleteFileA(p);   /* AMIS-SRV */
        EnterCriticalSection(&verrou);
        snprintf(amis_donnes, sizeof amis_donnes, "\x01"); snprintf(en_ligne_donnes, sizeof en_ligne_donnes, "\x01");
        LeaveCriticalSection(&verrou);
    }
    partie_noter();                                         /* JC-PARTIE : version et heure de cette partie */
    {   /* LANCEUR-DIAG : le numero de ce lancement, que jouer.cmd ecrit en tete de moteur\analysis\demarrage.txt */
        char h[9]; hasard_hex(h, 4);
        snprintf(dem_id, sizeof dem_id, "%s", h);
        SetEnvironmentVariableA("U3M_LANCE", dem_id);
    }
    STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (CreateProcessA(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
#endif
    return 1;
}
/* 12 nov. 2026 : Jouer = les pieces PC (armes et personnages ajoutes) si besoin, avec la barre, puis le jeu */
static void jeu_lance(void);
static int jeu_suivi;                                       /* PRESENCE : voir jeu_suivre */
static int m102_demarrer(void);                             /* MAJ-DIFF : un passage vient de partir */
static int mc_a_faire, mc_question, m102_a_faire, mc_apres;
static int dg_bloque(void);                                 /* LANCEUR-DIAG, plus bas */
static void jouer(int *fin, int *jouer_apres_dl) {
    (void)fin;                                              /* PRESENCE : le lanceur ne se ferme plus, il se reduit */
    if (jeu_suivi) {                                        /* deja lance (il demarre encore, ou il tourne) */
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer", tr("Le jeu est déjà ouvert. Fermez-le avant de le relancer."), NULL);
        return;
    }
    if (dg_bloque()) return;                                /* LANCEUR-DIAG : dossier qui ne s'ecrit pas, jeu chiffre : dit a l'ecran */
    if (community_ui) {
        if (!community_session[0]) { ecran = COMMUNITY_ACCOUNT_PAGE; return; }
        if (!donnees_pretes()) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Comunidad Obesa",
                "Faltan los datos multijugador o las voces del idioma seleccionado. Elegí un idioma instalado o volvé a instalar usando una copia local que tenga esos datos.", NULL);
            return;
        }
        SetEnvironmentVariableA("U3_COMMUNITY_SESSION", community_session);
        SetEnvironmentVariableA("U3LATAM_ARENA4", community_arena4 ? "1" : "0");
        SetEnvironmentVariableA("U3LATAM_ARENA5", community_arena5 ? "1" : "0");
        SetEnvironmentVariableA("U3LATAM_ADVENTURE4", community_adventure4 ? "1" : "0");
        SetEnvironmentVariableA("U3LATAM_ARENA_ENEMY_BOOST", "0"); /* Older runtimes still read this. */
        if (lancer()) jeu_lance();
        return;
    }
    /* MAJ-REVOIR : la boucle reprend Jouer ensuite. MAJ-ANNONCE : une version deja annoncee est prise avant de jouer. Chaque
     * etape une seule fois par clic (clic_maj, clic_m102, remis a 0 par le clic) : sinon un version.txt muet ou un passage
     * 1.02 rate ferait tourner Jouer en rond. */
    if (!clic_maj) {
        clic_maj = 1;
        if (maj_revoir(maj_annonce() ? 0 : MAJ_REVOIR_MS)) { maj_avant_jeu = 1; return; }
    }
    if (!donnees_ok) { ini_ecrire(); telechargement_demarrer(); *jouer_apres_dl = 1; return; }   /* un nouveau joueur, apres la recherche de la 1.02 */
    if (maj_controle && maj_etat != ME_OK && maj_etat != ME_DANS_JEU && !clic_m102) {            /* MAJ-DIFF */
        clic_m102 = 1;
        mc_a_faire = mc_question = m102_a_faire = mc_apres = 0;   /* ce que l'ouverture devait faire : Jouer le fait, la question vient avec lui */
        if (m102_demarrer()) { *jouer_apres_dl = 1; return; }
    }
    if (pieces_demarrer()) { *jouer_apres_dl = 1; return; }
    if (lancer()) jeu_lance();
}
/* ---- 1er lancement et clics (8 nov. 2026 : sans Epic, assistant, reglages en onglets, annuaire, Discord) ---- */
static SDL_Window *fenetre;
static float echelle = 1;
/* PRESENCE : le jeu lance par ce lanceur. 1 attendu (Uncharted.exe pas encore la, 3 min au plus), 2 il tourne, 3 il
 * vient de se fermer (5 s pour que le moteur finisse boot.json) ; puis la fenetre revient et le journal d'une partie
 * plantee part tout de suite (journal_crash_demarrer, inchange). */
static Uint64 jeu_depuis;
static void jeu_lance(void) {
    jeu_suivi = 1; jeu_depuis = SDL_GetTicks();
    if (fenetre) SDL_MinimizeWindow(fenetre);
    SetEvent(reveil);
}
/* ---- LANCEUR-DIAG : l'ecran 5 (un probleme qui empeche de jouer) et ses actions ---- */
static void assistant_ouvrir(void);
static void changer_dossier(void);
static void changer_maj(void);
static void dg_ouvrir(int quoi) {
    static int dit[DG_DEMARRAGE + 1];                       /* un rapport par genre et par ouverture du lanceur */
    if (saisie) { saisie = 0; if (fenetre) SDL_StopTextInput(fenetre); }
    dg_quoi = quoi; dg_copie = 0; ecran = 5;
    if (quoi != DG_DEMARRAGE && !dit[quoi]) {
        dit[quoi] = 1;
        if (quoi == DG_CHIFFRE) diag_rapport("chiffre", jeu_chiffre == 2 ? "pas de programme d'Uncharted 3" : chiffre_ou ? "mise a jour chiffree" : "jeu chiffre", NULL, 0);
        else diag_rapport("dossier", quoi == DG_TEMP ? "dossier temporaire" : "dossier non inscriptible", NULL, 0);
    }
    if (fenetre) { SDL_RestoreWindow(fenetre); SDL_RaiseWindow(fenetre); }
}
static void dg_fermer(void) {
    dg_copie = 0;
    if (community_ui) ecran = community_session[0] ? 0 : COMMUNITY_ACCOUNT_PAGE;
    else if (pseudo_valide(pseudo)) ecran = 0;
    else assistant_ouvrir();
}
/* Jouer (ou une inscription) : 1 si un probleme l'empeche, et l'ecran 5 le dit */
static int dg_bloque(void) {
    if (dossier_pb) { dg_ouvrir(dossier_pb); return 1; }
    if (jeu_chiffre_examiner()) { dg_ouvrir(DG_CHIFFRE); return 1; }
    return 0;
}
/* Le jeu n'est pas apparu (verdict 1 : le script a fini ; 2 : rien apres le delai) : la raison, le rapport, l'ecran */
static void dem_echec(int verdict, Uint64 attente) {
    size_t n = 0; int fin = 0; long long silence = -1;
    char *t = dem_lire(&n, &fin, &silence);
    dem_verdict_vu = verdict; dem_attente_s = (int)(attente / 1000);
    jeu_titre[0] = 0;
    if (jeu[0]) sfo_valeur(jeu, "TITLE_ID", jeu_titre, sizeof jeu_titre);   /* l'edition du jeu, dite si elle n'est pas connue */
    dem_classer(t, verdict);
    if (dem_raison == DR_INCONNUE || dem_raison == DR_DELAI) {          /* un fichier du moteur manque : dit sans attendre le script */
        static const char *const F[] = {"python\\python.exe", "tools\\probe_uncharted.py", "gow3_pc\\scripts\\prepare.py"};
        for (int i = 0; i < 3; ++i) if (!existe(dossier_moteur(), F[i])) {
            dem_raison = DR_MANQUE;
            snprintf(dem_detail, sizeof dem_detail, "%s\\%s", dossier_moteur(), F[i]);
            break;
        }
    }
    diag_rapport("demarrage", DR_NOM[dem_raison], t, n);
    free(t);
    dg_ouvrir(DG_DEMARRAGE);
}
static void dg_copier(void) {
    if (dem_copie && SDL_SetClipboardText(dem_copie)) dg_copie = 1;
}
static void dg_clic(int i, int *fin) {
    if (i == D_AUTRE) {
        if (dg_quoi == DG_FIGE) {                           /* Reessayer : le dossier s'ecrit maintenant ? */
            dossier_controler();
            if (!dossier_pb) ini_ecrire();
            if (!dossier_pb) dg_fermer();
        } else if (dg_quoi == DG_CHIFFRE) {                 /* un autre dossier du jeu (ou de la 1.02) */
            if (chiffre_ou) changer_maj(); else changer_dossier();
            if (!jeu_chiffre_examiner()) dg_fermer(); else dg_ouvrir(DG_CHIFFRE);
        } else if (dg_quoi == DG_DEMARRAGE) dg_copier();
    } else if (i == D_OK) {
        if (dg_quoi == DG_TEMP || dg_quoi == DG_FIGE) *fin = 1;   /* Quitter : rien ne peut etre garde ici */
        else dg_fermer();
    }
}
static int jeu_suivre(void) {                               /* 1 : la fenetre est revenue, a redessiner */
    static Uint64 vu;
    if (!jeu_suivi) return 0;
    const Uint64 t = SDL_GetTicks();
    if (t - vu < 2000) return 0;
    vu = t;
    const int ouvert = jeu_ouvert();
    if (jeu_suivi == 1 && ouvert) { jeu_suivi = 2; InterlockedExchange(&jeu_actif, 1); SetEvent(reveil); return 0; }
    if (jeu_suivi == 1) {                                   /* LANCEUR-DIAG : le script a-t-il fini sans jeu ? le delai est-il passe ? */
        size_t n = 0; int fini = 0; long long silence = -1;
        free(dem_lire(&n, &fini, &silence));
        const int v = dem_verdict(t - jeu_depuis, fini, silence);
        if (!v) return 0;
        dem_echec(v, t - jeu_depuis);                       /* la raison a l'ecran, le rapport au VPS ; puis le retour, comme avant */
    }
    if (jeu_suivi == 2 && ouvert) { journaux_surveiller(); return 0; }   /* JOURNAUX-AUTO : un gel, des qu'il est ecrit */
    if (jeu_suivi == 2) { jeu_suivi = 3; jeu_depuis = t; InterlockedExchange(&jeu_actif, 0); SetEvent(reveil); return 0; }
    if (jeu_suivi == 3 && t - jeu_depuis < 5000) return 0;
    jeu_suivi = 0;                                          /* fini (ou jamais parti) : on revient */
    InterlockedExchange(&jeu_actif, 0);
    if (fenetre) { SDL_RestoreWindow(fenetre); SDL_RaiseWindow(fenetre); }
    journal_crash_demarrer();
    journaux_demarrer(JA_GEL | JA_PARTIE);                  /* JOURNAUX-AUTO */
    maj_revoir(MAJ_REVOIR_MS / 10);                         /* MAJ-REVOIR : une version sortie pendant la partie ? */
    return 1;
}
/* PRESENCE-GARDE (23 nov. 2026) : la croix pendant la partie. Le lanceur fait passer la presence (PR-2, ENLIGNE,
 * AMIS-DIRECT) : ferme, le joueur restait « dans le salon » pour les autres (Huhuhu557, 22-23 nov. : 3 h de jeu sans
 * lanceur, vu « In the lobby » sur Discord en pleine partie) et son onglet Friends ne bougeait plus. Pendant la partie,
 * la croix le reduit donc, apres une question (Garder ouvert par defaut, Fermer quand meme possible). 1 : on quitte. */
static int fermer_pendant_jeu(void) {
    if (!jeu_suivi || moteur_fait()) return 1;   /* AMIS-SRV : le jeu tient sa presence lui-meme, le lanceur peut se fermer */
    const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0,
                                            tr("Garder ouvert")}, {0, 1, tr("Fermer quand même")}};
    const SDL_MessageBoxData d = {SDL_MESSAGEBOX_INFORMATION, fenetre, community_ui ? "Comunidad Obesa" : "Uncharted Multiplayer",
        community_ui ? "El juego está abierto. Si dejás el launcher abierto, se va a minimizar y volverá a aparecer al cerrar el juego."
        : tr("Le jeu tourne : gardez le lanceur ouvert, il se range dans la barre des tâches.\n\n"
        "C'est lui qui montre à vos amis que vous êtes en ligne, et qui vous montre les joueurs en ligne dans l'onglet "
        "Friends du jeu. Sans lui, votre onglet Friends ne se met plus à jour.\n\nIl revient tout seul quand le jeu se ferme."),
        2, b, NULL};
    int choix = 0;
    if (SDL_ShowMessageBox(&d, &choix) && choix == 1) return 1;
    if (fenetre) SDL_MinimizeWindow(fenetre);
    return 0;
}
static void saisie_debut(int s) {
    if (saisie && saisie != s) ini_ecrire();
    saisie = s;
    if (fenetre) SDL_StartTextInput(fenetre);
}
static void saisie_fin(void) {
    if (!saisie) return;
    saisie = 0;
    if (fenetre) SDL_StopTextInput(fenetre);
    ini_ecrire();
}
/* ---- CODE-SECOURS : les actions (fil principal) ---- */
/* l'ecran du code : 0 depuis les reglages, 1 rappel dans l'assistant (puis l'etape des amis), 2 rappel a l'accueil */
static void sec_ouvrir(int retour) {
    if (!sec_dispo()) return;
    saisie_fin();
    sec_retour = retour; sec_copie = 0; ecran = 4;
}
static void sec_copier(void) {                            /* le code, tel qu'il est montre, dans le presse-papiers */
    char code[140];
    sec_formater(cle, code, sizeof code);
    sec_copie = SDL_SetClipboardText(code) ? 1 : 0;
    SecureZeroMemory(code, sizeof code);
}
/* des caracteres tapes dans le champ du code : les chiffres hexa seulement (tirets et espaces ignores), 64 au plus */
static void sec_taper(const char *s) {
    for (; *s; ++s) {
        const size_t n = strlen(sec_code);
        const int x = sec_chiffre((unsigned char)*s);
        if (x && n < 64) { sec_code[n] = (char)x; sec_code[n + 1] = 0; }
    }
    sec_msg[0] = 0;
}
/* un texte colle : un code entier, et rien d'autre que des chiffres hexa, des tirets et des espaces */
static void sec_coller_texte(const char *s) {
    char k[80];
    if (sec_normaliser(s, k, sizeof k)) { snprintf(sec_code, sizeof sec_code, "%s", k); sec_msg[0] = 0; }
    else snprintf(sec_msg, sizeof sec_msg, "%s", tr("Le presse-papiers ne contient pas un code de secours."));
    SecureZeroMemory(k, sizeof k);
}
static void sec_coller(void) {
    char *p = SDL_GetClipboardText();
    sec_coller_texte(p ? p : "");
    SDL_free(p);
    saisie_debut(6);
}
static void sec_reprise_ouvrir(void) {                    /* « J'ai deja un pseudo » */
    etape = 2; sec_msg[0] = 0; sec_code[0] = 0;
    inscription_erreur[0] = 0; inscription_pris = 0;      /* le refus « deja pris » de l'etape d'avant : ici, on le reprend */
    saisie_debut(pseudo_valide(pseudo) ? 6 : 1);
}
static void sec_reprise_fermer(void) {                    /* Retour : l'etape du pseudo */
    SecureZeroMemory(sec_code, sizeof sec_code); sec_msg[0] = 0;
    etape = 0;
    saisie_debut(1);
}
/* Reprendre : 1 = repris. Le pseudo est d'abord cherche a l'annuaire (/chercher, sans cle) : on prend sa casse exacte, et
 * un pseudo inconnu n'est pas inscrit (une faute de frappe creerait un pseudo neuf avec ce code). Puis /inscription avec
 * le code comme cle : refuse, la cle d'avant revient. */
static int sec_reprendre(void) {
    char k[80], q[64], corps[160], canon[20] = "";
    static char rep[4096];
    sec_msg[0] = 0;
    if (!pseudo_valide(pseudo)) {
        snprintf(sec_msg, sizeof sec_msg, "%s", tr("Tapez d'abord votre pseudo : 3 à 16 caractères."));
        return 0;
    }
    if (!sec_normaliser(sec_code, k, sizeof k)) {
        snprintf(sec_msg, sizeof sec_msg, "%s", tr("Code incomplet : il compte 32 chiffres et lettres (0 à 9, A à F)."));
        return 0;
    }
    enc(q, sizeof q, pseudo);
    snprintf(corps, sizeof corps, "q=%s\n", q);
    if (!api("/chercher", corps, rep, sizeof rep) || strncmp(rep, "ok", 2)) {
        SecureZeroMemory(k, sizeof k);
        snprintf(sec_msg, sizeof sec_msg, "%s", tr("L'annuaire ne répond pas pour le moment."));
        return 0;
    }
    for (char *l = rep; l && *l && !canon[0];) {
        char *nl = strchr(l, '\n'); if (nl) *nl = 0;
        char *f[7]; const int nf = champs(l, f, 7);
        if (f[0][0] == 'C' && !f[0][1] && nf >= 4 && egal_nom(f[3], pseudo) && pseudo_valide(f[3])) snprintf(canon, sizeof canon, "%s", f[3]);
        l = nl ? nl + 1 : NULL;
    }
    if (!canon[0]) {
        SecureZeroMemory(k, sizeof k);
        snprintf(sec_msg, sizeof sec_msg, "%s", tr("Ce pseudo n'est pas inscrit ici : vérifiez son orthographe."));
        return 0;
    }
    char avant[sizeof cle];
    EnterCriticalSection(&verrou);
    snprintf(avant, sizeof avant, "%s", cle);
    snprintf(pseudo, sizeof pseudo, "%s", canon);
    snprintf(cle, sizeof cle, "%s", k);
    inscrit = 0;
    const int r = inscrire2(0);                           /* le code tape seulement : pas les cles d'avant de ce PC */
    if (r != 1) snprintf(cle, sizeof cle, "%s", avant);
    else cle_garder(avant);                               /* la cle d'avant de ce PC reste dans l'ini (cles_avant=) */
    LeaveCriticalSection(&verrou);
    SecureZeroMemory(k, sizeof k); SecureZeroMemory(avant, sizeof avant);
    if (r != 1) {
        inscription_erreur[0] = 0; inscription_pris = 0;  /* le message est celui de la reprise, pas « deja pris » */
        snprintf(sec_msg, sizeof sec_msg, "%s", r == 0 ? tr("Pseudo ou code faux.") : tr("L'annuaire ne répond pas pour le moment."));
        return 0;
    }
    SecureZeroMemory(sec_code, sizeof sec_code);
    return 1;
}
/* ---- CODE-SECOURS : fin des actions ---- */
static void assistant_ouvrir(void) { ecran = 2; etape = 0; inscription_erreur[0] = 0; saisie_debut(1); }
static void assistant_suivant(void) {
    if (etape != 1) {                                     /* LANCEUR-DIAG : pas d'inscription tant que l'ini ne peut pas etre ecrit */
        dossier_controler();
        if (dossier_pb) { dg_ouvrir(dossier_pb); return; }
    }
    if (etape == 2) {                                     /* CODE-SECOURS : reprendre son pseudo */
        if (saisie == 1 && pseudo_valide(pseudo) && strlen(sec_code) < 32) { saisie_debut(6); return; }   /* Entree sur le pseudo : au code */
        if (!sec_reprendre()) return;                     /* le message sous les champs dit pourquoi */
        ini_ecrire();
        etape = 1;
        saisie_fin();
        SetEvent(reveil);
        return;
    }
    if (etape == 0) {
        if (!pseudo_valide(pseudo)) return;
        int neuf = 0;
        if (!inscrit) {                                   /* reserver le pseudo ; sans reponse, on reessaiera plus tard */
            EnterCriticalSection(&verrou);
            const int r = inscrire();
            LeaveCriticalSection(&verrou);
            if (r == 0) return;                           /* pris : l'aide sous le champ le dit */
            neuf = r == 1;
        }
        ini_ecrire();
        etape = 1;
        saisie_fin();                                     /* AMIS-SRV : l'etape 2 n'a plus de saisie */
        SetEvent(reveil);
        if (neuf && !discord_nom[0]) sec_ouvrir(1);       /* CODE-SECOURS : le rappel du code, avant l'etape des amis */
    } else { saisie_fin(); ecran = 0; SetEvent(reveil); }
}
/* le pseudo est lie au profil du VPS (profiles/<pseudo>/profile.86) : le changer demande une confirmation */
static int confirmer_changement_pseudo(void) {
    const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, tr("Annuler")},
                                           {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, tr("Changer de pseudo")}};
    const SDL_MessageBoxData d = {SDL_MESSAGEBOX_WARNING, fenetre, tr("Changer de pseudo"),
        tr("Votre pseudo est lié à votre profil : niveau, argent, tenues et statistiques.\n\n"
        "Avec un nouveau pseudo, vous repartez d'un profil neuf. L'ancienne progression reste attachée à l'ancien pseudo, "
        "qui reste réservé à ce PC.\n\nChanger de pseudo quand même ?"), 2, b, NULL};
    int choix = 0;
    return SDL_ShowMessageBox(&d, &choix) && choix == 1;
}
/* ---- Recuperer mon profil : les actions (fil principal) ---- */
static void imp_maj_vue(void) {
    EnterCriticalSection(&verrou);
    const char *s = imp.etat;
    const int fin = !strcmp(s, "fini") || !strcmp(s, "vide") || !strcmp(s, "echec") || !strcmp(s, "expire");
    imp_v = !strcmp(s, "attente") ? V_ATTENTE : !strcmp(s, "choix") ? V_CHOIX : (fin && !imp_form) ? V_RESULTAT : V_FORM;
    imp_vu_ok = imp.vu[0] != 0;
    LeaveCriticalSection(&verrou);
    imp_suivi = ecran == 3 || imp_v == V_ATTENTE || imp_v == V_CHOIX;
}
static void imp_ouvrir(void) { ecran = 3; imp_err[0] = 0; imp_suivi = 1; imp_maj_vue(); SetEvent(reveil); }
/* une demande a l'annuaire au nom de ce PC ; 1 si "ok" (l'etat est relu) ; sinon imp_err dit pourquoi */
static int imp_api(const char *chemin, const char *extra) {
    static char rep[8192];
    char p[64], c[96], corps[700];
    if (!inscrit) { snprintf(imp_err, sizeof imp_err, "%s", tr("Choisissez d'abord votre pseudo sur l'accueil.")); return 0; }
    enc(p, sizeof p, pseudo); enc(c, sizeof c, cle);
    snprintf(corps, sizeof corps, "pseudo=%s\ncle=%s\n%s", p, c, extra);
    if (!api(chemin, corps, rep, sizeof rep)) { snprintf(imp_err, sizeof imp_err, "%s", tr("Le serveur ne répond pas pour le moment.")); return 0; }
    const int ok = !strncmp(rep, "ok", 2);
    char code[24] = "";
    if (!ok) sscanf(rep, "erreur %23s", code);
    if (strchr(rep, '\n')) { EnterCriticalSection(&verrou); imp_lire(rep); LeaveCriticalSection(&verrou); }
    if (ok) { imp_err[0] = 0; return 1; }
    snprintf(imp_err, sizeof imp_err, "%s",
             !strcmp(code, "cle") ? tr("Votre pseudo n'est pas encore enregistré sur le serveur.") :
             !strcmp(code, "ferme") ? tr("La récupération de profil n'est pas encore ouverte.") :
             !strcmp(code, "pseudo") ? tr("Pseudo invalide : 3 à 16 lettres, chiffres, - ou _.") :
             !strcmp(code, "occupe") ? tr("Ce pseudo est déjà en cours de récupération. Réessayez dans 30 min.") :
             !strcmp(code, "trop") ? tr("Trop de demandes aujourd'hui : réessayez demain.") :
             !strcmp(code, "ip") ? tr("Votre adresse Internet n'est pas reconnue.") :
             (!strcmp(code, "etat") || !strcmp(code, "cible")) ? tr("Ce choix n'est plus possible : la demande a changé.") :
             (!strcmp(code, "import") || !strcmp(code, "serveur")) ? tr("Le serveur des profils ne répond pas pour le moment.") :
             tr("Le serveur a refusé la demande."));
    return 0;
}
static void imp_commencer(const char *ancien) {
    if (!imp_pseudo_ok(ancien)) { snprintf(imp_err, sizeof imp_err, "%s", tr("Écrivez votre pseudo exact (3 à 16 caractères).")); return; }
    if (!imp_pc && !imp_ps3) { snprintf(imp_err, sizeof imp_err, "%s", tr("Choisissez au moins ce PC ou votre PS3.")); return; }
    char a[64], extra[200];
    enc(a, sizeof a, ancien);
    snprintf(extra, sizeof extra, "ancien=%s\nserveur=%s\ncibles=%s%s%s\n", a, IMP_ID[imp_serveur], imp_pc ? "pc" : "",
             imp_pc && imp_ps3 ? "," : "", imp_ps3 ? "ps3" : "");
    if (imp_api("/import_demander", extra)) { imp_form = 0; imp_suivi = 1; SetEvent(reveil); }
}
static void imp_abandonner(void) {
    if (imp_v == V_CHOIX) {
        const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, tr("Retour")},
                                               {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, tr("Ne rien changer")}};
        const SDL_MessageBoxData d = {SDL_MESSAGEBOX_INFORMATION, fenetre, tr("Ne rien changer"),
            tr("Vos profils d'ici restent tels qu'ils sont, et le profil de l'ancien serveur n'est pas installé.\n\n"
            "Vous pourrez faire une nouvelle demande plus tard."), 2, b, NULL};
        int choix = 0;
        if (!SDL_ShowMessageBox(&d, &choix) || choix != 1) return;
    }
    imp_api("/import_abandonner", "");
    imp_form = 1;
}
/* ancien : 1 le profil de l'ancien serveur, 0 celui d'ici ; une confirmation, puis le choix au serveur */
static void imp_choisir(int ancien) {
    ImpEtat e;
    EnterCriticalSection(&verrou); e = imp; LeaveCriticalSection(&verrou);
    const int k = imp_a_choisir(&e);
    if (k < 0) return;
    const ImpChoix *c = &e.c[k];
    const ImpProfil *pa = &e.p[0], *pi = &e.p[!strcmp(c->cible, "pc") ? 1 : 2];
    const char *srv = imp_nom(e.serveur);
    char msg[700];
    if (ancien)
        snprintf(msg, sizeof msg, tr("Installer le profil de %s (%s, niveau %d) pour %s ?\n\nVotre profil actuel (%s, niveau %d) est "
                 "sauvegardé sur le serveur : un administrateur peut le remettre.%s"), srv, pa->pseudo, pa->niveau, imp_cible(c),
                 pi->pseudo, pi->niveau, strcmp(c->cible, "pc") ? tr("\n\nSur la PS3, quittez ensuite le multijoueur puis revenez-y.") : "");
    else
        snprintf(msg, sizeof msg, tr("Garder votre profil actuel (%s, niveau %d) pour %s ?\n\nLe profil de %s n'est pas installé."),
                 pi->pseudo, pi->niveau, imp_cible(c), srv);
    const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, tr("Annuler")},
                                           {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, ancien ? tr("Installer") : tr("Garder")}};
    const SDL_MessageBoxData d = {SDL_MESSAGEBOX_INFORMATION, fenetre, tr("Récupérer mon profil"), msg, 2, b, NULL};
    int choix = 0;
    if (!SDL_ShowMessageBox(&d, &choix) || choix != 1) return;
    char extra[80];
    snprintf(extra, sizeof extra, "cible=%s\nquel=%s\n", c->cible, ancien ? "ancien" : "ici");
    imp_api("/import_choisir", extra);
}
/* la reponse du VPS apres la connexion Discord (dans le fil principal) */
static void discord_traiter(void) {
    InterlockedExchange(&discord_etat, 0);
    char r[sizeof discord_res]; snprintf(r, sizeof r, "%s", discord_res);
    char *l = strchr(r, '\n');
    if (!l) return;
    char *f[5]; const int n = champs(l + 1, f, 5);
    if (n < 4) return;
    char *fin = strchr(f[3], '\n'); if (fin) *fin = 0;
    snprintf(discord_nom, sizeof discord_nom, "%s", f[3]);
    if (f[0][0] == 'P') {                                 /* ce compte Discord a deja un pseudo : on le reprend */
        snprintf(pseudo, sizeof pseudo, "%s", f[1]);
        char avant[sizeof cle]; snprintf(avant, sizeof avant, "%s", cle);
        snprintf(cle, sizeof cle, "%s", f[2]);
        cle_garder(avant);                                /* CODE-SECOURS : la cle d'avant de ce PC n'est plus perdue */
        SecureZeroMemory(avant, sizeof avant);
        inscrit = 1; inscription_erreur[0] = 0;
        if (ecran == 2 && etape != 1) { etape = 1; SecureZeroMemory(sec_code, sizeof sec_code); saisie_fin(); }   /* CODE-SECOURS : aussi depuis la reprise */
    } else if (f[0][0] == 'X') {                          /* pas encore de pseudo : l'inscription le liera */
        snprintf(discord_jeton, sizeof discord_jeton, "%s", f[2]);
    }
    ini_ecrire();
    SetEvent(reveil);
}
static void changer_dossier(void) {
    char ancien[512]; snprintf(ancien, sizeof ancien, "%s", jeu);
    if (!choisir_dossier(tr("Dossier du jeu (CUSA02320)"), jeu, sizeof jeu)) return;
    jeu_dans_sous_dossier();
    trouver_maj();
    if (charger()) {
        ini_ecrire(); free(fond.p); fond.p = NULL;
        if (jeu_chiffre_examiner()) dg_ouvrir(DG_CHIFFRE);   /* LANCEUR-DIAG : un dump encore chiffre, dit des le choix du dossier */
        return;
    }
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer",
        tr("Ce dossier ne contient pas le jeu (eboot.bin, sce_sys, u3data). Le dossier précédent est conservé."), fenetre);
    snprintf(jeu, sizeof jeu, "%s", ancien);
    trouver_maj();
    charger();
}
/* ---- MAJ-DOSSIER (23 nov. 2026) : choisir le dossier de la 1.02, et le demander quand elle manque ---- */
static int meme_dossier(const char *a, const char *b) {
    char x[600], y[600];
    snprintf(x, sizeof x, "%s", a); snprintf(y, sizeof y, "%s", b);
    for (char *s = x; *s; ++s) if (*s == '/') *s = '\\';
    for (char *s = y; *s; ++s) if (*s == '/') *s = '\\';
    size_t n = strlen(x); while (n && x[n - 1] == '\\') x[--n] = 0;
    n = strlen(y); while (n && y[n - 1] == '\\') y[--n] = 0;
    return x[0] && !_stricmp(x, y);
}
/* on a pris le dossier du dessus (D:\Nathan Drake PS4 Collection) : la 1.02 parmi ses sous-dossiers, une valable d'abord */
static int maj_sous_dossier(const char *d, char *out, size_t n) {
    char motif[700], s[900], r[900], why[sizeof maj_pb], ct[sizeof maj_court];
    snprintf(motif, sizeof motif, "%s\\*", d);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(motif, &f);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int meilleur = 0;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == '.') continue;
        snprintf(s, sizeof s, "%s\\%s", d, f.cFileName);
        if (meme_dossier(s, jeu) || !maj_racine(s, r, sizeof r) || strlen(r) >= n) continue;
        const int e = maj_examiner(r, 0, why, sizeof why, ct, sizeof ct);
        const int score = e == ME_OK ? 3 : e == ME_INCOMPLETE ? 2 : 0;   /* le jeu de base (ME_MAUVAISE) n'est pas pris */
        if (score > meilleur) { meilleur = score; snprintf(out, n, "%s", r); }
    } while (FindNextFileA(h, &f));
    FindClose(h);
    return meilleur > 0;
}
/* Reglages > Jeu > Mise a jour 1.02 : l'Explorateur, puis le controle du dossier (son code compris). Une 1.02 valable (ou
 * incomplete gardee par le joueur) devient maj=, la cle de RecompLauncher. Sinon la raison, et l'ancien choix reste. */
static volatile LONG mc_stop;
static void changer_maj(void) {
    char ch[512] = "", r[600] = "", why[sizeof maj_pb], ct[sizeof maj_court];
    if (maj[0]) snprintf(ch, sizeof ch, "%s", maj);
    else if (jeu[0]) { snprintf(ch, sizeof ch, "%s", jeu); char *s = strrchr(ch, '\\'); if (s) *s = 0; }   /* a cote du jeu */
    if (!choisir_dossier(tr("Dossier de la mise à jour 1.02 (CUSA02320-patch)"), ch, sizeof ch)) return;
    int e;
    if (meme_dossier(ch, jeu)) {                  /* le dossier du jeu : bon seulement s'il contient deja la 1.02 */
        if (jeu_a_la_102()) { maj_choisie[0] = 0; ini_ecrire(); trouver_maj(); return; }
        snprintf(why, sizeof why, "%s", tr("C'est le dossier du jeu. Choisissez celui de la mise à jour 1.02, à part (souvent CUSA02320-patch)."));
        e = ME_MAUVAISE;
    } else if (maj_racine(ch, r, sizeof r) || maj_sous_dossier(ch, r, sizeof r)) e = maj_examiner(r, 1, why, sizeof why, ct, sizeof ct);
    else e = maj_examiner(ch, 0, why, sizeof why, ct, sizeof ct);   /* pas d'eboot.bin : la raison seulement */
    if (e == ME_INCOMPLETE) {
        char msg[900];
        snprintf(msg, sizeof msg, tr("%s\n\nGarder ce dossier quand même ?"), why);
        const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, tr("Annuler")},
                                               {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, tr("Garder")}};
        const SDL_MessageBoxData d = {SDL_MESSAGEBOX_WARNING, fenetre, tr("Mise à jour 1.02"), msg, 2, b, NULL};
        int choix = 0;
        if (!SDL_ShowMessageBox(&d, &choix) || choix != 1) return;
    }
    if (e == ME_OK || e == ME_INCOMPLETE) {
        snprintf(maj_choisie, sizeof maj_choisie, "%s", r);
        ini_ecrire();
        trouver_maj();
        mc_stop = 1;                              /* MAJ-CHERCHE : une recherche en cours s'arrete */
        if (jeu_chiffre_examiner()) dg_ouvrir(DG_CHIFFRE);   /* LANCEUR-DIAG */
        return;
    }
    char msg[900];
    snprintf(msg, sizeof msg, tr("%s\n\nLe dossier précédent est conservé."), why);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer", msg, fenetre);
}
/* ---- MAJ-CHERCHE (24 nov. 2026) : trouver seul la 1.02 du joueur sur son PC ----
 * Elle manque, ou le dossier choisi ne va pas : un fil cherche une 1.02 valable (memes controles qu'au choix du dossier, code
 * d'origine compris), d'abord autour du jeu, puis sur tous les disques du PC, et le lanceur la choisit (maj=). Rien n'est
 * telecharge ni modifie. Jouer l'arrete. Sans resultat : la question d'avant (choisir le dossier), et pas de nouvelle
 * recherche toute seule avant 24 h pour le meme jeu (donnees\maj_cherche.txt) ; le bouton « Chercher sur ce PC » la relance. */
#define MC_PROFONDEUR 7
#define MC_TEMPS 45000u                          /* 45 s au plus */
static char mc_trouve[600], mc_reste[600];       /* une 1.02 valable ; sinon une incomplete ou modifiee, */
static char mc_reste_pb[sizeof maj_pb], mc_reste_court[sizeof maj_court];   /* et sa raison (trouver_maj ne lit pas le code) */
static volatile LONG mc_stop, mc_vus;
static LONG64 mc_total;                          /* dl_total d'avant (les donnees a prendre au 1er lancement), remis a la fin */
static int mc_a_faire, mc_question;              /* chercher des que le panneau est libre ; la question apres, sans resultat */
static Uint64 mc_debut;
static int mc_exclu(const char *n) {
    static const char *const E[] = {"Windows", "Windows.old", "$Recycle.Bin", "$WinREAgent", "System Volume Information", "Recovery", "ProgramData",
                                    "AppData", "node_modules", "WindowsApps", "PerfLogs", "MSOCache", "Config.Msi", "u1data", "u2data", "u3data",
                                    "maj102.tmp", "maj102.vieux"};      /* MAJ-DIFF : un passage coupe */
    for (size_t i = 0; i < sizeof E / sizeof E[0]; ++i) if (!_stricmp(n, E[i])) return 1;
    return n[0] == '.';
}
/* une archive lisible (PSAR) et, pour la CUSA02320, celle d'origine : la recherche ne choisit pas seule un dossier abime ou modifie */
static int mc_archive(const char *d, const char *f, const char *sha) {
    char p[900], h[65], m[4] = "";
    snprintf(p, sizeof p, "%s\\%s", d, f);
    FILE *g = fopen(p, "rb");
    if (!g) return 0;
    const int psar = fread(m, 1, 4, g) == 4 && !memcmp(m, "PSAR", 4);
    fclose(g);
    return psar && (!sha || (sha256_fichier(p, h) && !strcmp(h, sha)));
}
static int mc_fini(void) { return mc_trouve[0] || mc_stop || SDL_GetTicks() - mc_debut > MC_TEMPS; }
static void mc_dossier(const char *d, int reste) {
    if (mc_fini()) return;
    InterlockedIncrement(&mc_vus);
    if (existe(d, "eboot.bin")) {                /* un jeu ou une mise a jour : on ne descend pas plus bas */
        char ver[16], cat[16], why[sizeof maj_pb], ct[sizeof maj_court];
        if (!existe(d, "sce_sys\\param.sfo") || strlen(d) >= sizeof maj || meme_dossier(d, jeu)) return;
        sfo_valeur(d, "CATEGORY", cat, sizeof cat);
        sfo_valeur(d, "APP_VER", ver, sizeof ver);
        if (!strcmp(cat, "gd") || strcmp(ver, "01.02") || !existe(d, "big3-ps4_Shipping.elf")) return;
        int e = maj_examiner(d, 1, why, sizeof why, ct, sizeof ct);
        static const char *const A[] = {"u3data\\data.psarc", "u3data\\build\\main\\bin.psarc", "u3data\\build\\main\\core.psarc"};
        static const char *const AS[] = {"fee6e5e4e00807d2e01cd0b074373eb4357723c888ac3d9b3c0703ba732b1fad",
                                         "2c40ad5b3b6dabb5d8b9ea639be4d6748291c661aa3b35f646929d3b5bf8aa14",
                                         "d5a7201f5ffda9f3cab1d0f80c9bcdd1bcb9c4a7d4b66f83193916cd8cc6b501"};
        char tid[16]; sfo_valeur(d, "TITLE_ID", tid, sizeof tid);
        for (int k = 0; k < 3 && e == ME_OK; ++k)            /* maj_examiner ne connait que les tailles, et de la CUSA02320 seulement */
            if (taille_dans(d, A[k]) < 1 << 20 || !mc_archive(d, A[k], strcmp(tid, "CUSA02320") ? NULL : AS[k])) {
                e = ME_INCOMPLETE;
                snprintf(why, sizeof why, tr("La mise à jour 1.02 est incomplète : %d fichier(s) d'Uncharted 3 manquent ou n'ont pas la bonne "
                         "taille (par exemple %s). Extrayez-la à nouveau, en entier."), 1, A[k]);
                snprintf(ct, sizeof ct, tr("Incomplète : %d fichier(s) manquent."), 1);
            }
        if (e == ME_OK) snprintf(mc_trouve, sizeof mc_trouve, "%s", d);
        else if (e == ME_INCOMPLETE && !mc_reste[0]) {
            snprintf(mc_reste, sizeof mc_reste, "%s", d);
            snprintf(mc_reste_pb, sizeof mc_reste_pb, "%s", why); snprintf(mc_reste_court, sizeof mc_reste_court, "%s", ct);
        }
        return;
    }
    if (reste <= 0) return;
    char m[900];
    if (strlen(d) > 560) return;
    snprintf(m, sizeof m, "%s\\*", d);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileExA(m, FindExInfoBasic, &f, FindExSearchLimitToDirectories, NULL, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..") || mc_exclu(f.cFileName)) continue;
        char s[900];
        snprintf(s, sizeof s, "%s\\%s", d, f.cFileName);
        mc_dossier(s, reste - 1);
    } while (!mc_fini() && FindNextFileA(h, &f));
    FindClose(h);
}
static void mc_chercher(void) {
    char p[600];
    mc_trouve[0] = mc_reste[0] = 0; mc_vus = 0; mc_debut = SDL_GetTicks();
    snprintf(p, sizeof p, "%s", jeu);            /* autour du jeu : le dossier du dessus, puis celui d'encore au-dessus */
    for (int k = 0; k < 2 && !mc_fini(); ++k) {
        size_t n = strlen(p); while (n && (p[n - 1] == '\\' || p[n - 1] == '/')) p[--n] = 0;
        char *c = strrchr(p, '\\'); if (!c) c = strrchr(p, '/');
        if (!c || c == p || c[-1] == ':') break; /* la racine d'un disque : plus bas, avec les disques */
        *c = 0;
        mc_dossier(p, 3);
    }
    const DWORD disques = GetLogicalDrives();
    for (int prof = 3; prof <= MC_PROFONDEUR && !mc_fini(); prof += 4)   /* tous les disques pres de la racine, puis a fond */
        for (int i = 0; i < 26 && !mc_fini(); ++i) {
            char r[8]; snprintf(r, sizeof r, "%c:\\", 'A' + i);
            if (!(disques & 1u << i)) continue;
            const UINT t = GetDriveTypeA(r);
            if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE) continue;
            r[2] = 0;
            mc_dossier(r, prof);
        }
}
static DWORD WINAPI mc_fil(LPVOID x) {
    (void)x;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);      /* un lecteur vide : pas de fenetre de Windows */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    mc_chercher();
    dl_etat = 2;
    return 0;
}
static int mc_demarrer(void) {
    if (dl_etat != 0) return 0;
    mc_stop = 0; mc_total = dl_total; dl_quoi = 3; dl_total = 0; dl_fait = 0; dl_msg[0] = 0;
    dl_etat = 1;
    HANDLE h = CreateThread(NULL, 0, mc_fil, NULL, 0, NULL);
    if (h) { CloseHandle(h); return 1; }
    dl_etat = 0; dl_quoi = 0;
    return 0;
}
static void mc_note(char *p, size_t n) { snprintf(p, n, "%sdonnees\\maj_cherche.txt", base_dir); }
static int mc_recente(void) {                    /* deja cherchee sans resultat il y a moins de 24 h, pour ce jeu */
    char p[700], l[700]; long long t = 0;
    mc_note(p, sizeof p);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    const int ok = fgets(l, sizeof l, f) && (l[strcspn(l, "\r\n")] = 0, !strcmp(l, jeu)) && fscanf(f, "%lld", &t) == 1;
    fclose(f);
    const long long m = (long long)time(NULL);
    return ok && m >= t && m - t < 86400;
}
static int maj_demander(int au_jeu);
static int m102_a_faire, mc_apres;
static void mc_finir(void) {                     /* la recherche est finie (fil principal) */
    char p[700];
    if (maj_etat == ME_OK || maj_etat == ME_DANS_JEU) { mc_question = mc_apres = 0; return; }   /* le joueur l'a choisie entre-temps */
    mc_note(p, sizeof p);
    if (mc_trouve[0]) {
        DeleteFileA(p);
        snprintf(maj_choisie, sizeof maj_choisie, "%s", mc_trouve);
        snprintf(maj_trouvee, sizeof maj_trouvee, "%s", mc_trouve);
        ini_ecrire();
        trouver_maj();
        char msg[900];
        snprintf(msg, sizeof msg, tr("La mise à jour 1.02 a été trouvée sur ce PC et choisie :\n\n%s"), mc_trouve);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Uncharted Multiplayer", msg, fenetre);
    } else if (mc_stop) mc_question = 0;         /* arretee par Jouer : la question vient avec Jouer */
    else {
        char d[700]; snprintf(d, sizeof d, "%sdonnees", base_dir); CreateDirectoryA(d, NULL);
        FILE *f = fopen(p, "w");
        if (f) { fprintf(f, "%s\n%lld\n", jeu, (long long)time(NULL)); fclose(f); }
        if (maj_etat == ME_ABSENTE && mc_reste[0]) {    /* une 1.02 qui ne va pas : sa raison est dite (rien n'est ecrit dans l'ini) */
            snprintf(maj, sizeof maj, "%s", mc_reste);
            maj_etat = ME_INCOMPLETE;
            snprintf(maj_pb, sizeof maj_pb, "%s", mc_reste_pb); snprintf(maj_court, sizeof maj_court, "%s", mc_reste_court);
        }
        if (mc_question) { mc_question = 0; maj_demander(0); }
    }
}
/* ---- MAJ-DIFF (24 nov. 2026) : refaire la 1.02 depuis le jeu du joueur ----
 * Des joueurs ont le jeu sans pouvoir prendre la 1.02, ou un dossier que d'autres portages ont modifie. Le VPS garde un fichier
 * de differences (8 Mo, faire_diff102.py) : il ne contient aucun fichier du jeu et ne sert a rien sans le jeu de base du joueur.
 * L'auteur donne l'acces joueur par joueur (outil de gestion, onglet « Mise a jour 1.02 ») apres l'avoir verifie avec lui. Au
 * joueur autorise, le lanceur prend les differences (annuaire, /maj102, avec sa cle), verifie chaque fichier de son jeu par son
 * empreinte, refait les 23 fichiers (empreinte verifiee), les range dans donnees\maj102 et choisit ce dossier (maj=). Le dossier
 * du jeu n'est que lu. Sans accord, la question d'avant, avec « Demander la 1.02 ». */
#define M102_MAX (64 << 20)
enum { M102_INCONNU, M102_AUTORISE, M102_AUCUNE, M102_ATTENTE, M102_REFUSE };
static volatile LONG m102_etat;                  /* ce que dit l'annuaire ; M102_INCONNU : pas de reponse, pas inscrit, indisponible */
static char m102_pb[400];                        /* pourquoi la 1.02 n'a pas pu etre refaite */
static int m102_durable;                         /* ... et ca ne changera pas tout seul (pas une panne de disque, d'antivirus ou de reseau) */
static char m102_fautif[1000];                   /* le fichier du jeu en cause, "" sinon */
static volatile LONG m102_fait;                  /* 1 : refaite par le dernier passage */
static int m102_a_faire;
static int m102_lire(const char *rep, long long *taille, char sha[65]) {
    static const struct { const char *n; int e; } E[] = {{"autorise", M102_AUTORISE}, {"aucune", M102_AUCUNE}, {"attente", M102_ATTENTE},
                                                         {"refuse", M102_REFUSE}};
    char n[32] = "", h[65] = ""; long long t = 0;
    if (strncmp(rep, "ok", 2)) return M102_INCONNU;
    const char *l = strstr(rep, "\nE\t");
    if (!l || sscanf(l + 3, "%31[a-z]\t%lld\t%64[0-9a-f-]", n, &t, h) != 3) return M102_INCONNU;
    *taille = t; snprintf(sha, 65, "%s", h);
    for (size_t i = 0; i < sizeof E / sizeof E[0]; ++i) if (!strcmp(n, E[i].n)) return E[i].e;
    return M102_INCONNU;
}
static void m102_corps(char *o, size_t n) {
    char p[64], c[260];
    EnterCriticalSection(&verrou);
    enc(p, sizeof p, pseudo); enc(c, sizeof c, cle);
    LeaveCriticalSection(&verrou);
    char id[16] = ""; sfo_valeur(jeu, "TITLE_ID", id, sizeof id);
    for (char *q = id; *q; ++q) if (!isalnum((unsigned char)*q)) { *q = 0; break; }
    snprintf(o, n, "pseudo=%s\ncle=%s\ntitre=%s\n", p, c, id);
}
/* POST sur l'annuaire, la reponse dans un fichier (api() ne rend que du texte court) */
static int m102_prendre(const char *dest, long long taille) {
    wchar_t hote[96]; char corps[400];
    m102_corps(corps, sizeof corps);
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, hote, 96);
    HINTERNET s = WinHttpOpen(L"UnchartedMultiplayer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 5000, 5000, 10000, 20000);
    HINTERNET c = WinHttpConnect(s, hote, ANNUAIRE_PORT, 0);
    HINTERNET q = c ? WinHttpOpenRequest(c, L"POST", L"/maj102", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    const DWORD n = (DWORD)strlen(corps);
    int ok = 0;
    if (q && WinHttpSendRequest(q, L"Content-Type: text/plain; charset=utf-8\r\n", (DWORD)-1L, corps, n, n, 0) && WinHttpReceiveResponse(q, NULL)) {
        DWORD code = 0, l = sizeof code;
        WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &l, WINHTTP_NO_HEADER_INDEX);
        if (code == 403) ok = -1;                /* trop d'envois aujourd'hui, ou l'acces vient d'etre retire */
        FILE *f = code == 200 ? fopen(dest, "wb") : NULL;
        if (f) {
            char *buf = (char *)malloc(1 << 16);
            long long pris = 0; DWORD lu = 0;
            ok = buf != NULL;
            while (ok && WinHttpReadData(q, buf, 1 << 16, &lu) && lu) {
                pris += lu;
                if (pris > taille || fwrite(buf, 1, lu, f) != lu) ok = 0;
                InterlockedAdd64(&dl_fait, lu);
            }
            free(buf);
            if (fclose(f) || pris != taille) ok = 0;
        }
    }
    if (q) WinHttpCloseHandle(q);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
static int m102_sha(const u8 *p, size_t n, u8 o[32]) {
    BCRYPT_ALG_HANDLE a; BCRYPT_HASH_HANDLE h = NULL;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0)) return 0;
    const int ok = !BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) && !BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0) && !BCryptFinishHash(h, o, 32, 0);
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(a, 0);
    return ok;
}
/* les segments en clair d'un programme (SELF ou ELF) : PT_LOAD et PT_SCE_RELRO, dans l'ordre, comme faire_diff102.py ; malloc */
static u8 *m102_segments(const u8 *d, size_t z, size_t *n) {
    size_t base = 0; u32 nseg = 0;
    const int self = z >= 128 && !memcmp(d, "\x4f\x15\x3d\x1d", 4);
    *n = 0;
    if (self) { nseg = d[24] | d[25] << 8; base = 32 + (size_t)nseg * 32; }
    if (base + 64 > z || memcmp(d + base, "\x7f" "ELF\x02\x01", 6) || (d[base + 0x36] | d[base + 0x37] << 8) != 56) return NULL;
    const u32 nph = d[base + 0x38] | d[base + 0x39] << 8;
    const u64 ph0 = base + le64(d + base + 0x20);
    if (!nph || nph > 64 || ph0 > z || ph0 + (u64)nph * 56 > z) return NULL;
    u8 *o = (u8 *)malloc(z);
    size_t k = 0;
    for (u32 i = 0; o && i < nph; ++i) {
        const u8 *ph = d + ph0 + (size_t)i * 56;
        const u32 t = le32(ph);
        const u64 fs = le64(ph + 32);
        u64 off = le64(ph + 8);
        if ((t != 1 && t != 0x61000010) || !fs) continue;
        if (self) {
            int vu = 0;
            for (u32 j = 0; j < nseg && !vu; ++j) {
                const u8 *e = d + 32 + (size_t)j * 32;
                const u64 fl = le64(e);
                if ((fl & 0x800) && !(fl & 10) && ((u32)(fl >> 20) & 4095) == i && le64(e + 16) == fs && le64(e + 24) == fs) { off = le64(e + 8); vu = 1; }
            }
            if (!vu) { free(o); return NULL; }
        }
        if (off > z || fs > z - off || fs > z - k) { free(o); return NULL; }
        memcpy(o + k, d + off, (size_t)fs);
        k += (size_t)fs;
    }
    *n = k;
    return o;
}
static int m102_ecrire(const char *dest, const char *rel, const u8 *p, size_t n) {
    char f[1000];
    snprintf(f, sizeof f, "%s\\%s", dest, rel);
    for (char *q = f + strlen(dest) + 1; *q; ++q) if (*q == '\\') { *q = 0; CreateDirectoryA(f, NULL); *q = '\\'; }
    FILE *h = fopen(f, "wb");
    if (!h) return 0;
    const int ok = fwrite(p, 1, n, h) == n;
    return !fclose(h) && ok;
}
/* le param.sfo du jeu devient celui de la mise a jour : CATEGORY gp, APP_VER 01.02 ; la region (TITLE_ID, CONTENT_ID) reste */
static int m102_sfo(u8 *s, size_t z) {
    int vu = 0;
    if (z < 20 || memcmp(s, "\0PSF", 4)) return 0;
    const u32 kt = le32(s + 8), dt = le32(s + 12), ne = le32(s + 16);
    for (u32 i = 0; i < ne && 20 + 16 * (size_t)i + 16 <= z; ++i) {
        const u8 *e = s + 20 + 16 * (size_t)i;
        const u32 ko = e[0] | e[1] << 8, mx = le32(e + 8), d0 = le32(e + 12);
        if ((size_t)kt + ko >= z || !memchr(s + kt + ko, 0, z - kt - ko) || (size_t)dt + d0 + mx > z) continue;
        const char *k = (const char *)s + kt + ko;
        if (!strcmp(k, "CATEGORY") && mx >= 3) { memcpy(s + dt + d0, "gp", 3); vu |= 1; }
        if (!strcmp(k, "APP_VER") && mx >= 6) { memcpy(s + dt + d0, "01.02", 6); vu |= 2; }
    }
    return vu == 3;
}
/* u : le fichier de differences ; base : le jeu du joueur ; dest : un dossier neuf. 1, ou 0 et m102_pb. */
static int m102_refaire(const u8 *u, size_t uz, const char *base, const char *dest) {
    size_t at = 8;
    m102_pb[0] = 0; m102_durable = 1; m102_fautif[0] = 0;
    if (uz < 8 || memcmp(u, "U3D1", 4) || le32(u + 4) > 64) { snprintf(m102_pb, sizeof m102_pb, "%s", tr("Le fichier reçu n'est pas lisible.")); return 0; }
    const u32 n = le32(u + 4);
    struct { char f[300]; u8 mode, ss[32], ds[32]; u64 sz, dz, pz, po; } *E = calloc(n ? n : 1, sizeof *E);
    int ok = E != NULL && n > 0;
    char laisses[1200] = "";                     /* les fichiers facultatifs laisses de cote */
    u64 total = 0;
    for (u32 i = 0; ok && i < n; ++i) {
        const u32 l = at + 2 <= uz ? (u32)(u[at] | u[at + 1] << 8) : 9999;
        if (l == 0 || l >= sizeof E[i].f || at + 2 + l + 1 + 8 + 32 + 8 + 32 + 8 > uz) { ok = 0; break; }
        memcpy(E[i].f, u + at + 2, l); at += 2 + l;
        for (char *q = E[i].f; *q; ++q) if (*q == '/') *q = '\\';
        if (strstr(E[i].f, "..") || strchr(E[i].f, ':') || E[i].f[0] == '\\') { ok = 0; break; }
        E[i].mode = u[at]; E[i].sz = le64(u + at + 1); memcpy(E[i].ss, u + at + 9, 32);
        E[i].dz = le64(u + at + 41); memcpy(E[i].ds, u + at + 49, 32); E[i].pz = le64(u + at + 81);
        at += 89;
        if (E[i].dz > 512ull << 20 || E[i].sz > 512ull << 20) ok = 0;
        total += E[i].dz;
    }
    for (u32 i = 0; ok && i < n; ++i) {
        if (E[i].pz > uz - at) { ok = 0; break; }
        E[i].po = at; at += (size_t)E[i].pz;
    }
    if (!ok) snprintf(m102_pb, sizeof m102_pb, "%s", tr("Le fichier reçu n'est pas lisible."));
    dl_fait = 0; dl_total = (LONG64)total;
    for (u32 i = 0; ok && i < n; ++i) {
        char p[1000]; size_t z = 0; u8 h[32];
        snprintf(p, sizeof p, "%s\\%s", base, E[i].f);
        u8 *a = file_read(p, &z);
        const int genre = E[i].mode & 15;
        if (genre == 2) {                        /* param.sfo */
            if (!a || !m102_sfo(a, z)) { snprintf(m102_pb, sizeof m102_pb, tr("La 1.02 n'a pas pu être refaite (%s)."), E[i].f); ok = 0; }
            else if (!m102_ecrire(dest, E[i].f, a, z)) { snprintf(m102_pb, sizeof m102_pb, "%s", tr("La 1.02 n'a pas pu être écrite sur le disque (place disque : 450 Mo).")); ok = 0; }
            if (!ok) m102_durable = 0;
            free(a);
            if (!ok) break;
            continue;
        }
        if (a && genre == 1) { size_t k; u8 *b = m102_segments(a, z, &k); free(a); a = b; z = k; }
        const int autre = !a || z != E[i].sz || !m102_sha(a, z, h) || memcmp(h, E[i].ss, 32);
        if (autre && (E[i].mode & 0x30)) {       /* autre region ou modifie, mais le multijoueur s'en passe */
            const size_t k = strlen(laisses);
            snprintf(laisses + k, sizeof laisses - k, "%s\n", E[i].f);
            free(a); a = NULL;
            if (E[i].mode & 0x20) {              /* eboot.bin : celui du joueur, tel quel */
                a = file_read(p, &z);
                if (!a || !m102_ecrire(dest, E[i].f, a, z)) {
                    m102_durable = 0;
                    snprintf(m102_pb, sizeof m102_pb, tr("La 1.02 n'a pas pu être refaite (%s)."), E[i].f); ok = 0;
                }
            }
            free(a);
            dl_fait += (LONG64)E[i].dz;
            if (!ok) break;
            continue;
        }
        if (autre) {
            snprintf(m102_fautif, sizeof m102_fautif, "%s", p);
            snprintf(m102_pb, sizeof m102_pb, tr("Un fichier de votre jeu (%s) n'est pas celui d'origine : modifié, incomplet, ou d'une autre version que "
                     "la 1.00."), E[i].f);
            free(a); ok = 0; break;
        }
        u8 *o = (u8 *)malloc((size_t)E[i].dz + 1);
        ZSTD_DCtx *x = ZSTD_createDCtx();
        size_t r = 0;
        if (o && x) {
            ZSTD_DCtx_setParameter(x, ZSTD_d_windowLogMax, 29);
            ZSTD_DCtx_refPrefix(x, a, z);
            r = ZSTD_decompressDCtx(x, o, (size_t)E[i].dz, u + E[i].po, (size_t)E[i].pz);
        }
        ZSTD_freeDCtx(x);
        if (!o || ZSTD_isError(r) || r != E[i].dz || !m102_sha(o, r, h) || memcmp(h, E[i].ds, 32)) {
            snprintf(m102_pb, sizeof m102_pb, tr("La 1.02 n'a pas pu être refaite (%s)."), E[i].f); ok = 0;
        } else if (!m102_ecrire(dest, E[i].f, o, r)) {
            m102_durable = 0;
            snprintf(m102_pb, sizeof m102_pb, "%s", tr("La 1.02 n'a pas pu être écrite sur le disque (place disque : 450 Mo).")); ok = 0;
        }
        free(o); free(a);
        dl_fait += (LONG64)E[i].dz;
    }
    free(E);
    if (ok && !m102_ecrire(dest, "maj102.txt", (const u8 *)laisses, strlen(laisses))) {    /* la marque d'une 1.02 refaite */
        ok = m102_durable = 0;
        snprintf(m102_pb, sizeof m102_pb, "%s", tr("La 1.02 n'a pas pu être écrite sur le disque (place disque : 450 Mo)."));
    }
    return ok;
}
/* ce qui differe dans le jeu du joueur (nom, taille, debut d'empreinte), pour l'auteur : une region ou un outil qu'on ne connait
 * pas. Rien du contenu, rien de personnel. */
static void m102_rapport(const u8 *u, size_t uz, const char *base) {
    char t[1500] = "", id[16] = "", ver[16] = "";
    static char corps[6000], rep[300], x[4600];
    if (uz < 8 || le32(u + 4) > 64) return;
    sfo_valeur(base, "TITLE_ID", id, sizeof id); sfo_valeur(base, "APP_VER", ver, sizeof ver);
    snprintf(t, sizeof t, "%s %s", id[0] ? id : "?", ver[0] ? ver : "?");
    size_t at = 8;
    for (u32 i = 0; i < le32(u + 4); ++i) {
        const u32 l = at + 2 <= uz ? (u32)(u[at] | u[at + 1] << 8) : 9999;
        char f[300], p[1000]; size_t z = 0; u8 h[32] = {0};
        if (l == 0 || l >= sizeof f || at + 2 + l + 89 > uz) break;
        memcpy(f, u + at + 2, l); f[l] = 0; at += 2 + l;
        const u8 mode = u[at] & 15; const u64 sz = le64(u + at + 1); const u8 *ss = u + at + 9;
        at += 89;
        if (mode == 2) continue;
        snprintf(p, sizeof p, "%s\\%s", base, f);
        u8 *a = file_read(p, &z);
        if (a && mode == 1) { size_t k; u8 *b = m102_segments(a, z, &k); free(a); a = b; z = k; }
        const size_t k = strlen(t);
        if (!a) snprintf(t + k, sizeof t - k, "; %s absent", f);
        else if (!m102_sha(a, z, h) || z != sz || memcmp(h, ss, 32))
            snprintf(t + k, sizeof t - k, "; %s %llu %02x%02x%02x%02x", f, (unsigned long long)z, h[0], h[1], h[2], h[3]);
        free(a);
    }
    m102_corps(corps, 400);
    enc(x, sizeof x, t);
    const size_t k = strlen(corps);
    snprintf(corps + k, sizeof corps - k, "texte=%s\n", x);
    api("/maj102_rapport", corps, rep, sizeof rep);
}
/* date et taille d'un fichier : change si le joueur le remplace (0 : pas de fichier) */
static Uint64 m102_signature(const char *f) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!f[0] || !GetFileAttributesExA(f, GetFileExInfoStandard, &a)) return 0;
    return ((Uint64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) ^ ((Uint64)a.nFileSizeLow << 20) ^ a.nFileSizeHigh;
}
/* tmp -> d, en attendant 5 s qu'un antivirus lache les fichiers ; l'ancienne 1.02 refaite n'est effacee qu'apres */
static int m102_placer(const char *tmp, const char *d) {
    char vieux[740];
    snprintf(vieux, sizeof vieux, "%s.vieux", d);
    effacer_arbre(vieux);
    const int avait = GetFileAttributesA(d) != INVALID_FILE_ATTRIBUTES;
    int ote = !avait;
    for (int i = 0; i < 20 && !ote; ++i) { ote = MoveFileA(d, vieux) != 0; if (!ote) Sleep(250); }
    if (!ote) return 0;
    for (int i = 0; i < 20; ++i) {
        if (MoveFileA(tmp, d)) { effacer_arbre(vieux); return 1; }
        Sleep(250);
    }
    if (avait) MoveFileA(vieux, d);
    return 0;
}
/* prend les differences et refait la 1.02 dans donnees\maj102 ; seulement si l'annuaire dit « autorise » */
static void m102_passer(void) {
    char corps[400], rep[600], d[700], tmp[720], u3d[720], sha[65] = "", lu[65] = "";
    long long taille = 0;
    m102_fait = 0; m102_pb[0] = 0;
    m102_corps(corps, sizeof corps);
    m102_etat = api("/maj102_etat", corps, rep, sizeof rep) ? m102_lire(rep, &taille, sha) : M102_INCONNU;
    if (m102_etat != M102_AUTORISE || taille <= 8 || taille > M102_MAX) return;
    snprintf(d, sizeof d, "%sdonnees", base_dir); CreateDirectoryA(d, NULL);
    snprintf(d, sizeof d, "%sdonnees\\maj102", base_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", d);
    snprintf(u3d, sizeof u3d, "%s.u3d", d);
    dl_fait = 0; dl_total = taille;
    size_t n = 0; u8 *u = NULL;
    /* le meme fichier de differences vient d'echouer avec ce jeu : pas 8 Mo de plus avant 10 min */
    static char rate[600], rate_pb[sizeof m102_pb], rate_f[1000]; static Uint64 rate_t, rate_s;
    char cle_rate[600]; snprintf(cle_rate, sizeof cle_rate, "%s %s", sha, jeu);
    if (rate[0] && !strcmp(rate, cle_rate) && SDL_GetTicks() - rate_t < 600000 && m102_signature(rate_f) == rate_s) { snprintf(m102_pb, sizeof m102_pb, "%s", rate_pb); return; }
    rate[0] = 0;
    const int pris = m102_prendre(u3d, taille);
    if (pris < 0) snprintf(m102_pb, sizeof m102_pb, "%s", tr("Trop d'essais aujourd'hui pour la 1.02 : réessayez demain."));
    else if (!pris || !sha256_fichier(u3d, lu) || strcmp(lu, sha) || !(u = file_read(u3d, &n)))
        snprintf(m102_pb, sizeof m102_pb, "%s", tr("Le téléchargement n'est pas arrivé en entier. Réessayez."));
    else {
        effacer_arbre(tmp); CreateDirectoryA(tmp, NULL);
        if (m102_refaire(u, n, jeu, tmp)) {
            char why[sizeof maj_pb], ct[sizeof maj_court];
            if (maj_examiner(tmp, 1, why, sizeof why, ct, sizeof ct) != ME_OK) snprintf(m102_pb, sizeof m102_pb, "%s", why);
            else {
                if (m102_placer(tmp, d)) m102_fait = 1;
                else m102_durable = 0, snprintf(m102_pb, sizeof m102_pb, "%s", tr("La 1.02 refaite n'a pas pu être mise en place (un antivirus l'examine peut-être). Réessayez."));
            }
        }
        if (!m102_fait) {
            effacer_arbre(tmp);
            m102_rapport(u, n, jeu);
            if (m102_durable) {
                snprintf(rate, sizeof rate, "%s", cle_rate); snprintf(rate_pb, sizeof rate_pb, "%s", m102_pb); rate_t = SDL_GetTicks();
                snprintf(rate_f, sizeof rate_f, "%s", m102_fautif); rate_s = m102_signature(rate_f);
            }
        }
    }
    free(u);
    DeleteFileA(u3d);
}
static DWORD WINAPI m102_fil(LPVOID x) { (void)x; m102_passer(); dl_etat = 2; return 0; }
static int m102_demarrer(void) {
    if (dl_etat != 0 || !inscrit || !jeu[0] || jeu_ouvert()) return 0;
    mc_total = dl_total; dl_quoi = 4; dl_total = 0; dl_fait = 0; dl_msg[0] = 0;
    dl_etat = 1;
    HANDLE h = CreateThread(NULL, 0, m102_fil, NULL, 0, NULL);
    if (h) { CloseHandle(h); return 1; }
    dl_etat = 0; dl_quoi = 0;
    return 0;
}
static int maj_demander(int au_jeu);
static void m102_finir(int suite) {              /* fin du passage (fil principal) ; suite : Jouer continue tout seul */
    if (maj_etat == ME_OK || maj_etat == ME_DANS_JEU) { mc_question = mc_apres = 0; return; }   /* le joueur l'a choisie entre-temps */
    if (m102_fait) {
        char p[700];
        mc_note(p, sizeof p); DeleteFileA(p);
        snprintf(maj_choisie, sizeof maj_choisie, "%sdonnees\\maj102", base_dir);
        ini_ecrire();
        trouver_maj();
        mc_question = 0;
        if (!suite) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Uncharted Multiplayer",
                        tr("La mise à jour 1.02 a été préparée à partir de votre jeu. Vous pouvez jouer."), fenetre);
    } else if (mc_apres && !suite) { mc_apres = 0; mc_a_faire = 1; }      /* pas d'acces : chercher sur ce PC */
    else if (mc_question && !suite) { mc_question = 0; maj_demander(0); }
}
static void m102_demander(void) {                /* le joueur demande l'acces ; l'auteur verifie avec lui, puis decide */
    const SDL_MessageBoxButtonData b[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, tr("Annuler")},
                                           {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, tr("Je confirme et je demande")}};
    const SDL_MessageBoxData d = {SDL_MESSAGEBOX_INFORMATION, fenetre, tr("Mise à jour 1.02"),
        tr("Le lanceur peut préparer la 1.02 à partir de VOTRE jeu, si l'équipe vous y autorise.\n\n"
        "En envoyant cette demande, vous confirmez posséder une copie légale d'Uncharted: The Nathan Drake Collection.\n\n"
        "L'équipe vous contactera en privé sur Discord pour vérifier."), 2, b, NULL};
    int choix = 0;
    if (!SDL_ShowMessageBox(&d, &choix) || choix != 1) return;
    char corps[400], rep[600], sha[65]; long long t = 0;
    m102_corps(corps, sizeof corps);
    const int e = api("/maj102_demander", corps, rep, sizeof rep) ? m102_lire(rep, &t, sha) : M102_INCONNU;
    if (e != M102_INCONNU) m102_etat = e;
    if (e == M102_AUTORISE) { m102_a_faire = 1; mc_question = 1; mc_apres = 0; return; }   /* on prepare tout de suite ; un echec repose la question, avec sa raison */
    SDL_ShowSimpleMessageBox(e == M102_INCONNU ? SDL_MESSAGEBOX_WARNING : SDL_MESSAGEBOX_INFORMATION, "Uncharted Multiplayer",
        e == M102_REFUSE ? tr("L'équipe n'a pas accepté votre demande de la 1.02.")
        : e == M102_ATTENTE ? tr("Demande envoyée. Quand l'équipe l'aura acceptée, cliquez sur Jouer : le lanceur fera le reste.")
        : tr("La demande n'a pas pu être envoyée. Réessayez plus tard."), fenetre);
}
/* La 1.02 manque ou ne va pas : on le dit, avec la raison, et on propose de choisir son dossier. au_jeu : avant de lancer
 * (Annuler, Choisir le dossier, et Jouer quand meme si elle n'est qu'incomplete) ; sinon a l'ouverture du lanceur (Plus
 * tard, Choisir le dossier). 1 : on peut lancer. */
static int maj_demander(int au_jeu) {
    while (maj_etat != ME_OK && maj_etat != ME_DANS_JEU) {
        char msg[1200];
        snprintf(msg, sizeof msg, tr("%s\n\nLe multijoueur a besoin de la mise à jour 1.02 d'Uncharted: The Nathan Drake Collection, "
                 "extraite de son PKG (souvent un dossier nommé CUSA02320-patch). Sans elle, le jeu s'arrête au démarrage.\n\n"
                 "Elle peut être n'importe où : choisissez son dossier."),
                 maj_etat == ME_ABSENTE ? tr("La mise à jour 1.02 est introuvable.") : maj_pb);
        {   /* MAJ-DIFF : ou en est la demande, ou pourquoi la 1.02 n'a pas pu etre refaite */
            const char *plus = m102_pb[0] ? m102_pb : m102_etat == M102_ATTENTE ? tr("Votre demande de la 1.02 est en attente : l'équipe doit la vérifier avec vous.")
                             : m102_etat == M102_REFUSE ? tr("L'équipe n'a pas accepté votre demande de la 1.02.") : NULL;
            const size_t k = strlen(msg);
            if (plus) snprintf(msg + k, sizeof msg - k, "\n\n%s", plus);
        }
        SDL_MessageBoxButtonData b[5];
        int nb = 0;
        b[nb++] = (SDL_MessageBoxButtonData){SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, au_jeu ? tr("Annuler") : tr("Plus tard")};
        if (au_jeu && maj_etat == ME_INCOMPLETE) b[nb++] = (SDL_MessageBoxButtonData){0, 2, tr("Jouer quand même")};
        if (fenetre) b[nb++] = (SDL_MessageBoxButtonData){0, 3, tr("Chercher sur ce PC")};      /* MAJ-CHERCHE */
        if (fenetre && m102_etat == M102_AUCUNE) b[nb++] = (SDL_MessageBoxButtonData){0, 4, tr("Demander la 1.02")};   /* MAJ-DIFF */
        b[nb++] = (SDL_MessageBoxButtonData){SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, tr("Choisir le dossier")};
        const SDL_MessageBoxData d = {SDL_MESSAGEBOX_WARNING, fenetre, tr("Mise à jour 1.02"), msg, nb, b, NULL};
        int choix = 0;
        if (!SDL_ShowMessageBox(&d, &choix) || choix == 0) return 0;
        if (choix == 2) return 1;
        if (choix == 3) { mc_a_faire = 1; mc_question = 1; m102_a_faire = mc_apres = 0; return 0; }
        if (choix == 4) { m102_demander(); return 0; }
        changer_maj();
    }
    return 1;
}
/* la zone sous la souris, d'apres sa position sur le bureau (meme au-dessus d'une zone qui deplace la fenetre) */
static int souris_zone(SDL_Window *w, int lw, int lh, int (*zone_de)(int, int)) {
    float gx = 0, gy = 0; int wx = 0, wy = 0, ww = 0, wh = 0;
    SDL_GetGlobalMouseState(&gx, &gy);
    SDL_GetWindowPosition(w, &wx, &wy); SDL_GetWindowSize(w, &ww, &wh);
    const float lx = gx - wx, ly = gy - wy;
    if (ww <= 0 || wh <= 0 || lx < 0 || ly < 0 || lx >= ww || ly >= wh) return -1;
    return zone_de((int)(lx * lw / ww), (int)(ly * lh / wh));
}
static void coins_arrondis(SDL_Window *win) {
#ifdef _WIN32
    HWND h = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    if (!h) return;
    DWORD pref = 3;                                       /* DWMWCP_ROUNDSMALL (Windows 11) */
    if (FAILED(DwmSetWindowAttribute(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof pref))) {
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(win, &ww, &wh);
        SetWindowRgn(h, CreateRoundRectRgn(0, 0, ww + 1, wh + 1, 14, 14), TRUE);
    }
#endif
}
/* MAJ-ANNONCE : une version annoncee pour la 1re fois : le titre de la fenetre, et la barre des taches clignote */
static void maj_signaler(SDL_Window *w) {
    static char vue[64];
    char v[64];
    maj_dispo_lire(v, sizeof v);
    if (!strcmp(v, vue)) return;
    snprintf(vue, sizeof vue, "%s", v);
    SDL_SetWindowTitle(w, v[0] ? tr("Uncharted Multiplayer - mise à jour disponible") : "Uncharted Multiplayer");
    if (v[0]) SDL_FlashWindow(w, SDL_FLASH_UNTIL_FOCUSED);
}
/* un clic sur la zone i de l'ecran courant */
static char *community_input(void) {
    return community_focus == CO_USER ? community_user : community_password;
}

static int community_credential(const char *value) {
    return value && strlen(value) == 43 &&
        strspn(value, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == 43;
}

static int community_host_valid(const char *host) {
    IN_ADDR address;
    return host && InetPtonA(AF_INET, host, &address) == 1 &&
           (!strcmp(host, "127.0.0.1") || !strncmp(host, "25.", 3));
}

static void community_set_host(const char *host) {
    char address[16];
    snprintf(address, sizeof address, "%s", host);
    snprintf(serveur, sizeof serveur, "%s", address);
    snprintf(relais, sizeof relais, "%s:7305", address);
    SetEnvironmentVariableA("U3_COMMUNITY_HOST", address);
    SetEnvironmentVariableA("U3_COMMUNITY_SESSION", NULL);
}

static void community_credential_target(wchar_t target[80]) {
    wchar_t host[32];
    MultiByteToWideChar(CP_UTF8, 0, serveur, -1, host, 32);
    swprintf(target, 80, L"ComunidadObesa/password/%ls", host);
}

static void community_load_password(void) {
    wchar_t target[80];
    community_credential_target(target);
    PCREDENTIALW entry;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &entry)) return;
    if (entry->UserName && entry->CredentialBlobSize && entry->CredentialBlobSize < sizeof community_password &&
        WideCharToMultiByte(CP_UTF8, 0, entry->UserName, -1, community_user, sizeof community_user, NULL, NULL)) {
        memcpy(community_password, entry->CredentialBlob, entry->CredentialBlobSize);
        community_password[entry->CredentialBlobSize] = 0;
        community_remember = 1;
    }
    if (entry->CredentialBlob) SecureZeroMemory(entry->CredentialBlob, entry->CredentialBlobSize);
    CredFree(entry);
}

static void community_commit_host(void) {
    if (!community_host_valid(community_host_input)) {
        snprintf(community_host_error, sizeof community_host_error, "Ingresá una IPv4 de Hamachi válida.");
        return;
    }
    if (strcmp(serveur, community_host_input)) {
        community_set_host(community_host_input);
        SecureZeroMemory(community_session, sizeof community_session);
        SecureZeroMemory(community_password, sizeof community_password);
        community_user[0] = community_error[0] = pseudo[0] = 0;
        community_focus = community_remember = 0;
        community_load_password();
        serveur_test();
    }
    community_host_error[0] = 0;
    saisie_fin();
}

static void community_host_append(const char *text) {
    size_t length = strlen(community_host_input);
    for (; *text && length < sizeof community_host_input - 1; ++text)
        if ((*text >= '0' && *text <= '9') || *text == '.') community_host_input[length++] = *text;
    community_host_input[length] = 0;
    community_host_error[0] = 0;
}

static void community_save_password(void) {
    wchar_t target[80], user[17];
    community_credential_target(target);
    if (!community_remember) {
        CredDeleteW(target, CRED_TYPE_GENERIC, 0);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, community_user, -1, user, 17);
    CREDENTIALW entry = {0};
    entry.Type = CRED_TYPE_GENERIC;
    entry.TargetName = target;
    entry.UserName = user;
    entry.CredentialBlobSize = (DWORD)strlen(community_password);
    entry.CredentialBlob = (BYTE *)community_password;
    entry.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!CredWriteW(&entry, 0)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Comunidad Obesa",
            "Windows no pudo recordar la contraseña.", fenetre);
    }
}

static void community_append(const char *text) {
    char *out = community_input();
    const size_t limit = community_focus == CO_USER ? 16 : 96;
    size_t length = strlen(out);
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        const size_t bytes = *p < 0x80 ? 1 : *p >= 0xf0 ? 4 : *p >= 0xe0 ? 3 : 2;
        if (strlen((const char *)p) < bytes || length + bytes > limit) break;
        if (community_focus == CO_PASSWORD ? *p >= 0x20 : bytes == 1 && car_pseudo(*p)) {
            memcpy(out + length, p, bytes);
            length += bytes;
        }
        p += bytes;
    }
    out[length] = 0;
}

static void community_submit(int create) {
    if (!community_user[0] || strlen(community_password) < 8) {
        snprintf(community_error, sizeof community_error, "Revisá el usuario y la contraseña (mínimo 8 caracteres).");
        return;
    }
    char body[400], hex[193], response[96];
    size_t length = strlen(community_password);
    for (size_t i = 0; i < length; ++i) snprintf(hex + 2*i, 3, "%02x", (unsigned char)community_password[i]);
    snprintf(body, sizeof body, "pseudo=%s\npassword=%s\n", community_user, hex);
    DWORD status = community_api(create ? L"/cuenta/registro" : L"/cuenta/login", body, response, sizeof response);
    SecureZeroMemory(body, sizeof body);
    SecureZeroMemory(hex, sizeof hex);
    if (status == 200 && !strncmp(response, "ok\nsession=", 11)) {
        response[strcspn(response + 11, "\n") + 11] = 0;
        if (community_credential(response + 11)) {
            community_save_password();
            SecureZeroMemory(community_password, sizeof community_password);
            memcpy(community_session, response + 11, sizeof community_session);
            snprintf(pseudo, sizeof pseudo, "%s", community_user);
            community_error[0] = 0;
            community_focus = 0;
            en_ligne = 1;
            SDL_StopTextInput(fenetre);
            ini_ecrire();
            ecran = 0;
            SecureZeroMemory(response, sizeof response);
            return;
        }
    }
    SecureZeroMemory(community_password, sizeof community_password);
    SecureZeroMemory(response, sizeof response);
    snprintf(community_error, sizeof community_error, "%s", status == 409 ? "Ese usuario ya existe." :
        status == 401 ? "Usuario o credencial incorrectos." : status == 429 ? "Demasiados intentos. Esperá un minuto." :
        status == 400 ? "Revisá los datos de la cuenta." : "No se pudo conectar con el servidor de cuentas.");
}

static void clic(int i, int *fin, int *jouer_apres_dl) {
    if (i == FERMER) { *fin = fermer_pendant_jeu(); return; }   /* PRESENCE-GARDE : pendant la partie, reduit */
    if (community_ui && ecran == COMMUNITY_ACCOUNT_PAGE) {
        switch (i) {
        case CO_USER: case CO_PASSWORD:
            community_focus = i;
            SDL_StartTextInput(fenetre);
            break;
        case CO_LOGIN: case CO_CREATE: community_submit(i == CO_CREATE); break;
        case CO_REMEMBER: community_remember ^= 1; break;
        case CO_BACK:
            SDL_StopTextInput(fenetre);
            community_focus = 0;
            SecureZeroMemory(community_password, sizeof community_password);
            ecran = 0;
            break;
        }
        return;
    }
    if (ecran == 0) {
        if (community_ui && (i == S_PSEUDO || i == 2)) { ecran = COMMUNITY_ACCOUNT_PAGE; return; }
        if (community_ui && i == 0) { ini_ecrire(); jouer(fin, jouer_apres_dl); return; }
        if (community_ui && (i == 1 || i == 2 || i == S_AMIS || i == S_MAJ)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Comunidad Obesa",
                "Tus amigos se gestionan desde Play Online.", fenetre);
            return;
        }
        if (page_amis && i >= F_ONGLET0) { f_clic(i); return; }   /* la page Amis */
        if (i == 0) {                                     /* Jouer : ce qui manque d'abord */
            clic_maj = clic_m102 = 0;
            if (dg_bloque()) { }                          /* LANCEUR-DIAG : avant de telecharger quoi que ce soit */
            else if (dl_etat == 3 && dl_quoi) { maj_demarrer(); *jouer_apres_dl = 0; }   /* la mise a jour avait echoue : on reessaie */
            else if (!pseudo_valide(pseudo)) assistant_ouvrir();
            else if (pseudo_refuse()) { }                 /* 12 nov. : pseudo refuse par l'annuaire */
            else if (dl_etat == 1 && dl_quoi == 3) { mc_stop = 1; *jouer_apres_dl = 1; }   /* MAJ-CHERCHE : Jouer arrete la recherche */
            else if (dl_etat == 1 && dl_quoi == 4) { clic_m102 = 1; *jouer_apres_dl = 1; }  /* MAJ-DIFF : Jouer des que c'est pret */
            else if (dl_etat == 1 && dl_quoi == 1 && dl_total <= 0) { clic_maj = 1; maj_avant_jeu = 1; }   /* MAJ-REVOIR : des la fin de la recherche */
            else if (dl_etat == 4) {                      /* une version prete : posee des que le jeu est ferme */
                if (jeu_ouvert()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Uncharted Multiplayer",
                                      tr("Fermez le jeu pour installer la mise à jour."), fenetre);
            }
            else if (dl_etat == 2) { if (dl_quoi == 4) clic_m102 = 1; *jouer_apres_dl = 1; }   /* un travail vient de finir : sa fin d'abord, Jouer ensuite */
            else if (dl_etat == 1) { }
            else if (!donnees_ok) { ini_ecrire(); telechargement_demarrer(); *jouer_apres_dl = 1; }
            else { ini_ecrire(); jouer(fin, jouer_apres_dl); }
        } else if (i == S_MAJ) {                          /* MAJ-ANNONCE : installer la version annoncee, puis se relancer */
            if (jeu_suivi || jeu_ouvert())
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Uncharted Multiplayer",
                    tr("Fermez le jeu pour installer la mise à jour."), fenetre);
            else if (dl_etat == 0) { f_fermer(); maj_demarrer(); }
        } else if (i == 1) { if (page_amis) f_fermer(); else f_ouvrir(dem_recues > 0 ? T_DEMANDES : T_AMIS); }
        else if (i == 2) { f_fermer(); imp_ouvrir(); }
        else if (i == 3) { f_fermer(); ecran = 1; onglet = 0; }
        else if (i == 4) *fin = 1;
        else if (i == S_PSEUDO && (!pseudo_valide(pseudo) || (!inscrit && inscription_erreur[0]))) assistant_ouvrir();
        else if (i == S_AMIS) f_ouvrir(dem_recues > 0 ? T_DEMANDES : T_AMIS);
        else if (i == S_PSEUDO) { f_fermer(); ecran = 1; onglet = 0; }
        return;
    }
    if (ecran == 1) {
        if (i == RETOUR) { saisie_fin(); community_host_error[0] = 0; ecran = 0; return; }
        if (i >= ONGLET0 && i < ONGLET0 + option_tab_count()) { saisie_fin(); community_host_error[0] = 0; onglet = i - ONGLET0; return; }
        if (i < 0 || i >= option_count(onglet)) return;
        const int o = option_id(onglet,i);
        if (o == O_SERVER_IP) {
            if (saisie == COMMUNITY_HOST_EDIT) community_commit_host();
            else if (jeu_suivi || jeu_ouvert())
                snprintf(community_host_error, sizeof community_host_error, "Cerrá el juego para cambiar de servidor.");
            else {
                community_host_input[0] = community_host_error[0] = 0;
                saisie_debut(COMMUNITY_HOST_EDIT);
            }
            return;
        }
        if (community_ui && (o == O_PSEUDO || o == O_DISCORD || o == O_SECOURS)) {
            ecran = COMMUNITY_ACCOUNT_PAGE;
            return;
        }
        if (o == O_PSEUDO) {
            if (inscrit && saisie != 1) {                 /* lie au profil : confirmation, puis l'assistant */
                if (!confirmer_changement_pseudo()) return;
                inscrit = 0;
                assistant_ouvrir();
                return;
            }
            saisie_debut(1); return;
        }
        saisie_fin();
        if (o == O_DISCORD) discord_demarrer();
        else if (o == O_SECOURS) sec_ouvrir(0);                                  /* CODE-SECOURS */
        else if (o == O_DOSSIER) changer_dossier();
        else if (o == O_MAJ) changer_maj();                                      /* MAJ-DOSSIER */
        else {
            if (o == O_LANGUE) {                 /* 15 nov. : le fond (logo, credit) se redessine seul dans la nouvelle langue ; MAJ-DOSSIER : la raison aussi */
                voix = (voix_k() + 1) % N_VOIX; langue = voix ? 1 : 0;   /* VOIX-LANGUES : francais, anglais, puis les 8 autres */
                trouver_maj();
                if (dl_etat != 1) donnees_ok = donnees_pretes();      /* le pack de la nouvelle langue manque : Jouer le prend */
            }
            else if (o == O_AFF) plein ^= 1;
            else if (o == O_RESOL) resol = (res_eff() + 1) % (res_max() + 1);   /* RESOL : la suivante qui tient dans l'ecran */
            else if (o == O_FRIENDS) tous_friends ^= 1;                          /* ENLIGNE */
            else if (o == O_FLOU) flou ^= 1;                                     /* SANS-FLOU */
            else if (o == O_THEME) theme ^= 1;                                   /* APPARENCE */
            else if (o == O_ARENA5) community_arena5 ^= 1;
            else if (o == O_ADVENTURE4) community_adventure4 ^= 1;
            ini_ecrire();
        }
        return;
    }
    if (ecran == 3) {                                      /* Recuperer mon profil */
        if (i == I_RETOUR) { saisie_fin(); ecran = 0; }
        else if (i == I_SERVEUR) { saisie_fin(); imp_serveur ^= 1; }
        else if (i == I_CHAMP) saisie_debut(3);
        else if (i == I_PC) { saisie_fin(); imp_pc ^= 1; }
        else if (i == I_PS3) { saisie_fin(); imp_ps3 ^= 1; }
        else if (i == I_OK && imp_v == V_FORM) { saisie_fin(); imp_commencer(imp_ancien); }
        else if (i == I_OK) { ecran = 0; imp_form = 1; imp_err[0] = 0; }          /* Termine */
        else if (i == I_NOUVELLE) { imp_form = 1; imp_err[0] = 0; }
        else if (i == I_ANNULER) imp_abandonner();
        else if (i == I_CARTE0 || i == I_CARTE1) imp_choisir(i == I_CARTE0);
        else if (i == I_UTILISER) {
            char v[20];
            EnterCriticalSection(&verrou); snprintf(v, sizeof v, "%s", imp.vu); LeaveCriticalSection(&verrou);
            if (v[0]) { snprintf(imp_ancien, sizeof imp_ancien, "%s", v); imp_commencer(v); }
        }
        imp_maj_vue();
        return;
    }
    if (ecran == 5) { dg_clic(i, fin); return; }           /* LANCEUR-DIAG */
    if (ecran == 4) {                                      /* CODE-SECOURS : le code de ce PC */
        if (i == C_COPIER) sec_copier();
        else if (i == C_OK) {                              /* d'ou l'on vient : l'assistant (etape des amis), l'accueil, les reglages */
            sec_copie = 0;
            if (sec_retour == 1) ecran = 2; else if (sec_retour) ecran = 0; else { ecran = 1; onglet = 0; }
        }
        return;
    }
    if (i == A_CHAMP) saisie_debut(1);                    /* assistant */
    else if (i == A_DISCORD) discord_demarrer();
    else if (i == A_SUIVANT) assistant_suivant();
    else if (i == A_PASSER) { saisie_fin(); ecran = 0; }
    else if (i == A_DEJA) sec_reprise_ouvrir();           /* CODE-SECOURS : reprendre son pseudo */
    else if (i == R_PSEUDO) saisie_debut(1);
    else if (i == R_CODE) saisie_debut(6);
    else if (i == R_COLLER) sec_coller();
    else if (i == R_RETOUR) sec_reprise_fermer();
}
/* ---- MANETTE (23 nov. 2026, nouveau lanceur) : tout le lanceur a la manette, et au clavier ------------------------------
 * La croix directionnelle (ou le stick gauche, ou les fleches) va de la zone active a la zone cliquable la plus proche
 * dans cette direction. Les zones sont relevees sur l'ecran courant par item_at, tous les 6 points : aucun ecran n'a de
 * liste a tenir a jour. Croix (Entree) : comme un clic. Rond (Echap) : retour. L1 / R1 : l'onglet d'avant, d'apres.
 * Options : Jouer. Pendant la partie la manette est au jeu : le lanceur la lache (manettes_suivre) et n'ecoute rien. */
typedef struct { int id, x0, y0, x1, y1; } Zone;
static int zones_relever(Zone *z, int max) {
    int n = 0;
    for (int y = 3; y < SH; y += 6) for (int x = 3; x < SW; x += 6) {
        const int id = item_at(x, y);
        if (id < 0 || id == FERMER) continue;
        if (id >= F_LIGNE0 && (id - F_LIGNE0) % 4 == 0) continue;      /* le corps d'une ligne : ses boutons seulement */
        int k = 0;
        while (k < n && z[k].id != id) ++k;
        if (k == n) {
            if (n >= max) continue;
            z[n].id = id; z[n].x0 = z[n].x1 = x; z[n].y0 = z[n].y1 = y; ++n;
        } else {
            if (x < z[k].x0) z[k].x0 = x;
            if (x > z[k].x1) z[k].x1 = x;
            if (y > z[k].y1) z[k].y1 = y;
        }
    }
    return n;
}
/* la zone ou va (dx, dy) depuis sur ; sans zone active (ou disparue) : la premiere de la page ouverte, sinon du menu */
static int nav_aller(int sur, int dx, int dy) {
    static Zone z[128];
    const int n = zones_relever(z, 128);
    int k = 0;
    while (k < n && z[k].id != sur) ++k;
    if (k == n || (!dx && !dy)) {
        if (k < n) return sur;
        int m = -1;
        for (int i = 0; i < n; ++i) {
            const int dans = ecran == 0 && page_amis ? z[i].id >= F_ONGLET0 : 1;
            if (!dans) continue;
            if (m < 0 || z[i].y0 < z[m].y0 - 8 || (z[i].y0 < z[m].y0 + 8 && z[i].x0 < z[m].x0)) m = i;
        }
        return m < 0 ? (n ? z[0].id : -1) : z[m].id;
    }
    /* la page Amis ouverte : le menu et la page ont chacun leurs zones ; droite passe du menu a la page, gauche en sort */
    const int deux = ecran == 0 && page_amis, page_k = sur >= F_ONGLET0;
    if (deux && !page_k && dx > 0) return f_conv ? F_MSG : F_ONGLET0 + f_onglet;
    const float cx = (z[k].x0 + z[k].x1) / 2.f, cy = (z[k].y0 + z[k].y1) / 2.f;
    int m = -1;
    float mieux = 0;
    for (int i = 0; i < n; ++i) {
        if (i == k || (deux && (z[i].id >= F_ONGLET0) != page_k)) continue;
        /* vers un element large (une ligne du menu, un champ) : son point le plus proche sur l'axe de travers */
        float px = (z[i].x0 + z[i].x1) / 2.f, py = (z[i].y0 + z[i].y1) / 2.f;
        if (dy) px = cx < z[i].x0 ? z[i].x0 : cx > z[i].x1 ? z[i].x1 : cx;
        if (dx) py = cy < z[i].y0 ? z[i].y0 : cy > z[i].y1 ? z[i].y1 : cy;
        const float vx = px - cx, vy = py - cy;
        const float le_long = vx * dx + vy * dy, travers = fabsf(vx * dy) + fabsf(vy * dx);
        if (le_long < 4 || (dx && travers > 10)) continue;    /* gauche et droite : dans la meme rangee seulement */
        const float note = le_long + 3 * travers;
        if (m < 0 || note < mieux) { m = i; mieux = note; }
    }
    if (m < 0 && deux && page_k && dx < 0) return 1;         /* a gauche de la page : la ligne Amis du menu */
    return m < 0 ? sur : z[m].id;
}
enum { M_HAUT, M_BAS, M_GAUCHE, M_DROITE, M_OK, M_RETOUR, M_L1, M_R1, M_START };
static void manette_action(int quoi, int *sur, int *fin, int *jouer_apres_dl) {
    if (jeu_suivi) return;                                 /* le jeu tourne : la manette est pour lui */
    nav_manette = 1;
    switch (quoi) {
    case M_HAUT: case M_BAS: case M_GAUCHE: case M_DROITE: {
        const int dx = quoi == M_GAUCHE ? -1 : quoi == M_DROITE ? 1 : 0, dy = quoi == M_HAUT ? -1 : quoi == M_BAS ? 1 : 0;
        if (saisie) { if (!dy) break; saisie_fin(); }     /* on ecrit : haut ou bas sort du champ */
        /* la liste d'amis defile quand on en sort par le haut ou par le bas */
        if (ecran == 0 && page_amis && !f_conv && dy && *sur >= F_LIGNE0) {
            const int k = (*sur - F_LIGNE0) / 4;
            if (dy > 0 && k == f_rangs() - 1 && f_defile + f_rangs() < f_vue_n) { ++f_defile; break; }
            if (dy < 0 && k == 0 && f_defile > 0) { --f_defile; break; }
        }
        *sur = nav_aller(*sur, dx, dy);
        break;
    }
    case M_OK:
        if (*sur < 0) { *sur = nav_aller(-1, 0, 0); break; }
        {
            const int avant = page_amis;
            clic(*sur, fin, jouer_apres_dl);
            if (!avant && page_amis && ecran == 0) *sur = F_ONGLET0 + f_onglet;   /* la page s'ouvre : on y entre */
        }
        break;
    case M_RETOUR:
        if (saisie) saisie_fin();
        else if (ecran == 0 && page_amis) { if (f_conv) f_clic(F_RETOUR); else { f_fermer(); *sur = 1; } }
        else if (ecran == 1) clic(RETOUR, fin, jouer_apres_dl);
        else if (ecran == 3) clic(I_RETOUR, fin, jouer_apres_dl);
        else if (ecran == 4) { if (sec_retour != 1) clic(C_OK, fin, jouer_apres_dl); }   /* CODE-SECOURS ; dans l'assistant : Continuer seulement */
        else if (ecran == 5) { if (dg_quoi >= DG_CHIFFRE) clic(D_OK, fin, jouer_apres_dl); }   /* LANCEUR-DIAG : Rond ne quitte jamais le lanceur */
        else if (ecran == 2 && etape == 2) clic(R_RETOUR, fin, jouer_apres_dl);
        break;
    case M_L1: case M_R1: {
        const int d = quoi == M_R1 ? 1 : -1;
        if (ecran == 0 && page_amis && !f_conv) { f_clic(F_ONGLET0 + (f_onglet + d + F_N_ONGLETS) % F_N_ONGLETS); *sur = F_ONGLET0 + f_onglet; }
        else if (ecran == 1) {
            const int tabs = option_tab_count();
            clic(ONGLET0 + (onglet + d + tabs) % tabs, fin, jouer_apres_dl);
        }
        break;
    }
    case M_START:
        if (ecran == 0 && !saisie) clic(0, fin, jouer_apres_dl);
        break;
    default: break;
    }
    *sur = nav_aller(*sur, 0, 0);                          /* l'ecran a pu changer : une zone qui existe */
}
/* les manettes ouvertes par le lanceur (SDL n'envoie leurs touches qu'ouvertes) ; lachees pendant la partie */
static SDL_Gamepad *pads[4];
static int pads_ouverts;
static void manettes_fermer(void) {
    for (int i = 0; i < 4; ++i) if (pads[i]) { SDL_CloseGamepad(pads[i]); pads[i] = NULL; }
    pads_ouverts = 0;
}
static void manettes_ouvrir(void) {
    manettes_fermer();
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n && i < 4; ++i) pads[i] = SDL_OpenGamepad(ids[i]);
    SDL_free(ids);
    pads_ouverts = 1;
}
static void manettes_suivre(void) {
    if (jeu_suivi && pads_ouverts) manettes_fermer();
    else if (!jeu_suivi && !pads_ouverts) manettes_ouvrir();
}
/* ---- MANETTE : fin ---- */
/* 1er lancement : le jeu a cote du lanceur (dans son dossier, son dossier parent, ou un de leurs sous-dossiers) */
static int jeu_valide(const char *d) { return existe(d, "eboot.bin") && existe(d, "sce_sys\\param.sfo") && existe(d, "u3data"); }
static int nom_de_maj(const char *n) {
    char bas[MAX_PATH]; size_t i = 0;
    for (; n[i] && i < sizeof bas - 1; ++i) bas[i] = (char)tolower((unsigned char)n[i]);
    bas[i] = 0;
    return strstr(bas, "patch") || strstr(bas, "update");
}
static int detecter_jeu(void) {
    char racine[2][600];
    snprintf(racine[0], sizeof racine[0], "%s", base_dir);
    size_t l = strlen(racine[0]); while (l && (racine[0][l - 1] == '\\' || racine[0][l - 1] == '/')) racine[0][--l] = 0;
    snprintf(racine[1], sizeof racine[1], "%s", racine[0]);
    char *cut = strrchr(racine[1], '\\'); if (cut) *cut = 0; else racine[1][0] = 0;
    int meilleur = 0;
    char trouve[600] = "";
    for (int r = 0; r < 2; ++r) {
        if (!racine[r][0]) continue;
        char motif[700]; snprintf(motif, sizeof motif, "%s\\*", racine[r]);
        WIN32_FIND_DATAA f;
        HANDLE h = FindFirstFileA(motif, &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == '.' || nom_de_maj(f.cFileName)) continue;
            char d[900]; snprintf(d, sizeof d, "%s\\%s", racine[r], f.cFileName);
            if (!jeu_valide(d)) continue;
            char bas[MAX_PATH]; size_t i = 0;
            for (; f.cFileName[i] && i < sizeof bas - 1; ++i) bas[i] = (char)tolower((unsigned char)f.cFileName[i]);
            bas[i] = 0;
            const int score = 1 + (strstr(bas, "cusa02320") != NULL);
            if (score > meilleur) { meilleur = score; snprintf(trouve, sizeof trouve, "%s", d); }
        } while (FindNextFileA(h, &f));
        FindClose(h);
    }
    if (!meilleur) return 0;
    snprintf(jeu, sizeof jeu, "%s", trouve);
    return 1;
}
static void ecrire_rgba(const char *dossier, const char *nom, const Img *e) {
    char p[700]; snprintf(p, sizeof p, "%s/%s.rgba", dossier, nom);
    FILE *f = fopen(p, "wb"); if (f) { fwrite(e->p, 4, (size_t)e->w * e->h, f); fclose(f); }
}
/* --capture : des exemples pour la page Amis (sans reseau) */
static void exemple_joueurs(void) {
    static const struct { const char *p; char e, rel; int vu, nl; } X[] = {
        {"Daina2511", 'j', 'a', 0, 2}, {"Larajo2511", 'l', 'a', 20, 0}, {"Sasi_PC2", 'h', 'a', 7200, 0}, {"Drake_Fan", 'h', 'a', 90000, 0},
        {"Elena-K", 'h', 'r', 7200, 0}, {"Sully_77", 'h', 's', 3600, 0},
        {"Nate_Fan", 'j', 'e', 0, 0}, {"Chloe-F", 'l', 'e', 30, 0}, {"Cutter_UK", 'j', 'e', 0, 0}};
    jl_n = 0;
    for (size_t i = 0; i < sizeof X / sizeof X[0]; ++i) {
        memset(&jl[jl_n], 0, sizeof jl[jl_n]);
        snprintf(jl[jl_n].pseudo, 17, "%s", X[i].p); jl[jl_n].etat = X[i].e; jl[jl_n].rel = X[i].rel; jl[jl_n].vu = X[i].vu; jl[jl_n].non_lus = X[i].nl; ++jl_n;
    }
    /* PRESENCE : Daina2511 en partie dans un groupe de 3 ; Nate_Fan dans le salon ; Cutter_UK en recherche, groupe de 2 */
    memset(jl[0].pres, '0', 0xc0); jl[0].pres[0xc0] = 0;
    jl[0].pres[9] = '2'; jl[0].pres[11] = '3'; jl[0].pres[17] = '1';             /* +4 = 2, +5 = 3, +8 = 1 */
    snprintf(jl[6].pres, sizeof jl[6].pres, "%s", jl[0].pres); jl[6].pres[9] = '0'; jl[6].pres[11] = '1';
    snprintf(jl[8].pres, sizeof jl[8].pres, "%s", jl[0].pres); jl[8].pres[9] = '1'; jl[8].pres[11] = '2';
    dem_recues = 1; amis_en_ligne = 2; annuaire_ok = 1; annuaire_v2 = 1; repris_srv = 1;
    snprintf(amis, sizeof amis, "Daina2511,Larajo2511,Sasi_PC2,Drake_Fan");
    static const char *R[] = {"Cutter_UK", "Nate_Fan", "Talbot_x", "Sully_77"};
    renc_n = 0;
    for (size_t i = 0; i < sizeof R / sizeof R[0]; ++i) snprintf(renc[renc_n++], 17, "%s", R[i]);
    static const struct { const char *p; char e; int vu; } C[] = {{"Sasi_PC2", 'h', 7200}, {"Salim-D", 'l', 40}, {"Sam_Drake", 'h', 400000}};
    trouves_n = 0;
    for (size_t i = 0; i < sizeof C / sizeof C[0]; ++i) {
        memset(&trouves[trouves_n], 0, sizeof trouves[0]);
        snprintf(trouves[trouves_n].pseudo, 17, "%s", C[i].p); trouves[trouves_n].etat = C[i].e; trouves[trouves_n].vu = C[i].vu; ++trouves_n;
    }
    snprintf(cherche, sizeof cherche, "sa"); snprintf(cherche_fait, sizeof cherche_fait, "sa");
    static const struct { int age; const char *de, *t; } M[] = {
        {3600, "Daina2511", "Salut ! On fait une partie ce soir ?"}, {3500, "Sasi_Slk", "Oui, vers 21 h. Je lance le salon et je t'invite."},
        {120, "Daina2511", "Parfait, à tout à l'heure. Je ramène Larajo2511 si elle est dispo."}};
    fil_n = 0;
    for (size_t i = 0; i < sizeof M / sizeof M[0]; ++i) {
        fil[fil_n].id = (int)i; fil[fil_n].age = M[i].age; snprintf(fil[fil_n].de, 17, "%s", M[i].de);
        snprintf(fil[fil_n].texte, sizeof fil[0].texte, "%s", M[i].t); ++fil_n;
    }
    snprintf(fil_avec, sizeof fil_avec, "Daina2511");
}

/* --essai-diag : ce que dem_echec a conclu, et le rapport masque dans <sortie>.rapport (l'envoi attendu : 3 essais au plus) */
static void essai_diag_ecrire(FILE *f, const char *sortie) {
    char pr[900];
    for (int i = 0; i < 700 && diag_envoi == 1; ++i) Sleep(100);
    fprintf(f, "raison %s\ndetail %s\necran %d\nquoi %d\nenvoi %ld\nlignes %d\n", DR_NOM[dem_raison], dem_detail, ecran, dg_quoi,
            (long)diag_envoi, dem_nl);
    for (int i = 0; i < dem_nl; ++i) fprintf(f, "ligne %s\n", dem_lignes[i]);
    snprintf(pr, sizeof pr, "%s.rapport", sortie);
    FILE *r = fopen(pr, "wb");
    if (r) { if (dem_copie) fputs(dem_copie, r); fclose(r); }
}
static void community_read_version(void) {
    char path[700], version[32];
    snprintf(path, sizeof path, "%scommunity-version.txt", base_dir);
    FILE *file = fopen(path, "r");
    if (!file) return;
    const int read = fgets(version, sizeof version, file) != NULL;
    fclose(file);
    if (!read) return;
    const size_t digits = strspn(version, "0123456789");
    if (digits && digits <= 20 && version[0] != '0' &&
        version[digits + strspn(version + digits, "\r\n")] == '\0')
        snprintf(community_footer, sizeof community_footer, "Comunidad Obesa v%.*s", (int)digits, version);
}

static int community_update_at_start(SDL_Renderer *renderer, SDL_Texture *texture, Img *frame) {
    char python[700], script[700], command[1500];
    snprintf(python, sizeof python, "%smoteur\\python\\python.exe", base_dir);
    snprintf(script, sizeof script, "%scommunity_update.py", base_dir);
    if (GetFileAttributesA(script) == INVALID_FILE_ATTRIBUTES || jeu_ouvert()) return 0;
    STARTUPINFOA startup = {0};
    PROCESS_INFORMATION process = {0};
    startup.cb = sizeof startup;
    snprintf(command, sizeof command, "\"%s\" -I -B \"%s\"", python, script);
    if (!CreateProcessA(python, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, base_dir, &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    community_update_view = CO_UPDATE_CHECKING;
    const Uint64 started = SDL_GetTicks();
    int closing = 0, hover = -1;
    DWORD status = 0, wait;
    for (;;) {
        dessiner(frame, hover);
        SDL_UpdateTexture(texture, NULL, frame->p, frame->w * 4);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);
        wait = WaitForSingleObject(process.hProcess, 0);
        if (wait != WAIT_TIMEOUT || closing || SDL_GetTicks() - started >= 90000) break;
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, 33)) {
            do {
                SDL_ConvertEventToRenderCoordinates(renderer, &event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                    (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT &&
                     item_at((int)event.button.x, (int)event.button.y) == FERMER)) closing = 1;
                if (event.type == SDL_EVENT_MOUSE_MOTION)
                    hover = item_at((int)event.motion.x, (int)event.motion.y);
            } while (!closing && SDL_PollEvent(&event));
        }
    }
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &status);
    else if (wait == WAIT_TIMEOUT) {
        TerminateProcess(process.hProcess, ERROR_CANCELLED);
        WaitForSingleObject(process.hProcess, 1000);
    }
    CloseHandle(process.hProcess);
    community_update_view = CO_UPDATE_NONE;
    if (closing) return 1;
    if (status != 42) return 0;
    snprintf(command, sizeof command, "\"%s\" -I -B \"%s\" --apply %lu", python, script, (unsigned long)GetCurrentProcessId());
    if (!CreateProcessA(python, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, base_dir, &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    community_update_view = CO_UPDATE_INSTALLING;
    dessiner(frame, -1);
    SDL_UpdateTexture(texture, NULL, frame->p, frame->w * 4);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
    return 1;
}

int main(int argc, char **argv) {
    const char *base = SDL_GetBasePath();
    snprintf(ini_path, sizeof ini_path, "%su3_lanceur.ini", base ? base : "");
    snprintf(base_dir, sizeof base_dir, "%s", base ? base : "");
    InitializeCriticalSection(&verrou);
    InitializeCriticalSection(&maj_verrou);                 /* MAJ-ANNONCE */
    reveil = CreateEventA(NULL, FALSE, FALSE, NULL);
    langue = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? 0 : 1;   /* 15 nov. 2026 : sans langue= dans l'ini */
    ini_lire();
    /* Comunidad Obesa branch. The selector supplies only a short-lived session.
     * Keep the upstream Play/settings code, but never run its account or update workers. */
    const int skip_update = argc == 2 && !strcmp(argv[1], "--community-no-update");
    if (argc == 1 || skip_update || (argc == 3 && (!strcmp(argv[1], "--community-play") || !strcmp(argv[1], "--community-check") ||
                      !strcmp(argv[1], "--community-ui")))) {
        const int direct = argc == 1 || skip_update;
        const int check = !direct && !strcmp(argv[1], "--community-check");
        community_ui = !check; /* Older selectors use --community-play. Open the same window. */
        if (!direct && (strlen(argv[2]) > 16 || !argv[2][0] ||
            strspn(argv[2], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != strlen(argv[2]))) return 2;
        const char *session = direct ? NULL : getenv("U3_COMMUNITY_SESSION");
        if ((!direct && !check && !community_credential(session)) || !base || !jeu[0]) return 2;
        if (!direct) snprintf(pseudo, sizeof pseudo, "%s", argv[2]);
        snprintf(community_user, sizeof community_user, "%.16s", pseudo);
        if (session) snprintf(community_session, sizeof community_session, "%s", session);
        const char *arena = getenv("U3LATAM_ARENA4");
        if (arena && (!strcmp(arena, "1") || !strcmp(arena, "0"))) community_arena4 = arena[0] == '1';
        const char *configured = direct ? serveur : getenv("U3_COMMUNITY_HOST");
        if (!configured) configured = "127.0.0.1";
        if (!community_host_valid(configured)) {
            if (!direct) return 2;
            configured = "127.0.0.1";
        }
        community_set_host(configured);
        if (direct) community_load_password();
        snprintf(moteur, sizeof moteur, "%smoteur", base);
        salon = 7303;
        inscrit = 0;
        cle[0] = amis[0] = 0;
        snprintf(maj_url, sizeof maj_url, "0");
        journaux = 0;
        if (jeu_a_la_102()) maj_etat = ME_DANS_JEU;
        else {
            char why[256], content[256];
            maj_etat = maj_examiner(maj_choisie, 1, why, sizeof why, content, sizeof content);
            snprintf(maj, sizeof maj, "%s", maj_choisie);
        }
        cmd[0] = 0;
        if (!community_ui && ((maj_etat != ME_OK && maj_etat != ME_DANS_JEU) || !donnees_pretes())) return 3;
        if (check) return 0;
        snprintf(cmd, sizeof cmd, "%scommunity-play.cmd", base);
    }
    if (community_ui) community_read_version();
    dossier_controler();                                    /* LANCEUR-DIAG : dossier temporaire, ou qui ne s'ecrit pas ? */
    if (argc == 2 && !strcmp(argv[1], "--jeu-ouvert")) return jeu_ouvert();
    if (argc >= 4 && !strcmp(argv[1], "--essai-diag")) {    /* essais (LANCEUR-DIAG), sans fenetre : <fichier> puis
                                                             *   dossier : ce que vaut le dossier du lanceur ; ecrire : ini_ecrire d'abord
                                                             *   chemin <dossier> : temporaire ou non
                                                             *   self <fichier> ; jeu <dossier du jeu> [<dossier de la 1.02>]
                                                             *   verdict <attente ms> <fin 0|1> <silence ms>
                                                             *   demarrage <numero> <attente ms> : moteur\analysis\demarrage.txt de ce numero :
                                                             *     verdict, raison, lignes ; le rapport masque dans <fichier>.rapport
                                                             *   inscrire : Suivant de l'assistant (etape du pseudo), avec le pseudo de l'ini
                                                             *   lancer <secondes> : Jouer pour de bon (jouer.cmd du dossier), puis le suivi */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 9;
        const char *q = argv[3];
        int code = 0;
        if (!strcmp(q, "dossier") || !strcmp(q, "ecrire")) {
            if (!strcmp(q, "ecrire")) ini_ecrire();
            fprintf(f, "dossier_pb %d\ntemporaire %d\ninscriptible %d\n", dossier_pb, chemin_temporaire(base_dir), dossier_inscriptible());
        } else if (!strcmp(q, "chemin") && argc >= 5) fprintf(f, "temporaire %d\n", chemin_temporaire(argv[4]));
        else if (!strcmp(q, "self") && argc >= 5) fprintf(f, "chiffre %d\n", self_chiffre(argv[4]));
        else if (!strcmp(q, "jeu") && argc >= 5) {
            const int c = jeu_chiffre_dans(argv[4], argc >= 6 ? argv[5] : NULL);
            sfo_valeur(argv[4], "TITLE_ID", jeu_titre, sizeof jeu_titre);
            fprintf(f, "chiffre %d\nou %s\nfichier %s\nliste %s\ntitre %s\ninconnue %d\n", c, c == 1 ? (chiffre_ou ? "mise a jour" : "jeu") : "-",
                    chiffre_fichier, chiffre_liste[0], jeu_titre[0] ? jeu_titre : "-", edition_inconnue());
            fprintf(f, "liste_maj %s\n", chiffre_liste[1]);
        } else if (!strcmp(q, "verdict") && argc >= 7)
            fprintf(f, "verdict %d\n", dem_verdict((Uint64)_atoi64(argv[4]), atoi(argv[5]), _atoi64(argv[6])));
        else if (!strcmp(q, "demarrage") && argc >= 6) {
            size_t n = 0; int fini = 0; long long silence = -1;
            snprintf(dem_id, sizeof dem_id, "%s", argv[4]);
            char *t = dem_lire(&n, &fini, &silence);
            const Uint64 attente = (Uint64)_atoi64(argv[5]);
            const int v = dem_verdict(attente, fini, silence);
            fprintf(f, "journal %s\nfin %d\nverdict %d\n", t ? "lu" : "absent", fini, v);
            free(t);
            if (v) { dem_echec(v, attente); essai_diag_ecrire(f, argv[2]); }
        } else if (!strcmp(q, "inscrire")) {
            int f0 = 0, j0 = 0;
            ecran = 2; etape = 0; inscrit = 0; saisie = 0;
            clic(A_SUIVANT, &f0, &j0);
            fprintf(f, "dossier_pb %d\necran %d\nquoi %d\ninscrit %d\n", dossier_pb, ecran, dg_quoi, inscrit);
        } else if (!strcmp(q, "lancer") && argc >= 5) {
            if (jeu_ouvert()) { fprintf(f, "un jeu est deja ouvert : essai non fait\n"); code = 7; }
            else if (!lancer()) { fprintf(f, "lancer refuse\n"); code = 6; }
            else {
                const ULONGLONG t0 = GetTickCount64(), max = (ULONGLONG)atoi(argv[4]) * 1000;
                int v = 0, vu = 0;
                for (;;) {
                    Sleep(500);
                    const ULONGLONG t = GetTickCount64() - t0;
                    if (jeu_ouvert()) { vu = 1; break; }
                    size_t n = 0; int fini = 0; long long silence = -1;
                    free(dem_lire(&n, &fini, &silence));
                    v = dem_verdict(t, fini, silence);
                    if (v || t > max) break;
                }
                fprintf(f, "numero de %d caracteres\njeu vu %d\nverdict %d\napres %d ms\n", (int)strlen(dem_id), vu, v, (int)(GetTickCount64() - t0));
                if (v) { dem_echec(v, GetTickCount64() - t0); essai_diag_ecrire(f, argv[2]); }
            }
        } else code = 8;
        fclose(f);
        return code;
    }
    if (argc == 3 && !strcmp(argv[1], "--chemins")) {        /* essais (CHEMINS-UTF8) : ce que le lanceur voit, sans fenetre */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 9;
        char t[MAX_PATH * 3] = "", m[MAX_PATH * 3] = "";
        GetTempPathA(sizeof t, t); GetModuleFileNameA(NULL, m, sizeof m);
        size_t n; char *i = (char *)file_read(ini_path, &n);
        fprintf(f, "base %s\nini %s\njeu %s\njeu_valide %d\npseudo %s\ntemp %s\nexe %s\n", base_dir, i ? "lu" : "illisible", jeu,
                jeu[0] && jeu_valide(jeu), pseudo, t, m);
        free(i); fclose(f);
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "--extraire")) {      /* essais (EXTRAIRE-INTERNE) : <archive> <dossier> ; code = ri_tar_code */
        char d[700]; snprintf(d, sizeof d, "%sdonnees", base_dir); CreateDirectoryA(d, NULL);
        extraire(argv[2], argv[3]);
        return (int)ri_tar_code;
    }
    if (argc == 3 && !strcmp(argv[1], "--maj-examiner")) {   /* essais (MAJ-DOSSIER) : ce que vaut un dossier, sans fenetre */
        char r[600], why[sizeof maj_pb], ct[sizeof maj_court];
        FILE *f = fopen("maj_examiner.txt", "w");
        if (!f) return 9;
        const int trouve = maj_racine(argv[2], r, sizeof r) || maj_sous_dossier(argv[2], r, sizeof r);
        const int e = maj_examiner(trouve ? r : argv[2], 1, why, sizeof why, ct, sizeof ct);
        snprintf(jeu, sizeof jeu, "%s", argv[2]);                       /* le meme dossier, vu comme le jeu */
        fprintf(f, "dossier %s\nracine %s\netat %d\nraison %s\ncourt %s\njeu_a_la_102 %d\n", argv[2], trouve ? r : "-", e, why,
                ct, jeu_a_la_102());
        fclose(f);
        return e;
    }
    if (argc == 3 && !strcmp(argv[1], "--maj-chercher")) {   /* essais (MAJ-CHERCHE) : la recherche seule, sans fenetre ; argv[2] = le jeu */
        snprintf(jeu, sizeof jeu, "%s", argv[2]);
        mc_chercher();
        FILE *f = fopen("maj_chercher.txt", "w");
        if (!f) return 9;
        fprintf(f, "trouve %s\nincomplete %s\ndossiers %ld\nms %llu\n", mc_trouve[0] ? mc_trouve : "-", mc_reste[0] ? mc_reste : "-",
                (long)mc_vus, (unsigned long long)(SDL_GetTicks() - mc_debut));
        fclose(f);
        return mc_trouve[0] ? 0 : 1;
    }
    if (argc == 5 && !strcmp(argv[1], "--maj-refaire")) {    /* essais (MAJ-DIFF) : <differences> <jeu> <dossier neuf>, sans fenetre */
        size_t n = 0; u8 *u = file_read(argv[2], &n);
        CreateDirectoryA(argv[4], NULL);
        const Uint64 t0 = SDL_GetTicks();
        const int ok = u && m102_refaire(u, n, argv[3], argv[4]);
        char why[sizeof maj_pb] = "", ct[sizeof maj_court] = "";
        const int e = ok ? maj_examiner(argv[4], 1, why, sizeof why, ct, sizeof ct) : -1;
        FILE *f = fopen("maj_refaire.txt", "w");
        if (!f) return 9;
        fprintf(f, "ok %d\netat %d\npb %s\nms %llu\n", ok, e, m102_pb[0] ? m102_pb : why, (unsigned long long)(SDL_GetTicks() - t0));
        fclose(f);
        return ok && e == ME_OK ? 0 : 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--maj-veille")) {     /* essais (MAJ-ANNONCE) : la version publiee, sans fenetre */
        char v[64];
        paquet_version_lire();
        const int ok = maj_lire_version(v, sizeof v);
        FILE *f = fopen("maj_veille.txt", "w");
        if (!f) return 9;
        fprintf(f, "lu %d, publiee %s, paquet %s, annonce %d\n", ok, v, paquet_version, ok && strcmp(v, paquet_version));
        fclose(f);
        return ok ? 0 : 1;
    }
    maj_nettoyer();
    paquet_version_lire();
    if (argc == 2 && !strcmp(argv[1], "--maj")) {             /* essais : la mise a jour seule, sans fenetre ni relance */
        if (!paquet_version[0] || cmd[0] || !strcmp(maj_url, "0")) return 2;
        dl_quoi = 1; dl_etat = 1;
        maj_fil(NULL);
        int ok = dl_etat == 0 ? 0 : dl_etat == 4 && maj_poser() ? 0 : 1;
        const int pose = dl_etat == 4;
        paquet_version_lire();
        FILE *f = fopen("maj.txt", "w");
        if (f) { fprintf(f, "etat %ld, pose %d, ok %d, version %s, %s\n", (long)dl_etat, pose, !ok, paquet_version, dl_msg); fclose(f); }
        return ok;
    }
    if (!jeu[0] && detecter_jeu()) ini_ecrire();            /* le jeu a cote : rien a demander */
    if (jeu_dans_sous_dossier()) ini_ecrire();              /* 12 nov. : le dossier au-dessus du jeu, deja choisi */
    trouver_maj();
    LARGE_INTEGER mf, m0, m1; QueryPerformanceFrequency(&mf); QueryPerformanceCounter(&m0);
    int charge = charger();
    /* LANCEUR-DIAG : le lanceur tourne depuis le zip ou un dossier qui ne s'ecrit pas, et le jeu n'est pas encore connu :
     * le dire avant de demander le dossier du jeu (une boite de Windows : les images du lanceur viennent du jeu) */
    if (!charge && argc == 1 && dossier_pb) { dossier_boite(); return 1; }
    for (int essai = 0; !charge; charge = charger(), ++essai) {
        if (argc == 3) return 1;                          /* --capture : pas de fenetre a ouvrir */
        if (!essai)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, community_ui ? "Comunidad Obesa" : "Uncharted Multiplayer",
                community_ui ? "Elegí la carpeta de tu juego de PS4 (CUSA02320). Debe contener eboot.bin y sce_sys.\n\n"
                "Si la actualización 1.02 está en otra carpeta, el launcher te va a pedir su ubicación."
                : tr("Bienvenue dans Uncharted Multiplayer !\n\nPour commencer, indiquez le dossier de votre jeu PS4 Uncharted: "
                "The Nathan Drake Collection (CUSA02320) : celui qui contient eboot.bin et sce_sys.\n\n"
                "Ensuite, si le lanceur ne trouve pas la mise à jour 1.02 à côté du jeu, il vous demandera son dossier."), NULL);
        else                                              /* 12 nov. : dire pourquoi on redemande */
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, community_ui ? "Comunidad Obesa" : "Uncharted Multiplayer",
                community_ui ? "Elegí la carpeta CUSA02320 que contiene eboot.bin, sce_sys y u3data."
                : tr("Le jeu n'est pas dans ce dossier.\n\nChoisissez le dossier du jeu lui-même (souvent nommé CUSA02320) : "
                "celui qui contient eboot.bin, sce_sys et u3data."), NULL);
        if (!choisir_dossier(tr("Dossier du jeu (CUSA02320)"), jeu, sizeof jeu)) return 1;
        jeu_dans_sous_dossier();
        trouver_maj();
        ini_ecrire();
    }
    /* MAJ-DOSSIER (23 nov. 2026) : la raison, et le choix du dossier tout de suite (avant : un avertissement seul, a chaque
     * ouverture). Pas de fenetre dans les modes d'essai a argument (--telecharger, --capture...) : Jouer le redemandera. */
    if (argc == 1 && !community_ui && maj_etat != ME_OK && maj_etat != ME_DANS_JEU) {
        mc_question = 1;                                    /* la question en dernier */
        m102_a_faire = 1;                                   /* MAJ-DIFF : l'annuaire d'abord (un joueur autorise n'attend rien) */
        mc_apres = !mc_recente();                           /* MAJ-CHERCHE : sinon la chercher sur ce PC, puis la question */
    }
    QueryPerformanceCounter(&m1);
    if (argc == 3 && !strcmp(argv[1], "--mesure")) {        /* essais : temps de chargement et de dessin, en ms */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 1;
        fprintf(f, "charger %.1f ms\n", (m1.QuadPart - m0.QuadPart) * 1000.0 / mf.QuadPart);
        static const struct { int ecran, onglet, sur; const char *nom; } V[] = {
            {0, 0, -1, "accueil"}, {0, 0, 1, "accueil-survol"}, {1, 0, -1, "reglages-joueur"}, {1, 0, 2, "reglages-survol"}};
        for (int q = 2; q <= 3; ++q) {
            Q = q;
            Img e = img_new(SW * Q, SH * Q);
            for (size_t k = 0; k < sizeof V / sizeof V[0]; ++k) {
                ecran = V[k].ecran; onglet = V[k].onglet;
                dessiner(&e, V[k].sur);                        /* la 1re fois remplit les caches */
                QueryPerformanceCounter(&m0);
                for (int i = 0; i < 10; ++i) dessiner(&e, V[k].sur);
                QueryPerformanceCounter(&m1);
                fprintf(f, "Q=%d %-16s %.1f ms\n", q, V[k].nom, (m1.QuadPart - m0.QuadPart) * 100.0 / mf.QuadPart);
            }
            free(e.p);
        }
        fclose(f);
        return 0;
    }
    if (argc >= 3 && argc <= 4 && !strcmp(argv[1], "--essai-images")) {   /* essais (IMAGES-JEU), sans fenetre ni reseau :
                                                             * <fichier> [n] : les lignes de l'onglet Affichage, n clics sur
                                                             * la 1re (Fenetre / Plein ecran : l'ini du lanceur est recrit),
                                                             * puis les reglages du jeu ecrits comme par Jouer (reglages_jeu).
                                                             * Le lanceur n'a plus de ligne Images/s et n'ecrit plus fps_limit. */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 9;
        int f0 = 0, j0 = 0;
        const int n = argc == 4 ? atoi(argv[3]) : 0;
        ecran = 1; onglet = 2;
        fprintf(f, "lignes %d\n", ONGLET_N[onglet]);
        for (int i = 0; i < ONGLET_N[onglet]; ++i) {
            char v[96]; const int o = ONGLET_O[onglet][i];
            valeur_option(o, v, sizeof v);
            fprintf(f, "ligne %d %s|%s|%s|%d\n", i, OPT_NOM[o], tr(OPT_NOM[o]), v, opt_cliquable(o));
        }
        fprintf(f, "plein %d\n", plein);
        for (int k = 0; k < n; ++k) { clic(0, &f0, &j0); fprintf(f, "clic %d -> plein %d\n", k + 1, plein); }
        if (reglages) reglages_jeu();
        fprintf(f, "ecrit %s\nreglages %d\nmoteur %s\n", !reglages ? "rien" : plein ? "borderless" : "windowed", reglages, dossier_moteur());
        fclose(f);
        return 0;
    }
    serveur_test();
    donnees_ok = donnees_pretes();
    if (argc == 2 && !strcmp(argv[1], "--telecharger")) {     /* essais : le telechargement seul, sans fenetre */
        if (!liste_lire()) return 2;
        if (donnees_ok) return 0;
        dl_etat = 1;
        telecharger(NULL);
        FILE *f = fopen("telecharger.txt", "w");
        if (f) { fprintf(f, "etat %ld, %lld / %lld octets, %s, installation %s\n", (long)dl_etat, (long long)dl_fait, (long long)dl_total, dl_msg,
                         dl_mode_neuf ? "neuf" : "chaine"); fclose(f); }                    /* PAQUET-NEUF */
        return dl_etat == 2 ? 0 : 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--pieces")) {         /* essais : les pieces PC seules, sans fenetre (donnees\pieces.txt) */
        dl_quoi = 2; dl_etat = 1;
        pieces_fil(NULL);
        return pieces_ok ? 0 : 1;
    }
    if (argc >= 3 && !strcmp(argv[1], "--essai-amis")) {    /* essais (AMIS-SRV), sans fenetre : le fil de l'annuaire, puis des
                                                             * actions (ajouter:X accepter:X refuser:X retirer:X chercher:xx
                                                             * attendre:s), et l'etat final dans le fichier */
        SDL_Init(SDL_INIT_EVENTS);
        ev_annuaire = SDL_RegisterEvents(1);
        { HANDLE h = CreateThread(NULL, 0, annuaire_fil, NULL, 0, NULL); if (h) CloseHandle(h); }
        FILE *f = fopen(argv[2], "w");
        if (!f) return 1;
        Sleep(2500);
        for (int k = 3; k < argc; ++k) {
            char *v = strchr(argv[k], ':');
            if (!v) continue;
            *v++ = 0;
            f_msg[0] = 0;
            if (!strcmp(argv[k], "ajouter")) ami_action("/ami_demander", v, "", tr("Demande d'ami envoyée à %s."));
            else if (!strcmp(argv[k], "accepter")) ami_action("/ami_repondre", v, "oui=1\n", tr("%s et vous êtes maintenant amis."));
            else if (!strcmp(argv[k], "refuser")) ami_action("/ami_repondre", v, "oui=0\n", tr("Demande de %s refusée."));
            else if (!strcmp(argv[k], "retirer")) ami_action("/ami_retirer", v, "", tr("%s n'est plus dans vos amis."));
            else if (!strcmp(argv[k], "chercher")) {
                EnterCriticalSection(&verrou); snprintf(cherche, sizeof cherche, "%s", v); LeaveCriticalSection(&verrou);
                SetEvent(reveil);
            } else if (!strcmp(argv[k], "attendre")) Sleep((DWORD)atoi(v) * 1000);
            fprintf(f, "action %s %s -> %s\n", argv[k], v, f_msg);
            Sleep(1500);
        }
        EnterCriticalSection(&verrou);
        fprintf(f, "pseudo %s inscrit %d annuaire_ok %d v2 %d repris %d demandes %d amis_en_ligne %d amis=%s\n", pseudo, inscrit,
                annuaire_ok, annuaire_v2, repris_srv, dem_recues, amis_en_ligne, amis);
        for (int i = 0; i < jl_n; ++i) fprintf(f, "J %c %c %s nl=%d\n", jl[i].rel, jl[i].etat, jl[i].pseudo, jl[i].non_lus);
        for (int i = 0; i < trouves_n; ++i) fprintf(f, "T %c %s\n", trouves[i].etat, trouves[i].pseudo);
        LeaveCriticalSection(&verrou);
        fclose(f);
        ini_ecrire();
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--essai-secours")) { /* essais (CODE-SECOURS), sans fenetre : <fichier> puis
                                                             *   reprendre <pseudo> <code> [coller] : la reprise, comme dans l'assistant
                                                             *   inscrire <pseudo> : une 1re inscription, puis le rappel du code
                                                             *   masquer : la cle de l'ini dans un faux journal, passe par jc_masquer
                                                             * Le fichier dit ce qui s'est passe ; la cle n'y est jamais ecrite. */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 9;
        int f0 = 0, j0 = 0, bon = 0;
        char avant[sizeof cle], k[80] = "";
        snprintf(avant, sizeof avant, "%s", cle);
        if (!strcmp(argv[3], "reprendre") && argc >= 6) {
            ecran = 2; etape = 0; inscrit = 0;
            clic(A_DEJA, &f0, &j0);
            snprintf(pseudo, sizeof pseudo, "%.16s", argv[4]);
            if (argc >= 7 && !strcmp(argv[6], "coller")) sec_coller_texte(argv[5]); else sec_taper(argv[5]);
            const int lus = (int)strlen(sec_code), norm = sec_normaliser(argv[5], k, sizeof k);
            saisie = 0;
            clic(A_SUIVANT, &f0, &j0);
            bon = ecran == 2 && etape == 1 && inscrit;
            fprintf(f, "repris %d\npseudo %s\ninscrit %d\necran %d etape %d\nmessage %s\nchiffres lus %d\ncode normalisable %d\n"
                    "la cle est le code %d\nla cle est celle d'avant %d\n", bon, pseudo, inscrit, ecran, etape, sec_msg, lus, norm,
                    norm && !strcmp(cle, k), !strcmp(cle, avant));
        } else if (!strcmp(argv[3], "inscrire") && argc >= 5) {
            ecran = 2; etape = 0; inscrit = 0;
            snprintf(pseudo, sizeof pseudo, "%.16s", argv[4]);
            clic(A_SUIVANT, &f0, &j0);
            const int rappel = ecran == 4 && sec_retour == 1;
            char code[140]; sec_formater(cle, code, sizeof code);
            fprintf(f, "inscrit %d\nrappel %d\ncode de %d caracteres, %d tirets\npris %d\nmessage %s\n", inscrit, rappel, (int)strlen(code),
                    (int)(strlen(code) - strlen(cle)), inscription_pris, inscription_erreur);
            if (rappel) { clic(C_OK, &f0, &j0); fprintf(f, "apres Continuer : ecran %d etape %d\n", ecran, etape); }
            bon = inscrit;
        } else if (!strcmp(argv[3], "masquer")) {
            char t[600], maj_k[sizeof cle]; size_t nm = 0;
            for (size_t i = 0; i <= strlen(cle); ++i) maj_k[i] = (char)toupper((unsigned char)cle[i]);
            const int n = snprintf(t, sizeof t, "GOW3_U3MP_CLE=%s\nligne 2 cle=%s fin\n192.168.1.20 %sx\navant %s.\n", cle, maj_k, cle,
                                   cles_avant[0]);
            char *m = jc_masquer(t, (size_t)n, &nm);
            bon = m && strlen(cle) >= 32 && !strstr(m, cle) && !strstr(m, maj_k) && strstr(m, "<cle>")
                  && (!cles_avant[0][0] || !strstr(m, cles_avant[0]));
            fprintf(f, "cle de %d caracteres\nsortie de %d octets pour %d\ncle absente de la sortie %d\n", (int)strlen(cle), (int)nm, n, bon);
            if (m) { for (char *p = m; *p; ++p) if (*p == '\n') *p = '|'; fprintf(f, "sortie %s\n", bon ? m : "(non ecrite)"); }
            free(m);
        }
        fclose(f);
        return bon ? 0 : 1;
    }
    if (argc == 3 && !strcmp(argv[1], "--capture")) {       /* les ecrans en .rgba (2 x la taille logique), sans fenetre */
        ini_fige = 1;                                       /* CODE-SECOURS : rien de ce mode ne va dans l'ini */
        dossier_pb = DG_AUCUN;                              /* LANCEUR-DIAG : ni l'etat du dossier de l'essai dans les ecrans */
        Q = 2;
        snprintf(discord_cid, sizeof discord_cid, "exemple");  /* montrer le bouton Discord */
        Img e = img_new(SW * Q, SH * Q);
        static const struct { int ecran, onglet, etape, sur; const char *nom; } V[] = {
            {0, 0, 0, 0, "accueil"}, {1, 0, 0, -1, "reglages-joueur"}, {1, 1, 0, 0, "reglages-jeu"},
            {1, 2, 0, -1, "reglages-affichage"}, {1, 2, 0, 2, "reglages-affichage-resolution"}, {1, 2, 0, 3, "reglages-affichage-flou"}, {2, 0, 0, -1, "assistant-pseudo"}, {2, 0, 1, A_SUIVANT, "assistant-amis"}};
        for (size_t k = 0; k < sizeof V / sizeof V[0]; ++k) {
            ecran = V[k].ecran; onglet = V[k].onglet; etape = V[k].etape;
            saisie = ecran == 2 && etape == 0 ? 1 : 0;
            dessiner(&e, V[k].sur);
            ecrire_rgba(argv[2], V[k].nom, &e);
        }
        saisie = 0;
        {   /* SANS-FLOU : la ligne en anglais, survolee, et la valeur Non */
            const int l0 = langue, f0 = flou;
            ecran = 1; onglet = 2; langue = 1; dessiner(&e, 3); ecrire_rgba(argv[2], "reglages-affichage-flou-en", &e);
            langue = l0; flou = 0; dessiner(&e, -1); ecrire_rgba(argv[2], "reglages-affichage-flou-non", &e); flou = f0;
        }
        {   /* IMAGES-JEU (1er dec. 2026) : l'onglet Affichage sans la ligne Images/s (4 lignes), dans les deux apparences et
             * les deux langues : sans survol, puis chaque ligne survolee (son aide) ; puis la manette (nav_affichage.txt) :
             * toutes les zones de l'onglet vers le bas puis vers le haut, Croix sur chaque ligne, Rond pour revenir. */
            const int l0 = langue, t0 = theme, m0 = manette, p0 = plein, r0 = resol, fl0 = flou;
            static const char *SV[] = {"", "-affichage", "-manette", "-resolution", "-flou", "-retour"};
            static const int SVZ[] = {-1, 0, 1, 2, 3, RETOUR};
            char nom[96];
            ecran = 1; onglet = 2; saisie = 0;
            for (theme = 0; theme < 2; ++theme) for (langue = 0; langue < 2; ++langue) for (int k = 0; k < 6; ++k) {
                snprintf(nom, sizeof nom, "affichage-%s-%s%s", theme ? "bleu" : "papier", langue ? "en" : "fr", SV[k]);
                dessiner(&e, SVZ[k]); ecrire_rgba(argv[2], nom, &e);
            }
            theme = t0; langue = l0; manette = 1;
            {
                static const char *PN[] = {"haut", "bas", "gauche", "droite", "croix", "rond", "L1", "R1", "options"};
                char pn[700];
                snprintf(pn, sizeof pn, "%s/nav_affichage.txt", argv[2]);
                FILE *nf = fopen(pn, "w");
                int s = -1, f0 = 0, j0 = 0;
#define NAV_AFF(q) do { manette_action(q, &s, &f0, &j0); \
        if (nf) fprintf(nf, "%-6s -> ecran %d onglet %d zone %d plein %d resolution %s flou %d%c", PN[q], ecran, onglet, s, plein, \
                        RES_NOM[res_eff()], flou, 10); } while (0)
                for (int k = 0; k < 6; ++k) NAV_AFF(M_BAS);                  /* l'onglet, Affichage, Resolution, Flou, Retour (Manette : pas une zone) */
                for (int k = 0; k < 5; ++k) NAV_AFF(M_HAUT);                 /* et retour en haut, par les memes zones */
                NAV_AFF(M_BAS); NAV_AFF(M_OK); NAV_AFF(M_OK);                /* Affichage : Croix deux fois (Fenetre, Plein ecran) */
                NAV_AFF(M_BAS); NAV_AFF(M_OK);                               /* Resolution : la suivante */
                NAV_AFF(M_BAS); NAV_AFF(M_OK); NAV_AFF(M_OK);                /* Flou : Non, Oui */
                NAV_AFF(M_RETOUR);                                           /* Rond : l'accueil */
#undef NAV_AFF
                if (nf) fclose(nf);
            }
            plein = p0; resol = r0; flou = fl0; manette = m0; ecran = 1; onglet = 2;
        }
        {   /* LANCEUR-DIAG (1er dec. 2026) : l'ecran 5 dans chacun de ses cas, les deux apparences, les deux langues. Les
             * dossiers et les lignes montres sont des exemples. Puis la manette (nav_diag.txt) : jamais Croix sur Copier
             * (le presse-papiers du PC) ni sur Autre dossier (une fenetre de Windows). */
            const int l0 = langue, t0 = theme, m0 = manette;
            char b0[sizeof base_dir], ps0[sizeof pseudo], mo0[sizeof moteur], j0x[sizeof jeu], mj0[sizeof maj], nom[96];
            snprintf(b0, sizeof b0, "%s", base_dir); snprintf(ps0, sizeof ps0, "%s", pseudo); snprintf(mo0, sizeof mo0, "%s", moteur);
            snprintf(j0x, sizeof j0x, "%s", jeu); snprintf(mj0, sizeof mj0, "%s", maj);
            snprintf(pseudo, sizeof pseudo, "Nate_Fan");
            moteur[0] = 0; manette = 1; ecran = 5; saisie = 0;
            for (theme = 0; theme < 2; ++theme) for (langue = 0; langue < 2; ++langue) {
                const char *th = theme ? "bleu" : "papier", *lg = langue ? "en" : "fr";
                InterlockedExchange(&diag_envoi, 2); dg_copie = 0; dem_nl = 0; dem_detail[0] = 0;
                snprintf(base_dir, sizeof base_dir, "C:\\Users\\Nate\\AppData\\Local\\Temp\\Temp1_Uncharted.Multiplayer.zip\\Uncharted Multiplayer\\");
                dg_quoi = DG_TEMP; snprintf(nom, sizeof nom, "diag-temp-%s-%s", th, lg);
                dessiner(&e, D_OK); ecrire_rgba(argv[2], nom, &e);
                snprintf(base_dir, sizeof base_dir, "C:\\Program Files\\Uncharted Multiplayer\\");
                dg_quoi = DG_FIGE; snprintf(nom, sizeof nom, "diag-fige-%s-%s", th, lg);
                dessiner(&e, D_AUTRE); ecrire_rgba(argv[2], nom, &e);
                snprintf(jeu, sizeof jeu, "D:\\CUSA02320"); snprintf(maj, sizeof maj, "D:\\CUSA02320-patch"); jeu_titre[0] = 0;
                dg_quoi = DG_CHIFFRE; jeu_chiffre = 1; chiffre_ou = 0;   /* le cas du 30 nov. : sce_module oublie */
                snprintf(chiffre_liste[0], sizeof chiffre_liste[0], "sce_module\\libc.prx, sce_module\\libSceFios2.prx"); chiffre_liste[1][0] = 0;
                snprintf(nom, sizeof nom, "diag-chiffre-%s-%s", th, lg);
                dessiner(&e, D_AUTRE); ecrire_rgba(argv[2], nom, &e);
                snprintf(chiffre_liste[1], sizeof chiffre_liste[1], "big3-ps4_Shipping.elf, eboot.bin, big2-ps4_Shipping.elf");   /* le jeu et sa 1.02 */
                snprintf(nom, sizeof nom, "diag-chiffre-tout-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                chiffre_ou = 1; chiffre_liste[0][0] = 0;   /* la 1.02 seule */
                snprintf(nom, sizeof nom, "diag-chiffre-maj-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                jeu_chiffre = 2; chiffre_ou = 0; chiffre_liste[0][0] = chiffre_liste[1][0] = 0;   /* une autre edition, sans le programme d'Uncharted 3 */
                snprintf(jeu, sizeof jeu, "E:\\PS4\\CUSA03282"); snprintf(jeu_titre, sizeof jeu_titre, "CUSA03282");
                snprintf(nom, sizeof nom, "diag-programme-absent-%s-%s", th, lg);
                dessiner(&e, D_AUTRE); ecrire_rgba(argv[2], nom, &e);
                snprintf(jeu, sizeof jeu, "D:\\CUSA02320"); jeu_titre[0] = 0; jeu_chiffre = 0;
                dg_quoi = DG_DEMARRAGE; dem_verdict_vu = 1;
                dem_raison = DR_CHIFFRE; snprintf(dem_detail, sizeof dem_detail, "prepare failed: encrypted/compressed SELF segment is unsupported");
                snprintf(nom, sizeof nom, "diag-demarrage-chiffre-%s-%s", th, lg);
                dessiner(&e, D_OK); ecrire_rgba(argv[2], nom, &e);
                dem_raison = DR_COMBINER; snprintf(dem_detail, sizeof dem_detail, "Could not combine the game and its update");
                snprintf(dem_lignes[0], sizeof dem_lignes[0], "Update 01.02: D:\\CUSA02320-patch");
                snprintf(dem_lignes[1], sizeof dem_lignes[0], "Game view in C:\\Games\\Uncharted Multiplayer\\moteur\\analysis\\views failed: [WinError 5] Access is denied");
                snprintf(dem_lignes[2], sizeof dem_lignes[0], "Game view in D:\\.uncharted-views failed: [WinError 5] Access is denied");
                snprintf(dem_lignes[3], sizeof dem_lignes[0], "Could not combine the game and its update");
                dem_nl = 4; snprintf(nom, sizeof nom, "diag-demarrage-combiner-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                snprintf(base_dir, sizeof base_dir, "C:\\Games\\Uncharted Multiplayer\\");
                dem_raison = DR_MANQUE; dem_nl = 0; snprintf(dem_detail, sizeof dem_detail, "%s\\python\\python.exe", dossier_moteur());
                snprintf(nom, sizeof nom, "diag-demarrage-manque-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                InterlockedExchange(&diag_envoi, 0);
                dem_raison = DR_DELAI; dem_verdict_vu = 2; dem_attente_s = 180; dem_detail[0] = 0;
                snprintf(nom, sizeof nom, "diag-demarrage-delai-%s-%s", th, lg);
                dessiner(&e, D_AUTRE); ecrire_rgba(argv[2], nom, &e);
                InterlockedExchange(&diag_envoi, 2);
                dem_raison = DR_INCONNUE; dem_verdict_vu = 1; dg_copie = 1;
                snprintf(dem_lignes[0], sizeof dem_lignes[0], "Update 01.02: D:\\CUSA02320-patch");
                snprintf(dem_lignes[1], sizeof dem_lignes[0], "Traceback (most recent call last):");
                snprintf(dem_lignes[2], sizeof dem_lignes[0], "  File \"tools\\probe_uncharted.py\", line 2019, in <module>");
                snprintf(dem_lignes[3], sizeof dem_lignes[0], "    sys.exit(main())");
                snprintf(dem_lignes[4], sizeof dem_lignes[0], "PermissionError: [WinError 5] Access is denied: 'analysis\\\\big3-ps4_Shipping'");
                dem_nl = 5; snprintf(nom, sizeof nom, "diag-demarrage-inconnue-%s-%s", th, lg);
                dessiner(&e, D_AUTRE); ecrire_rgba(argv[2], nom, &e);
            }
            theme = t0; langue = l0; dg_copie = 0;
            {
                static const char *PN[] = {"haut", "bas", "gauche", "droite", "croix", "rond", "L1", "R1", "options"};
                char pn[700];
                snprintf(pn, sizeof pn, "%s/nav_diag.txt", argv[2]);
                FILE *nf = fopen(pn, "w");
                int s = -1, f0 = 0, j0 = 0;
#define NAV_DIAG(q) do { manette_action(q, &s, &f0, &j0); \
        if (nf) fprintf(nf, "%-6s -> ecran %d cas %d zone %d quitter %d%c", PN[q], ecran, dg_quoi, s, f0, 10); } while (0)
#define NAV_CAS(c, titre) do { dg_quoi = c; ecran = 5; s = -1; f0 = 0; if (nf) fprintf(nf, "---- %s%c", titre, 10); } while (0)
                NAV_CAS(DG_CHIFFRE, "jeu chiffre : Autre dossier (171) a gauche, Retour (170) a droite, Rond = Retour");
                NAV_DIAG(M_BAS); NAV_DIAG(M_DROITE); NAV_DIAG(M_GAUCHE); NAV_DIAG(M_RETOUR);
                NAV_CAS(DG_DEMARRAGE, "le jeu n'a pas demarre : Copier (171), Retour (170), Croix sur Retour");
                NAV_DIAG(M_BAS); NAV_DIAG(M_DROITE); NAV_DIAG(M_OK);
                NAV_CAS(DG_TEMP, "dossier temporaire : Quitter (170) seul, Rond ne fait rien, Croix quitte");
                NAV_DIAG(M_BAS); NAV_DIAG(M_RETOUR); NAV_DIAG(M_OK);
                NAV_CAS(DG_FIGE, "dossier protege : Reessayer (171), Quitter (170), Rond ne fait rien, Croix sur Reessayer");
                NAV_DIAG(M_BAS); NAV_DIAG(M_DROITE); NAV_DIAG(M_RETOUR); NAV_DIAG(M_GAUCHE); NAV_DIAG(M_OK);
#undef NAV_DIAG
#undef NAV_CAS
                if (nf) fclose(nf);
            }
            snprintf(base_dir, sizeof base_dir, "%s", b0); snprintf(pseudo, sizeof pseudo, "%s", ps0); snprintf(moteur, sizeof moteur, "%s", mo0);
            snprintf(jeu, sizeof jeu, "%s", j0x); snprintf(maj, sizeof maj, "%s", mj0);
            jeu_chiffre = 0; chiffre_liste[0][0] = chiffre_liste[1][0] = 0; jeu_titre[0] = 0;
            manette = m0; dg_quoi = DG_AUCUN; dossier_pb = DG_AUCUN; dem_nl = 0; dem_detail[0] = 0; chiffre_fichier[0] = 0;
            InterlockedExchange(&diag_envoi, 0);
            ecran = 1; onglet = 2;
        }
        ecran = 0; presse = 1; dessiner(&e, 2); ecrire_rgba(argv[2], "accueil-appui", &e); presse = 0;
        non_lus_total = 2; dessiner(&e, 1); ecrire_rgba(argv[2], "accueil-non-lus", &e); non_lus_total = 0;
        ecran = 1; onglet = 0; dessiner(&e, 2); ecrire_rgba(argv[2], "reglages-apparence-survol", &e);
        dessiner(&e, 0); ecrire_rgba(argv[2], "reglages-pseudo-survol", &e);
        ecran = 0;
        snprintf(discord_nom, sizeof discord_nom, "Uncharted-Multiplayer");   /* Discord connecte */
        dessiner(&e, -1); ecrire_rgba(argv[2], "accueil-discord", &e);
        ecran = 1; onglet = 0; dessiner(&e, -1); ecrire_rgba(argv[2], "reglages-discord", &e);
        dessiner(&e, 1); ecrire_rgba(argv[2], "reglages-discord-survol", &e);
        discord_nom[0] = 0; discord_etat = 1; dessiner(&e, -1); ecrire_rgba(argv[2], "reglages-discord-attente", &e);
        discord_etat = 0; dessiner(&e, -1); ecrire_rgba(argv[2], "reglages-discord-libre", &e);
        dessiner(&e, 1); ecrire_rgba(argv[2], "reglages-discord-libre-survol", &e);
        {   /* 12 nov. : les pieces PC avant le jeu (verification, puis telechargement a 40 %) */
            const int d0 = donnees_ok;
            ecran = 0; donnees_ok = 1; dl_quoi = 2; dl_etat = 1; dl_total = 0; dl_fait = 0;
            dessiner(&e, -1); ecrire_rgba(argv[2], "accueil-pieces-verification", &e);
            dl_total = 71942184; dl_fait = 28776873;
            dessiner(&e, -1); ecrire_rgba(argv[2], "accueil-pieces-telechargement", &e);
            dl_quoi = 0; dl_etat = 0; dl_total = 0; dl_fait = 0; donnees_ok = d0;
        }
        {   /* MAJ-ANNONCE et MAJ-CHERCHE (24 nov.) : le bandeau, les deux apparences, les deux langues */
            const int d0 = donnees_ok, l0 = langue, t0 = theme;
            char nom[96];
            ecran = 0; donnees_ok = 1;
            for (theme = 0; theme < 2; ++theme) for (langue = 0; langue < 2; ++langue) {
                snprintf(maj_dispo, sizeof maj_dispo, "2026.11.25-1");
                snprintf(nom, sizeof nom, "accueil-maj-dispo-%s-%s", theme ? "bleu" : "papier", langue ? "en" : "fr");
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                snprintf(nom, sizeof nom, "accueil-maj-dispo-%s-%s-survol", theme ? "bleu" : "papier", langue ? "en" : "fr");
                dessiner(&e, S_MAJ); ecrire_rgba(argv[2], nom, &e);
                maj_dispo[0] = 0;
                dl_quoi = 3; dl_etat = 1; mc_vus = 48213;
                snprintf(nom, sizeof nom, "accueil-recherche-102-%s-%s", theme ? "bleu" : "papier", langue ? "en" : "fr");
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                dl_quoi = 4; dl_total = 227000000; dl_fait = 96000000;
                snprintf(nom, sizeof nom, "accueil-prepare-102-%s-%s", theme ? "bleu" : "papier", langue ? "en" : "fr");
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                dl_quoi = 0; dl_etat = 0; mc_vus = 0; dl_total = 0; dl_fait = 0;
            }
            donnees_ok = d0; langue = l0; theme = t0;
        }
        {   /* MAJ-DOSSIER (23 nov.) : la ligne Mise a jour 1.02 dans chaque etat, survolee ou non, en francais et en anglais */
            const int e0 = maj_etat, l0 = langue;
            char m0[sizeof maj], c0[sizeof maj_court];
            snprintf(m0, sizeof m0, "%s", maj); snprintf(c0, sizeof c0, "%s", maj_court);
            static const struct { int etat; const char *dossier, *court, *nom; } M[] = {
                {ME_OK, "D:\\Nathan Drake PS4 Collection\\CUSA02320-patch-", "", "maj-ok"},
                {ME_OK, "E:\\Jeux\\CUSA02320-patch\\uroot", "", "maj-ok-uroot"},
                {ME_DANS_JEU, "", "", "maj-dans-le-jeu"},
                {ME_ABSENTE, "", "", "maj-absente"},
                {ME_MAUVAISE, "E:\\Jeux\\CUSA02320-patch", "C'est le jeu de base, pas la 1.02.", "maj-jeu-de-base"},
                {ME_INCOMPLETE, "E:\\Jeux\\CUSA02320-patch", "Incomplète : %d fichier(s) manquent.", "maj-incomplete"}};
            for (int l = 0; l < 2; ++l) {
                langue = l;
                for (size_t k = 0; k < sizeof M / sizeof M[0]; ++k) {
                    char nom[80];
                    maj_etat = M[k].etat;
                    snprintf(maj, sizeof maj, "%s", M[k].dossier);
                    snprintf(maj_court, sizeof maj_court, tr(M[k].court), 6);
                    ecran = 1; onglet = 1;
                    snprintf(nom, sizeof nom, "reglages-jeu-%s-%s-survol", M[k].nom, l ? "en" : "fr");
                    dessiner(&e, 1); ecrire_rgba(argv[2], nom, &e);
                    snprintf(nom, sizeof nom, "reglages-jeu-%s-%s", M[k].nom, l ? "en" : "fr");
                    dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                }
            }
            langue = l0; maj_etat = e0;
            snprintf(maj, sizeof maj, "%s", m0); snprintf(maj_court, sizeof maj_court, "%s", c0);
        }
        {   /* Recuperer mon profil : les vues, avec un exemple (sans reseau) */
            snprintf(pseudo, sizeof pseudo, "God_Uncharted");
            ecran = 0; memset(&imp, 0, sizeof imp); imp_maj_vue();
            dessiner(&e, 2); ecrire_rgba(argv[2], "accueil-import-survol", &e);
            ecran = 3; imp_form = 0; imp_pc = 1; imp_ps3 = 1; snprintf(imp_ancien, sizeof imp_ancien, "Sasi_Slk"); imp_maj_vue();
            dessiner(&e, I_OK); ecrire_rgba(argv[2], "import-formulaire", &e);
            saisie = 3; imp_ancien[0] = 0; dessiner(&e, -1); ecrire_rgba(argv[2], "import-formulaire-vide", &e); saisie = 0;
            snprintf(imp_ancien, sizeof imp_ancien, "Sasi_Slkk");
            snprintf(imp.etat, sizeof imp.etat, "attente"); imp.reste = 1712;
            snprintf(imp.ancien, sizeof imp.ancien, "Sasi_Slkk"); snprintf(imp.serveur, sizeof imp.serveur, "reload");
            imp_maj_vue(); dessiner(&e, -1); ecrire_rgba(argv[2], "import-attente", &e);
            snprintf(imp.vu, sizeof imp.vu, "Sasi_Slk"); imp_maj_vue();
            dessiner(&e, I_UTILISER); ecrire_rgba(argv[2], "import-attente-pseudo-vu", &e);
            ecran = 0; dessiner(&e, -1); ecrire_rgba(argv[2], "accueil-import-en-attente", &e); ecran = 3;
            memset(&imp, 0, sizeof imp);
            snprintf(imp.etat, sizeof imp.etat, "choix"); snprintf(imp.ancien, sizeof imp.ancien, "Sasiraj92");
            snprintf(imp.serveur, sizeof imp.serveur, "reload");
            const ImpProfil pa = {"Sasiraj92", 22, 22, 0, 0, 0, 1, 0}, pp = {"God_Uncharted", 58, 58, 2, 0, 0, 1, 1},
                            ps = {"Sasiraj92", 1, 1, 4, 1, 0, 1, 0};
            imp.p[0] = pa; imp.p[1] = pp; imp.p[2] = ps; imp.nc = 2;
            const ImpChoix c0 = {"pc", "a_choisir", "God_Uncharted", 0}, c1 = {"ps3", "a_choisir", "Sasiraj92", 0};
            imp.c[0] = c0; imp.c[1] = c1;
            imp_maj_vue(); dessiner(&e, I_CARTE0); ecrire_rgba(argv[2], "import-choix-pc", &e);
            snprintf(imp.c[0].statut, sizeof imp.c[0].statut, "ancien_garde");
            dessiner(&e, -1); ecrire_rgba(argv[2], "import-choix-ps3", &e);
            snprintf(imp.etat, sizeof imp.etat, "fini"); snprintf(imp.c[1].statut, sizeof imp.c[1].statut, "ici_garde");
            imp_maj_vue(); dessiner(&e, I_OK); ecrire_rgba(argv[2], "import-fini", &e);
            snprintf(imp.etat, sizeof imp.etat, "echec");
            snprintf(imp.message, sizeof imp.message, "Reload n'a pas de profil pour « Sasi_Slkk ». Vérifiez l'orthographe exacte (majuscules comprises).");
            imp_maj_vue(); dessiner(&e, -1); ecrire_rgba(argv[2], "import-echec", &e);
            memset(&imp, 0, sizeof imp); ecran = 0; imp_maj_vue();
        }
        {   /* CODE-SECOURS (30 nov. 2026) : la ligne des reglages, l'ecran du code (depuis les reglages, puis en rappel),
             * l'assistant avec « J'ai deja un pseudo », le pseudo pris, la reprise ; les deux apparences, les deux langues.
             * Le code montre est un exemple : jamais la cle de l'ini (remise a la fin). Puis un parcours a la manette, sans
             * reseau (aucun Suivant sur un pseudo, aucun Reprendre avec un code entier), ecrit dans nav_secours.txt. */
            const int l0 = langue, t0 = theme, i0 = inscrit, m0 = manette;
            char c0[sizeof cle], p0[sizeof pseudo], nom[96];
            snprintf(c0, sizeof c0, "%s", cle); snprintf(p0, sizeof p0, "%s", pseudo);
            snprintf(cle, sizeof cle, "3f9a1c0e5b7d2468ace013579bdf2468");
            snprintf(pseudo, sizeof pseudo, "Nate_Fan");
            manette = 1;
            for (theme = 0; theme < 2; ++theme) for (langue = 0; langue < 2; ++langue) {
                const char *th = theme ? "bleu" : "papier", *lg = langue ? "en" : "fr";
                inscrit = 1; saisie = 0;
                ecran = 1; onglet = 0; snprintf(nom, sizeof nom, "secours-reglages-%s-%s", th, lg);
                dessiner(&e, 3); ecrire_rgba(argv[2], nom, &e);
                ecran = 4; sec_retour = 0; sec_copie = 0; snprintf(nom, sizeof nom, "secours-code-%s-%s", th, lg);
                dessiner(&e, C_COPIER); ecrire_rgba(argv[2], nom, &e);
                sec_copie = 1; snprintf(nom, sizeof nom, "secours-code-copie-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                sec_copie = 0; sec_retour = 1; snprintf(nom, sizeof nom, "secours-rappel-%s-%s", th, lg);
                dessiner(&e, C_OK); ecrire_rgba(argv[2], nom, &e);
                inscrit = 0;
                ecran = 2; etape = 0; saisie = 1; snprintf(nom, sizeof nom, "secours-assistant-%s-%s", th, lg);
                dessiner(&e, A_DEJA); ecrire_rgba(argv[2], nom, &e);
                inscription_pris = 1;
                snprintf(inscription_erreur, sizeof inscription_erreur, "%s", tr("Ce pseudo est déjà pris : choisissez-en un autre."));
                snprintf(nom, sizeof nom, "secours-assistant-pris-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                inscription_erreur[0] = 0; inscription_pris = 0;
                etape = 2; saisie = 6; sec_msg[0] = 0; snprintf(sec_code, sizeof sec_code, "3f9a1c0e5b7d2468ace0");
                snprintf(nom, sizeof nom, "secours-reprise-%s-%s", th, lg);
                dessiner(&e, R_COLLER); ecrire_rgba(argv[2], nom, &e);
                saisie = 0; snprintf(sec_code, sizeof sec_code, "%s", cle);
                snprintf(sec_msg, sizeof sec_msg, "%s", tr("Pseudo ou code faux."));
                snprintf(nom, sizeof nom, "secours-reprise-faux-%s-%s", th, lg);
                dessiner(&e, A_SUIVANT); ecrire_rgba(argv[2], nom, &e);
                sec_code[0] = 0; saisie = 1; pseudo[0] = 0;
                snprintf(sec_msg, sizeof sec_msg, "%s", tr("Ce pseudo n'est pas inscrit ici : vérifiez son orthographe."));
                snprintf(nom, sizeof nom, "secours-reprise-vide-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e);
                sec_msg[0] = 0; saisie = 0; etape = 0; snprintf(pseudo, sizeof pseudo, "Nate_Fan");
            }
            theme = 0; langue = 0; inscrit = 0; ecran = 1; onglet = 0;
            dessiner(&e, -1); ecrire_rgba(argv[2], "secours-reglages-non-inscrit", &e);
            {
                static const int P[] = {M_BAS, M_BAS, M_BAS, M_OK, M_BAS, M_BAS, M_OK, M_BAS, M_DROITE, M_OK, M_GAUCHE, M_OK, M_RETOUR,
                                        -1, M_BAS, M_BAS, M_HAUT, M_OK, M_RETOUR, M_BAS, M_BAS, M_BAS, M_BAS, M_OK, M_RETOUR};
                static const char *PN[] = {"haut", "bas", "gauche", "droite", "croix", "rond", "L1", "R1", "options"};
                char pn[700];
                snprintf(pn, sizeof pn, "%s/nav_secours.txt", argv[2]);
                FILE *nf = fopen(pn, "w");
                int s = -1, f0 = 0, j0 = 0;
                ecran = 2; etape = 0; inscrit = 0; saisie = 0; sec_code[0] = 0; sec_msg[0] = 0;
                for (size_t k = 0; nf && k < sizeof P / sizeof P[0]; ++k) {
                    if (P[k] < 0) { inscrit = 1; ecran = 4; sec_retour = 0; saisie = 0; s = -1; fprintf(nf, "---- le code, depuis les reglages%c", 10); continue; }
                    manette_action(P[k], &s, &f0, &j0);
                    fprintf(nf, "%-6s -> ecran %d etape %d reglages %d saisie %d zone %d %s%c", PN[P[k]], ecran, etape, onglet, saisie, s, sec_msg, 10);
                }
                if (nf) fclose(nf);
            }
            saisie = 0; ecran = 0; etape = 0; sec_code[0] = 0; sec_msg[0] = 0; sec_copie = 0; sec_retour = 0;
            langue = l0; theme = t0; inscrit = i0; manette = m0;
            snprintf(cle, sizeof cle, "%s", c0); snprintf(pseudo, sizeof pseudo, "%s", p0);
        }
        exemple_joueurs();
        snprintf(pseudo, sizeof pseudo, "Sasi_Slk");          /* l'exemple : vous etes Sasi_Slk */
        {   /* la page Amis (23 nov. 2026) : chaque onglet, Retirer, une conversation, l'accueil et les reglages, en papier
             * et en bleu, en francais et en anglais, avec les touches de la manette */
            static const char *NOMS[F_N_ONGLETS] = {"amis", "demandes", "en-ligne", "rencontres", "chercher"};
            const int l0 = langue, t0 = theme;
            char nom[96];
            ecran = 0; manette = 1; inscrit = 1;
            for (theme = 0; theme < 2; ++theme) for (langue = 0; langue < 2; ++langue) {
                const char *th = theme ? "bleu" : "papier", *lg = langue ? "en" : "fr";
                page_amis = 1;
                for (int k = 0; k < F_N_ONGLETS; ++k) {
                    f_onglet = k; f_conv = 0;
                    snprintf(nom, sizeof nom, "amis-%s-%s-%s", NOMS[k], th, lg);
                    dessiner(&e, F_LIGNE0 + 2); ecrire_rgba(argv[2], nom, &e);
                }
                f_onglet = T_AMIS;
                snprintf(f_confirme, sizeof f_confirme, "Larajo2511");
                snprintf(f_msg, sizeof f_msg, tr("Retirer %s de vos amis ? Appuyez encore pour confirmer."), "Larajo2511"); f_msg_err = 1;
                snprintf(nom, sizeof nom, "amis-retirer-%s-%s", th, lg);
                dessiner(&e, F_LIGNE0 + 4 + 1); ecrire_rgba(argv[2], nom, &e);
                f_confirme[0] = 0; f_msg[0] = 0;
                f_conv = 1; snprintf(nom, sizeof nom, "amis-messages-%s-%s", th, lg);
                dessiner(&e, -1); ecrire_rgba(argv[2], nom, &e); f_conv = 0;
                page_amis = 0; snprintf(nom, sizeof nom, "accueil-%s-%s", th, lg);
                dessiner(&e, 1); ecrire_rgba(argv[2], nom, &e);
                ecran = 1; onglet = 0; snprintf(nom, sizeof nom, "reglages-%s-%s", th, lg);
                dessiner(&e, 2); ecrire_rgba(argv[2], nom, &e);
                ecran = 2; etape = 1; snprintf(nom, sizeof nom, "assistant-amis-%s-%s", th, lg);
                dessiner(&e, A_SUIVANT); ecrire_rgba(argv[2], nom, &e);
                ecran = 0;
            }
            langue = l0; theme = t0; page_amis = 0; manette = 0;
        }
        {   /* MANETTE : un parcours a la manette sur l'exemple, sans reseau (inscrit = 0 : aucune action ne part) ; la zone
             * active apres chaque touche est ecrite dans nav.txt */
            static const int P[] = {M_BAS, M_BAS, M_OK, M_BAS, M_DROITE, M_BAS, M_HAUT, M_HAUT, M_L1, M_BAS, M_BAS, M_GAUCHE, M_OK,
                                    M_DROITE, M_OK, M_RETOUR, M_R1, M_R1, M_R1, M_R1, M_BAS, M_BAS, M_RETOUR, M_BAS, M_BAS, M_OK,
                                    M_R1, M_BAS, M_BAS, M_BAS, M_BAS, M_BAS, M_RETOUR};
            static const char *PN[] = {"haut", "bas", "gauche", "droite", "croix", "rond", "L1", "R1", "options"};
            char pn[700];
            snprintf(pn, sizeof pn, "%s/nav.txt", argv[2]);
            FILE *nf = fopen(pn, "w");
            int s = -1, f0 = 0, j0 = 0;
            ecran = 0; page_amis = 0; f_conv = 0; inscrit = 0;
            for (size_t k = 0; nf && k < sizeof P / sizeof P[0]; ++k) {
                manette_action(P[k], &s, &f0, &j0);
                fprintf(nf, "%-6s -> ecran %d page %d onglet %d conv %d reglages %d zone %d %s%c", PN[P[k]], ecran, page_amis, f_onglet,
                        f_conv, onglet, s, f_confirme, 10);
            }
            if (nf) fclose(nf);
            saisie = 0; page_amis = 0; ecran = 0;
        }
        return 0;
    }
    /* ICONE (15 nov. 2026) : les fenetres prennent l'icone 1 de l'exe (u3_lanceur.rc, icone.ico : la jaquette
     * d'Uncharted 3, recadree sur Drake en petit) ; avant, la barre des taches montrait une fenetre vide */
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    /* PRESENCE-GARDE (23 nov. 2026) : fermer la fenetre ne quitte plus de soi-meme (SDL_EVENT_QUIT apres le dernier
     * SDL_EVENT_WINDOW_CLOSE_REQUESTED) : la croix est traitee ici, et pendant la partie elle reduit le lanceur */
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
    ev_annuaire = SDL_RegisterEvents(1);
    /* la meme taille a l'oeil quelle que soit l'echelle de Windows, sans deborder de l'ecran */
    SDL_DisplayID dpy = SDL_GetPrimaryDisplay();
    float k = SDL_GetDisplayContentScale(dpy);
    if (k < 1) k = 1;
    SDL_Rect u;
    if (SDL_GetDisplayUsableBounds(dpy, &u) && SW * k > u.w * 0.9f) k = u.w * 0.9f / SW;
    echelle = k;
    SDL_Window *win; SDL_Renderer *r;
    if (!SDL_CreateWindowAndRenderer(community_ui ? "Comunidad Obesa" : "Uncharted Multiplayer", (int)(SW * k), (int)(SH * k), SDL_WINDOW_BORDERLESS, &win, &r)) return 1;
    fenetre = win;
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SetWindowHitTest(win, zone, NULL);
    coins_arrondis(win);
    {   /* la qualite : au moins 2 fois la taille logique, plus si la fenetre est plus grande */
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        Q = (pw + SW - 1) / SW;
        if (Q < 2) Q = 2;
        if (Q > 3) Q = 3;
    }
    SDL_SetRenderLogicalPresentation(r, SW, SH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_Texture *tx = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, SW * Q, SH * Q);
    SDL_SetTextureScaleMode(tx, SDL_SCALEMODE_LINEAR);
    Img ecr = img_new(SW * Q, SH * Q);
    if (argc == 1 && community_ui && community_update_at_start(r, tx, &ecr)) {
        SDL_Quit();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--mesure-fenetre")) {   /* essais : une image complete dans la vraie fenetre */
        FILE *f = fopen(argv[2], "w");
        if (!f) return 1;
        double td = 0, tu = 0, tp = 0, mx = 0;
        LARGE_INTEGER a0, a1, a2, a3;
        for (int i = 0; i < 60; ++i) {
            SDL_PumpEvents();
            QueryPerformanceCounter(&a0); dessiner(&ecr, i & 1 ? 1 : -1);
            QueryPerformanceCounter(&a1); SDL_UpdateTexture(tx, NULL, ecr.p, SW * Q * 4);
            QueryPerformanceCounter(&a2); SDL_RenderClear(r); SDL_RenderTexture(r, tx, NULL, NULL); SDL_RenderPresent(r);
            QueryPerformanceCounter(&a3);
            const double k2 = 1000.0 / mf.QuadPart, tot = (a3.QuadPart - a0.QuadPart) * k2;
            if (i >= 5) { td += (a1.QuadPart - a0.QuadPart) * k2; tu += (a2.QuadPart - a1.QuadPart) * k2; tp += (a3.QuadPart - a2.QuadPart) * k2; if (tot > mx) mx = tot; }
        }
        int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(win, &pw, &ph);
        fprintf(f, "rendu %s, fenetre %dx%d px, echelle %.2f, Q=%d\ndessin %.1f ms, envoi %.1f ms, affichage %.1f ms, pire image %.1f ms\n",
                SDL_GetRendererName(r), pw, ph, echelle, Q, td / 55, tu / 55, tp / 55, mx);
        fclose(f);
        SDL_Quit();
        return 0;
    }
    SDL_Cursor *main_c = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER), *fleche = SDL_GetDefaultCursor();
    manette = SDL_HasGamepad();
    if (!community_ui) { HANDLE h = CreateThread(NULL, 0, annuaire_fil, NULL, 0, NULL); if (h) CloseHandle(h); }
    int sur = -1, appui = -1, sale = 1, fin = 0, jouer_apres_dl = 0;
    int rep_quoi = -1, stick_quoi = -1;                     /* MANETTE : la direction tenue (croix ou stick), a repeter */
    Uint64 rep_t = 0;
    if (dossier_pb) dg_ouvrir(dossier_pb);                  /* LANCEUR-DIAG : rien ne peut etre garde ici : le dire d'abord */
    else if (jeu_chiffre_examiner()) dg_ouvrir(DG_CHIFFRE); /* LANCEUR-DIAG : un jeu encore chiffre ne demarrera pas */
    else if (community_ui && !community_session[0]) ecran = COMMUNITY_ACCOUNT_PAGE;
    else if (!community_ui && !pseudo_valide(pseudo)) assistant_ouvrir();    /* 1er lancement (ou pseudo invalide) : l'assistant d'abord */
    maj_demarrer();                                         /* une version plus recente publiee ? */
    maj_veiller();                                          /* MAJ-ANNONCE : et plus tard, fenetre ouverte */
    journal_crash_demarrer();                               /* 15 nov. : la derniere partie a plante ? son journal au VPS */
    journaux_demarrer(JA_GEL | JA_COUPE | JA_PARTIE);       /* JOURNAUX-AUTO */
    if (argc == 2 && !strcmp(argv[1], "--essai-jouer")) {   /* essais (PRESENCE) : Jouer tout de suite, comme un clic */
        int f0 = 0, j0 = 0;
        jouer(&f0, &j0);
    }
    if (argc == 2 && !strcmp(argv[1], "--essai-installer") && !donnees_ok) telechargement_demarrer();   /* essais (RAPPORT-INSTALL) */
    Uint64 vu_a = 0;                                    /* l'heure de la derniere image du lanceur */
    LONG etat_dessine = -1;                              /* dl_etat a la derniere image : un changement redessine */
    while (!fin) {
        if (dl_etat != etat_dessine) { etat_dessine = dl_etat; sale = 1; }
        /* d'abord les evenements deja arrives, puis une seule image : l'affichage ne prend pas de retard sur la souris
         * (et jamais plus de 40 ms sans image si les evenements ne s'arretent pas) */
        SDL_PumpEvents();
        const int en_file = SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST) && SDL_GetTicks() - vu_a < 40;
        if (sale && !en_file) {
            presse = appui >= 0 && appui == sur;
            dessiner(&ecr, sur);
            SDL_UpdateTexture(tx, NULL, ecr.p, SW * Q * 4);
            SDL_RenderClear(r); SDL_RenderTexture(r, tx, NULL, NULL); SDL_RenderPresent(r);
            sale = 0; vu_a = SDL_GetTicks();
        }
        manettes_suivre();                               /* MANETTE : lachees pendant la partie, reprises apres */
        if (rep_quoi >= 0 && SDL_GetTicks() >= rep_t) {  /* MANETTE : une direction tenue se repete */
            int v = sur;
            manette_action(rep_quoi, &v, &fin, &jouer_apres_dl);
            sur = v; sale = 1; rep_t = SDL_GetTicks() + 110;
            continue;
        }
        if (maj_avant_jeu && dl_etat != 1) {             /* MAJ-REVOIR : recherche finie. 0 : a jour, ou pas de reponse */
            maj_avant_jeu = 0;
            if (dl_etat == 0) { sale = 1; jouer(&fin, &jouer_apres_dl); continue; }
        }
        if ((mc_a_faire || m102_a_faire) && (maj_etat == ME_OK || maj_etat == ME_DANS_JEU)) mc_a_faire = m102_a_faire = mc_question = mc_apres = 0;
        if (mc_a_faire && dl_etat == 0 && ecran != 2 && !jeu_suivi) { mc_a_faire = 0; mc_demarrer(); sale = 1; }   /* MAJ-CHERCHE */
        if (m102_a_faire && dl_etat == 0 && ecran != 2 && !jeu_suivi) {      /* MAJ-DIFF */
            m102_a_faire = 0; sale = 1;
            if (!m102_demarrer()) { m102_fait = 0; m102_finir(0); }
        }
        if (dl_etat == 2 && dl_quoi == 4) {              /* MAJ-DIFF : le passage est fini */
            dl_etat = 0; dl_quoi = 0; dl_total = mc_total; dl_fait = 0; sale = 1;
            m102_finir(jouer_apres_dl);
            if (jouer_apres_dl) { jouer_apres_dl = 0; jouer(&fin, &jouer_apres_dl); }
            continue;
        }
        if (dl_etat == 2 && dl_quoi == 3) {              /* MAJ-CHERCHE : la recherche est finie */
            dl_etat = 0; dl_quoi = 0; dl_total = mc_total; dl_fait = 0; sale = 1;
            mc_finir();
            if (jouer_apres_dl) { jouer_apres_dl = 0; jouer(&fin, &jouer_apres_dl); }
            continue;
        }
        if (dl_etat == 2) {                              /* donnees installees (ou pieces PC prises) : on continue comme Jouer */
            if (dl_quoi == 2) pieces_faites = 1; else donnees_ok = 1;
            dl_etat = 0; dl_quoi = 0; sale = 1;
            if (jouer_apres_dl) { jouer_apres_dl = 0; jouer(&fin, &jouer_apres_dl); }
            continue;
        }
        if (dl_etat == 4 && maj_pose_libre()) {          /* nouvelle version telechargee : on la pose et on se relance */
            if (maj_poser()) { ini_ecrire(); se_relancer(); fin = 1; }
            else {
                snprintf(dl_msg, sizeof dl_msg, "%s", tr("Mise à jour incomplète"));
                dl_etat = 3; sale = 1;
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Uncharted Multiplayer",
                    tr("La mise à jour n'a pas pu remplacer tous les fichiers. Fermez le jeu s'il est ouvert, puis cliquez sur Jouer."), fenetre);
            }
            continue;
        }
        rapport_installation_surveiller();               /* RAPPORT-INSTALL : installation figee depuis 5 min ? */
        SDL_Event ev;
        /* sans evenement : le telechargement avance (250 ms) ; un survol se reverifie aussi (80 ms), car Windows
         * n'envoie pas de mouvement de souris au-dessus des zones qui servent a deplacer la fenetre */
        int attente = dl_etat == 1 || dl_etat == 4 ? 250 : (sur >= 0 && !nav_manette) ? 80 : -1;
        if (rep_quoi >= 0 && (attente < 0 || attente > 30)) attente = 30;
        if (jeu_suivi && (attente < 0 || attente > 1000)) attente = 1000;   /* PRESENCE : le jeu suivi chaque seconde */
        if (jeu_suivre()) { sale = 1; if (ecran == 5) sur = nav_manette ? D_OK : -1; }   /* LANCEUR-DIAG : le jeu n'a pas demarre */
        if (dossier_pb && ecran != 5 && !jeu_suivi) {    /* LANCEUR-DIAG : l'ini ne s'ecrit plus (vu par ini_ecrire) */
            dg_ouvrir(dossier_pb); sur = nav_manette ? D_OK : -1; sale = 1;
        }
        if (renc_suivre()) sale = 1;                     /* RENC-SUIVI : les joueurs rencontres, relus si le jeu les a reecrits */
        if (!(attente < 0 ? SDL_WaitEvent(&ev) : SDL_WaitEventTimeout(&ev, attente))) {
            if (dl_etat == 1) sale = 1;
            if (!nav_manette) {                          /* a la manette, la zone active ne suit pas la souris */
                const int vise = sur >= 0 ? souris_zone(win, SW, SH, item_at) : -1;
                if (vise != sur) { sur = vise; sale = 1; SDL_SetCursor(sur >= 0 ? main_c : fleche); }
            }
            continue;
        }
        if (ev.type == ev_annuaire) {                    /* des nouvelles de l'annuaire ou de Discord */
            if (InterlockedExchange(&ini_a_ecrire, 0)) ini_ecrire();
            if (discord_etat == 2) discord_traiter();
            if (sec_rappel) {                            /* CODE-SECOURS : le fil de l'annuaire vient d'inscrire le pseudo */
                if (discord_nom[0] || !sec_dispo()) InterlockedExchange(&sec_rappel, 0);   /* Discord lie : pas besoin du code */
                else if (ecran == 0 && !page_amis && !jeu_suivi && dl_etat == 0 && !saisie) {   /* a l'accueil, rien en cours */
                    InterlockedExchange(&sec_rappel, 0);
                    sec_ouvrir(2);
                    sur = nav_manette ? C_OK : -1;
                }
            }
            imp_maj_vue();
            maj_signaler(win);                               /* MAJ-ANNONCE */
            sale = 1;
            continue;
        }
        SDL_ConvertEventToRenderCoordinates(r, &ev);    /* ---- le lanceur ---- */
        int vise = sur;
        switch (ev.type) {
        case SDL_EVENT_QUIT: fin = 1; break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: fin = fermer_pendant_jeu(); break;   /* PRESENCE-GARDE (Alt+F4, barre des taches) */
        case SDL_EVENT_WINDOW_EXPOSED: sale = 1; break;
        case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED: manette = SDL_HasGamepad(); pads_ouverts = 0; sale = 1; break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: {      /* MANETTE */
            const int bt = ev.gbutton.button;
            const int q = bt == SDL_GAMEPAD_BUTTON_DPAD_UP ? M_HAUT : bt == SDL_GAMEPAD_BUTTON_DPAD_DOWN ? M_BAS
                        : bt == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? M_GAUCHE : bt == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? M_DROITE
                        : bt == SDL_GAMEPAD_BUTTON_SOUTH ? M_OK : bt == SDL_GAMEPAD_BUTTON_EAST ? M_RETOUR
                        : bt == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? M_L1 : bt == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? M_R1
                        : bt == SDL_GAMEPAD_BUTTON_START ? M_START : -1;
            if (q < 0) break;
            if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP) { if (q == rep_quoi) rep_quoi = -1; break; }
            if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) break;        /* seulement la fenetre active */
            vise = sur; manette_action(q, &vise, &fin, &jouer_apres_dl); sale = 1;
            rep_quoi = q <= M_DROITE ? q : -1; rep_t = SDL_GetTicks() + 380;
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {                                        /* MANETTE : le stick gauche */
            static int ax, ay;
            if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) ax = ev.gaxis.value;
            else if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) ay = ev.gaxis.value;
            else break;
            const int q = ay < -20000 ? M_HAUT : ay > 20000 ? M_BAS : ax < -20000 ? M_GAUCHE : ax > 20000 ? M_DROITE : -1;
            if (q == stick_quoi) break;
            stick_quoi = q;
            if (q < 0) { rep_quoi = -1; break; }
            if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) break;
            vise = sur; manette_action(q, &vise, &fin, &jouer_apres_dl); sale = 1;
            rep_quoi = q; rep_t = SDL_GetTicks() + 380;
            break;
        }
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: if (!nav_manette) vise = -1; appui = -1; break;
        case SDL_EVENT_MOUSE_MOTION: nav_manette = 0; vise = item_at((int)ev.motion.x, (int)ev.motion.y); break;
        case SDL_EVENT_MOUSE_WHEEL:                                                  /* la liste de la page Amis */
            if (ecran == 0 && page_amis && !f_conv) { f_defile -= ev.wheel.y > 0 ? 1 : -1; if (f_defile < 0) f_defile = 0; sale = 1; }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (ev.button.button == SDL_BUTTON_LEFT) { appui = item_at((int)ev.button.x, (int)ev.button.y); sale = appui >= 0 || sale; }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (ev.button.button != SDL_BUTTON_LEFT) break;
            {
                const int mx = (int)ev.button.x, my = (int)ev.button.y, i = item_at(mx, my);
                if (i >= 0 && i == appui) { nav_manette = 0; clic(i, &fin, &jouer_apres_dl); sale = 1; }
                appui = -1;
                vise = item_at(mx, my);          /* l'ecran a pu changer sous la souris */
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (saisie == COMMUNITY_HOST_EDIT) {
                community_host_append(ev.text.text);
                sale = 1;
                break;
            }
            if (community_ui && ecran == COMMUNITY_ACCOUNT_PAGE) {
                if (community_focus) community_append(ev.text.text);
                sale = 1;
                break;
            }
            if (saisie == 1) {
                for (const char *c = ev.text.text; *c; ++c) {      /* un pseudo : regles PSN, 16 au plus */
                    size_t n = strlen(pseudo);
                    if (car_pseudo((unsigned char)*c) && n < 16) { pseudo[n] = *c; pseudo[n + 1] = 0; inscription_erreur[0] = 0; sec_msg[0] = 0; }
                }
                sale = 1;
            } else if (saisie == 6) {                          /* CODE-SECOURS : le code tape */
                sec_taper(ev.text.text);
                sale = 1;
            } else if (saisie == 4) {                          /* Chercher : un debut de pseudo (le fil de l'annuaire le lit) */
                EnterCriticalSection(&verrou);
                for (const char *c = ev.text.text; *c; ++c) {
                    size_t n = strlen(cherche);
                    if (car_pseudo((unsigned char)*c) && n < 16) { cherche[n] = *c; cherche[n + 1] = 0; }
                }
                LeaveCriticalSection(&verrou);
                f_defile = 0; sale = 1; SetEvent(reveil);
            } else if (saisie == 5) {                          /* un message */
                for (const char *c = ev.text.text; *c; ++c) {
                    size_t n = strlen(jtexte);
                    if ((unsigned char)*c >= 0x20 && n < 300) { jtexte[n] = *c; jtexte[n + 1] = 0; }
                }
                sale = 1;
            } else if (saisie == 3) {
                for (const char *c = ev.text.text; *c; ++c) {      /* l'ancien pseudo : tel quel, 16 au plus */
                    size_t n = strlen(imp_ancien);
                    if (car_pseudo((unsigned char)*c) && n < 16) { imp_ancien[n] = *c; imp_ancien[n + 1] = 0; imp_err[0] = 0; }
                }
                sale = 1;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (saisie == COMMUNITY_HOST_EDIT) {
                const SDL_Keycode key = ev.key.key;
                const size_t n = strlen(community_host_input);
                if (key == SDLK_ESCAPE) { community_host_error[0] = 0; saisie_fin(); }
                else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !ev.key.repeat) community_commit_host();
                else if (key == SDLK_BACKSPACE && n) {
                    community_host_input[n - 1] = community_host_error[0] = 0;
                } else if (key == SDLK_A && (ev.key.mod & SDL_KMOD_CTRL)) {
                    community_host_input[0] = community_host_error[0] = 0;
                } else if (key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                    char *text = SDL_GetClipboardText();
                    if (community_host_valid(text)) {
                        snprintf(community_host_input, sizeof community_host_input, "%s", text);
                        community_host_error[0] = 0;
                    } else snprintf(community_host_error, sizeof community_host_error, "Pegá solo la IPv4 del anfitrión.");
                    SDL_free(text);
                }
                sale = 1;
                break;
            }
            if (community_ui && ecran == COMMUNITY_ACCOUNT_PAGE) {
                const SDL_Keycode key = ev.key.key;
                if (key == SDLK_ESCAPE) clic(CO_BACK, &fin, &jouer_apres_dl);
                else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !ev.key.repeat) community_submit(0);
                else if (key == SDLK_TAB && !ev.key.repeat) {
                    const int next = community_focus == CO_USER ? CO_PASSWORD : CO_USER;
                    clic(next, &fin, &jouer_apres_dl);
                } else if (community_focus && key == SDLK_BACKSPACE) {
                    char *input = community_input();
                    size_t size = strlen(input);
                    if (size) {
                        do { --size; } while (size && ((unsigned char)input[size] & 0xc0) == 0x80);
                        input[size] = 0;
                    }
                } else if (community_focus && key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                    char *text = SDL_GetClipboardText();
                    if (text) { community_append(text); SecureZeroMemory(text, strlen(text)); SDL_free(text); }
                }
                sale = 1;
                break;
            }
            if (ecran == 2 && etape == 2 && ev.key.key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {   /* CODE-SECOURS : Ctrl+V colle le code */
                sec_coller(); sale = 1;
                break;
            }
            if (saisie) {
                char *const buf = saisie == 3 ? imp_ancien : saisie == 4 ? cherche : saisie == 5 ? jtexte : saisie == 6 ? sec_code : pseudo;
                size_t n = strlen(buf);
                if (ev.key.key == SDLK_BACKSPACE && n) {            /* un caractere UTF-8 entier */
                    EnterCriticalSection(&verrou);
                    do { --n; } while (n && ((unsigned char)buf[n] & 0xC0) == 0x80);
                    buf[n] = 0;
                    LeaveCriticalSection(&verrou);
                    if (saisie == 1) inscription_erreur[0] = 0;
                    if (saisie == 1 || saisie == 6) sec_msg[0] = 0;
                    if (saisie == 4) { f_defile = 0; SetEvent(reveil); }
                }
                else if (ev.key.key == SDLK_TAB && ecran == 2 && etape == 2) saisie_debut(saisie == 6 ? 1 : 6);   /* d'un champ a l'autre */
                else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                    if (ecran == 2) assistant_suivant();
                    else if (saisie == 3) { saisie_fin(); imp_commencer(imp_ancien); imp_maj_vue(); }
                    else if (saisie == 5) j_envoyer();              /* le message part, on continue d'ecrire */
                    else if (saisie == 4) SetEvent(reveil);
                    else saisie_fin();
                }
                else if (ev.key.key == SDLK_ESCAPE) saisie_fin();
                sale = 1;
            } else {                                                /* MANETTE : les fleches, Entree et Echap aussi */
                const SDL_Keycode k = ev.key.key;
                const int q = k == SDLK_UP ? M_HAUT : k == SDLK_DOWN ? M_BAS : k == SDLK_LEFT ? M_GAUCHE : k == SDLK_RIGHT ? M_DROITE
                            : k == SDLK_RETURN || k == SDLK_KP_ENTER ? M_OK : k == SDLK_ESCAPE ? M_RETOUR : -1;
                if (q >= 0) { vise = sur; manette_action(q, &vise, &fin, &jouer_apres_dl); sale = 1; }
            }
            break;
        default: break;
        }
        if (vise != sur) { sur = vise; sale = 1; SDL_SetCursor(sur >= 0 ? main_c : fleche); }
    }
    saisie_fin();
    manettes_fermer();
    SDL_Quit();
    return 0;
}
