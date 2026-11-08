#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <assert.h>
#include <endian.h>
typedef int status_t;
typedef uintptr_t addr_t;
#define CACHE_LINE 64
#define __NONNULL(...)
#define ROUNDUP(a,b) (((a)+(b)-1)&~((b)-1))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define LE16(a) le16toh(a)
#define LE32(a) le32toh(a)
#define LE16SWAP(a) ((a)=LE16(a))
#define LE32SWAP(a) ((a)=LE32(a))
#define DEBUG_ASSERT(a) assert(a)
#define LTRACEF(...) ((void)0)
#define INFO 0
#define dprintf(...) ((void)0)
static inline size_t strlcpy(char *d, const char *s, size_t n) {
    size_t i=0; while(s[i]) { if(i+1<n) d[i]=s[i]; i++; }
    if(n) d[i<n?i:n-1]=0;
    return i;
}
