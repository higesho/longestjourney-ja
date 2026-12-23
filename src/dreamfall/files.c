/*
 * .pak の差し替え。ゲームが pak の目次を読むときに、日本語にするファイルの「位置・大きさ」だけを
 * ファイルの終わりより後ろの仮の場所に書き換えて渡し、そこが読まれたら作っておいた中身を返す。
 * pak（tlj_pack0001）: 12 字の印, u32 節の数, u32 名前表の数, u32 字の表の長さ, 節 {位置, 大きさ, 子の基点, 名前の長さ, 続きの字の場所}×n, 字の表
 */
#include "dfjp.h"
static HANDLE (WINAPI *o_cf)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE) = CreateFileA;
static BOOL (WINAPI *o_rf)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED) = ReadFile;
static DWORD (WINAPI *o_gs)(HANDLE, LPDWORD) = GetFileSize;
static BOOL (WINAPI *o_ch)(HANDLE) = CloseHandle;
typedef struct { uint32_t node, off, size; const uint8_t *data; font_t *font; int dds; } vf_t;
typedef struct { char name[32]; HANDLE h; int ready; uint32_t vbase, vend, tab_end; vf_t v[80]; int n; } pak_t;
static pak_t g_pk[3] = { { "init.pak" }, { "common.pak" }, { "laidback.pak" } };
static CRITICAL_SECTION g_cs;
static uint8_t *g_loc; static uint32_t g_loclen;

/* ---- 文章: id <TAB> 日本語（\n \t \\ は 2 字で書く） */
typedef struct { uint32_t id; const char *s; } tr_t;
static tr_t *g_tr; static int g_ntr, g_ctr;
static int cmp_tr(const void *a, const void *b) { uint32_t x = ((tr_t*)a)->id, y = ((tr_t*)b)->id; return x < y ? -1 : x > y ? 1 : 0; }
static const char *tr(uint32_t id) { tr_t k, *r; k.id = id; r = g_ntr ? (tr_t*)bsearch(&k, g_tr, g_ntr, sizeof k, cmp_tr) : NULL; return r ? r->s : NULL; }
static void load_tsv(const char *d, uint32_t len)
{
    char *b = (char*)malloc(len + 1), *p = b, *e; int base = g_ntr;
    memcpy(b, d, len); b[len] = 0;
    if (len > 3 && !memcmp(b, "\xef\xbb\xbf", 3)) p += 3;
    for (; *p; p = e) {
        char *t, *o, *q; uint32_t id;
        e = strchr(p, '\n'); if (e) *e++ = 0; else e = p + strlen(p);
        if (*p == '#') continue;
        id = strtoul(p, &t, 16); if (t == p || *t != '\t') continue;
        o = q = ++t; { char *z = strchr(t, '\t'); if (z) *z = 0; }          /* 3 列目（英文など）は読まない */
        for (; *t && *t != '\r'; t++) {
            if (*t == '\\' && t[1]) { t++; *q++ = *t == 'n' ? '\n' : *t == 'r' ? '\r' : *t == 't' ? '\t' : *t; } else *q++ = *t;
        }
        *q = 0; if (!*o) continue;
        if (base) { tr_t k, *r; k.id = id; r = (tr_t*)bsearch(&k, g_tr, base, sizeof k, cmp_tr); if (r) { r->s = o; continue; } }
        if (g_ntr == g_ctr) { g_ctr = g_ctr ? g_ctr * 2 : 16384; g_tr = (tr_t*)realloc(g_tr, g_ctr * sizeof *g_tr); }
        g_tr[g_ntr].id = id; g_tr[g_ntr++].s = o;
    }
    qsort(g_tr, g_ntr, sizeof *g_tr, cmp_tr);
}
static void load_text(void)
{
    uint32_t n; const uint8_t *p = res(IDR_TEXT, &n); char path[MAX_PATH]; HANDLE h; DWORD got;
    if (p) load_tsv((const char*)p, n);
    /* 利用者が直した訳（任意）: ゲームのフォルダの dreamfall_jp.txt */
    lstrcpyA(path, g_gamedir); lstrcatA(path, "dreamfall_jp.txt");
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { char *b; n = GetFileSize(h, NULL); b = (char*)malloc(n + 1); if (ReadFile(h, b, n, &got, NULL)) load_tsv(b, got); free(b); CloseHandle(h); }
    dbg("text %d\n", g_ntr);
}
/* 元の表と同じ形で作り直す: 言語の頭, 件数, 字の長さ, {id, 位置}×n, 文字列 */
static void build_loc(const uint8_t *d, uint32_t len)
{
    uint32_t p = 0, n, pool, i, tot, head, w; const uint8_t *idx, *str; uint8_t *o; static uint8_t seen[0x10000 / 8]; uint32_t *cp; int nc = 0;
    for (i = 0; i < 2; i++) { p += 4 + *(uint32_t*)(d + p); if (p + 16 > len) return; }
    head = p; n = *(uint32_t*)(d + p); pool = *(uint32_t*)(d + p + 4); idx = d + p + 8; str = idx + n * 8;
    if ((uint64_t)p + 8 + (uint64_t)n * 8 + pool > len) return;
    for (tot = 0, i = 0; i < n; i++) { const char *s = tr(*(uint32_t*)(idx + i * 8)); if (!s) s = (const char*)str + *(uint32_t*)(idx + i * 8 + 4); tot += (uint32_t)strlen(s) + 1; }
    g_loclen = head + 8 + n * 8 + tot; o = (uint8_t*)malloc(g_loclen + 1);
    memcpy(o, d, head + 8); *(uint32_t*)(o + head + 4) = tot;
    cp = (uint32_t*)malloc(65536 * 4);
    for (i = 0x20; i < 0x17f; i++) if (i < 0x7f || i > 0xa0) { seen[i >> 3] |= 1 << (i & 7); cp[nc++] = i; }
    for (w = 0, i = 0; i < n; i++) {
        uint32_t id = *(uint32_t*)(idx + i * 8), l; const char *s = tr(id); const uint8_t *q;
        if (!s) s = (const char*)str + *(uint32_t*)(idx + i * 8 + 4);
        *(uint32_t*)(o + head + 8 + i * 8) = id; *(uint32_t*)(o + head + 8 + i * 8 + 4) = w;
        l = (uint32_t)strlen(s) + 1; memcpy(o + head + 8 + n * 8 + w, s, l); w += l;
        for (q = (const uint8_t*)s; *q; ) {
            uint32_t c = *q, k = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            if (k == 2) c = (c & 31) << 6 | (q[1] & 63); else if (k == 3) c = (c & 15) << 12 | (q[1] & 63) << 6 | (q[2] & 63);
            if (k < 4 && c >= 0x20 && !(seen[c >> 3] & 1 << (c & 7))) { seen[c >> 3] |= 1 << (c & 7); cp[nc++] = c; }
            while (k-- && *q) q++;
        }
    }
    g_loc = o; font_chars(cp, nc);
    dbg("localization %u -> %u, %u strings, %d chars\n", len, g_loclen, n, nc);
}

/* ---- 目次 */
static int code(int c)
{
    if (c >= 'A' && c <= 'Z') c += 32;
    if (c >= 'a' && c <= 'z') return c - 'a' + 1;
    if (c >= '0' && c <= '9') return c - '0' + 0x22;
    return c == '/' || c == '\\' ? 0x1b : c == ' ' ? 0x1d : c == '-' ? 0x1e : c == '_' ? 0x1f : c == '\'' ? 0x20 : c == '.' ? 0x21 : -1;
}
typedef struct { uint32_t off, size, base, len, name; } node_t;
static int lookup(const node_t *e, uint32_t n, const uint8_t *s, uint32_t sl, const char *name)
{
    uint32_t i; int pos = 0, len = (int)strlen(name);
    for (i = code(name[0]); i < n; i = e[i].base + code(name[pos])) {
        uint32_t q = e[i].name; pos++;
        while (pos < len && q < sl && s[q]) { if (s[q] != code(name[pos])) return -1; q++; pos++; }
        if (pos == len) return q < sl && !s[q] && e[i].size && e[i].len == (uint32_t)len ? (int)i : -1;
    }
    return -1;
}
static void add(pak_t *k, uint32_t node, uint32_t size, const uint8_t *data, font_t *f, int dds)
{
    vf_t *v = &k->v[k->n++]; v->node = node; v->size = size; v->data = data; v->font = f; v->dds = dds;
    v->off = k->vend; k->vend = (k->vend + size + 0x1ffff) & ~0x1ffffu;
}
static void prepare(pak_t *k, const char *path)
{
    static const char *face[3] = { "verdana", "trajanpro-regular", "trajanpro-bold" };
    static const int sz[10] = { 18, 20, 24, 30, 34, 38, 42, 48, 56, 72 };
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); uint32_t hd[6], fs, tl; DWORD got; uint8_t *t; int i, a, b; char nm[160];
    if (k->ready || h == INVALID_HANDLE_VALUE) { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); return; }
    k->ready = 1; fs = GetFileSize(h, NULL);
    if (!ReadFile(h, hd, 24, &got, NULL) || got != 24 || memcmp(hd, "tlj_pack0001", 12) || hd[3] > 1000000 || hd[5] > 50000000) { CloseHandle(h); return; }
    tl = hd[3] * 20 + hd[5]; t = (uint8_t*)malloc(tl);
    if (!ReadFile(h, t, tl, &got, NULL) || got != tl) { free(t); CloseHandle(h); return; }
    k->vbase = k->vend = (fs + 0x3ffff) & ~0x1ffffu;
#define LK(s) lookup((node_t*)t, hd[3], t + hd[3] * 20, hd[5], s)
    if ((i = LK("data/generated/config/universe/localization.dat")) >= 0) {
        node_t *e = (node_t*)t + i;
        if (!g_loc) { uint8_t *d = (uint8_t*)malloc(e->size + 4); SetFilePointer(h, e->off, NULL, FILE_BEGIN); if (ReadFile(h, d, e->size, &got, NULL) && got == e->size) build_loc(d, got); free(d); }
        if (g_loc) add(k, i, g_loclen, g_loc, NULL, 0);
    }
    if (g_loc) for (a = 0; a < 3; a++) for (b = 0; b < 10; b++) {
        int d, p; font_t *f;
        wsprintfA(nm, "art/gui/font/%s_en_%d.dat", face[a], sz[b]); d = LK(nm);
        wsprintfA(nm, "art/gui/font/%s_en_%d_0.tga", face[a], sz[b]); p = LK(nm);
        if (d < 0 || p < 0) continue;
        wsprintfA(nm, "art/gui/font/%s_en", face[a]); f = font_new(nm, sz[b]);
        { node_t *e = (node_t*)t + d; char o[128]; SetFilePointer(h, e->off, NULL, FILE_BEGIN); if (ReadFile(h, o, 128, &got, NULL) && got == 128) memcpy(f->name, o, 128); }   /* ページの名前の頭は元のまま */
        add(k, d, DATLEN, NULL, f, 0); add(k, p, f->ddslen, NULL, f, 1);
    }
    k->tab_end = 0x18 + hd[3] * 20; free(t); CloseHandle(h);
    dbg("%s: %d files, base %x end %x\n", k->name, k->n, k->vbase, k->vend);
}
static HANDLE WINAPI h_cf(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    HANDLE h = o_cf(n, a, s, sa, c, f, t); int i; const char *b;
    if (h == INVALID_HANDLE_VALUE || !n) return h;
    b = strrchr(n, '\\'); b = b ? b + 1 : n;
    for (i = 0; i < 3; i++) if (!lstrcmpiA(b, g_pk[i].name)) {
        EnterCriticalSection(&g_cs);
        if (!g_loc && !g_ntr) load_text();
        prepare(&g_pk[i], n); if (g_pk[i].n) g_pk[i].h = h;
        LeaveCriticalSection(&g_cs);
    }
    return h;
}
static pak_t *pak_of(HANDLE h) { int i; if (h) for (i = 0; i < 3; i++) if (g_pk[i].h == h) return &g_pk[i]; return NULL; }
static void vread(pak_t *k, uint32_t pos, uint8_t *b, uint32_t n)
{
    int i; memset(b, 0, n);
    for (i = 0; i < k->n; i++) {
        vf_t *v = &k->v[i]; uint32_t s = pos > v->off ? pos : v->off, e = pos + n < v->off + v->size ? pos + n : v->off + v->size; const uint8_t *d;
        if (s >= e) continue;
        if (v->font) { font_render(v->font); d = v->dds ? v->font->dds : v->font->dat; } else d = v->data;
        if (d) memcpy(b + (s - pos), d + (s - v->off), e - s);
    }
}
static BOOL WINAPI h_rf(HANDLE h, LPVOID buf, DWORD n, LPDWORD pr, LPOVERLAPPED ov)
{
    pak_t *k = pak_of(h); uint32_t pos; BOOL r; DWORD got = 0; int i;
    if (!k || !ov) return o_rf(h, buf, n, pr, ov);
    pos = ov->Offset;
    if (pos >= k->vbase) {
        EnterCriticalSection(&g_cs); vread(k, pos, (uint8_t*)buf, n); LeaveCriticalSection(&g_cs);
        ov->Internal = 0; ov->InternalHigh = n; if (pr) *pr = n;
        if (ov->hEvent) SetEvent(ov->hEvent);
        return TRUE;
    }
    r = o_rf(h, buf, n, pr, ov);
    if (pos >= k->tab_end) return r;
    if (!r && GetLastError() != ERROR_IO_PENDING) return r;
    if (!GetOverlappedResult(h, ov, &got, TRUE)) return FALSE;
    for (i = 0; i < k->n; i++) {
        uint32_t at = 0x18 + k->v[i].node * 20, x[2], j; x[0] = k->v[i].off; x[1] = k->v[i].size;
        for (j = 0; j < 8; j++) if (at + j >= pos && at + j < pos + got) ((uint8_t*)buf)[at + j - pos] = ((uint8_t*)x)[j];
    }
    if (pr) *pr = got;
    if (ov->hEvent) SetEvent(ov->hEvent);
    return TRUE;
}
static DWORD WINAPI h_gs(HANDLE h, LPDWORD hi) { pak_t *k = pak_of(h); if (k) { if (hi) *hi = 0; return k->vend; } return o_gs(h, hi); }
static BOOL WINAPI h_ch(HANDLE h) { pak_t *k = pak_of(h); if (k) k->h = NULL; return o_ch(h); }
void files_init(void) { InitializeCriticalSection(&g_cs); }
void *files_proc(const char *n, void *real)
{
    if (!strcmp(n, "CreateFileA")) { *(void**)&o_cf = real; return h_cf; }
    if (!strcmp(n, "ReadFile")) { *(void**)&o_rf = real; return h_rf; }
    if (!strcmp(n, "GetFileSize")) { *(void**)&o_gs = real; return h_gs; }
    if (!strcmp(n, "CloseHandle")) { *(void**)&o_ch = real; return h_ch; }
    return NULL;
}
