/*
 * Dreamfall: The Longest Journey 日本語化パッチ（実行時部分）
 * dreamfall.exe に dinput8.dll の代理として読み込まれる。ゲームのファイルは書き換えない。
 *  - 文章・字体: ゲームが .pak を読むときに、文章の表と字体のファイルだけを日本語版に差し替えて渡す（files.c, font.c）
 *  - 折り返し: 日本語の字の間で折り返し、禁則を守る（番地は型 sigs.h で探す）
 *  - 映像: せりふのあるムービーに字幕を描く（movie.c）
 */
#include "dfjp.h"
#include "sigs.h"
void proxy_init(void);
HMODULE g_me; char g_gamedir[MAX_PATH];

const uint8_t *res(int id, uint32_t *len)
{
    HRSRC r = FindResourceA(g_me, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!r) { *len = 0; return NULL; }
    *len = SizeofResource(g_me, r); return (const uint8_t*)LockResource(LoadResource(g_me, r));
}
static uint8_t *find_sig(const char *s)
{
    uint8_t v[128], m[128], *b = (uint8_t*)GetModuleHandleA(NULL), *r = NULL; int n = 0; uint32_t i, len;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    IMAGE_SECTION_HEADER *sc = IMAGE_FIRST_SECTION(nt);
    b += sc->VirtualAddress; len = sc->Misc.VirtualSize;
    while (*s && n < 128) {
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '?') { m[n] = 0; v[n++] = 0; } else { m[n] = 1; v[n++] = (uint8_t)strtoul(s, NULL, 16); }
        s += 2;
    }
    for (i = 0; i + n <= len; i++) {
        int k = 1;
        if (b[i] != v[0]) continue;
        while (k < n && (!m[k] || b[i + k] == v[k])) k++;
        if (k == n) { if (r) return NULL; r = b + i; }     /* 2 か所以上なら使わない */
    }
    return r;
}
static void poke(void *at, const void *src, int n)
{
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old); memcpy(at, src, n); VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}

/* ------------------------------------------------------- 折り返し */
static uint32_t next_cp(const uint8_t *p)
{
    if (*p < 0x80) return *p;
    if ((*p & 0xe0) == 0xc0) return (*p & 0x1f) << 6 | (p[1] & 0x3f);
    if ((*p & 0xf0) == 0xe0) return (*p & 0x0f) << 12 | (p[1] & 0x3f) << 6 | (p[2] & 0x3f);
    return 0xffff;
}
static int in(const wchar_t *s, uint32_t c) { for (; *s; s++) if (*s == c) return 1; return 0; }
static const wchar_t NOHEAD[] = L"、。，．・：；？！ー―…‥ゝゞヽヾ々）］｝」』】〕〉》”’ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ～〜％℃)]}!?,.:;%";
static const wchar_t NOTAIL[] = L"（［｛「『【〔〈《“‘([{";
static int hira(uint32_t c) { return c >= 0x3041 && c <= 0x309f; }
/* 文節の切れ目らしい所: 句読点の後ろ、開き括弧の前、ひらがなからほかの字へ移る所 */
static int seg(uint32_t c, uint32_t n)
{
    if (c <= 0x20 || n <= 0x20) return 1;
    if (in(NOTAIL, c)) return 0;
    if (in(NOTAIL, n)) return 1;
    if (in(NOHEAD, n)) return 0;
    if (in(L"、。，．！？!?…―—」』）］】〉》", c)) return 1;
    if (in(L"がはを", c) && in(L"おご", n)) return 1;                               /* 「〜が お伝えします」 */
    return hira(c) && !hira(n) && n != 0x30fc && c != 0x304a && c != 0x3054;      /* 「お」「ご」の後ろは続き */
}
#define SEGMAX 14
static int kata(uint32_t c) { return c >= 0x30a1 && c <= 0x30fe && c != 0x30fb; }
static int kanji(uint32_t c) { return c >= 0x3400 && c <= 0x9fff; }
/* 弱い切れ目: 「・」の後ろ、カタカナと漢字の境目 */
static int seg2(uint32_t c, uint32_t n)
{
    return seg(c, n) || (c == 0x30fb && !in(NOHEAD, n)) || (kata(c) && kanji(n)) || (kanji(c) && kata(n));
}
/* 位置 pos をまたぐ塊（f の切れ目から切れ目まで）が SEGMAX 字より長いか */
static int longseg(int (*f)(uint32_t, uint32_t), uint32_t c, uint32_t n, const uint8_t *b, int pos)
{
    const uint8_t *q = b + pos; int len = 2; uint32_t a, x = n, y;
    while (len <= SEGMAX) { do q++; while ((*q & 0xc0) == 0x80); y = next_cp(q); if (!y || f(x, y)) break; x = y; len++; }
    q = b + pos; x = c; do { if (q <= b) break; q--; } while ((*q & 0xc0) == 0x80);
    while (len <= SEGMAX && q > b) { do q--; while (q > b && (*q & 0xc0) == 0x80); a = next_cp(q); if (f(a, x)) break; x = a; len++; }
    return len > SEGMAX;
}
/* 今の字 c の後ろで折れるか。str はエンジンの文字列（+8 が中身）、pos は次の字の位置 */
static int __cdecl can_break(uint32_t c, const uint8_t *str, int pos)
{
    uint32_t n;
    if (!str || c <= 0x20) return 0;
    n = next_cp(str + 8 + pos);
    if (n <= 0x20) return 0;
    if (c < 0x2000 && n < 0x2000) return 0;                       /* 英語どうし */
    if (in(NOHEAD, n) || in(NOTAIL, c)) return 0;
    if (c < 0x80 && c != '}' && c != ')' && c != ']' && c >= '0' && c <= '9') return 0;   /* 数字と助数詞 */
    if (seg(c, n)) return 1;
    /* 語の途中: 塊が長いときだけ、弱い切れ目で折る。それでも長い塊は、どこでも折る */
    if (!longseg(seg, c, n, str + 8, pos)) return 0;
    return seg2(c, n) || longseg(seg2, c, n, str + 8, pos);
}
static void *g_brk_ret;
static __declspec(naked) void brk_stub(void)
{
    __asm {
        mov edx, [esp + 24h]
        push edx
        mov eax, [ebp + 0a4h]
        push eax
        push esi
        call can_break
        add esp, 12
        test eax, eax
        je done
        mov byte ptr [esp + 12h], 1
    done:
        jmp dword ptr [g_brk_ret]
    }
}
static float g_sec_per_char = 0.11f;

static void hook_code(void)
{
    static int done; uint8_t *p, j[5];
    if (done) return;
    done = 1;
    if ((p = find_sig(SIG_BREAK)) != NULL) {
        g_brk_ret = p + 29; j[0] = 0xe9; *(int32_t*)(j + 1) = (int32_t)((uint8_t*)brk_stub - p - 5); poke(p, j, 5);
    }
    dbg("break %p\n", p);
    /* 音声のないせりふの表示時間: 空白の数 × 0.25 秒 → 字の数 × 0.11 秒 */
    if ((p = find_sig(SIG_TIME)) != NULL) { float *f = &g_sec_per_char; j[0] = 0x72; poke(p + 3, j, 1); poke(p + 9, &f, 4); }
    dbg("time %p\n", p);
    /* 声はあるのに字幕を出さない設定のせりふ（背景の会話・叫び声など 252 件）にも字幕を出す:
     * 項目 "subtitles" を読む名前を変えると、項目がないものとして既定値の「出す」になる */
    if ((p = find_sig(SIG_SUBS)) != NULL) { static const char nm[] = "subtitles_jp"; const char *q = nm; poke(p + 16, &q, 4); }
    dbg("subs %p\n", p);
}

/* ------------------------------------------------------- 起動
 * exe は圧縮されていて、展開した後に dinput8.dll（この DLL）などを読み込み、関数の番地を調べてから本体の開始位置へ飛ぶ。
 * 開始位置に割り込み、そこで関数の表（IAT）の中の番地を差し替える。
 * ほかの物（Steam のオーバーレイなど）に先に読み込まれたときは、まだ展開前で開始位置が見つからない。
 * そのときは展開係が使う GetProcAddress に割り込み、展開が済むのを待つ。
 * （v1.0 は winmm.dll の代理で、オーバーレイが先に winmm を読むと英語のままになっていた） */
static const struct { const char *dll, *fn; } HOOKS[] = {
    { "kernel32.dll", "CreateFileA" }, { "kernel32.dll", "ReadFile" }, { "kernel32.dll", "GetFileSize" }, { "kernel32.dll", "CloseHandle" },
    { "binkw32.dll", "_BinkOpen@8" }, { "binkw32.dll", "_BinkClose@4" }, { "binkw32.dll", "_BinkCopyToBuffer@28" },
#ifdef DFJP_TEST
#define U(n) { "user32.dll", n },
    U("CreateWindowExA") U("ShowWindow") U("SetWindowPos") U("SetFocus") U("SetActiveWindow") U("SetCapture") U("SetForegroundWindow") U("BringWindowToTop") U("GetFocus") U("GetActiveWindow")
    U("GetForegroundWindow") U("SetCursorPos") U("ClipCursor") U("ChangeDisplaySettingsA") U("MessageBoxA") U("ShowCursor") { "d3d9.dll", "Direct3DCreate9" }, { "dinput8.dll", "DirectInput8Create" },
#endif
};
#ifdef DFJP_TEST
static int g_rel; static void *g_rel_stub;      /* 配布版（dfjp_rel.dll）を中で動かし、こちらは窓と撮影だけを受け持つ */
#endif
static void hook_iat(void)
{
    enum { N = sizeof HOOKS / sizeof *HOOKS }; void *real[N], *hook[N]; int i, hit = 0; uint32_t *p, *e;
    uint8_t *b = (uint8_t*)GetModuleHandleA(NULL); IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); IMAGE_SECTION_HEADER *sc = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < N; i++) {
        HMODULE m = strcmp(HOOKS[i].dll, "dinput8.dll") ? GetModuleHandleA(HOOKS[i].dll) : g_me; hook[i] = NULL;
        real[i] = m ? (void*)GetProcAddress(m, HOOKS[i].fn) : NULL;
        if (!real[i]) { dbg("no %s\n", HOOKS[i].fn); continue; }
#ifdef DFJP_TEST
        if (!g_rel)
#endif
        if (!(hook[i] = files_proc(HOOKS[i].fn, real[i]))) hook[i] = movie_proc(HOOKS[i].fn, real[i]);
#ifdef DFJP_TEST
        if (!hook[i]) hook[i] = testio_proc(HOOKS[i].fn, real[i]);
#endif
    }
    p = (uint32_t*)(b + sc->VirtualAddress); e = p + sc->Misc.VirtualSize / 4;
    for (; p < e; p++) {
        if (*p < 0x10000000) continue;                                  /* DLL の番地はもっと上 */
        for (i = 0; i < N; i++) if (hook[i] && *p == (uint32_t)(uintptr_t)real[i]) { poke(p, &hook[i], 4); hit++; break; }
    }
    dbg("iat hooks %d\n", hit); (void)hit;
}
static uint8_t *g_entry; static uint32_t g_entry_imm;
static void __cdecl at_entry(void) { hook_iat(); hook_code(); }
static __declspec(naked) void entry_stub(void)
{
    __asm {
        pushad
        call at_entry
        popad
        push 74h
        push dword ptr [g_entry_imm]
        jmp dword ptr [g_entry]
    }
}
#ifdef DFJP_TEST
static __declspec(naked) void rel_stub(void) { __asm { pushad } __asm { call hook_iat } __asm { popad } __asm { jmp dword ptr [g_rel_stub] } }
#endif
#ifdef DFJP_TEST
static __declspec(naked) void eng_stub(void) { __asm { pushad } __asm { call hook_iat } __asm { popad } __asm { push 74h } __asm { push dword ptr [g_entry_imm] } __asm { jmp dword ptr [g_entry] } }
#endif
static int hook_entry(void)
{
    uint8_t j[5], *p = find_sig(SIG_ENTRY); dbg("entry %p\n", p);
    if (!p) return 0;
    g_entry_imm = *(uint32_t*)(p + 3); g_entry = p + 7; j[0] = 0xe9; *(int32_t*)(j + 1) = (int32_t)((uint8_t*)entry_stub - p - 5); poke(p, j, 5); return 1;
}
/* 展開係の GetProcAddress。展開が済むまで、呼ばれるたびに開始位置を探す */
static FARPROC (WINAPI *o_gpa)(HMODULE, LPCSTR); static void **g_gpa_slot;
static FARPROC WINAPI h_gpa(HMODULE m, LPCSTR n)
{
    static int left = 3000;
    if (left > 0 && (--left == 0 || hook_entry())) { left = 0; poke(g_gpa_slot, &o_gpa, 4); }
    return o_gpa(m, n);
}
static void hook_unpacker(void)
{
    uint8_t *b = (uint8_t*)GetModuleHandleA(NULL); IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; IMAGE_IMPORT_DESCRIPTOR *d; void *h = (void*)h_gpa, *real = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcAddress");
    if (!dd->VirtualAddress) return;
    for (d = (IMAGE_IMPORT_DESCRIPTOR*)(b + dd->VirtualAddress); d->Name; d++) {
        void **t = (void**)(b + d->FirstThunk);                       /* 名前の表は番地で上書きされて残らないので、番地で探す */
        for (; *t; t++) if (*t == real) { *(void**)&o_gpa = real; g_gpa_slot = t; poke(t, &h, 4); dbg("unpacker %p\n", t); return; }
    }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        char *q;
        g_me = h; DisableThreadLibraryCalls(h); proxy_init();
        GetModuleFileNameA(NULL, g_gamedir, MAX_PATH); q = strrchr(g_gamedir, '\\'); if (q) q[1] = 0;
#ifdef DFJP_TEST
        testio_init();
        if (GetEnvironmentVariableA("DFJP_REL", NULL, 0)) {
            HMODULE m; uint8_t *p, j[5]; p = find_sig(SIG_ENTRY); m = LoadLibraryA("dfjp_rel.dll"); g_rel = 1; dbg("rel %p entry %p %02x\n", m, p, p ? *p : 0);
            if (p && *p == 0xe9) { g_rel_stub = p + 5 + *(int32_t*)(p + 1); j[0] = 0xe9; *(int32_t*)(j + 1) = (int32_t)((uint8_t*)rel_stub - p - 5); poke(p, j, 5); }
            else if (p) { g_entry_imm = *(uint32_t*)(p + 3); g_entry = p + 7; j[0] = 0xe9; *(int32_t*)(j + 1) = (int32_t)((uint8_t*)eng_stub - p - 5); poke(p, j, 5); }   /* 英語のまま（比較用） */
            return TRUE;
        }
#endif
        files_init();
        if (!hook_entry()) hook_unpacker();
    }
    return TRUE;
}
