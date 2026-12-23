/*
 * 字体のファイルを作る（.dat = 字の表、_0.tga = 中身は DXT5 の DDS）。
 * 字形は同梱の BIZ UDPゴシック / BIZ UD明朝（OFL）から、文章に出てくる字だけを描く。
 */
#include "dfjp.h"
static uint32_t *g_cp; static int g_ncp;
void font_chars(const uint32_t *cp, int n)
{
    if (n > MAXG) { dbg("too many chars %d\n", n); n = MAXG; }
    g_cp = (uint32_t*)malloc(n * 4); memcpy(g_cp, cp, n * 4); g_ncp = n;
}
font_t *font_new(const char *face, int size)
{
    font_t *f = (font_t*)calloc(1, sizeof *f); int e;
    f->mincho = strstr(face, "trajan") != NULL; f->size = size; f->n = g_ncp; lstrcpynA(f->name, face, 128);
    for (e = size; e > 8; e--) {
        f->cw = e + e / 8 + 4; f->ch = e + e / 6 + 4;
        for (f->tw = 512; f->tw <= 4096; f->tw *= 2) { f->cols = f->tw / f->cw; f->th = ((f->n + f->cols - 1) / f->cols) * f->ch + 2; if (f->th <= f->tw) break; }
        if (f->tw <= 4096) break;
    }
    f->em = e; for (e = 256; e < f->th; e *= 2) ; f->th = e;
    f->ddslen = 128 + f->tw * f->th;
    return f;
}
static HDC g_dc;
int font_glyph(int mincho, int em, uint32_t c, uint8_t *out, int pitch, GLYPHMETRICS *gm)
{
    static HFONT fn[2]; static int last[2], loaded; static const MAT2 id = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } }; DWORD n; uint8_t *b; unsigned x, y, p; WORD gi; WCHAR wc = (WCHAR)c;
    if (!loaded) {
        int i; loaded = 1; g_dc = CreateCompatibleDC(NULL);
        for (i = 0; i < 2; i++) { uint32_t l; DWORD k; const uint8_t *d = res(i ? IDR_MINCHO : IDR_GOTHIC, &l); if (d) AddFontMemResourceEx((void*)d, l, NULL, &k); }
    }
    if (last[mincho] != em) {
        if (fn[mincho]) DeleteObject(fn[mincho]);
        fn[mincho] = CreateFontW(-em, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, mincho ? L"DFJP Mincho" : L"DFJP Gothic"); last[mincho] = em;
    }
    SelectObject(g_dc, fn[mincho]);
    if (GetGlyphIndicesW(g_dc, &wc, 1, &gi, GGI_MARK_NONEXISTING_GLYPHS) != 1 || gi == 0xffff) {
        /* 同梱の字体にない字（ø, é など）は Windows の標準の字体で描く */
        static HFONT fb[2]; static int fl[2];
        if (fl[mincho] != em) { if (fb[mincho]) DeleteObject(fb[mincho]); fb[mincho] = CreateFontW(-em, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, mincho ? L"Times New Roman" : L"Tahoma"); fl[mincho] = em; }
        SelectObject(g_dc, fb[mincho]);
        if (GetGlyphIndicesW(g_dc, &wc, 1, &gi, GGI_MARK_NONEXISTING_GLYPHS) != 1 || gi == 0xffff) return 0;
    }
    n = GetGlyphOutlineW(g_dc, c, GGO_GRAY8_BITMAP, gm, 0, NULL, &id);
    if (n == GDI_ERROR) return 0;
    if (!n) { gm->gmBlackBoxX = gm->gmBlackBoxY = 0; return 1; }
    b = (uint8_t*)malloc(n); GetGlyphOutlineW(g_dc, c, GGO_GRAY8_BITMAP, gm, n, b, &id); p = (gm->gmBlackBoxX + 3) & ~3;
    if (out) for (y = 0; y < gm->gmBlackBoxY; y++) for (x = 0; x < gm->gmBlackBoxX; x++) out[y * pitch + x] = b[y * p + x];
    free(b); return 1;
}
void font_render(font_t *f)
{
    uint8_t *a, *o; int32_t *d; int i, x, y, nn = 0;
    if (f->dat) return;
    f->dat = (uint8_t*)calloc(1, DATLEN); a = (uint8_t*)calloc(1, f->tw * f->th);
    memcpy(f->dat, f->name, 128); d = (int32_t*)(f->dat + 140);
    for (i = 0; i < f->n; i++) {
        GLYPHMETRICS gm; int cx = nn % f->cols * f->cw + 1, cy = nn / f->cols * f->ch + 1, w, h; int32_t *g = d + nn * 15; float *u = (float*)(g + 9); uint8_t cell[128 * 128];
        memset(cell, 0, sizeof cell);
        if (!font_glyph(f->mincho, f->em, g_cp[i], cell, 128, &gm)) { dbg("no glyph %x\n", g_cp[i]); continue; }
        w = gm.gmBlackBoxX; h = gm.gmBlackBoxY; if (w > f->cw - 3) w = f->cw - 3; if (h > f->ch - 3) h = f->ch - 3;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) a[(cy + 1 + y) * f->tw + cx + 1 + x] = cell[y * 128 + x] * 255 / 64;
        g[0] = g_cp[i]; g[1] = h; g[2] = w ? gm.gmptGlyphOrigin.y : 0; g[5] = gm.gmCellIncX; g[6] = w ? gm.gmptGlyphOrigin.x - 1 : 0; g[7] = w ? w + 2 : 2; g[8] = h ? h + 2 : 2;
        u[0] = (float)cx / f->tw; u[1] = (float)cy / f->th; u[2] = (float)(cx + g[7]) / f->tw; u[3] = (float)(cy + g[8]) / f->th;
        nn++;
    }
    { uint32_t *h = (uint32_t*)(f->dat + 128); h[0] = f->size; h[1] = 1; h[2] = nn; }
    o = (uint8_t*)calloc(1, f->ddslen); f->dds = o;
    { uint32_t *h = (uint32_t*)o; h[0] = 0x20534444; h[1] = 124; h[2] = 0x81007; h[3] = f->th; h[4] = f->tw; h[5] = f->tw * f->th; h[6] = 0; h[7] = 0; h[19] = 32; h[20] = 4; h[21] = 0x35545844; h[27] = 0x1000; }
    o += 128;
    for (y = 0; y < f->th; y += 4) for (x = 0; x < f->tw; x += 4, o += 16) {     /* 色は白、濃さは 0〜255 の 8 段 */
        uint64_t v = 0; int k; static const uint8_t ix[8] = { 1, 7, 6, 5, 4, 3, 2, 0 };
        for (k = 0; k < 16; k++) v |= (uint64_t)ix[(a[(y + k / 4) * f->tw + x + (k & 3)] * 7 + 127) / 255] << (k * 3);
        o[0] = 255; o[1] = 0; memcpy(o + 2, &v, 6); *(uint32_t*)(o + 8) = 0xffffffff; *(uint32_t*)(o + 12) = 0;
    }
    free(a); dbg("font %s %d: em %d, %d glyphs, %dx%d\n", f->name, f->size, f->em, nn, f->tw, f->th);
}
