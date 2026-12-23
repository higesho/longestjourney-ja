/* Dreamfall Chapters 日本語化 version.dll
   Unity（Mono）が mono_runtime_invoke を取りに来たときに差し替え、
   最初にスクリプトの Awake / Start などが呼ばれたところで、DLL に入れた C# の部分（DFCJP.dll）を読み込んで DFCJP.Loader.Init を呼ぶ。
   ゲームの関数は C# 側で名前から探し、ここの n_hook で差し替える（番地は使わない）。 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef DFCJP_TEST
#pragma comment(lib, "advapi32.lib")
#endif
#include "MinHook.h"

void proxy_init(void);

typedef void *(*invoke_t)(void *method, void *obj, void **params, void **exc);
static invoke_t o_invoke;
static FARPROC (WINAPI *o_gpa)(HMODULE, LPCSTR);
static volatile LONG g_state;
static HMODULE g_mono;
HINSTANCE g_inst;

#ifdef DFCJP_TEST
static FILE *g_log;
void jlog(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) g_log = fopen("dfcjp_log.txt", "w");
    if (!g_log) return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}
#else
#define jlog(...) ((void)0)
#endif

#define MF(r, n, a) typedef r (*n##_t) a; static n##_t n
MF(const char *, mono_method_get_name, (void *));
MF(void *, mono_image_open_from_data_with_name, (char *, unsigned, int, int *, int, const char *));
MF(void *, mono_assembly_load_from_full, (void *, const char *, int *, int));
MF(void *, mono_class_from_name, (void *, const char *, const char *));
MF(void *, mono_class_get_method_from_name, (void *, const char *, int));
MF(void *, mono_object_to_string, (void *, void **));
MF(char *, mono_string_to_utf8, (void *));
MF(void, mono_add_internal_call, (const char *, const void *));

static int mono_funcs(void)
{
#define G(n) if (!(n = (n##_t)o_gpa(g_mono, #n))) return 0
    G(mono_method_get_name);
    G(mono_image_open_from_data_with_name);
    G(mono_assembly_load_from_full);
    G(mono_class_from_name);
    G(mono_class_get_method_from_name);
    mono_object_to_string = (mono_object_to_string_t)o_gpa(g_mono, "mono_object_to_string");
    G(mono_string_to_utf8);
    G(mono_add_internal_call);
    return 1;
}

/* DLL に入れたデータ（3 = 訳文）を渡す */
static void *n_res(int id, int *len)
{
    HRSRC r = FindResourceA(g_inst, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10));
    *len = r ? (int)SizeofResource(g_inst, r) : 0;
    return r ? LockResource(LoadResource(g_inst, r)) : NULL;
}
/* from（JIT 済みの関数）を to へ差し替え、orig（中身のない C# の関数）から元の処理へ飛べるようにする */
static int n_hook(void *from, void *to, void *orig)
{
    void *tr = NULL; unsigned char j[14] = { 0xff, 0x25, 0, 0, 0, 0 }; DWORD old;
    if (!from || !to || MH_CreateHook(from, to, &tr) != MH_OK) return 0;
    if (orig) {
        memcpy(j + 6, &tr, 8);
        if (!VirtualProtect(orig, 14, PAGE_EXECUTE_READWRITE, &old)) return 0;
        memcpy(orig, j, 14);
        FlushInstructionCache(GetCurrentProcess(), orig, 14);
    }
    return MH_EnableHook(from) == MH_OK;
}

static void load_managed(void)
{
    HRSRC r = FindResourceA(g_inst, MAKEINTRESOURCEA(2), MAKEINTRESOURCEA(10));
    DWORD n = r ? SizeofResource(g_inst, r) : 0;
    char *data = r ? (char *)LockResource(LoadResource(g_inst, r)) : NULL;
    int st = 0;
    void *img, *as, *k, *m, *exc = NULL;
    if (!data || !mono_funcs()) { jlog("no managed data / mono funcs"); return; }
    img = mono_image_open_from_data_with_name(data, n, 1, &st, 0, "DFCJP.dll");
    if (!img) { jlog("image open failed %d", st); return; }
    as = mono_assembly_load_from_full(img, "DFCJP.dll", &st, 0);
    if (!as) { jlog("assembly load failed %d", st); return; }
    mono_add_internal_call("DFCJP.Native::Res", n_res);
    mono_add_internal_call("DFCJP.Native::Hook", n_hook);
    k = mono_class_from_name(img, "DFCJP", "Loader");
    m = k ? mono_class_get_method_from_name(k, "Init", 0) : NULL;
    if (!m) { jlog("Loader.Init not found"); return; }
    o_invoke(m, NULL, NULL, &exc);
    if (exc) {
        void *e2 = NULL, *s = mono_object_to_string ? mono_object_to_string(exc, &e2) : NULL;
        jlog("Init exception: %s", s ? mono_string_to_utf8(s) : "?");
    } else jlog("Init ok");
}

static void *h_invoke(void *method, void *obj, void **params, void **exc)
{
    if (g_state == 0 && obj) {
        const char *nm;
        if (!mono_method_get_name) mono_method_get_name = (mono_method_get_name_t)o_gpa(g_mono, "mono_method_get_name");
        nm = mono_method_get_name ? mono_method_get_name(method) : NULL;
        if (nm && (!strcmp(nm, "Awake") || !strcmp(nm, "Start") || !strcmp(nm, "OnEnable"))) {
            if (InterlockedCompareExchange(&g_state, 1, 0) == 0) {
                jlog("first script call: %s", nm);
                load_managed();
            }
        }
    }
    return o_invoke(method, obj, params, exc);
}

static FARPROC WINAPI h_gpa(HMODULE mod, LPCSTR name)
{
    FARPROC r = o_gpa(mod, name);
    if (r && ((ULONG_PTR)name >> 16) && !strcmp(name, "mono_runtime_invoke") && !o_invoke) {
        g_mono = mod;
        o_invoke = (invoke_t)r;
        jlog("mono_runtime_invoke hooked");
        return (FARPROC)h_invoke;
    }
    return r;
}

#ifdef DFCJP_TEST
/* 試験用: ゲームの窓に固有の名前を付ける */
static BOOL CALLBACK ren_cb(HWND h, LPARAM l)
{
    DWORD pid;
    char cls[64];
    GetWindowThreadProcessId(h, &pid);
    GetClassNameA(h, cls, sizeof cls);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !strcmp(cls, "UnityWndClass")) {
        SetWindowTextA(h, "DFCJP_TEST");
        *(int *)l = 1;
    }
    return TRUE;
}
/* 試験用: 窓を前に出さず、画面の外で動かす */
static HWND (WINAPI *o_cwe)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_cwe(DWORD ex, LPCWSTR c, LPCWSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l)
{
    if (((ULONG_PTR)c >> 16) && !wcscmp(c, L"UnityWndClass")) { x = -9000; y = 0; ex |= WS_EX_NOACTIVATE; st &= ~WS_VISIBLE; }
    return o_cwe(ex, c, t, st, x, y, w, h, p, m, i, l);
}
static BOOL (WINAPI *o_sw)(HWND, int);
static BOOL WINAPI h_sw(HWND h, int c) { return o_sw(h, c == SW_HIDE ? c : SW_SHOWNOACTIVATE); }
static BOOL (WINAPI *o_swp)(HWND, HWND, int, int, int, int, UINT);
static BOOL WINAPI h_swp(HWND h, HWND a, int x, int y, int w, int t, UINT f) { (void)a; (void)x; (void)y; return o_swp(h, HWND_BOTTOM, -9000, 0, w, t, f | SWP_NOACTIVATE); }
static BOOL WINAPI h_true(HWND h) { (void)h; return TRUE; }
static HWND WINAPI h_none(HWND h) { return h; }
static BOOL WINAPI h_scp(int x, int y) { (void)x; (void)y; return TRUE; }
static BOOL WINAPI h_clip(const RECT *r) { (void)r; return TRUE; }
static LONG WINAPI h_cds(void *a, void *b, HWND h, DWORD f, LPVOID l) { (void)a; (void)b; (void)h; (void)f; (void)l; jlog("ChangeDisplaySettings"); return 0; }

/* 試験用: この環境のレジストリでは Steam の番号が 0 に見えるので、このプロセスにだけ、動いている Steam の番号を見せる */
static void steam_reg(void)
{
    char b[16], d[MAX_PATH] = "", d64[MAX_PATH] = ""; HKEY k, t, r; DWORD n, one = 1, l;
    if (!GetEnvironmentVariableA("DFCJP_STEAMPID", b, 16) || RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\DFCJP_TESTREG", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, NULL, &t, NULL)) return;
    n = strtoul(b, NULL, 10);
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam\\ActiveProcess", 0, KEY_READ, &r)) {
        l = sizeof d; RegQueryValueExA(r, "SteamClientDll", NULL, NULL, (BYTE *)d, &l); l = sizeof d64; RegQueryValueExA(r, "SteamClientDll64", NULL, NULL, (BYTE *)d64, &l); RegCloseKey(r);
    }
    RegCreateKeyExA(t, "Software\\Valve\\Steam\\ActiveProcess", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, NULL, &k, NULL);
    RegSetValueExA(k, "pid", 0, REG_DWORD, (BYTE *)&n, 4); RegSetValueExA(k, "SteamClientDll", 0, REG_SZ, (BYTE *)d, (DWORD)strlen(d) + 1);
    RegSetValueExA(k, "SteamClientDll64", 0, REG_SZ, (BYTE *)d64, (DWORD)strlen(d64) + 1); RegSetValueExA(k, "Universe", 0, REG_SZ, (BYTE *)"Public", 7); RegCloseKey(k);
    RegCreateKeyExA(t, "Software\\Valve\\Steam", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, NULL, &k, NULL);
    RegSetValueExA(k, "Running", 0, REG_DWORD, (BYTE *)&one, 4); { char *q = strrchr(d, '\\'); if (q) *q = 0; } RegSetValueExA(k, "SteamPath", 0, REG_SZ, (BYTE *)d, (DWORD)strlen(d) + 1); RegCloseKey(k);
    jlog("reg override %d", RegOverridePredefKey(HKEY_CURRENT_USER, t));
}
static DWORD WINAPI ren_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        int found = 0;
        EnumWindows(ren_cb, (LPARAM)&found);
        Sleep(found ? 2000 : 300);
    }
}
#endif

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p)
{
    (void)p;
    if (r == DLL_PROCESS_ATTACH) {
        char exe[MAX_PATH];
        DisableThreadLibraryCalls(h);
        g_inst = h;
        proxy_init();
        GetModuleFileNameA(NULL, exe, MAX_PATH);
        if (!strstr(exe, "Dreamfall Chapters.exe")) return TRUE;
        jlog("dfcjp start");
#ifdef DFCJP_TEST
        /* DFCJP_REL: 日本語化は配布版の DLL（dfcjp_rel.dll）に任せ、ここは窓と Steam の補助だけにする */
        if (getenv("DFCJP_REL")) { MH_Initialize(); jlog("rel %p", LoadLibraryA("dfcjp_rel.dll")); }
        else
#endif
        if (MH_Initialize() == MH_OK &&
            MH_CreateHookApi(L"kernel32", "GetProcAddress", h_gpa, (LPVOID *)&o_gpa) == MH_OK &&
            MH_EnableHook(MH_ALL_HOOKS) == MH_OK)
            jlog("GetProcAddress hooked");
#ifdef DFCJP_TEST
        steam_reg();
        MH_CreateHookApi(L"user32", "CreateWindowExW", h_cwe, (LPVOID *)&o_cwe);
        MH_CreateHookApi(L"user32", "ShowWindow", h_sw, (LPVOID *)&o_sw);
        MH_CreateHookApi(L"user32", "SetWindowPos", h_swp, (LPVOID *)&o_swp);
        MH_CreateHookApi(L"user32", "SetForegroundWindow", h_true, NULL);
        MH_CreateHookApi(L"user32", "BringWindowToTop", h_true, NULL);
        MH_CreateHookApi(L"user32", "SetFocus", h_none, NULL);
        MH_CreateHookApi(L"user32", "SetActiveWindow", h_none, NULL);
        MH_CreateHookApi(L"user32", "SetCursorPos", h_scp, NULL);
        MH_CreateHookApi(L"user32", "ClipCursor", h_clip, NULL);
        MH_CreateHookApi(L"user32", "ChangeDisplaySettingsExW", h_cds, NULL);
        MH_EnableHook(MH_ALL_HOOKS);
        CreateThread(NULL, 0, ren_thread, NULL, 0, NULL);
#endif
    }
    return TRUE;
}
