/*
 * Minimal WABT wasm-rt runtime for PS5 & Linux host.
 * Uses standard calloc/realloc instead of mmap/mprotect so PS5 titles never
 * hit virtual reservation / page-table limits.
 */
#include "wasm-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

#define PAGE_SIZE 65536u

static jmp_buf g_trap_jmp;
static bool g_trap_jmp_active = false;
static wasm_rt_trap_t g_last_trap = WASM_RT_TRAP_NONE;

uint8_t* g_wasm_mem_base = NULL;
static uint64_t g_wasm_mem_cap = 0;

uint32_t wasm_rt_call_stack_depth = 0;

void wasm_rt_init(void) {
}

bool wasm_rt_is_initialized(void) {
    return true;
}

void wasm_rt_free(void) {
}

void wasm_rt_trap(wasm_rt_trap_t code) {
    g_last_trap = code;
    fprintf(stderr, "[wasm-rt] TRAP code=%d\n", (int)code);
    if (g_trap_jmp_active) {
        longjmp(g_trap_jmp, (int)code);
    }
    abort();
}

void wasm_rt_allocate_memory(wasm_rt_memory_t* memory,
                             uint64_t initial_pages,
                             uint64_t max_pages,
                             bool is64) {
    (void)is64;
    uint64_t byte_length = initial_pages * PAGE_SIZE;
    uint64_t max_bytes = max_pages * PAGE_SIZE;
    uint64_t cap_bytes = byte_length;
    if (max_bytes > byte_length) {
        uint64_t target_cap = 512ULL * 1024 * 1024;
        if (target_cap < byte_length) target_cap = byte_length;
        if (target_cap > max_bytes) target_cap = max_bytes;
        cap_bytes = target_cap;
    }

    uint8_t* data = (uint8_t*)malloc(cap_bytes ? cap_bytes : 1);
    if (!data && cap_bytes > 256ULL * 1024 * 1024) {
        cap_bytes = 256ULL * 1024 * 1024;
        if (cap_bytes < byte_length) cap_bytes = byte_length;
        data = (uint8_t*)malloc(cap_bytes ? cap_bytes : 1);
    }
    if (!data) {
        cap_bytes = byte_length ? byte_length : 1;
        data = (uint8_t*)malloc(cap_bytes);
    }
    if (!data) {
        fprintf(stderr, "[wasm-rt] Failed to allocate %llu bytes\n",
                (unsigned long long)byte_length);
        abort();
    }
    if (byte_length > 0) {
        memset(data, 0, byte_length);
    }

    memory->pages = initial_pages;
    memory->max_pages = max_pages;
    memory->size = byte_length;
    memory->is64 = false;
    memory->data = data;
    g_wasm_mem_base = data;
    g_wasm_mem_cap = cap_bytes;
}

uint64_t wasm_rt_grow_memory(wasm_rt_memory_t* memory, uint64_t delta) {
    uint64_t old_pages = memory->pages;
    uint64_t new_pages = old_pages + delta;
    if (delta == 0) return old_pages;
    if (new_pages < old_pages || new_pages > memory->max_pages) {
        return (uint64_t)-1;
    }
    uint64_t old_size = old_pages * PAGE_SIZE;
    uint64_t new_size = new_pages * PAGE_SIZE;
    if (memory->data == g_wasm_mem_base && new_size <= g_wasm_mem_cap) {
        memset(memory->data + old_size, 0, new_size - old_size);
        memory->pages = new_pages;
        memory->size = new_size;
        return old_pages;
    }
    bool was_global = (memory->data == g_wasm_mem_base);
    uint8_t* new_data = (uint8_t*)realloc(memory->data, new_size);
    if (!new_data) {
        return (uint64_t)-1;
    }
    memset(new_data + old_size, 0, new_size - old_size);
    memory->data = new_data;
    memory->pages = new_pages;
    memory->size = new_size;
    if (was_global) {
        g_wasm_mem_base = new_data;
        g_wasm_mem_cap = new_size;
    }
    return old_pages;
}

void wasm_rt_free_memory(wasm_rt_memory_t* memory) {
    if (memory->data == g_wasm_mem_base) {
        g_wasm_mem_base = NULL;
        g_wasm_mem_cap = 0;
    }
    free(memory->data);
    memory->data = NULL;
    memory->size = 0;
    memory->pages = 0;
}

void wasm_rt_allocate_funcref_table(wasm_rt_funcref_table_t* table,
                                    uint32_t elements,
                                    uint32_t max_elements) {
    table->size = elements;
    table->max_size = max_elements;
    table->data = (wasm_rt_funcref_t*)calloc(elements ? elements : 1, sizeof(wasm_rt_funcref_t));
}

void wasm_rt_free_funcref_table(wasm_rt_funcref_table_t* table) {
    free(table->data);
    table->data = NULL;
    table->size = 0;
}

void wasm_rt_allocate_externref_table(wasm_rt_externref_table_t* table,
                                      uint32_t elements,
                                      uint32_t max_elements) {
    table->size = elements;
    table->max_size = max_elements;
    table->data = (wasm_rt_externref_t*)calloc(elements ? elements : 1, sizeof(wasm_rt_externref_t));
}

void wasm_rt_free_externref_table(wasm_rt_externref_table_t* table) {
    free(table->data);
    table->data = NULL;
    table->size = 0;
}
