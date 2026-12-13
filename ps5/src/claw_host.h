#ifndef CLAW_HOST_H
#define CLAW_HOST_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "Claw2.h"

#ifdef __cplusplus
extern "C" {
#endif

struct w2c_env { int dummy; };
struct w2c_wasi__snapshot__preview1 { int dummy; };

extern w2c_Claw2 g_claw;
extern struct w2c_env g_env;
extern struct w2c_wasi__snapshot__preview1 g_wasi;

extern char g_assets_root[512];
extern char g_save_root[512];
extern bool g_quit_requested;
extern uint32_t g_rendered_frames;
extern bool g_claw_started;
extern const char* g_dump_frame_path;
extern volatile bool g_in_menu;
extern uint64_t g_frame_shader_us;
extern uint32_t g_frame_shader_calls;

typedef struct {
    bool aspect_16_9;
    bool filter_linear;
    bool use_vulkan;
    bool perf_log;
    int  cursor_speed;
} ClawConfig;

extern ClawConfig g_cfg;

static inline uint8_t* mem_base(void) {
    return g_claw.w2c_memory.data;
}

static inline size_t mem_size(void) {
    return g_claw.w2c_memory.size;
}

static inline void* mem_ptr(u32 addr) {
    if (addr == 0 || (size_t)addr >= g_claw.w2c_memory.size) {
        return NULL;
    }
    return g_claw.w2c_memory.data + addr;
}

static inline const char* mem_cstr(u32 addr) {
    if (addr == 0 || (size_t)addr >= g_claw.w2c_memory.size) {
        return "";
    }
    return (const char*)(g_claw.w2c_memory.data + addr);
}

static inline u32 mem_read_u32(u32 addr) {
    u32 v = 0;
    if ((size_t)addr + 4 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(&v, g_claw.w2c_memory.data + addr, 4);
    }
    return v;
}

static inline void mem_write_u32(u32 addr, u32 v) {
    if ((size_t)addr + 4 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(g_claw.w2c_memory.data + addr, &v, 4);
    }
}

static inline u64 mem_read_u64(u32 addr) {
    u64 v = 0;
    if ((size_t)addr + 8 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(&v, g_claw.w2c_memory.data + addr, 8);
    }
    return v;
}

static inline void mem_write_u64(u32 addr, u64 v) {
    if ((size_t)addr + 8 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(g_claw.w2c_memory.data + addr, &v, 8);
    }
}

static inline void mem_write_u16(u32 addr, u16 v) {
    if ((size_t)addr + 2 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(g_claw.w2c_memory.data + addr, &v, 2);
    }
}

static inline void mem_write_u8(u32 addr, u8 v) {
    if ((size_t)addr + 1 <= g_claw.w2c_memory.size) {
        g_claw.w2c_memory.data[addr] = v;
    }
}

static inline f32 mem_read_f32(u32 addr) {
    f32 v = 0;
    if ((size_t)addr + 4 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(&v, g_claw.w2c_memory.data + addr, 4);
    }
    return v;
}

static inline void mem_write_f32(u32 addr, f32 v) {
    if ((size_t)addr + 4 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(g_claw.w2c_memory.data + addr, &v, 4);
    }
}

static inline void mem_write_f64(u32 addr, f64 v) {
    if ((size_t)addr + 8 <= g_claw.w2c_memory.size) {
        __builtin_memcpy(g_claw.w2c_memory.data + addr, &v, 8);
    }
}

static inline void mem_write_str(u32 addr, const char* s, size_t max_len) {
    if (!addr || !max_len || (size_t)addr >= g_claw.w2c_memory.size) return;
    size_t avail = g_claw.w2c_memory.size - (size_t)addr;
    if (max_len > avail) max_len = avail;
    size_t i = 0;
    while (i + 1 < max_len && s && s[i]) {
        g_claw.w2c_memory.data[addr + i] = (uint8_t)s[i];
        i++;
    }
    g_claw.w2c_memory.data[addr + i] = 0;
}

/* Indirect function table helper */
static inline const wasm_rt_funcref_t* claw_table_get(u32 idx) {
    if (idx >= g_claw.w2c_0x5F_indirect_function_table.size) return NULL;
    return &g_claw.w2c_0x5F_indirect_function_table.data[idx];
}

/* Subsystem APIs */
void claw_storage_init(void);
void claw_config_load(void);
void claw_config_save(void);
void claw_config_toggle_aspect(void);

bool ps5_vk_init(void);
void ps5_vk_present(u32 w, u32 h, const void* rgba_pixels);
void ps5_vk_shutdown(void);

void claw_posix_init(const char* assets_root, const char* save_root);
void claw_on_state_refresh(u32 claw_mgr_ptr);
void claw_video_present(u32 w, u32 h, u32 pixels_ptr);
void claw_audio_init(void);
void claw_audio_pump(void);
void claw_audio_shutdown(void);
int  claw_audio_asm_const(u32 id, const u32* args, u32* out_ret);

void claw_input_init(void);
void claw_input_poll(void);
void claw_input_shutdown(void);
void claw_input_send_key(u32 event_type, u32 keycode, const char* key, const char* code, u32 location);
int  claw_input_rumble(u32 pad_idx, u32 weak, u32 strong, u32 lt, u32 rt);
int  claw_input_has_rumble(u32 pad_idx);
void claw_input_get_name(u32 pad_idx, u32 buf_ptr, u32 buf_len);

u32  claw_mouse_get_x(void);
u32  claw_mouse_get_y(void);
u32  claw_mouse_get_buttons(void);
u32  claw_mouse_get_button(u32 dom_button_idx);
void claw_mouse_add_delta(float dx, float dy);
void claw_mouse_set_ext_buttons(u32 mask);
void claw_mouse_register_struct_size(u32 size);
void claw_mouse_register_window(u32 window_data);
void claw_mouse_register_global_up(u32 global_data);

#ifdef __PROSPERO__
void ps5_ext_input_init(void);
void ps5_ext_input_poll(void);
void ps5_ext_input_shutdown(void);
#endif

void claw_shader_set_uniform4f(const char* name, f32 x, f32 y, f32 z, f32 w);
void claw_shader_set_uniform1f(const char* name, f32 x);
void claw_shader_set_uniform2f(const char* name, f32 x, f32 y);
void claw_shader_reset_text(void);
int  claw_shader_render_text(u32 input_ptr, u32 output_ptr, u32 width, u32 height);
int  claw_shader_render_palette(u32 input_ptr, u32 palette_ptr, u32 output_ptr,
                                u32 width, u32 height, u32 palette_height,
                                u32 colors_ptr, u32 shader_src_ptr);

typedef void (*claw_main_loop_fn)(void);
extern u32 g_main_loop_func_idx;
extern bool g_main_loop_running;
extern uint32_t g_frame_invoke_calls;

#ifdef __cplusplus
}
#endif

#endif /* CLAW_HOST_H */
