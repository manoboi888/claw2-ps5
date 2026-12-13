/*
 * Emscripten JS-style C++ exception handling & invoke_* wrappers for wasm2c.
 * Implements setjmp/longjmp stack unwinding over w2c_Claw2___indirect_function_table.
 */
#include "claw_host.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_INVOKE_DEPTH 512

#if defined(__GNUC__) && defined(__x86_64__)
typedef void* FastJmpBuf[5];
#define FAST_SETJMP(b) __builtin_setjmp(b)
#define FAST_LONGJMP(b) __builtin_longjmp((b), 1)
#else
typedef jmp_buf FastJmpBuf;
#define FAST_SETJMP(b) setjmp(b)
#define FAST_LONGJMP(b) longjmp((b), 1)
#endif

typedef struct {
    FastJmpBuf env;
    u32 saved_sp;
} InvokeFrame;

static InvokeFrame g_invoke_stack[MAX_INVOKE_DEPTH];
static int g_invoke_depth = 0;

uint32_t g_frame_invoke_calls = 0;

static u32 g_last_thrown_ptr = 0;
static u32 g_uncaught_exceptions = 0;

/* Track caught exceptions stack for __cxa_rethrow */
#define MAX_CAUGHT_DEPTH 64
static u32 g_caught_stack[MAX_CAUGHT_DEPTH];
static int g_caught_depth = 0;

static void eh_throw_ptr(u32 ptr) {
    g_last_thrown_ptr = ptr;
    if (g_invoke_depth > 0) {
        FAST_LONGJMP(g_invoke_stack[g_invoke_depth - 1].env);
    }
    fprintf(stderr, "[emscripten_eh] Uncaught C++ exception ptr=0x%x\n", ptr);
    abort();
}

void w2c_env_0x5F_cxa_throw(struct w2c_env* env, u32 ptr, u32 type, u32 destructor) {
    (void)env;
    /* Emscripten ExceptionInfo layout:
     * ptr - 24: __cxa_exception header; we store type at ptr-12, destructor at ptr-8,
     * or rely on __cxa_can_catch exported from Wasm which reads the header.
     * In Emscripten's __cxa_throw, Wasm has already called __cxa_allocate_exception
     * and __cxa_throw is called with (ptr, type, destructor).
     * Store type & destructor in the Emscripten exception header (ptr - 24).
     */
    /* Emscripten ExceptionInfo offsets (from library_exceptions.js):
     * ptr - 24: refcount (u32) = 0
     * ptr - 20: adjustedPtr (u32) = ptr
     * ptr - 16: type (u32) = type
     * ptr - 12: destructor (u32) = destructor
     * ptr - 8:  caught (u8), rethrown (u8)
     */
    if (ptr >= 24) {
        mem_write_u32(ptr - 24, 0);
        mem_write_u32(ptr - 20, ptr);
        mem_write_u32(ptr - 16, type);
        mem_write_u32(ptr - 12, destructor);
        mem_write_u8(ptr - 8, 0);
        mem_write_u8(ptr - 7, 0);
    }
    g_uncaught_exceptions++;
    eh_throw_ptr(ptr);
}

void w2c_env_0x5F_resumeException(struct w2c_env* env, u32 ptr) {
    (void)env;
    eh_throw_ptr(ptr);
}

u32 w2c_env_0x5F_cxa_begin_catch(struct w2c_env* env, u32 ptr) {
    (void)env;
    if (g_uncaught_exceptions > 0) g_uncaught_exceptions--;
    if (ptr >= 24) {
        mem_write_u8(ptr - 8, 1); /* caught = true */
        mem_write_u8(ptr - 7, 0); /* rethrown = false */
    }
    if (g_caught_depth < MAX_CAUGHT_DEPTH) {
        g_caught_stack[g_caught_depth++] = ptr;
    }
    w2c_Claw2_0x5F_cxa_increment_exception_refcount(&g_claw, ptr);
    u32 adj = (ptr >= 24) ? mem_read_u32(ptr - 20) : ptr;
    return adj ? adj : ptr;
}

void w2c_env_0x5F_cxa_end_catch(struct w2c_env* env) {
    (void)env;
    w2c_Claw2_setThrew(&g_claw, 0, 0);
    if (g_caught_depth > 0) {
        u32 ptr = g_caught_stack[--g_caught_depth];
        u8 rethrown = (ptr >= 24) ? g_claw.w2c_memory.data[ptr - 7] : 0;
        if (!rethrown) {
            w2c_Claw2_0x5F_cxa_decrement_exception_refcount(&g_claw, ptr);
        }
    }
}

void w2c_env_0x5F_cxa_rethrow(struct w2c_env* env) {
    (void)env;
    u32 ptr = (g_caught_depth > 0) ? g_caught_stack[g_caught_depth - 1] : g_last_thrown_ptr;
    if (ptr >= 24) {
        mem_write_u8(ptr - 7, 1); /* rethrown = true */
        mem_write_u8(ptr - 8, 0); /* caught = false */
    }
    g_uncaught_exceptions++;
    w2c_Claw2_0x5F_cxa_increment_exception_refcount(&g_claw, ptr);
    eh_throw_ptr(ptr);
}

u32 w2c_env_0x5F_cxa_uncaught_exceptions(struct w2c_env* env) {
    (void)env;
    return g_uncaught_exceptions;
}

u32 w2c_env_0x5F_cxa_current_primary_exception(struct w2c_env* env) {
    (void)env;
    if (g_caught_depth > 0) {
        u32 ptr = g_caught_stack[g_caught_depth - 1];
        w2c_Claw2_0x5F_cxa_increment_exception_refcount(&g_claw, ptr);
        return ptr;
    }
    return 0;
}

void w2c_env_0x5F_cxa_rethrow_primary_exception(struct w2c_env* env, u32 ptr) {
    (void)env;
    if (!ptr) return;
    if (ptr >= 24) {
        mem_write_u8(ptr - 7, 1);
        mem_write_u8(ptr - 8, 0);
    }
    g_uncaught_exceptions++;
    w2c_Claw2_0x5F_cxa_increment_exception_refcount(&g_claw, ptr);
    eh_throw_ptr(ptr);
}

u32 w2c_env_llvm_eh_typeid_for(struct w2c_env* env, u32 type) {
    (void)env;
    return type;
}

static u32 find_matching_catch(const u32* types, int count) {
    u32 thrown = g_last_thrown_ptr;
    if (!thrown) {
        w2c_Claw2_0x5Femscripten_tempret_set(&g_claw, 0);
        return 0;
    }
    u32 thrown_type = (thrown >= 24) ? mem_read_u32(thrown - 16) : 0;
    if (!thrown_type) {
        w2c_Claw2_0x5Femscripten_tempret_set(&g_claw, 0);
        return thrown;
    }
    /* Allocate 4 bytes on Wasm stack for adjustedPtr */
    u32 sp = w2c_Claw2_emscripten_stack_get_current(&g_claw);
    u32 adj_ptr_addr = w2c_Claw2_0x5Femscripten_stack_alloc(&g_claw, 4);
    for (int i = 0; i < count; i++) {
        u32 caught_type = types[i];
        if (caught_type == 0) {
            /* catch (...) */
            w2c_Claw2_0x5Femscripten_stack_restore(&g_claw, sp);
            w2c_Claw2_0x5Femscripten_tempret_set(&g_claw, 0);
            return thrown;
        }
        mem_write_u32(adj_ptr_addr, thrown);
        if (w2c_Claw2_0x5F_cxa_can_catch(&g_claw, caught_type, thrown_type, adj_ptr_addr)) {
            u32 adj = mem_read_u32(adj_ptr_addr);
            if (thrown >= 24) mem_write_u32(thrown - 20, adj);
            w2c_Claw2_0x5Femscripten_stack_restore(&g_claw, sp);
            w2c_Claw2_0x5Femscripten_tempret_set(&g_claw, caught_type);
            return thrown;
        }
    }
    w2c_Claw2_0x5Femscripten_stack_restore(&g_claw, sp);
    w2c_Claw2_0x5Femscripten_tempret_set(&g_claw, thrown_type);
    return thrown;
}

u32 w2c_env_0x5F_cxa_find_matching_catch_2(struct w2c_env* env) {
    (void)env;
    return find_matching_catch(NULL, 0);
}

u32 w2c_env_0x5F_cxa_find_matching_catch_3(struct w2c_env* env, u32 a0) {
    (void)env;
    u32 types[1] = {a0};
    return find_matching_catch(types, 1);
}

u32 w2c_env_0x5F_cxa_find_matching_catch_4(struct w2c_env* env, u32 a0, u32 a1) {
    (void)env;
    u32 types[2] = {a0, a1};
    return find_matching_catch(types, 2);
}

u32 w2c_env_0x5F_cxa_find_matching_catch_5(struct w2c_env* env, u32 a0, u32 a1, u32 a2) {
    (void)env;
    u32 types[3] = {a0, a1, a2};
    return find_matching_catch(types, 3);
}

/* Macros for invoke_* wrappers */
#define INVOKE_RET(name, ret_t, zero_val, fn_sig, call_args, ...) \
ret_t w2c_env_##name(struct w2c_env* env, u32 idx, ##__VA_ARGS__) { \
    (void)env; \
    g_frame_invoke_calls++; \
    const wasm_rt_funcref_t* ref = claw_table_get(idx); \
    if (__builtin_expect(!ref || !ref->func, 0)) { \
        fprintf(stderr, "[emscripten_eh] Null indirect call in " #name " idx=%u\n", idx); \
        return zero_val; \
    } \
    if (__builtin_expect(g_invoke_depth >= MAX_INVOKE_DEPTH, 0)) { \
        fprintf(stderr, "[emscripten_eh] invoke stack overflow\n"); \
        abort(); \
    } \
    InvokeFrame* frame = &g_invoke_stack[g_invoke_depth++]; \
    frame->saved_sp = g_claw.w2c_0x5F_stack_pointer; \
    if (FAST_SETJMP(frame->env) == 0) { \
        typedef ret_t (*fn_t) fn_sig; \
        ret_t res = ((fn_t)ref->func) call_args; \
        g_invoke_depth--; \
        return res; \
    } else { \
        u32 saved_sp = g_invoke_stack[--g_invoke_depth].saved_sp; \
        w2c_Claw2_0x5Femscripten_stack_restore(&g_claw, saved_sp); \
        w2c_Claw2_setThrew(&g_claw, 1, g_last_thrown_ptr); \
        return zero_val; \
    } \
}

#define INVOKE_VOID(name, fn_sig, call_args, ...) \
void w2c_env_##name(struct w2c_env* env, u32 idx, ##__VA_ARGS__) { \
    (void)env; \
    g_frame_invoke_calls++; \
    const wasm_rt_funcref_t* ref = claw_table_get(idx); \
    if (__builtin_expect(!ref || !ref->func, 0)) { \
        fprintf(stderr, "[emscripten_eh] Null indirect call in " #name " idx=%u\n", idx); \
        return; \
    } \
    if (__builtin_expect(g_invoke_depth >= MAX_INVOKE_DEPTH, 0)) { \
        fprintf(stderr, "[emscripten_eh] invoke stack overflow\n"); \
        abort(); \
    } \
    InvokeFrame* frame = &g_invoke_stack[g_invoke_depth++]; \
    frame->saved_sp = g_claw.w2c_0x5F_stack_pointer; \
    if (FAST_SETJMP(frame->env) == 0) { \
        typedef void (*fn_t) fn_sig; \
        ((fn_t)ref->func) call_args; \
        g_invoke_depth--; \
    } else { \
        u32 saved_sp = g_invoke_stack[--g_invoke_depth].saved_sp; \
        w2c_Claw2_0x5Femscripten_stack_restore(&g_claw, saved_sp); \
        w2c_Claw2_setThrew(&g_claw, 1, g_last_thrown_ptr); \
    } \
}

#define MI (ref->module_instance)

INVOKE_RET(invoke_d, f64, 0.0, (void*), (MI))
INVOKE_RET(invoke_diii, f64, 0.0, (void*, u32, u32, u32), (MI, a0, a1, a2), u32 a0, u32 a1, u32 a2)
INVOKE_RET(invoke_fii, f32, 0.0f, (void*, u32, u32), (MI, a0, a1), u32 a0, u32 a1)
INVOKE_RET(invoke_fiifi, f32, 0.0f, (void*, u32, u32, f32, u32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, f32 a2, u32 a3)
INVOKE_RET(invoke_fiii, f32, 0.0f, (void*, u32, u32, u32), (MI, a0, a1, a2), u32 a0, u32 a1, u32 a2)

INVOKE_RET(invoke_i, u32, 0, (void*), (MI))
INVOKE_RET(invoke_idiii, u32, 0, (void*, f64, u32, u32, u32), (MI, a0, a1, a2, a3), f64 a0, u32 a1, u32 a2, u32 a3)
INVOKE_RET(invoke_ii, u32, 0, (void*, u32), (MI, a0), u32 a0)
INVOKE_RET(invoke_iif, u32, 0, (void*, u32, f32), (MI, a0, a1), u32 a0, f32 a1)
INVOKE_RET(invoke_iiffff, u32, 0, (void*, u32, f32, f32, f32, f32), (MI, a0, a1, a2, a3, a4), u32 a0, f32 a1, f32 a2, f32 a3, f32 a4)
INVOKE_RET(invoke_iii, u32, 0, (void*, u32, u32), (MI, a0, a1), u32 a0, u32 a1)
INVOKE_RET(invoke_iiii, u32, 0, (void*, u32, u32, u32), (MI, a0, a1, a2), u32 a0, u32 a1, u32 a2)
INVOKE_RET(invoke_iiiii, u32, 0, (void*, u32, u32, u32, u32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u32 a2, u32 a3)
INVOKE_RET(invoke_iiiiidii, u32, 0, (void*, u32, u32, u32, u32, f64, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6), u32 a0, u32 a1, u32 a2, u32 a3, f64 a4, u32 a5, u32 a6)
INVOKE_RET(invoke_iiiiii, u32, 0, (void*, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4)
INVOKE_RET(invoke_iiiiiii, u32, 0, (void*, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5)
INVOKE_RET(invoke_iiiiiiii, u32, 0, (void*, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6)
INVOKE_RET(invoke_iiiiiiiii, u32, 0, (void*, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7)
INVOKE_RET(invoke_iiiiiiiiii, u32, 0, (void*, u32, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7, u32 a8)
INVOKE_RET(invoke_iiiiiiiiiiii, u32, 0, (void*, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7, u32 a8, u32 a9, u32 a10)

INVOKE_RET(invoke_iiiiij, u32, 0, (void*, u32, u32, u32, u32, u64), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u32 a2, u32 a3, u64 a4)
INVOKE_RET(invoke_iiiij, u32, 0, (void*, u32, u32, u32, u64), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u32 a2, u64 a3)
INVOKE_RET(invoke_iiiiji, u32, 0, (void*, u32, u32, u32, u64, u32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u32 a2, u64 a3, u32 a4)
INVOKE_RET(invoke_iiij, u32, 0, (void*, u32, u32, u64), (MI, a0, a1, a2), u32 a0, u32 a1, u64 a2)
INVOKE_RET(invoke_iiiji, u32, 0, (void*, u32, u32, u64, u32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u64 a2, u32 a3)
INVOKE_RET(invoke_iiijj, u32, 0, (void*, u32, u32, u64, u64), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u64 a2, u64 a3)
INVOKE_RET(invoke_iiji, u32, 0, (void*, u32, u64, u32), (MI, a0, a1, a2), u32 a0, u64 a1, u32 a2)
INVOKE_RET(invoke_ijjiii, u32, 0, (void*, u64, u64, u32, u32, u32), (MI, a0, a1, a2, a3, a4), u64 a0, u64 a1, u32 a2, u32 a3, u32 a4)

INVOKE_RET(invoke_j, u64, 0, (void*), (MI))
INVOKE_RET(invoke_ji, u64, 0, (void*, u32), (MI, a0), u32 a0)
INVOKE_RET(invoke_jii, u64, 0, (void*, u32, u32), (MI, a0, a1), u32 a0, u32 a1)
INVOKE_RET(invoke_jiii, u64, 0, (void*, u32, u32, u32), (MI, a0, a1, a2), u32 a0, u32 a1, u32 a2)
INVOKE_RET(invoke_jijii, u64, 0, (void*, u32, u64, u32, u32), (MI, a0, a1, a2, a3), u32 a0, u64 a1, u32 a2, u32 a3)

INVOKE_VOID(invoke_v, (void*), (MI))
INVOKE_VOID(invoke_vi, (void*, u32), (MI, a0), u32 a0)
INVOKE_VOID(invoke_vif, (void*, u32, f32), (MI, a0, a1), u32 a0, f32 a1)
INVOKE_VOID(invoke_vifff, (void*, u32, f32, f32, f32), (MI, a0, a1, a2, a3), u32 a0, f32 a1, f32 a2, f32 a3)
INVOKE_VOID(invoke_viffffi, (void*, u32, f32, f32, f32, f32, u32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, f32 a1, f32 a2, f32 a3, f32 a4, u32 a5)
INVOKE_VOID(invoke_vifi, (void*, u32, f32, u32), (MI, a0, a1, a2), u32 a0, f32 a1, u32 a2)
INVOKE_VOID(invoke_vii, (void*, u32, u32), (MI, a0, a1), u32 a0, u32 a1)
INVOKE_VOID(invoke_viif, (void*, u32, u32, f32), (MI, a0, a1, a2), u32 a0, u32 a1, f32 a2)
INVOKE_VOID(invoke_viiff, (void*, u32, u32, f32, f32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, f32 a2, f32 a3)
INVOKE_VOID(invoke_viifff, (void*, u32, u32, f32, f32, f32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, f32 a2, f32 a3, f32 a4)
INVOKE_VOID(invoke_viiffif, (void*, u32, u32, f32, f32, u32, f32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, u32 a1, f32 a2, f32 a3, u32 a4, f32 a5)
INVOKE_VOID(invoke_viiffiii, (void*, u32, u32, f32, f32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6), u32 a0, u32 a1, f32 a2, f32 a3, u32 a4, u32 a5, u32 a6)
INVOKE_VOID(invoke_viii, (void*, u32, u32, u32), (MI, a0, a1, a2), u32 a0, u32 a1, u32 a2)
INVOKE_VOID(invoke_viiif, (void*, u32, u32, u32, f32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u32 a2, f32 a3)
INVOKE_VOID(invoke_viiiffffiii, (void*, u32, u32, u32, f32, f32, f32, f32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9), u32 a0, u32 a1, u32 a2, f32 a3, f32 a4, f32 a5, f32 a6, u32 a7, u32 a8, u32 a9)
INVOKE_VOID(invoke_viiifffii, (void*, u32, u32, u32, f32, f32, f32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7), u32 a0, u32 a1, u32 a2, f32 a3, f32 a4, f32 a5, u32 a6, u32 a7)
INVOKE_VOID(invoke_viiii, (void*, u32, u32, u32, u32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u32 a2, u32 a3)
INVOKE_VOID(invoke_viiiif, (void*, u32, u32, u32, u32, f32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u32 a2, u32 a3, f32 a4)
INVOKE_VOID(invoke_viiiifi, (void*, u32, u32, u32, u32, f32, u32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, u32 a1, u32 a2, u32 a3, f32 a4, u32 a5)
INVOKE_VOID(invoke_viiiii, (void*, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4)
INVOKE_VOID(invoke_viiiiif, (void*, u32, u32, u32, u32, u32, f32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, f32 a5)
INVOKE_VOID(invoke_viiiiii, (void*, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5)
INVOKE_VOID(invoke_viiiiiii, (void*, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6)
INVOKE_VOID(invoke_viiiiiiii, (void*, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7)
INVOKE_VOID(invoke_viiiiiiiiii, (void*, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7, u32 a8, u32 a9)
INVOKE_VOID(invoke_viiiiiiiiiiiii, (void*, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7, u32 a8, u32 a9, u32 a10, u32 a11, u32 a12)
INVOKE_VOID(invoke_viiiiiiiiiiiiiii, (void*, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32), (MI, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14), u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7, u32 a8, u32 a9, u32 a10, u32 a11, u32 a12, u32 a13, u32 a14)
INVOKE_VOID(invoke_viiji, (void*, u32, u32, u64, u32), (MI, a0, a1, a2, a3), u32 a0, u32 a1, u64 a2, u32 a3)
INVOKE_VOID(invoke_viijii, (void*, u32, u32, u64, u32, u32), (MI, a0, a1, a2, a3, a4), u32 a0, u32 a1, u64 a2, u32 a3, u32 a4)
INVOKE_VOID(invoke_vij, (void*, u32, u64), (MI, a0, a1), u32 a0, u64 a1)
INVOKE_VOID(invoke_viji, (void*, u32, u64, u32), (MI, a0, a1, a2), u32 a0, u64 a1, u32 a2)
INVOKE_VOID(invoke_vijii, (void*, u32, u64, u32, u32), (MI, a0, a1, a2, a3), u32 a0, u64 a1, u32 a2, u32 a3)
INVOKE_VOID(invoke_vijiii, (void*, u32, u64, u32, u32, u32), (MI, a0, a1, a2, a3, a4), u32 a0, u64 a1, u32 a2, u32 a3, u32 a4)
INVOKE_VOID(invoke_vijj, (void*, u32, u64, u64), (MI, a0, a1, a2), u32 a0, u64 a1, u64 a2)
INVOKE_VOID(invoke_vijjff, (void*, u32, u64, u64, f32, f32), (MI, a0, a1, a2, a3, a4), u32 a0, u64 a1, u64 a2, f32 a3, f32 a4)
