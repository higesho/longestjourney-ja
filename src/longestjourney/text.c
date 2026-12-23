/*
 * 英文 → 日本語の差し替えと、日本語の描画。
 * ゲームは文字をすべて DrawTextA で描く（枠の大きさも DT_CALCRECT で決める）ので、ここだけで足りる。
 */
#include "tljjp.h"
#include <stdio.h>
void late_init(void);
/* ------------------------------------------------------- 訳の表 */
typedef struct { const char *en; int len; wchar_t *ja; int em, wrap, lh, rw, rh; } ent_t;
static ent_t *g_ent; static int *g_hash, g_n, g_mask;
static uint32_t hsh(const char *s, int n) { uint32_t h = 2166136261u; while (n--) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
static int unesc(char *p)                       /* \n \r \t \\ を戻す（英文側。改行は \n だけにそろえる） */
{
    char *o = p, *b = p;
    for (; *p; p++) if (*p == '\\' && p[1]) { p++; *o++ = *p == 'n' ? '\n' : *p == 'r' ? '\r' : *p == 't' ? '\t' : *p; } else *o++ = *p;
    *o = 0; return (int)(o - b);
}
static int norm(const char *s, int n, char *o)  /* CR を捨て、末尾の空白を落とす */
{
    int i, k = 0; for (i = 0; i < n; i++) if (s[i] != '\r') o[k++] = s[i];
    while (k && (o[k - 1] == ' ' || o[k - 1] == '\n' || o[k - 1] == '\t')) k--;
    return k;
}
static ent_t *tmpl(const char *b, int n);
static ent_t *find(const char *s, int n)
{
    static char b[16384]; uint32_t h; int k;
    if (!g_n || n <= 0 || n > (int)sizeof b) return NULL;
    n = norm(s, n, b); if (!n) return NULL;
    for (h = hsh(b, n); (k = g_hash[h & g_mask]) >= 0; h++) if (g_ent[k].len == n && !memcmp(g_ent[k].en, b, n)) return &g_ent[k];
    return tmpl(b, n);
}
static void add(ent_t *e) { uint32_t h = hsh(e->en, e->len); while (g_hash[h & g_mask] >= 0) h++; g_hash[h & g_mask] = (int)(e - g_ent); }
static void load(void)                          /* 1 行 = 英文 <TAB> 日本語（UTF-8。英文は cp1252 に直して比べる） */
{
    uint32_t len, i, rows = 0, ul = 0; const char *d = (const char*)res(IDR_TEXT, &len); char *t, *p, *q, *e, u[MAX_PATH]; wchar_t *w; FILE *uf;
    if (!d) return;
    /* ゲームのフォルダに longestjourney_jp.txt があれば、その訳を優先する（先に登録したものが勝つ） */
    wsprintfA(u, "%slongestjourney_jp.txt", g_gamedir); uf = fopen(u, "rb"); if (uf) { fseek(uf, 0, SEEK_END); ul = ftell(uf); fseek(uf, 0, SEEK_SET); if (ul > 4000000) ul = 0; }
    t = (char*)malloc(ul + len + 2); if (uf) { ul = (uint32_t)fread(t, 1, ul, uf); fclose(uf); if (ul >= 3 && !memcmp(t, "\xef\xbb\xbf", 3)) memset(t, '\n', 3); for (i = 0; i < ul; i++) if (t[i] == '\r' || !t[i]) t[i] = ' '; t[ul++] = '\n'; }
    memcpy(t + ul, d, len); len += ul; t[len] = 0; for (i = 0; i < len; i++) rows += t[i] == '\n';
    g_ent = (ent_t*)calloc(rows + 1, sizeof(ent_t)); for (g_mask = 1024; g_mask < (int)rows * 2; g_mask *= 2) ;
    g_hash = (int*)malloc(g_mask * 4); memset(g_hash, 0xff, g_mask * 4); g_mask--;
    for (p = t; *p; p = e + 1) {
        ent_t *x = &g_ent[g_n]; int n, m; char *a;
        e = strchr(p, '\n'); if (!e) break;
        *e = 0; q = strchr(p, '\t'); if (!q) continue;
        *q++ = 0; { size_t z = strlen(q); while (z && q[z - 1] == ' ') q[--z] = 0; } if (!*q) continue; unesc(p); unesc(q);
        n = MultiByteToWideChar(CP_UTF8, 0, p, -1, NULL, 0); w = (wchar_t*)malloc(n * 2); MultiByteToWideChar(CP_UTF8, 0, p, -1, w, n);
        a = (char*)malloc(n + 1); m = WideCharToMultiByte(1252, 0, w, -1, a, n + 1, NULL, NULL); free(w); if (m <= 0) continue;
        x->len = norm(a, m - 1, a); x->en = a; if (!x->len) continue;
        n = MultiByteToWideChar(CP_UTF8, 0, q, -1, NULL, 0); x->ja = (wchar_t*)malloc(n * 2); MultiByteToWideChar(CP_UTF8, 0, q, -1, x->ja, n);
        g_n++; add(x);
    }
    free(t); dbg("text %d rows\n", g_n);
}
/* %s・%i が 1 つ入る文（上書きの確認など）は前後の一致で探す。中身は毎回変わるので使い回しの枠に作る */
/* セーブの見出し「Chapter 1」「22:30:27 12/23/26」とその両方をつないだ形 → 「第1章」「2026/12/23 22:30:27」 */
static int stamp(const char *b, int n, wchar_t *w)
{
    char t[64]; int c = -1, h, m, s, mo, d, y, k = 0; const char *p = t;
    if (n < 9 || n > 40) return 0;
    memcpy(t, b, n); t[n] = 0;
    if (sscanf(p, "Chapter %d%n", &c, &k) == 1 && k) { p += k; if (*p == ' ') p++; else if (*p) return 0; } else { c = -1; p = t; }
    if (c > 14) return 0;
    if (c >= 0) w += c == 0 ? wsprintfW(w, L"プロローグ") : c == 14 ? wsprintfW(w, L"エピローグ") : wsprintfW(w, L"第%d章", c);
    if (!*p) return c >= 0;
    k = 0; if (sscanf(p, "%d:%d:%d %d/%d/%d%n", &h, &m, &s, &mo, &d, &y, &k) != 6 || p[k]) return 0;
    wsprintfW(w, L"%s%d/%02d/%02d %02d:%02d:%02d", c >= 0 ? L" " : L"", y < 100 ? y + 2000 : y, mo, d, h, m, s);
    return 1;
}
static ent_t *tmpl(const char *b, int n)
{
    static ent_t dyn[32]; static int nx; int i, k; wchar_t w[512]; ent_t *d;
    if (stamp(b, n, w)) {
        for (k = 0; k < 32; k++) if (dyn[k].len == n && !memcmp(dyn[k].en, b, n)) return &dyn[k];
        d = &dyn[nx++ & 31]; if (d->en) { free((void*)d->en); free(d->ja); } memset(d, 0, sizeof *d);
        d->en = (char*)malloc(n); memcpy((void*)d->en, b, n); d->len = n; d->ja = _wcsdup(w); return d;
    }
    for (i = 0; i < g_n; i++) {
        const char *e = g_ent[i].en, *p = strchr(e, '%'); const wchar_t *q; wchar_t *o; int a, z, m;
        if (!p || (p[1] != 's' && p[1] != 'i') || strchr(p + 1, '%')) continue;
        a = (int)(p - e); z = g_ent[i].len - a - 2; m = n - a - z;
        if (a < 6 || m < 0 || m > 500 || memcmp(b, e, a) || memcmp(b + n - z, p + 2, z) || !(q = wcschr(g_ent[i].ja, '%'))) continue;
        if (m && stamp(b + a, m, w)) m = (int)wcslen(w); else { m = m ? MultiByteToWideChar(CP_ACP, 0, b + a, m, w, 511) : 0; w[m] = 0; }
        for (k = 0; k < 32; k++) if (dyn[k].len == n && !memcmp(dyn[k].en, b, n)) return &dyn[k];
        d = &dyn[nx++ & 31]; if (d->en) { free((void*)d->en); free(d->ja); } memset(d, 0, sizeof *d);
        d->en = (char*)malloc(n); memcpy((void*)d->en, b, n); d->len = n; o = d->ja = (wchar_t*)malloc((wcslen(g_ent[i].ja) + m + 1) * 2);
        memcpy(o, g_ent[i].ja, (q - g_ent[i].ja) * 2); o += q - g_ent[i].ja; wcscpy(o, w); wcscpy(o + m, q + 2);
        return d;
    }
    return NULL;
}
/* ------------------------------------------------------- 字体 */
enum { GOTHIC, HAND, MINCHO, NFACE };
static const wchar_t *const FACE[NFACE] = { L"TLJJP Gothic", L"TLJJP Hand", L"TLJJP Mincho" };
typedef struct { HFONT h; int *w; int asc, hgt; } fnt_t;
static fnt_t g_f[NFACE][40]; static HDC g_dc;
static fnt_t *font(int face, int em)
{
    fnt_t *f; static int loaded; TEXTMETRICW tm;
    if (!loaded) { int i; loaded = 1; g_dc = CreateCompatibleDC(NULL); for (i = 0; i < NFACE; i++) { uint32_t l; DWORD k; const uint8_t *d = res(IDR_FONT1 + i, &l); if (d) AddFontMemResourceEx((void*)d, l, NULL, &k); } }
    if (em < 8) em = 8; if (em > 39) em = 39;
    f = &g_f[face][em]; if (f->h) return f;
    f->h = CreateFontW(-em, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, FACE[face]);
    f->w = (int*)malloc(65536 * 4); memset(f->w, 0xff, 65536 * 4); SelectObject(g_dc, f->h); GetTextMetricsW(g_dc, &tm); f->asc = tm.tmAscent; f->hgt = tm.tmHeight;
    return f;
}
static int cw(fnt_t *f, wchar_t c) { if (f->w[c] < 0) { SIZE z; SelectObject(g_dc, f->h); GetTextExtentPoint32W(g_dc, &c, 1, &z); f->w[c] = z.cx; } return f->w[c]; }
/* ------------------------------------------------------- 折り返し */
static int in(const wchar_t *s, wchar_t c) { for (; *s; s++) if (*s == c) return 1; return 0; }
static const wchar_t NOHEAD[] = L"、。，．・：；？！ー―…‥ゝゞヽヾ々）］｝」』】〕〉》”’ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ～〜％℃)]}!?,.:;%";
static const wchar_t NOTAIL[] = L"（［｛「『【〔〈《“‘([{";
static int hira(wchar_t c) { return c >= 0x3041 && c <= 0x309f; }
static int seg(wchar_t c, wchar_t n)             /* 文節の切れ目らしい所 */
{
    if (c <= 0x20 || n <= 0x20 || c == 0x3000) return 1;
    if (in(NOTAIL, c)) return 0;
    if (in(NOTAIL, n)) return 1;
    if (in(NOHEAD, n)) return 0;
    if (in(L"、。，．！？!?…―—」』）］】〉》", c)) return 1;
    if (in(L"がはを", c) && in(L"おご", n)) return 1;
    return hira(c) && !hira(n) && c != L'お' && c != L'ご';
}
static int can(wchar_t c, wchar_t n)             /* c と n の間で折ってよいか */
{
    if (c == ' ' || c == 0x3000) return n != ' ';
    if (n == ' ' || in(NOHEAD, n) || in(NOTAIL, c)) return 0;
    if (c < 0x2000 && n < 0x2000) return c == '-' && n != '-';
    if (c >= '0' && c <= '9') return 0;                                       /* 数字と助数詞 */
    if ((c == 0x2014 || c == 0x2015 || c == 0x2026) && c == n) return 0;
    return 1;
}
typedef struct { const wchar_t *s; int n, w; } line_t;
#define MAXL 80
static int wrap(fnt_t *f, const wchar_t *t, int width, line_t *L, int *mx)
{
    int n = 0; *mx = 0;
    for (;;) {
        const wchar_t *p = t; int w = 0, w2;
        while (*p && *p != '\n' && w + (w2 = cw(f, *p)) <= width) { w += w2; p++; }
        if (*p && *p != '\n' && p > t) {
            const wchar_t *b = p, *lim = p - 8, *s = NULL, *c = NULL;
            for (; b > t && !(c && b < lim); b--) { if (can(b[-1], *b)) { if (!c) c = b; if (width > 400 && seg(b[-1], *b)) { s = b; break; } } }
            if (s && s < lim) s = NULL;
            if (c) p = s ? s : c;
        } else if (*p && *p != '\n') p++;
        if (n < MAXL) { const wchar_t *e = p; int k, ww = 0; while (e > t && (e[-1] == ' ' || e[-1] == 0x3000) && *p != '\n') e--; for (k = 0; k < e - t; k++) ww += cw(f, t[k]); L[n].s = t; L[n].n = (int)(e - t); L[n].w = ww; if (ww > *mx) *mx = ww; n++; }
        if (!*p) break;
        if (*p == '\n') { p++; if (!*p) break; } else while (*p == ' ') p++;
        t = p;
    }
    return n;
}
/* ------------------------------------------------------- 描画 */
static int style(const LOGFONTA *lf, int h, int *em, int *lh)   /* 元の書体と高さ → 字体・大きさ・行の高さ */
{
    if (!strncmp(lf->lfFaceName, "Bradley", 7)) { *em = h >= 19 ? 17 : h >= 16 ? 15 : 14; *lh = *em + 4; return HAND; }
    if (h == 13) { *em = 15; *lh = 19; return HAND; }                          /* 本（Florentine Script 13） */
    if (h >= 18) { *em = 16; *lh = 19; } else { *em = h >= 14 ? 13 : 12; *lh = *em + 3; }
    return GOTHIC;
}
static void paint(HDC dc, fnt_t *f, const line_t *L, int n, int lh, const RECT *r, UINT fl, int y0)
{
    int W = r->right - r->left, H = r->bottom - r->top, i, x, y, key; BITMAPINFO bi = { 0 }; uint32_t *a, *b; HBITMAP ha, hb; HDC m1, m2; HGDIOBJ o1, o2, of; uint32_t kc, c = GetTextColor(dc); int cr = c & 255, cg = c >> 8 & 255, cb = c >> 16 & 255, dark;
    if (W <= 0 || H <= 0 || W > 2000 || H > 2000) return;
    bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    m1 = CreateCompatibleDC(NULL); m2 = CreateCompatibleDC(NULL); ha = CreateDIBSection(m1, &bi, 0, (void**)&a, NULL, 0); hb = CreateDIBSection(m2, &bi, 0, (void**)&b, NULL, 0);
    if (!ha || !hb) goto end;
    o1 = SelectObject(m1, ha); o2 = SelectObject(m2, hb); of = SelectObject(m1, f->h); SetTextColor(m1, 0xffffff); SetBkMode(m1, TRANSPARENT); memset(a, 0, W * H * 4);
    for (i = 0, y = y0; i < n; i++, y += lh) { x = fl & DT_CENTER ? (W - L[i].w) / 2 : fl & DT_RIGHT ? W - L[i].w : 0; TextOutW(m1, x, y + (lh - f->hgt) / 2, L[i].s, L[i].n); }
    BitBlt(m2, 0, 0, W, H, dc, r->left, r->top, SRCCOPY); GdiFlush();
    /* 四隅が同じ色なら透明色の上。前の字が残っていることがあるので塗り直し、縁は透明色と混ぜずに作る */
    kc = b[0] & 0xffffff; key = kc == (b[W - 1] & 0xffffff) && kc == (b[(H - 1) * W] & 0xffffff) && kc == (b[H * W - 1] & 0xffffff);
    dark = cr * 3 + cg * 6 + cb < 900;
    if (GetBkMode(dc) == OPAQUE) { uint32_t k = GetBkColor(dc); k = (k & 255) << 16 | (k & 0xff00) | (k >> 16 & 255); for (i = 0; i < W * H; i++) b[i] = k; key = 0; }   /* 選択中の行などは、背景色の帯の上に描く */
    dbg("paint %dx%d color %02x%02x%02x key %d %06x bk %d %06x\n", W, H, cr, cg, cb, key, kc, GetBkMode(dc), GetBkColor(dc));
    for (i = 0; i < W * H; i++) {
        int v = a[i] >> 8 & 255, R = b[i] >> 16 & 255, G = b[i] >> 8 & 255, B = b[i] & 255;
        if (key) {
            if (v < (dark ? 70 : 60)) { b[i] = kc; continue; }
            if (dark) { R = 178; G = 164; B = 136; } else { R = cr / 8; G = cg / 8; B = cb / 8; v = v * 5 / 4; if (v > 255) v = 255; }
        }
        R += (cr - R) * v / 255; G += (cg - G) * v / 255; B += (cb - B) * v / 255; b[i] = R << 16 | G << 8 | B;
    }
    BitBlt(dc, r->left, r->top, W, H, m2, 0, 0, SRCCOPY); GdiFlush();
    SelectObject(m1, of); SelectObject(m1, o1); SelectObject(m2, o2);
end:
    if (ha) DeleteObject(ha); if (hb) DeleteObject(hb); DeleteDC(m1); DeleteDC(m2);
}
#define SUBH 78                                                              /* 字幕の欄に入る高さ */
static int (WINAPI *o_dt)(HDC, LPCSTR, int, LPRECT, UINT);
static int draw(HDC dc, ent_t *e, LPRECT r, UINT f)
{
    LOGFONTA lf; TEXTMETRICA tm; int em, lh, face, n, mx, W = r->right - r->left, H = r->bottom - r->top, h; line_t L[MAXL]; fnt_t *ft;
    GetObjectA(GetCurrentObject(dc, OBJ_FONT), sizeof lf, &lf); GetTextMetricsA(dc, &tm); face = style(&lf, tm.tmHeight, &em, &lh);
    if (!(f & DT_WORDBREAK)) { if (f & DT_CALCRECT || W <= 0) W = 100000; }
    if (f & DT_CALCRECT) {
        for (;; em--, lh--) { ft = font(face, em); n = wrap(ft, e->ja, W, L, &mx); if (W < 500 || W > 1000 || n * lh <= SUBH || em <= 11) break; }
        e->em = em; e->lh = lh; e->wrap = W; e->rw = mx; e->rh = n * lh;
        r->right = r->left + mx; r->bottom = r->top + n * lh; return n * lh;
    }
    if (e->em && W == e->rw && H == e->rh) { ft = font(face, e->em); lh = e->lh; n = wrap(ft, e->ja, e->wrap, L, &mx); }
    else for (;; em--, lh--) { ft = font(face, em); n = wrap(ft, e->ja, W, L, &mx); if (n * lh <= H + 2 && mx <= W || em <= 9) break; }
    if (n == 2 && H <= 60 && W <= 200 && !wcschr(e->ja, '\n')) {              /* 名簿などの短い欄は、少し縮めて 1 行に収まるなら 1 行にする */
        int k, m2; for (k = em - 1; k >= 10 && k >= em - 3; k--) { fnt_t *t = font(face, k); if (wrap(t, e->ja, W, L, &m2) == 1) { ft = t; em = k; n = 1; mx = m2; break; } }
        if (n == 2) n = wrap(ft, e->ja, W, L, &mx);
    }
    h = n * lh; paint(dc, ft, L, n, lh, r, f, (f & DT_SINGLELINE) && (f & DT_VCENTER) ? (H - h) / 2 : wcslen(e->ja) == 19 && e->ja[4] == '/' && H >= h + 4 ? 4 : 0);   /* セーブの日時は、上の章の行と重ならないように少し下げる */
    dbg("draw em %d lines %d %dx%d in %dx%d\n", em, n, mx, h, W, H);
    return h;
}
#ifdef TLJJP_TEST
static int WINAPI h_dt(HDC dc, LPCSTR s, int n, LPRECT r, UINT f);
static void test_fit(void)                       /* test/fit.tsv（id 幅 高さ 字の高さ 書体 英文）の全部を実際の描画で test/fit/ に書き出す */
{
    char f[MAX_PATH], *t, *p, *e, *c[6]; FILE *q; long z; int i;
    if (!GetEnvironmentVariableA("TLJJP_FIT", NULL, 0)) return;
    wsprintfA(f, "%s_jp\\test\\fit.tsv", g_gamedir); q = fopen(f, "rb"); if (!q) return;
    fseek(q, 0, SEEK_END); z = ftell(q); fseek(q, 0, SEEK_SET); t = (char*)malloc(z + 1); fread(t, 1, z, q); t[z] = 0; fclose(q);
    for (p = t; *p && (e = strchr(p, '\n')); p = e + 1) {
        BITMAPINFO bi = { 0 }; BITMAPFILEHEADER bf = { 0x4d42 }; uint32_t *b; HDC m; HBITMAP h; RECT r = { 0 }; HFONT fo; int W, H;
        *e = 0; c[0] = p; for (i = 1; i < 6; i++) { c[i] = strchr(c[i - 1], '\t'); *c[i]++ = 0; }
        unesc(c[5]); W = atoi(c[1]); H = atoi(c[2]); bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        m = CreateCompatibleDC(NULL); h = CreateDIBSection(m, &bi, 0, (void**)&b, NULL, 0); SelectObject(m, h); for (i = 0; i < W * H; i++) b[i] = 0xd8c8a8;
        fo = CreateFontA(atoi(c[3]), 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, c[4]); SelectObject(m, fo); SetTextColor(m, 0); SetBkMode(m, TRANSPARENT); r.right = W; r.bottom = H;
        dbg("fit %s ", c[0]); h_dt(m, c[5], -1, &r, DT_WORDBREAK | DT_NOPREFIX | 0x840); GdiFlush();
        wsprintfA(f, "%s_jp\\test\\fit\\%s.bmp", g_gamedir, c[0]); q = fopen(f, "wb"); if (q) { bf.bfOffBits = 54; bf.bfSize = 54 + W * H * 4; fwrite(&bf, 14, 1, q); fwrite(&bi, 40, 1, q); fwrite(b, 4, W * H, q); fclose(q); }
        DeleteDC(m); DeleteObject(h); DeleteObject(fo);
    }
    dbg("fit end\n");
}
#endif
static int WINAPI h_dt(HDC dc, LPCSTR s, int n, LPRECT r, UINT f)
{
    ent_t *e; int v; RECT q; late_init();
#ifdef TLJJP_TEST
    { static int once; if (!once) { once = 1; test_fit(); } }
#endif
    if (!s || !r) return o_dt(dc, s, n, r, f);
#ifdef TLJJP_TEST
    { static int en = -1; if (en < 0) en = GetEnvironmentVariableA("TLJJP_EN", NULL, 0) != 0; if (en) { dbg("en %s | bk %d %06x color %06x f %x\n", s, GetBkMode(dc), GetBkColor(dc), GetTextColor(dc), f); return o_dt(dc, s, n, r, f); } }   /* 英語のままの見え方を比べる */
#endif
    q = *r; if (n < 0) n = lstrlenA(s);
    e = find(s, n); v = e ? draw(dc, e, r, f) : o_dt(dc, s, n, r, f);
#ifdef TLJJP_TEST
    test_drawn(dc, s, n, e ? e->ja : NULL, f & DT_CALCRECT ? r : &q, f, e != NULL);
#endif
    return v;
}
/* ------------------------------------------------------- 設定ファイルの文字（章の題・確認の文） */
static DWORD (WINAPI *o_ini)(LPCSTR, LPCSTR, LPCSTR, LPSTR, DWORD, LPCSTR);
static DWORD WINAPI h_ini(LPCSTR a, LPCSTR k, LPCSTR d, LPSTR o, DWORD n, LPCSTR f)
{
    DWORD v = o_ini(a, k, d, o, n, f); const char *t = NULL;
#ifdef TLJJP_TEST
    if (k && !strcmp(k, "bool_StartFullscreen")) t = "0";
    if (k && !strcmp(k, "str_Level") && GetEnvironmentVariableA("TLJJP_LEVEL", NULL, 0)) { GetEnvironmentVariableA("TLJJP_LEVEL", o, n); v = lstrlenA(o); }
    if (k && !strcmp(k, "str_Location") && GetEnvironmentVariableA("TLJJP_LOC", NULL, 0)) { GetEnvironmentVariableA("TLJJP_LOC", o, n); v = lstrlenA(o); }
#endif
    if (t) { lstrcpynA(o, t, n); v = lstrlenA(o); }
    dbg("ini [%s] %s = %s (%s)\n", a ? a : "", k ? k : "", o, f ? f : ""); return v;
}
/* 確認の窓など */
static int (WINAPI *o_mb)(HWND, LPCSTR, LPCSTR, UINT);
static int WINAPI h_mb(HWND h, LPCSTR t, LPCSTR c, UINT u)
{
    ent_t *a = t ? find(t, lstrlenA(t)) : NULL, *b = c ? find(c, lstrlenA(c)) : NULL; wchar_t w[2048], v[256]; dbg("MessageBox %x %s: %s\n", u, c ? c : "", t ? t : "");
#ifdef TLJJP_TEST
    if (GetEnvironmentVariableA("TLJJP_TEST", NULL, 0)) return (u & 15) == MB_YESNO ? IDYES : IDOK;
#endif
    if (!a) return o_mb(h, t, c, u);
    if (!b) MultiByteToWideChar(CP_ACP, 0, c ? c : "", -1, v, 256);
    lstrcpynW(w, a->ja, 2048); return MessageBoxW(h, w, b ? b->ja : v, u);
}
/* ------------------------------------------------------- 映像の中の文字（章題カードなど）: 1 コマ写すたびに下へ重ねる */
typedef struct { uint32_t w, h, dw, dh, frames, num, last, rate, div; } bink_t;
static void *(__stdcall *o_bo)(const char *, uint32_t); static int (__stdcall *o_bc)(bink_t *, void *, int, uint32_t, uint32_t, uint32_t, uint32_t);
static bink_t *g_bk; static char g_bkid[8];
static int g_bkttl;   /* 題を重ねる動画か。重ねるときは毎コマ全体を写させる（差分だけだと字の縁が重なって太る） */
static void *__stdcall h_bo(const char *n, uint32_t f)
{
#ifdef TLJJP_TEST
    { static int k; char l[200], *q; static char m[MAX_PATH]; int z = HIWORD(n) && !(f & 0x800000) ? lstrlenA(n) : 0;   /* 試験: 開く動画を TLJJP_BIKS の並びに順に差し替える */
      if (z > 8 && GetEnvironmentVariableA("TLJJP_BIKS", l, 200) && k * 5 + 4 <= lstrlenA(l)) { q = l + 5 * k++; lstrcpynA(m, n, MAX_PATH); memcpy(m + z - 8, q, 4); n = m; } }
#endif
    void *r = o_bo(n, f); const char *b;
    if (r && HIWORD(n) && !(f & 0x800000)) { for (b = n + lstrlenA(n); b > n && b[-1] != '\\' && b[-1] != '/'; b--) ; lstrcpynA(g_bkid, b, 5); g_bk = (bink_t*)r; { int i; for (g_bkttl = i = 0; i < g_n; i++) if (g_ent[i].en[0] == '@' && !strncmp(g_ent[i].en + 1, g_bkid, 4)) g_bkttl = 1; } dbg("bink %s\n", n); }
    return r;
}
static const uint8_t *mask(const wchar_t *t, int *w, int *h)     /* 字の濃さ（下位 = 字, 縁は描くときに作る） */
{
    static const wchar_t *last; static uint8_t *m; static int mw, mh; int i, W; HBITMAP b; HDC d; uint32_t *p; BITMAPINFO bi = { 0 }; fnt_t *f; HGDIOBJ o, q;
    if (last == t) { *w = mw; *h = mh; return m; }
    f = font(MINCHO, 26); for (W = 0, i = 0; t[i]; i++) W += cw(f, t[i]);
    mw = W + 8; mh = f->hgt + 8; bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = mw; bi.bmiHeader.biHeight = -mh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    d = CreateCompatibleDC(NULL); b = CreateDIBSection(d, &bi, 0, (void**)&p, NULL, 0); o = SelectObject(d, b); q = SelectObject(d, f->h); SetTextColor(d, 0xffffff); SetBkMode(d, TRANSPARENT); memset(p, 0, mw * mh * 4);
    TextOutW(d, 4, 4, t, i); GdiFlush(); free(m); m = (uint8_t*)malloc(mw * mh); for (i = 0; i < mw * mh; i++) m[i] = (uint8_t)p[i];
    SelectObject(d, q); SelectObject(d, o); DeleteObject(b); DeleteDC(d); last = t; *w = mw; *h = mh; return m;
}
static int __stdcall h_bc(bink_t *b, void *buf, int pitch, uint32_t H, uint32_t X, uint32_t Y, uint32_t f)
{
    int r = o_bc(b, buf, pitch, H, X, Y, b == g_bk && g_bkttl ? f | 0x4000000 : f), i, x, y, w, h, fmt = f & 15, bpp; float t;
    if (b != g_bk || !buf || !b->rate) return r;
    bpp = pitch >= (int)b->w * 4 ? 4 : pitch >= (int)b->w * 2 && (fmt == 9 || fmt == 10) ? 2 : 0; if (!bpp) return r;
    t = (float)b->num * b->div / b->rate;
    for (i = 0; i < g_n; i++) {
        const char *e = g_ent[i].en; float a, z, k; const uint8_t *m; int x0, y0;
        if (e[0] != '@' || strncmp(e + 1, g_bkid, 4) || sscanf(e + 6, "%f:%f", &a, &z) != 2 || t < a || t > z) continue;
        k = (t - a) / .8f; if ((z - t) / .5f < k) k = (z - t) / .5f; if (k > 1) k = 1;
        m = mask(g_ent[i].ja, &w, &h); x0 = X + ((int)b->w - w) / 2; y0 = Y + (int)b->h * 81 / 100 - h / 2;
        if (x0 < 0) x0 = 0;
        for (y = 1; y < h - 1 && y < (int)(Y + H) - y0; y++) for (x = 1; x < w - 1; x++) {
            const uint8_t *q = m + y * w + x; int v = *q, s = q[-1] + q[1] + q[-w] + q[w] + (q[-w - 1] + q[-w + 1] + q[w - 1] + q[w + 1]) / 2, R, G, B; uint8_t *p = (uint8_t*)buf + (y0 + y) * pitch + (x0 + x) * bpp; uint32_t c;
            if (!v && !s) continue;
            if (s > 255) s = 255; v = (int)(v * k); s = (int)(s * k * .85f);
            if (bpp == 4) { c = *(uint32_t*)p; R = c >> 16 & 255; G = c >> 8 & 255; B = c & 255; }
            else { c = *(uint16_t*)p; if (fmt == 10) { R = (c >> 11) << 3; G = (c >> 5 & 63) << 2; } else { R = (c >> 10 & 31) << 3; G = (c >> 5 & 31) << 3; } B = (c & 31) << 3; }
            R -= R * s / 255; G -= G * s / 255; B -= B * s / 255; R += (176 - R) * v / 255; G += (208 - G) * v / 255; B += (240 - B) * v / 255;
            if (bpp == 4) *(uint32_t*)p = R << 16 | G << 8 | B; else *(uint16_t*)p = (uint16_t)(fmt == 10 ? (R >> 3) << 11 | (G >> 2) << 5 | B >> 3 : (R >> 3) << 10 | (G >> 3) << 5 | B >> 3);
        }
    }
#ifdef TLJJP_TEST
    test_frame((uint8_t*)buf + Y * pitch + X * bpp, pitch, b->w, b->h, bpp);
#endif
    return r;
}
void text_init(void) { load(); }
void *text_proc(const char *n, void *r)
{
    if (!strcmp(n, "DrawTextA")) { o_dt = r; return h_dt; }
    if (!strcmp(n, "GetPrivateProfileStringA")) { o_ini = r; return h_ini; }
    if (!strcmp(n, "_BinkOpen@8")) { o_bo = r; return h_bo; }
    if (!strcmp(n, "_BinkCopyToBuffer@28")) { o_bc = r; return h_bc; }
    if (!strcmp(n, "MessageBoxA")) { o_mb = r; return h_mb; }
    return NULL;
}
