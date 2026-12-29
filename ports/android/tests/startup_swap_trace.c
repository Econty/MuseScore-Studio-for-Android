/* SPDX-License-Identifier: GPL-3.0-only */
/* Linux-only test shim: timestamp real SDL buffer submissions for both the
   stable and candidate builds without modifying their rendering code. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static int64_t epoch;
static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000000000LL+t.tv_nsec;
}
__attribute__((constructor)) static void begin(void)
{
    epoch=now_ns();
}
void SDL_GL_SwapWindow(void* window)
{
    static void (*swap)(void*);
    if(!swap)swap=(void(*)(void*))dlsym(RTLD_NEXT,"SDL_GL_SwapWindow");
    if(!swap)return;
    int64_t start=now_ns();
    swap(window);
    int64_t end=now_ns();
    dprintf(STDERR_FILENO,"PORT_SWAP %.3f %.3f\n",(end-epoch)/1000000.0,(end-start)/1000000.0);
}
