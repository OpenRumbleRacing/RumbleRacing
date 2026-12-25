/*
 * This file declares the function that allocates memory with a given size and alignment.
 */

#ifndef LLMEM_H
#define LLMEM_H
#include "types.h"

void *Mem_AllocFunc(s32 size, s32 align);

void Mem_FreeFunc(void *p);
s32 Mem_Size(void *p);

#endif
