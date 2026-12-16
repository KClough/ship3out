/* G's game stack (game_stack.h): ucontext, Emscripten fibers, Win32 fibers
 * or, on the Switch and Android, an AArch64 register swap. */
#if defined(__APPLE__)
#define _XOPEN_SOURCE 600
#define _DARWIN_C_SOURCE
#endif
#define _GNU_SOURCE
#include "game_stack.h"

#include <stdint.h>
#include <stdio.h>
#include "ship_abort.h"

enum { GAME_STACK_BYTES = 4 << 20 };

#if defined(__EMSCRIPTEN__)
#include <emscripten/fiber.h>
static emscripten_fiber_t host_side, game_side;
static void (*game_entry)(void);
static void *stack;

static void fiber_entry(void *unused)
{
    (void)unused;
    game_entry();
}

bool game_stack_start(void (*entry)(void))
{
    enum { ASYNCIFY_STACK_BYTES = 64 << 10 };
    _Alignas(16) static uint8_t host_async[ASYNCIFY_STACK_BYTES], game_async[ASYNCIFY_STACK_BYTES];
    /* Wasm code assumes a 16-byte-aligned C stack; malloc may provide only eight. */
    stack = aligned_alloc(16, GAME_STACK_BYTES);
    if (!stack) { perror("game stack"); return false; }
    game_entry = entry;
    emscripten_fiber_init_from_current_context(&host_side, host_async, sizeof host_async);
    emscripten_fiber_init(&game_side, fiber_entry, NULL, stack, GAME_STACK_BYTES,
                          game_async, sizeof game_async);
    return true;
}

void game_stack_resume(void) { emscripten_fiber_swap(&host_side, &game_side); }
void game_stack_yield(void) { emscripten_fiber_swap(&game_side, &host_side); }

void game_stack_stop(void)
{
    free(stack);
    stack = NULL;
}

#elif defined(_WIN32)
#include <windows.h>

static void *host_side, *game_side;
static void (*game_entry)(void);
static bool converted; /* the thread became a fiber in game_stack_start */

static void WINAPI fiber_entry(void *unused)
{
    (void)unused;
    game_entry();
}

bool game_stack_start(void (*entry)(void))
{
    game_entry = entry;
    host_side = ConvertThreadToFiber(NULL);
    converted = host_side != NULL;
    if (!host_side && GetLastError() == ERROR_ALREADY_FIBER) host_side = GetCurrentFiber();
    if (host_side) game_side = CreateFiber(GAME_STACK_BYTES, fiber_entry, NULL);
    if (!game_side) {
        fprintf(stderr, "game stack: Windows error %lu\n", GetLastError());
        return false;
    }
    return true;
}

void game_stack_resume(void) { SwitchToFiber(game_side); }
void game_stack_yield(void) { SwitchToFiber(host_side); }

void game_stack_stop(void)
{
    DeleteFiber(game_side);
    game_side = NULL;
    if (converted) ConvertFiberToThread();
    converted = false;
}

#elif defined(__SWITCH__) || defined(__ANDROID__)
/* libnx and Bionic have no ucontext. A swap saves the AAPCS64 callee-saved
 * registers (x19-x30, sp, d8-d15) and loads the other side's; the caller-saved ones
 * are dead across the call. */
typedef struct { uint64_t x[12], sp, d[8]; } StackContext;
static StackContext host_side, game_side;
static void (*game_entry)(void);
static void *stack;

void ship_game_stack_swap(StackContext *save, const StackContext *load);
__asm__(".text\n"
        ".p2align 2\n"
        ".global ship_game_stack_swap\n"
        ".hidden ship_game_stack_swap\n"
        ".type ship_game_stack_swap, %function\n"
        "ship_game_stack_swap:\n"
        "    stp x19, x20, [x0, #0]\n"
        "    stp x21, x22, [x0, #16]\n"
        "    stp x23, x24, [x0, #32]\n"
        "    stp x25, x26, [x0, #48]\n"
        "    stp x27, x28, [x0, #64]\n"
        "    stp x29, x30, [x0, #80]\n"
        "    mov x9, sp\n"
        "    str x9, [x0, #96]\n"
        "    stp d8, d9, [x0, #104]\n"
        "    stp d10, d11, [x0, #120]\n"
        "    stp d12, d13, [x0, #136]\n"
        "    stp d14, d15, [x0, #152]\n"
        "    ldp x19, x20, [x1, #0]\n"
        "    ldp x21, x22, [x1, #16]\n"
        "    ldp x23, x24, [x1, #32]\n"
        "    ldp x25, x26, [x1, #48]\n"
        "    ldp x27, x28, [x1, #64]\n"
        "    ldp x29, x30, [x1, #80]\n"
        "    ldr x9, [x1, #96]\n"
        "    mov sp, x9\n"
        "    ldp d8, d9, [x1, #104]\n"
        "    ldp d10, d11, [x1, #120]\n"
        "    ldp d12, d13, [x1, #136]\n"
        "    ldp d14, d15, [x1, #152]\n"
        "    ret\n"
        ".size ship_game_stack_swap, . - ship_game_stack_swap\n");

/* The game's first resume returns here, on the game's own stack. */
static void game_start(void)
{
    game_entry();
    fputs("game returned\n", stderr);
    abort();
}

bool game_stack_start(void (*entry)(void))
{
    stack = aligned_alloc(16, GAME_STACK_BYTES);
    if (!stack) { perror("game stack"); return false; }
    game_entry = entry;
    game_side = (StackContext){ .sp = (uintptr_t)stack + GAME_STACK_BYTES };
    game_side.x[11] = (uintptr_t)game_start; /* x30, where the swap returns */
    return true;
}

void game_stack_resume(void) { ship_game_stack_swap(&host_side, &game_side); }
void game_stack_yield(void) { ship_game_stack_swap(&game_side, &host_side); }

void game_stack_stop(void)
{
    free(stack);
    stack = NULL;
}

#elif defined(__3DS__)
/* newlib on the 3DS has no ucontext. The swap saves the AAPCS callee-saved
 * registers (r4-r11, sp, lr, d8-d15) and loads the other side's. */
#include <stdlib.h>
typedef struct { uint32_t r[10]; uint64_t d[8]; } StackContext; /* r4-r11, sp, lr */
static StackContext host_side, game_side;
static void (*game_entry)(void);
static void *stack;

void ship_game_stack_swap(StackContext *save, const StackContext *load);
__asm__(".text\n"
        ".arm\n"
        ".p2align 2\n"
        ".global ship_game_stack_swap\n"
        ".hidden ship_game_stack_swap\n"
        ".type ship_game_stack_swap, %function\n"
        "ship_game_stack_swap:\n"
        "    stmia r0, {r4-r11, sp, lr}\n"
        "    add r2, r0, #40\n"
        "    vstmia r2, {d8-d15}\n"
        "    ldmia r1, {r4-r11, sp, lr}\n"
        "    add r2, r1, #40\n"
        "    vldmia r2, {d8-d15}\n"
        "    bx lr\n"
        ".size ship_game_stack_swap, . - ship_game_stack_swap\n");

static void game_start(void)
{
    game_entry();
    fputs("game returned\n", stderr);
    abort();
}

bool game_stack_start(void (*entry)(void))
{
    stack = aligned_alloc(16, GAME_STACK_BYTES);
    if (!stack) { perror("game stack"); return false; }
    game_entry = entry;
    game_side = (StackContext){ .r = { [8] = (uint32_t)(uintptr_t)stack + GAME_STACK_BYTES,
                                       [9] = (uint32_t)(uintptr_t)game_start } };
    return true;
}

void game_stack_resume(void) { ship_game_stack_swap(&host_side, &game_side); }
void game_stack_yield(void) { ship_game_stack_swap(&game_side, &host_side); }

void game_stack_stop(void)
{
    free(stack);
    stack = NULL;
}

#else
#include <ucontext.h>

static ucontext_t host_side, game_side;
static void *stack; /* macOS swapcontext overwrites uc_stack.ss_sp. */

bool game_stack_start(void (*entry)(void))
{
    if (getcontext(&game_side) || !(stack = malloc(GAME_STACK_BYTES))) {
        perror("game stack");
        return false;
    }
    game_side.uc_stack = (stack_t){ .ss_sp = stack, .ss_size = GAME_STACK_BYTES };
    game_side.uc_link = NULL;
    makecontext(&game_side, entry, 0);
    return true;
}

void game_stack_resume(void)
{
    if (swapcontext(&host_side, &game_side)) { perror("game resume"); abort(); }
}

void game_stack_yield(void)
{
    if (swapcontext(&game_side, &host_side)) { perror("game yield"); abort(); }
}

void game_stack_stop(void)
{
    free(stack);
    stack = NULL;
}
#endif
