/*
 * テスト用（build.bat test のときだけ組み込む）。環境変数 DFJP_TEST=1 のときだけ動く。
 * 窓には固有の題名「DFJP-TEST <pid>」を付け、画面の外に置き、前面に出さない。実物のマウス・キーボードは使わない。
 * 共有メモリ "DFJP_TESTIO2": magic, req, ack, frame, path[260], ereq, eack, ev[4], w, h, movie[260]
 *  ev: 1 キー押す(DIK) 2 離す 3 マウス移動(dx,dy) 4 ボタン押す(n) 5 離す 6 ホイール(d)
 */
#include "dfjp.h"
#include <stdarg.h>
#define DIRECTINPUT_VERSION 0x0800
#define COBJMACROS
#include <d3d9.h>
#include <dinput.h>
#pragma comment(lib, "advapi32.lib")
typedef struct { uint32_t magic; volatile int32_t req, ack, frame; char path[260]; volatile int32_t ereq, eack; int32_t ev[4]; volatile int32_t w, h; char movie[260]; } shm_t;
static shm_t *g_shm; static HWND g_wnd; static int g_on;
void dbg(const char *fmt, ...)
{
    static HANDLE lh; char p[MAX_PATH], t[2048]; int n; DWORD w; va_list ap; static CRITICAL_SECTION cs; static int init;
    if (!g_on) return;
    if (!init) { InitializeCriticalSection(&cs); init = 1; }
    EnterCriticalSection(&cs);
    if (!lh) { wsprintfA(p, "%s_jp\\test\\log.txt", g_gamedir); lh = CreateFileA(p, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, 0, NULL); }
    va_start(ap, fmt); n = _vsnprintf(t, sizeof t - 1, fmt, ap); va_end(ap); if (n < 0) n = sizeof t - 1;
    WriteFile(lh, t, n, &w, NULL); LeaveCriticalSection(&cs);
}
static void *vt(void *obj, int i, void *hook)
{
    void **v = *(void***)obj, *o = v[i]; DWORD old;
    if (o == hook) return NULL;
    VirtualProtect(v + i, 4, PAGE_READWRITE, &old); v[i] = hook; VirtualProtect(v + i, 4, old, &old); return o;
}
/* ---- 窓 */
static void size(DWORD st, DWORD ex, int *w, int *h)      /* 中身の大きさを DFJP_RES にする */
{ char v[16]; RECT r = { 0, 0, 0, 0 }; if (GetEnvironmentVariableA("DFJP_RES", v, 16) && sscanf(v, "%dx%d", &r.right, &r.bottom) == 2) { AdjustWindowRectEx(&r, st, FALSE, ex); *w = r.right - r.left; *h = r.bottom - r.top; } }
static HWND (WINAPI *o_cw)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_cw(DWORD ex, LPCSTR cls, LPCSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l)
{
    char b[200]; HWND r;
    dbg("window %s | %s %x %d,%d %dx%d\n", (uintptr_t)cls > 0xffff ? cls : "#", t ? t : "", st, x, y, w, h);
    if (p || (uintptr_t)cls <= 0xffff) return o_cw(ex, cls, t, st, x, y, w, h, p, m, i, l);
    wsprintfA(b, "DFJP-TEST %u | %s", GetCurrentProcessId(), t ? t : "");
    size(st, ex, &w, &h);
    r = o_cw((ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW) & ~WS_EX_TOPMOST, cls, b, st & ~(WS_VISIBLE | WS_MAXIMIZE), -9000, 0, w, h, p, m, i, l);
    if (r) { g_wnd = r; SetWindowPos(r, HWND_BOTTOM, -9000, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); }
    return r;
}
static BOOL (WINAPI *o_sw)(HWND, int);
static BOOL WINAPI h_sw(HWND h, int c) { return o_sw(h, c == SW_HIDE ? c : SW_SHOWNOACTIVATE); }
static BOOL WINAPI h_swp(HWND h, HWND a, int x, int y, int w, int t, UINT f) { (void)a; (void)x; (void)y; if (!(f & SWP_NOSIZE)) size(GetWindowLongA(h, GWL_STYLE), GetWindowLongA(h, GWL_EXSTYLE), &w, &t); return SetWindowPos(h, HWND_BOTTOM, -9000, 0, w, t, f | SWP_NOACTIVATE); }
static HWND WINAPI h_none(HWND h) { return h; }
static BOOL WINAPI h_true(HWND h) { (void)h; return TRUE; }
static HWND WINAPI h_focus(void) { return g_wnd; }
static BOOL WINAPI h_scp(int x, int y) { (void)x; (void)y; return TRUE; }
static BOOL WINAPI h_clip(const RECT *r) { (void)r; return TRUE; }
static LONG WINAPI h_cds(void *a, DWORD b) { (void)a; (void)b; dbg("ChangeDisplaySettings\n"); return 0; }
static int WINAPI h_mb(HWND h, LPCSTR t, LPCSTR c, UINT u) { (void)h; (void)u; dbg("MessageBox %s: %s\n", c ? c : "", t ? t : ""); return IDOK; }
static int WINAPI h_sc(BOOL b) { return b ? 0 : -1; }
/* ---- 画面 */
static HRESULT (WINAPI *o_present)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT (WINAPI *o_reset)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static HRESULT (WINAPI *o_cdev)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
static void shot(IDirect3DDevice9 *d)
{
    IDirect3DSurface9 *bb = NULL, *rt = NULL, *sm = NULL; D3DSURFACE_DESC ds; D3DLOCKED_RECT lr; HRESULT r;
    BITMAPFILEHEADER fh = {0}; BITMAPINFOHEADER ih = {0}; FILE *o; UINT y;
    if (IDirect3DDevice9_GetBackBuffer(d, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) return;
    IDirect3DSurface9_GetDesc(bb, &ds); g_shm->w = ds.Width; g_shm->h = ds.Height;
    IDirect3DDevice9_CreateRenderTarget(d, ds.Width, ds.Height, D3DFMT_X8R8G8B8, 0, 0, FALSE, &rt, NULL);
    IDirect3DDevice9_CreateOffscreenPlainSurface(d, ds.Width, ds.Height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &sm, NULL);
    if (rt && sm && !(r = IDirect3DDevice9_StretchRect(d, bb, NULL, rt, NULL, D3DTEXF_NONE)) && !(r = IDirect3DDevice9_GetRenderTargetData(d, rt, sm)) && !IDirect3DSurface9_LockRect(sm, &lr, NULL, D3DLOCK_READONLY)) {
        if ((o = fopen(g_shm->path, "wb")) != NULL) {
            fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + ds.Width * ds.Height * 4;
            ih.biSize = sizeof ih; ih.biWidth = ds.Width; ih.biHeight = -(LONG)ds.Height; ih.biPlanes = 1; ih.biBitCount = 32;
            fwrite(&fh, sizeof fh, 1, o); fwrite(&ih, sizeof ih, 1, o);
            for (y = 0; y < ds.Height; y++) fwrite((char*)lr.pBits + y * lr.Pitch, 4, ds.Width, o);
            fclose(o);
        }
        IDirect3DSurface9_UnlockRect(sm);
    }
    if (rt) IDirect3DSurface9_Release(rt); if (sm) IDirect3DSurface9_Release(sm); IDirect3DSurface9_Release(bb);
}
static HRESULT WINAPI h_present(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r)
{
    g_shm->frame++;
    if (g_shm->req != g_shm->ack) { int q = g_shm->req; shot(d); g_shm->ack = q; }
    { HRESULT q = o_present(d, a, b, w, r); static HRESULT last; if (q != last) dbg("Present %x frame %d\n", q, g_shm->frame); last = q; return q; }
}
static void win(D3DPRESENT_PARAMETERS *p)
{
    dbg("d3d %dx%d fmt %d windowed %d ms %d\n", p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat, p->Windowed, p->MultiSampleType);
    p->Windowed = TRUE; p->FullScreen_RefreshRateInHz = 0; p->PresentationInterval = D3DPRESENT_INTERVAL_ONE;
}
static HRESULT WINAPI h_reset(IDirect3DDevice9 *d, D3DPRESENT_PARAMETERS *p) { HRESULT r; win(p); r = o_reset(d, p); dbg("Reset %x\n", r); return r; }
static HRESULT WINAPI h_cdev(IDirect3D9 *o, UINT a, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *p, IDirect3DDevice9 **out)
{
    HRESULT r; void *q; int n;
    win(p);
    for (n = 0; n < 60; n++) { r = o_cdev(o, a, t, w, f, p, out); dbg("CreateDevice %x\n", r); if (r != 0x88760868) break; Sleep(1000); }   /* ほかのゲームが全画面を占有している間は待つ */
    if (!r && *out) { if ((q = vt(*out, 17, h_present)) != NULL) *(void**)&o_present = q; if ((q = vt(*out, 16, h_reset)) != NULL) *(void**)&o_reset = q; }
    return r;
}
static IDirect3D9 *(WINAPI *o_d3d)(UINT);
static IDirect3D9 *WINAPI h_d3d(UINT v) { IDirect3D9 *d = o_d3d(v); void *q; dbg("Direct3DCreate9 %p\n", d); if (d && (q = vt(d, 16, h_cdev)) != NULL) *(void**)&o_cdev = q; return d; }
/* ---- 入力 */
static uint8_t g_key[256]; static LONG g_dx, g_dy, g_dz; static uint8_t g_btn[8];
static struct { int mouse; DIDEVICEOBJECTDATA d; } g_q[256]; static int g_qr, g_qw; static DWORD g_seq; static CRITICAL_SECTION g_ics;
static IDirectInputDevice8A *g_dev[16]; static int g_kind[16], g_nd;
static void push(int mouse, DWORD ofs, DWORD data) { int n = (g_qw + 1) & 255; if (n == g_qr) return; memset(&g_q[g_qw].d, 0, sizeof g_q[0].d); g_q[g_qw].mouse = mouse; g_q[g_qw].d.dwOfs = ofs; g_q[g_qw].d.dwData = data; g_q[g_qw].d.dwTimeStamp = GetTickCount(); g_q[g_qw].d.dwSequence = ++g_seq; g_qw = n; }
static int kind(void *d) { int i; for (i = 0; i < g_nd; i++) if (g_dev[i] == d) return g_kind[i]; return 0; }
static HRESULT WINAPI h_state(IDirectInputDevice8A *d, DWORD cb, LPVOID p)
{
    int k = kind(d); static int once[4]; if (!once[k]) { once[k] = 1; dbg("GetDeviceState kind %d cb %d\n", k, cb); }
    memset(p, 0, cb); EnterCriticalSection(&g_ics);
    if (k == 1 && cb == 256) memcpy(p, g_key, 256);
    if (k == 2 && cb >= 16) { LONG *m = (LONG*)p; m[0] = g_dx; m[1] = g_dy; m[2] = g_dz; g_dx = g_dy = g_dz = 0; memcpy(m + 3, g_btn, cb - 12 < 8 ? cb - 12 : 8); }
    LeaveCriticalSection(&g_ics); return DI_OK;
}
static HRESULT WINAPI h_data(IDirectInputDevice8A *d, DWORD cb, LPDIDEVICEOBJECTDATA o, LPDWORD n, DWORD f)
{
    int k = kind(d), i, w; DWORD c = 0; static int once[4]; if (!once[k]) { once[k] = 1; dbg("GetDeviceData kind %d cb %d\n", k, cb); }
    EnterCriticalSection(&g_ics);
    for (i = w = g_qr; i != g_qw; i = (i + 1) & 255) {
        if (k && g_q[i].mouse == k - 1 && (!o || c < *n)) { if (o) memcpy((char*)o + c * cb, &g_q[i].d, cb < sizeof g_q[i].d ? cb : sizeof g_q[i].d); c++; if (!(f & DIGDD_PEEK)) continue; }
        if (w != i) g_q[w] = g_q[i]; w = (w + 1) & 255;
    }
    g_qw = w; *n = c; LeaveCriticalSection(&g_ics); return DI_OK;
}
static HRESULT WINAPI h_ok(void *d) { (void)d; return DI_OK; }
static HRESULT WINAPI h_coop(void *d, HWND w, DWORD f) { (void)d; (void)w; (void)f; return DI_OK; }
static HRESULT WINAPI h_note(void *d, HANDLE e) { (void)d; dbg("SetEventNotification %p\n", e); return DI_OK; }
static HRESULT (WINAPI *o_dcd)(IDirectInput8A *, REFGUID, LPDIRECTINPUTDEVICE8A *, LPUNKNOWN);
static HRESULT WINAPI h_dcd(IDirectInput8A *di, REFGUID g, LPDIRECTINPUTDEVICE8A *o, LPUNKNOWN u)
{
    static const GUID K = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0 } }, M = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
    HRESULT r = o_dcd(di, g, o, u); int k = !memcmp(g, &K, 16) ? 1 : !memcmp(g, &M, 16) ? 2 : 0;
    dbg("DI CreateDevice kind %d %x\n", k, r);
    if (!r && g_nd < 16) { g_dev[g_nd] = *o; g_kind[g_nd++] = k; vt(*o, 7, h_ok); vt(*o, 8, h_ok); vt(*o, 9, h_state); vt(*o, 10, h_data); vt(*o, 12, h_note); vt(*o, 13, h_coop); vt(*o, 25, h_ok); }
    return r;
}
static HRESULT (WINAPI *o_di)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
static HRESULT WINAPI h_di(HINSTANCE h, DWORD v, REFIID i, LPVOID *o, LPUNKNOWN u) { HRESULT r = o_di(h, v, i, o, u); void *q; if (!r && (q = vt(*o, 3, h_dcd)) != NULL) *(void**)&o_dcd = q; return r; }
static DWORD WINAPI th(LPVOID q)
{
    (void)q;
    for (;; Sleep(3)) if (g_shm->ereq != g_shm->eack) {
        int32_t *e = (int32_t*)g_shm->ev;
        EnterCriticalSection(&g_ics);
        if (e[0] == 1 || e[0] == 2) { g_key[e[1] & 255] = e[0] == 1 ? 0x80 : 0; push(0, e[1], e[0] == 1 ? 0x80 : 0); if (g_wnd) PostMessageA(g_wnd, e[0] == 1 ? WM_KEYDOWN : WM_KEYUP, MapVirtualKeyA(e[1] & 127, 1), e[1] << 16 | 1 | (e[0] == 2 ? 0xc0000000 : 0)); }
        if (e[0] == 3) { g_dx += e[1]; g_dy += e[2]; if (e[1]) push(1, DIMOFS_X, e[1]); if (e[2]) push(1, DIMOFS_Y, e[2]); }
        if (e[0] == 4 || e[0] == 5) { g_btn[e[1] & 7] = e[0] == 4 ? 0x80 : 0; push(1, DIMOFS_BUTTON0 + (e[1] & 7), e[0] == 4 ? 0x80 : 0); }
        if (e[0] == 6) { g_dz += e[1]; push(1, DIMOFS_Z, e[1]); }
        LeaveCriticalSection(&g_ics);
        g_shm->eack = g_shm->ereq;
    }
}
static LONG CALLBACK veh(EXCEPTION_POINTERS *e)
{
    DWORD c = e->ExceptionRecord->ExceptionCode, *sp = (DWORD *)e->ContextRecord->Esp; int i, n = 0; HMODULE me = NULL;
    if (c < 0xc0000000 || c >= 0xd0000000) return 0;
    GetModuleHandleExA(6, (LPCSTR)veh, &me);
    dbg("exc %x at %p info %x %x eax %x ecx %x esi %x edi %x me %p\n", c, e->ExceptionRecord->ExceptionAddress, (unsigned)e->ExceptionRecord->ExceptionInformation[0], (unsigned)e->ExceptionRecord->ExceptionInformation[1], e->ContextRecord->Eax, e->ContextRecord->Ecx, e->ContextRecord->Esi, e->ContextRecord->Edi, me);
    for (i = 0; i < 400 && n < 24 && !IsBadReadPtr(sp + i, 4); i++)
        if ((sp[i] > 0x401000 && sp[i] < 0x800000) || (sp[i] > (DWORD)me + 0x1000 && sp[i] < (DWORD)me + 0x40000)) { dbg("  [%d] %x\n", i, sp[i]); n++; }
    return 0;
}
void testio_movie(const char *s) { if (g_shm) lstrcpynA(g_shm->movie, s, 260); }
void testio_init(void)
{
    char v[8]; HANDLE h;
    if (!GetEnvironmentVariableA("DFJP_TEST", v, sizeof v) || v[0] != '1') return;
    g_on = 1; InitializeCriticalSection(&g_ics); AddVectoredExceptionHandler(1, veh);
    h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, "DFJP_TESTIO2");
    if (!h || !(g_shm = (shm_t*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_t)))) { g_on = 0; return; }
    memset(g_shm, 0, sizeof *g_shm); g_shm->magic = 0x54534554;
    CreateThread(NULL, 0, th, NULL, 0, NULL);
    /* この環境のレジストリでは Steam の番号が 0 に見えるので、このプロセスにだけ正しい番号を見せる */
    { char b[16], d[MAX_PATH]; HKEY k, t, r; DWORD n, one = 1, l;
      if (GetEnvironmentVariableA("DFJP_STEAMPID", b, 16) && !RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\DFJP_TEST", 0, NULL, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, NULL, &t, NULL)) {
        n = strtoul(b, NULL, 10); l = sizeof d; d[0] = 0;
        if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam\\ActiveProcess", 0, KEY_READ, &r)) { RegQueryValueExA(r, "SteamClientDll", NULL, NULL, (BYTE*)d, &l); RegCloseKey(r); }
        RegCreateKeyExA(t, "Software\\Valve\\Steam\\ActiveProcess", 0, NULL, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, NULL, &k, NULL);
        RegSetValueExA(k, "pid", 0, REG_DWORD, (BYTE*)&n, 4); RegSetValueExA(k, "SteamClientDll", 0, REG_SZ, (BYTE*)d, (DWORD)strlen(d) + 1); RegSetValueExA(k, "Universe", 0, REG_SZ, (BYTE*)"Public", 7);
        RegCloseKey(k); RegCreateKeyExA(t, "Software\\Valve\\Steam", 0, NULL, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, NULL, &k, NULL);
        RegSetValueExA(k, "Running", 0, REG_DWORD, (BYTE*)&one, 4); { char *q = strrchr(d, '\\'); if (q) *q = 0; } RegSetValueExA(k, "SteamPath", 0, REG_SZ, (BYTE*)d, (DWORD)strlen(d) + 1); RegCloseKey(k);
        dbg("reg override %d\n", RegOverridePredefKey(HKEY_CURRENT_USER, t));
      } }
}
void *testio_proc(const char *n, void *real)
{
#define H(name, var, hook) if (!strcmp(n, name)) { *(void**)&var = real; return hook; }
    if (!g_on) return NULL;
    H("CreateWindowExA", o_cw, h_cw) H("ShowWindow", o_sw, h_sw) H("Direct3DCreate9", o_d3d, h_d3d) H("DirectInput8Create", o_di, h_di)
    { static const struct { const char *n; void *h; } t[] = { { "SetWindowPos", h_swp }, { "SetFocus", h_none }, { "SetActiveWindow", h_none }, { "SetCapture", h_none }, { "SetForegroundWindow", h_true }, { "BringWindowToTop", h_true },
        { "GetFocus", h_focus }, { "GetActiveWindow", h_focus }, { "GetForegroundWindow", h_focus }, { "SetCursorPos", h_scp }, { "ClipCursor", h_clip }, { "ChangeDisplaySettingsA", h_cds }, { "MessageBoxA", h_mb }, { "ShowCursor", h_sc } }; int i;
      for (i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(n, t[i].n)) return t[i].h; }
    return NULL;
}
