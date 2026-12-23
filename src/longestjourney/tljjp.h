#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define IDR_TEXT 1
#define IDR_FONT1 2
#ifdef TLJJP_TEST
void dbg(const char *fmt, ...);
void testio_init(void);
void testio_late(void); void test_frame(uint8_t *p, int pitch, int w, int h, int bpp);
void *testio_proc(const char *name, void *real);
void test_drawn(HDC dc, const char *src, int n, const wchar_t *out, const RECT *r, UINT f, int hit);
#else
#define dbg(...) ((void)0)
#endif
extern HMODULE g_me;
extern char g_gamedir[MAX_PATH];
const uint8_t *res(int id, uint32_t *len);
void poke(void *at, const void *src, int n);
void *detour(void *at, void *hook, int n);      /* 先頭 n バイト（命令の切れ目）を写して割り込む。元の処理の入口を返す */
void text_init(void);
void *text_proc(const char *name, void *real);
