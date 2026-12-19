// fstore.c on a computer (test/fstore_test.c): the FRAM is an array, the
// end of the firmware a variable, and every STORE can be the moment the
// power is cut.

#ifndef FSTORE_HOST_H
#define FSTORE_HOST_H

#include <stdint.h>
#include <setjmp.h>

extern uint8_t host_mem[65536];
extern uint16_t host_lo;        // where the firmware ends (__storage)
extern long host_cut;           // stores until the cut; < 0: no cut
extern long host_stores;        // stores so far
extern jmp_buf host_cut_env;

#define LO          host_lo
#define MEM(a)      (host_mem[(uint16_t)(a)])
#define FRAM(a)     ((void *)(host_mem + (a)))
#define STORE(lv, v) do { \
    if (host_cut == 0) longjmp(host_cut_env, 1); \
    if (host_cut > 0) host_cut--; \
    host_stores++; \
    (lv) = (v); \
} while (0)

#endif
