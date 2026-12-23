#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define IDR_TEXT 1
#define IDR_GOTHIC 2
#define IDR_MINCHO 3
#define IDR_MOVIE 4
#ifdef DFJP_TEST
void dbg(const char *fmt, ...);
void testio_init(void);
void *testio_proc(const char *name, void *real);
#else
#define dbg(...) ((void)0)
#endif
extern HMODULE g_me;
extern char g_gamedir[MAX_PATH];
const uint8_t *res(int id, uint32_t *len);
/* font.c */
typedef struct { int mincho, size, em, n, tw, th, cw, ch, cols; uint32_t *cp; uint8_t *dat, *dds; uint32_t ddslen; char name[128]; } font_t;
#define DATLEN 0x2ecac
#define MAXG 3192
void font_chars(const uint32_t *cp, int n);
font_t *font_new(const char *face, int size);       /* 大きさだけ決める */
void font_render(font_t *f);                        /* 字形を描く（最初に読まれたとき） */
int font_glyph(int mincho, int em, uint32_t c, uint8_t *out, int pitch, GLYPHMETRICS *gm);  /* 0〜64 の濃さ */
/* movie.c */
void *movie_proc(const char *name, void *real);
/* files.c */
void files_init(void);
void *files_proc(const char *name, void *real);
