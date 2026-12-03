/* just enough of libctru for stations.c on a PC (test/scan_test.c): threads run inline */
#pragma once
#include <stdint.h>
typedef int32_t s32; typedef uint32_t u32; typedef void *Thread;
#define CUR_THREAD_HANDLE 0
static inline int svcGetThreadPriority(s32 *p, int h) { (void)h; *p = 0x30; return 0; }
static inline Thread threadCreate(void (*f)(void *), void *a, int s, int p, int c, int d) { (void)s; (void)p; (void)c; (void)d; f(a); return (Thread)1; }
