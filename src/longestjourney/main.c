/*
 * The Longest Journey 日本語化パッチ（実行時部分）
 * game.exe が使う winmm.dll の代理として読み込まれる。ゲームのファイルは書き換えない。
 * 文字を描く Windows の関数の呼び出しに割り込み、英文を日本語に差し替えて描く（text.c）。
 * セーブデータの中身は英語のままなので、DLL を消せば英語版でそのまま続けられる。
 */
#include "tljjp.h"
void proxy_init(void);
HMODULE g_me; char g_gamedir[MAX_PATH];

const uint8_t *res(int id, uint32_t *len)
{
    HRSRC r = FindResourceA(g_me, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!r) { *len = 0; return NULL; }
    *len = SizeofResource(g_me, r); return (const uint8_t*)LockResource(LoadResource(g_me, r));
}
void poke(void *at, const void *src, int n)
{
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old); memcpy(at, src, n); VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}
void *detour(void *at, void *hook, int n)
{
    uint8_t *t = (uint8_t*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE), j[16];
    memcpy(t, at, n); t[n] = 0xe9; *(int32_t*)(t + n + 1) = (int32_t)((uint8_t*)at + n - (t + n + 5));
    memset(j, 0x90, sizeof j); j[0] = 0xe9; *(int32_t*)(j + 1) = (int32_t)((uint8_t*)hook - (uint8_t*)at - 5);
    poke(at, j, n); return t;
}
/* 割り込む関数。MFC71・dx_module・w_module の取り込み表と、展開後の game.exe の中の番地を差し替える */
static const struct { const char *dll, *fn; } HOOKS[] = {
    { "user32.dll", "DrawTextA" }, { "user32.dll", "MessageBoxA" }, { "kernel32.dll", "GetPrivateProfileStringA" }, { "binkw32.dll", "_BinkOpen@8" }, { "binkw32.dll", "_BinkCopyToBuffer@28" },
#ifdef TLJJP_TEST
#define U(n) { "user32.dll", n },
    U("CreateWindowExA") U("ShowWindow") U("SetWindowPos") U("SetFocus") U("SetActiveWindow") U("SetCapture") U("GetCapture") U("ReleaseCapture") U("SetForegroundWindow") U("BringWindowToTop") U("GetFocus") U("GetActiveWindow") U("SetWindowTextA") U("MoveWindow")
    U("GetForegroundWindow") U("SetCursorPos") U("GetCursorPos") U("ClipCursor") U("ChangeDisplaySettingsA") U("ShowCursor") U("GetAsyncKeyState") U("GetKeyState") { "ddraw.dll", "DirectDrawCreate" },
#endif
};
enum { NH = sizeof HOOKS / sizeof *HOOKS };
static void *g_real[NH], *g_hook[NH];
static int scan(void *lo, uint32_t len)
{
    uint32_t *p = (uint32_t*)lo, *e = p + len / 4; int i, hit = 0;
    for (; p < e; p++) {
        if (*p < 0x10000) continue;
        for (i = 0; i < NH; i++) if (g_hook[i] && *p == (uint32_t)(uintptr_t)g_real[i]) { poke(p, &g_hook[i], 4); hit++; break; }
    }
    return hit;
}
static int hook_module(const char *name)
{
    HMODULE m = GetModuleHandleA(name); uint8_t *b = (uint8_t*)m; IMAGE_NT_HEADERS *nt; IMAGE_DATA_DIRECTORY *d; int n;
    if (!m) { dbg("no module %s\n", name); return 0; }
    nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
    n = d->Size ? scan(b + d->VirtualAddress, d->Size) : 0; dbg("hook %s %d\n", name, n); return n;
}
static void hook_exe(void)                       /* 圧縮された exe が展開され、関数の番地が並んだ後 */
{
    uint8_t *b = (uint8_t*)GetModuleHandleA(NULL); MEMORY_BASIC_INFORMATION m; uint8_t *p = b + 0x1000; int n = 0;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); uint8_t *e = b + nt->OptionalHeader.SizeOfImage;
    while (p < e && VirtualQuery(p, &m, sizeof m)) { uint8_t *q = (uint8_t*)m.BaseAddress + m.RegionSize; if (q > e) q = e; if (m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) n += scan(p, (uint32_t)(q - p)); p = q; }
    dbg("hook exe %d\n", n);
}
void late_init(void) { static int done; if (done) return; done = 1; hook_exe(); 
#ifdef TLJJP_TEST
    testio_late();
#endif
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        char *q; int i;
        g_me = h; DisableThreadLibraryCalls(h); proxy_init();
        GetModuleFileNameA(NULL, g_gamedir, MAX_PATH); q = strrchr(g_gamedir, '\\'); if (q) q[1] = 0;
#ifdef TLJJP_TEST
        testio_init();
#endif
        /* game.exe は winmm.dll を先に読み込む。割り込む相手の DLL をここで読み込んでおく */
        { char p[MAX_PATH]; wsprintfA(p, "%sw_module.dll", g_gamedir); if (!LoadLibraryExA(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH)) { dbg("w_module.dll %d\n", GetLastError()); return TRUE; } }
        text_init();
        for (i = 0; i < NH; i++) {
            HMODULE m = GetModuleHandleA(HOOKS[i].dll);
            g_real[i] = m ? (void*)GetProcAddress(m, HOOKS[i].fn) : NULL;
            if (!g_real[i]) { dbg("no %s\n", HOOKS[i].fn); continue; }
#ifdef TLJJP_TEST
            if (!GetEnvironmentVariableA("TLJJP_REL", NULL, 0))   /* 配布版の確認: 訳と描画は配布版の DLL（tljjp_rel.dll）に任せる */
#endif
            g_hook[i] = text_proc(HOOKS[i].fn, g_real[i]);
#ifdef TLJJP_TEST
            if (!g_hook[i]) g_hook[i] = testio_proc(HOOKS[i].fn, g_real[i]);
#endif
        }
        hook_module("MFC71.dll"); hook_module("dx_module.dll"); hook_module("w_module.dll");
#ifdef TLJJP_TEST
        if (GetEnvironmentVariableA("TLJJP_REL", NULL, 0)) { char f[MAX_PATH]; wsprintfA(f, "%s_jp\\test\\tljjp_rel.dll", g_gamedir); dbg("rel %p\n", LoadLibraryA(f)); }
#endif
    }
    return TRUE;
}
