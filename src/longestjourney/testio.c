#include <intrin.h>
/*
 * 試験用（build.bat test のときだけ組み込む）。環境変数 TLJJP_TEST=1 のときだけ動く。
 * 窓には固有の題名「TLJJP-TEST <pid>」を付け、画面の外に置き、前面に出さない。実物のマウス・キーボードは使わない。
 * 共有メモリ "TLJJP_TESTIO": magic, req, ack, frame, path[260], ereq, eack, ev[4], drawn
 *  ev: 1 キー(VK) 2 移動(x,y) 3 左ボタン押す 4 離す 5 右押す 6 右離す 7 左の二度押し 8 文字
 */
#include "tljjp.h"
#include <stdarg.h>
#include <ddraw.h>
typedef struct { uint32_t magic; volatile int32_t req, ack, frame; char path[260]; volatile int32_t ereq, eack; int32_t ev[4]; volatile int32_t drawn; } shm_t;
static shm_t *g_shm; static HWND g_wnd; static int g_on; static POINT g_cur = { 320, 240 }; static HANDLE g_dh; static CRITICAL_SECTION g_cs;
void late_init(void);
static void put(HANDLE *h, const char *file, const char *t, int n)
{
    char p[MAX_PATH]; DWORD w; EnterCriticalSection(&g_cs);
    if (!*h) { wsprintfA(p, "%s_jp\\test\\%s", g_gamedir, file); *h = CreateFileA(p, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, 0, NULL); }
    WriteFile(*h, t, n, &w, NULL); LeaveCriticalSection(&g_cs);
}
void dbg(const char *fmt, ...)
{
    static HANDLE lh; char t[2048]; int n; va_list ap;
    if (!g_on) return;
    va_start(ap, fmt); n = _vsnprintf(t, sizeof t - 1, fmt, ap); va_end(ap); if (n < 0) n = sizeof t - 1;
    put(&lh, "log.txt", t, n);
}
/* 描いた文字の記録: 書体 \t 枠 \t 指定 \t 当たり \t 英文 \t 描いた文 */
void test_drawn(HDC dc, const char *s, int n, const wchar_t *out, const RECT *r, UINT f, int hit)
{
    static char b[40000]; char face[64]; TEXTMETRICA tm; int k, i; const char *q;
    if (!g_on) return;
    if (n < 0) n = lstrlenA(s); if (n > 9000) n = 9000;
    GetTextFaceA(dc, 64, face); GetTextMetricsA(dc, &tm);
    k = sprintf(b, "%s %d\t%d,%d,%d,%d\t%x\t%d\t", face, tm.tmHeight, r->left, r->top, r->right, r->bottom, f, hit);
    for (i = 0; i < n; i++) { char c = s[i]; if (c == '\r') { b[k++] = '\\'; b[k++] = 'r'; } else if (c == '\n') { b[k++] = '\\'; b[k++] = 'n'; } else if (c == '\t') { b[k++] = '\\'; b[k++] = 't'; } else b[k++] = c; }
    b[k++] = '\t';
    if (out) { char u[4]; for (; *out && k < 39000; out++) { int m; if (*out == '\n') { b[k++] = '\\'; b[k++] = 'n'; continue; } if (*out == '\r') continue; m = WideCharToMultiByte(CP_UTF8, 0, out, 1, u, 4, NULL, NULL); memcpy(b + k, u, m); k += m; } }
    b[k++] = '\n'; (void)q; put(&g_dh, "drawn.txt", b, k); g_shm->drawn++;
}
/* ---- 窓 */
static WNDPROC o_wp;
static LRESULT CALLBACK h_wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SETTEXT && l && strncmp((char*)l, "TLJJP-TEST", 10)) { char b[300]; wsprintfA(b, "TLJJP-TEST %u | %.200s", GetCurrentProcessId(), (char*)l); return CallWindowProcA(o_wp, h, m, w, (LPARAM)b); }
    if (m == WM_ACTIVATEAPP && !w) return 0;
    if (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE) return 0;
    if (m == WM_KILLFOCUS || m == WM_NCACTIVATE && !w) return m == WM_NCACTIVATE;
    return CallWindowProcA(o_wp, h, m, w, l);
}
static HWND (WINAPI *o_cw)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_cw(DWORD ex, LPCSTR cls, LPCSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l)
{
    char b[200]; HWND r; late_init();
    dbg("window %s | %s %x %d,%d %dx%d parent %p\n", (uintptr_t)cls > 0xffff ? cls : "#", t ? t : "", st, x, y, w, h, p);
    if (p && (st & WS_CHILD)) return o_cw(ex, cls, t, st, x, y, w, h, p, m, i, l);
    wsprintfA(b, "TLJJP-TEST %u | %s", GetCurrentProcessId(), t ? t : "");
    r = o_cw((ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW) & ~WS_EX_TOPMOST, cls, b, st & ~(WS_VISIBLE | WS_MAXIMIZE), -9000, 0, w, h, p, m, i, l);
    if (r) { if (!g_wnd) { g_wnd = r; o_wp = (WNDPROC)SetWindowLongA(r, GWL_WNDPROC, (LONG)h_wp); } SetWindowPos(r, HWND_BOTTOM, -9000, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | ((st & WS_VISIBLE) ? SWP_SHOWWINDOW : 0)); }
    return r;
}
static void InternalGetWindowTextA_(HWND h, char *b, int n);
static BOOL (WINAPI *o_sw)(HWND, int);
static BOOL WINAPI h_sw(HWND h, int c)    /* 開いた動作メニューには、本物と同じくすぐマウス移動を届ける */
{
    BOOL r = o_sw(h, c == SW_HIDE ? c : SW_SHOWNOACTIVATE); char b[40];
    if (c != SW_HIDE && (InternalGetWindowTextA_(h, b, 20), !strcmp(b, "FloatMenu"))) { POINT q = g_cur; MapWindowPoints(g_wnd, h, &q, 1); SendMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(q.x, q.y)); }
    return r;
}
static BOOL (WINAPI *o_swp)(HWND, HWND, int, int, int, int, UINT);
static BOOL WINAPI h_swp(HWND h, HWND a, int x, int y, int w, int t, UINT f) { if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) { char q[40]; InternalGetWindowTextA_(h, q, 20); if (q[0] == 'F') dbg("swp %s %d,%d %dx%d %x\n", q, x, y, w, t, f); } if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) return o_swp(h, a, x, y, w, t, f | SWP_NOACTIVATE); dbg("SetWindowPos %d,%d %dx%d %x\n", x, y, w, t, f); return o_swp(h, HWND_BOTTOM, -9000, 0, w, t, f | SWP_NOACTIVATE); }
static BOOL (WINAPI *o_mw)(HWND, int, int, int, int, BOOL);
static BOOL WINAPI h_mw(HWND h, int x, int y, int w, int t, BOOL b) { if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) return o_mw(h, x, y, w, t, b); dbg("MoveWindow %d,%d %dx%d\n", x, y, w, t); return o_mw(h, -9000, 0, w, t, b); }
static BOOL (WINAPI *o_swt)(HWND, LPCSTR);
static BOOL WINAPI h_swt(HWND h, LPCSTR t) { char b[300]; if (h != g_wnd) return o_swt(h, t); wsprintfA(b, "TLJJP-TEST %u | %.200s", GetCurrentProcessId(), t); return o_swt(h, b); }
static HWND g_foc;
static HWND WINAPI h_none(HWND h) { return h; }
static HWND WINAPI h_sf(HWND h) { HWND o = g_foc; g_foc = h; if (o && o != h) SendMessageA(o, WM_KILLFOCUS, (WPARAM)h, 0); if (h) SendMessageA(h, WM_SETFOCUS, (WPARAM)o, 0); return o; }
static BOOL WINAPI h_true(HWND h) { (void)h; return TRUE; }
static HWND WINAPI h_focus(void) { return g_foc ? g_foc : g_wnd; }
static HWND WINAPI h_top(void) { return g_wnd; }
static HWND g_cap; static HWND WINAPI h_scap(HWND h) { dbg("SetCapture %p\n", h); HWND o = g_cap; g_cap = h; return o; } static HWND WINAPI h_gcap(void) { return g_cap; } static BOOL WINAPI h_rcap(void) { dbg("ReleaseCapture\n"); g_cap = NULL; return TRUE; }
static BOOL WINAPI h_scp(int x, int y) { (void)x; (void)y; return TRUE; }
static BOOL WINAPI h_gcp(POINT *p) { *p = g_cur; if (g_wnd) ClientToScreen(g_wnd, p); return TRUE; }
static BOOL WINAPI h_clip(const RECT *r) { (void)r; return TRUE; }
static LONG WINAPI h_cds(void *a, DWORD b) { (void)a; (void)b; dbg("ChangeDisplaySettings\n"); return 0; }
static int WINAPI h_sc(BOOL b) { return b ? 0 : -1; }
static SHORT g_ks[256];
static SHORT WINAPI h_ks(int k) { return g_ks[k & 255]; }
static HRESULT (WINAPI *o_ddc)(GUID *, LPDIRECTDRAW *, IUnknown *);
static void vt(void *o, int i, void *h, void **old) { void **v = *(void***)o; DWORD p; if (v[i] == h) return; *old = v[i]; VirtualProtect(v + i, 4, PAGE_EXECUTE_READWRITE, &p); v[i] = h; VirtualProtect(v + i, 4, p, &p); }
static HRESULT (WINAPI *o_scl[2])(void *, HWND, DWORD), (WINAPI *o_sdm)(void *, DWORD, DWORD, DWORD, DWORD, DWORD), (WINAPI *o_dqi)(void *, const GUID *, void **);
static HRESULT WINAPI h_scl0(void *t, HWND h, DWORD f) { HRESULT r = o_scl[0](t, h, f); dbg("SetCooperativeLevel(1) %p %x -> %x\n", h, f, r); return r; }
static HRESULT WINAPI h_scl1(void *t, HWND h, DWORD f) { HRESULT r = o_scl[1](t, h, f); dbg("SetCooperativeLevel %p (wnd %p) %x -> %x\n", h, g_wnd, f, r); return r; }
static HRESULT WINAPI h_sdm(void *t, DWORD w, DWORD h, DWORD b, DWORD r, DWORD f) { HRESULT q = o_sdm(t, w, h, b, r, f); dbg("SetDisplayMode %ux%u %u -> %x\n", w, h, b, q); return q; }
static HRESULT WINAPI h_dqi(void *t, const GUID *g, void **o) { HRESULT r = o_dqi(t, g, o); dbg("ddraw QueryInterface %08x -> %x\n", g->Data1, r); if (!r && g->Data1 != 0x6C14DB80 && *o) { vt(*o, 20, h_scl1, (void**)&o_scl[1]); vt(*o, 21, h_sdm, (void**)&o_sdm); } return r; }
static HRESULT WINAPI h_ddc(GUID *g, LPDIRECTDRAW *d, IUnknown *u) { HRESULT r = o_ddc(g, d, u); dbg("DirectDrawCreate %x\n", r); if (!r) { vt(*d, 0, h_dqi, (void**)&o_dqi); vt(*d, 20, h_scl0, (void**)&o_scl[0]); } return r; }
/* ---- 画面: DX_DirectDraw_t::Sync の前に裏画面を取る */
typedef int (__fastcall *gbp_t)(void *, int, uint8_t **, long *); typedef void (__fastcall *rbp_t)(void *, int); typedef void *(*inst_t)(void); typedef DDPIXELFORMAT *(__fastcall *gpf_t)(void *, int);
static gbp_t x_gbp; static rbp_t x_rbp; static inst_t x_inst; static gpf_t x_gpf; static int (__fastcall *o_sync)(void *, int);
static void grab(void)
{
    void *s = x_inst(); uint8_t *p = NULL; long pitch = 0; int x, y, bpp; static uint8_t o[640 * 480 * 3]; HANDLE f; DWORD w; BITMAPFILEHEADER h = { 0 }; BITMAPINFOHEADER b = { 0 }; char path[260]; DDPIXELFORMAT *pf;
    lstrcpyA(path, g_shm->path); pf = x_gpf(s, 0); bpp = pf ? pf->dwRGBBitCount : 0;
    if (!x_gbp(s, 0, &p, &pitch) || !p) { dbg("grab: no backbuf\n"); return; }
    for (y = 0; y < 480; y++) for (x = 0; x < 640; x++) {
        uint8_t *q = o + (479 - y) * 1920 + x * 3; uint8_t *l = p + y * pitch;
        if (bpp == 32) memcpy(q, l + x * 4, 3);
        else { uint16_t v = ((uint16_t*)l)[x]; int g6 = pf->dwGBitMask == 0x7e0; q[0] = (v & 31) * 255 / 31; q[1] = g6 ? (v >> 5 & 63) * 255 / 63 : (v >> 5 & 31) * 255 / 31; q[2] = (v >> (g6 ? 11 : 10) & 31) * 255 / 31; }
    }
    x_rbp(s, 0);
    h.bfType = 0x4d42; h.bfOffBits = 54; h.bfSize = 54 + sizeof o; b.biSize = 40; b.biWidth = 640; b.biHeight = 480; b.biPlanes = 1; b.biBitCount = 24;
    f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(f, &h, 14, &w, NULL); WriteFile(f, &b, 40, &w, NULL); WriteFile(f, o, sizeof o, &w, NULL); CloseHandle(f);
}
void test_frame(uint8_t *p, int pitch, int w, int h, int bpp)
{
    HANDLE f; DWORD n; BITMAPFILEHEADER a = { 0 }; BITMAPINFOHEADER b = { 0 }; int y;
    if (!g_on || g_shm->req == g_shm->ack) return;
    a.bfType = 0x4d42; a.bfOffBits = 54; b.biSize = 40; b.biWidth = w; b.biHeight = -h; b.biPlanes = 1; b.biBitCount = (WORD)(bpp * 8);
    f = CreateFileA(g_shm->path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(f, &a, 14, &n, NULL); WriteFile(f, &b, 40, &n, NULL); for (y = 0; y < h; y++) WriteFile(f, p + y * pitch, w * bpp, &n, NULL); CloseHandle(f);
    g_shm->ack = g_shm->req;
}
static int __fastcall h_sync(void *t, int e) { (void)e; if (g_shm->req != g_shm->ack) { grab(); g_shm->ack = g_shm->req; } g_shm->frame++; return o_sync(t, 0); }
static void InternalGetWindowTextA_(HWND h, char *b, int n) { WCHAR w[64]; int i; w[0] = 0; InternalGetWindowText(h, w, 64); for (i = 0; i < n - 1 && w[i]; i++) b[i] = (char)w[i]; b[i] = 0; }
static DWORD WINAPI io(void *a)
{
    (void)a;
    for (;;) {
        { static int late; if (g_shm->req != g_shm->ack) { if (++late > 100 && x_inst) { grab(); g_shm->ack = g_shm->req; late = 0; } } else late = 0; }   /* 確認の窓などで画面の更新が止まっている間 */
        { static int n; if (++n > 40) { char b[16]; n = 0; if (g_wnd && IsWindow(g_wnd) && (InternalGetWindowTextA_(g_wnd, b, 11), strcmp(b, "TLJJP-TEST"))) { char t[200]; wsprintfA(t, "TLJJP-TEST %u", GetCurrentProcessId()); DefWindowProcA(g_wnd, WM_SETTEXT, 0, (LPARAM)t); } } }
        if (g_shm->ereq != g_shm->eack) {
            int *e = g_shm->ev; LPARAM l; HWND w = g_wnd;
            if (e[0] == 2) { g_cur.x = e[1]; g_cur.y = e[2]; }
            if (e[0] == 1 || e[0] == 8) w = g_foc && IsWindow(g_foc) ? g_foc : g_wnd;
            else if (g_cap && IsWindow(g_cap)) w = g_cap;
            else for (;;) { POINT q = g_cur; HWND c; MapWindowPoints(g_wnd, w, &q, 1); c = ChildWindowFromPointEx(w, q, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED); if (!c || c == w) break; w = c; }
            { POINT q = g_cur; MapWindowPoints(g_wnd, w, &q, 1); l = MAKELPARAM(q.x, q.y); }
            if (e[0] >= 2 && e[0] <= 4) { char c[64]; RECT r; GetWindowTextA(w, c, 64); GetWindowRect(w, &r); MapWindowPoints(NULL, g_wnd, (POINT*)&r, 2); dbg("ev %d at %d,%d -> %p '%s' %d,%d,%d,%d cap %p\n", e[0], g_cur.x, g_cur.y, w, c, r.left, r.top, r.right, r.bottom, g_cap); { HWND k = FindWindowExA(g_wnd, NULL, NULL, "FloatMenu"); GetWindowRect(k, &r); MapWindowPoints(NULL, g_wnd, (POINT*)&r, 2); dbg("  float %p vis %d en %d %d,%d,%d,%d\n", k, IsWindowVisible(k), IsWindowEnabled(k), r.left, r.top, r.right, r.bottom); } }
            switch (e[0]) {
            case 1: g_ks[e[1] & 255] = (SHORT)0x8000; PostMessageA(w, WM_KEYDOWN, e[1], 1 | MapVirtualKeyA(e[1], 0) << 16); Sleep(60); g_ks[e[1] & 255] = 0; PostMessageA(w, WM_KEYUP, e[1], 0xC0000001 | MapVirtualKeyA(e[1], 0) << 16); break;
            case 2: PostMessageA(w, WM_MOUSEMOVE, 0, l); break;
            case 3: g_ks[1] = (SHORT)0x8000; PostMessageA(w, WM_LBUTTONDOWN, MK_LBUTTON, l); break;
            case 4: g_ks[1] = 0; PostMessageA(w, WM_LBUTTONUP, 0, l); break;
            case 5: g_ks[2] = (SHORT)0x8000; PostMessageA(w, WM_RBUTTONDOWN, MK_RBUTTON, l); break;
            case 6: g_ks[2] = 0; PostMessageA(w, WM_RBUTTONUP, 0, l); break;
            case 7: PostMessageA(w, WM_LBUTTONDBLCLK, MK_LBUTTON, l); break;
            case 8: PostMessageA(w, WM_CHAR, e[1], 1); break;
            }
            g_shm->eack = g_shm->ereq;
        }
        Sleep(5);
    }
}
void testio_init(void)
{
    HANDLE h; InitializeCriticalSection(&g_cs);
    h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, "TLJJP_TESTIO"); g_shm = (shm_t*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    g_on = GetEnvironmentVariableA("TLJJP_TEST", NULL, 0) != 0; if (g_on) { g_shm->magic = 0x4a4c54; CreateThread(NULL, 0, io, NULL, 0, NULL); }
}
void testio_late(void)
{
    HMODULE d = GetModuleHandleA("dx_module.dll"); uint8_t *p;
    if (!g_on || !d) return;
    x_gbp = (gbp_t)GetProcAddress(d, "?GetBackBufPtr@DX_PrimarySurface_t@@QAEHAAPAEAAJ@Z"); x_rbp = (rbp_t)GetProcAddress(d, "?ReleaseBackBufPtr@DX_PrimarySurface_t@@QAEXXZ");
    x_inst = (inst_t)GetProcAddress(d, "?InstanceGet@DX_PrimarySurface_t@@SAPAV1@XZ"); x_gpf = (gpf_t)GetProcAddress(d, "?GetPixelformat@DX_PrimarySurface_t@@QAEPAU_DDPIXELFORMAT@@XZ");
    p = (uint8_t*)GetProcAddress(d, "?Sync@DX_DirectDraw_t@@QAEHXZ"); if (p) o_sync = detour(p, h_sync, 6);
    { char f[MAX_PATH]; HANDLE h; DWORD w; uint8_t *b = (uint8_t*)GetModuleHandleA(NULL); IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
      wsprintfA(f, "%s_jp\\test\\game_dump.bin", g_gamedir); h = CreateFileA(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(h, b, nt->OptionalHeader.SizeOfImage, &w, NULL); CloseHandle(h); dbg("dump %u\n", w); }
}
void *testio_proc(const char *n, void *r)
{
    if (!g_on) return NULL;
#define H(a, o, h) if (!strcmp(n, a)) { *(void**)&o = r; return h; }
#define S(a, h) if (!strcmp(n, a)) return h;
    H("CreateWindowExA", o_cw, h_cw) H("ShowWindow", o_sw, h_sw) H("SetWindowPos", o_swp, h_swp) H("MoveWindow", o_mw, h_mw) H("SetWindowTextA", o_swt, h_swt) H("DirectDrawCreate", o_ddc, h_ddc)
    S("SetFocus", h_sf) S("SetActiveWindow", h_none) S("SetCapture", h_scap) S("GetCapture", h_gcap) S("ReleaseCapture", h_rcap) S("SetForegroundWindow", h_true) S("BringWindowToTop", h_true) S("GetFocus", h_focus) S("GetActiveWindow", h_top) S("GetForegroundWindow", h_top)
    S("SetCursorPos", h_scp) S("GetCursorPos", h_gcp) S("ClipCursor", h_clip) S("ChangeDisplaySettingsA", h_cds) S("ShowCursor", h_sc) S("GetAsyncKeyState", h_ks) S("GetKeyState", h_ks)
    return NULL;
}
