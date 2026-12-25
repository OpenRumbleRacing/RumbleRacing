/*
 * This file declares the C library functions that the game uses.
 */

#ifndef CLIB_H
#define CLIB_H

#include "types.h"

char *strcpy(char *dst, const char *src);
char *strcat(char *dst, const char *src);
s32   strcmp(const char *a, const char *b);
s32   strcasecmp(const char *a, const char *b);
u32 strlen(const char *s);
int printf(const char *format, ...);
f32  acosf(f32 x);
f32   sinf(f32 x);
f32   fabsf(f32 x);

#endif
