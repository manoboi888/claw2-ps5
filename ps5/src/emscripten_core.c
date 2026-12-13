/*
 * Emscripten core runtime, timing, memory, and browser/activity stubs.
 */
#include "claw_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

u32 g_main_loop_func_idx = 0;
bool g_main_loop_running = false;
static u32 g_main_loop_timing_mode = 1;
static u32 g_main_loop_timing_val = 1;

void w2c_env_0x5F_assert_fail(struct w2c_env* env, u32 cond, u32 file, u32 line, u32 func) {
    (void)env;
    fprintf(stderr, "[Claw2] Assertion failed: %s at %s:%u (%s)\n",
            mem_cstr(cond), mem_cstr(file), line, mem_cstr(func));
    abort();
}

void w2c_env_0x5Fabort_js(struct w2c_env* env) {
    (void)env;
    fprintf(stderr, "[Claw2] _abort_js called\n");
    abort();
}

u32 w2c_env_emscripten_get_heap_max(struct w2c_env* env) {
    (void)env;
    return 2147483648u; /* 2 GiB */
}

u32 w2c_env_emscripten_resize_heap(struct w2c_env* env, u32 requested_size) {
    (void)env;
    u64 old_size = g_claw.w2c_memory.size;
    if (requested_size <= old_size) return 1;
    u64 pages_needed = ((u64)requested_size - old_size + 65535ULL) / 65536ULL;
    u64 res = wasm_rt_grow_memory(&g_claw.w2c_memory, pages_needed);
    return (res != (u64)-1) ? 1u : 0u;
}

f64 w2c_env_emscripten_get_now(struct w2c_env* env) {
    (void)env;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (f64)ts.tv_sec * 1000.0 + (f64)ts.tv_nsec / 1e6;
}

f64 w2c_env_emscripten_date_now(struct w2c_env* env) {
    (void)env;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (f64)ts.tv_sec * 1000.0 + (f64)ts.tv_nsec / 1e6;
}

static void write_tm(u32 tm_ptr, const struct tm* t) {
    mem_write_u32(tm_ptr + 0, (u32)t->tm_sec);
    mem_write_u32(tm_ptr + 4, (u32)t->tm_min);
    mem_write_u32(tm_ptr + 8, (u32)t->tm_hour);
    mem_write_u32(tm_ptr + 12, (u32)t->tm_mday);
    mem_write_u32(tm_ptr + 16, (u32)t->tm_mon);
    mem_write_u32(tm_ptr + 20, (u32)t->tm_year);
    mem_write_u32(tm_ptr + 24, (u32)t->tm_wday);
    mem_write_u32(tm_ptr + 28, (u32)t->tm_yday);
    mem_write_u32(tm_ptr + 32, (u32)t->tm_isdst);
    mem_write_u32(tm_ptr + 36, 0);
}

u32 w2c_env_0x5Fgmtime_js(struct w2c_env* env, u64 t_sec, u32 tm_ptr) {
    (void)env;
    time_t tt = (time_t)(int64_t)t_sec;
    struct tm t;
    gmtime_r(&tt, &t);
    write_tm(tm_ptr, &t);
    return 0;
}

u32 w2c_env_0x5Flocaltime_js(struct w2c_env* env, u64 t_sec, u32 tm_ptr) {
    (void)env;
    time_t tt = (time_t)(int64_t)t_sec;
    struct tm t;
    localtime_r(&tt, &t);
    write_tm(tm_ptr, &t);
    return 0;
}

void w2c_env_0x5Ftzset_js(struct w2c_env* env, u32 tz, u32 dl, u32 std_name, u32 dst_name) {
    (void)env;
    mem_write_u32(tz, 0);
    mem_write_u32(dl, 0);
    mem_write_str(std_name, "UTC", 16);
    mem_write_str(dst_name, "UTC", 16);
}

void w2c_env_emscripten_set_main_loop(struct w2c_env* env, u32 func, u32 fps, u32 simulate_infinite_loop) {
    (void)env; (void)fps; (void)simulate_infinite_loop;
    g_main_loop_func_idx = func;
    g_main_loop_running = (func != 0);
}

void w2c_env_emscripten_cancel_main_loop(struct w2c_env* env) {
    (void)env;
    g_main_loop_running = false;
}

u32 w2c_env_emscripten_set_main_loop_timing(struct w2c_env* env, u32 mode, u32 value) {
    (void)env;
    g_main_loop_timing_mode = mode;
    g_main_loop_timing_val = value;
    return 0;
}

void w2c_env_emscripten_get_main_loop_timing(struct w2c_env* env, u32 mode, u32 value) {
    (void)env;
    if (mode) mem_write_u32(mode, g_main_loop_timing_mode);
    if (value) mem_write_u32(value, g_main_loop_timing_val);
}

u32 w2c_env_emscripten_has_asyncify(struct w2c_env* env) { (void)env; return 0; }
void w2c_env_emscripten_sleep(struct w2c_env* env, u32 ms) { (void)env; (void)ms; }
void w2c_env_emscripten_run_script(struct w2c_env* env, u32 s) { (void)env; (void)s; }

/* Window / Canvas / Browser stubs */
f64 w2c_env_emscripten_get_device_pixel_ratio(struct w2c_env* env) { (void)env; return 1.0; }
void w2c_env_emscripten_get_screen_size(struct w2c_env* env, u32 w, u32 h) {
    (void)env;
    if (w) mem_write_u32(w, 640);
    if (h) mem_write_u32(h, 480);
}
u32 w2c_env_emscripten_get_element_css_size(struct w2c_env* env, u32 target, u32 w, u32 h) {
    (void)env; (void)target;
    if (w) mem_write_f64(w, 640.0);
    if (h) mem_write_f64(h, 480.0);
    return 0;
}
u32 w2c_env_emscripten_set_canvas_element_size(struct w2c_env* env, u32 target, u32 w, u32 h) {
    (void)env; (void)target; (void)w; (void)h; return 0;
}
u32 w2c_env_emscripten_set_element_css_size(struct w2c_env* env, u32 target, f64 w, f64 h) {
    (void)env; (void)target; (void)w; (void)h; return 0;
}
void w2c_env_emscripten_set_window_title(struct w2c_env* env, u32 title) { (void)env; (void)title; }
u32 w2c_env_emscripten_get_fullscreen_status(struct w2c_env* env, u32 s) { (void)env; (void)s; return 0; }
u32 w2c_env_emscripten_request_fullscreen_strategy(struct w2c_env* env, u32 t, u32 d, u32 s) { (void)env; (void)t; (void)d; (void)s; return 0; }
u32 w2c_env_emscripten_exit_fullscreen(struct w2c_env* env) { (void)env; return 0; }
u32 w2c_env_emscripten_request_pointerlock(struct w2c_env* env, u32 t, u32 d) { (void)env; (void)t; (void)d; return 0; }
u32 w2c_env_emscripten_exit_pointerlock(struct w2c_env* env) { (void)env; return 0; }
u32 w2c_env_emscripten_get_preloaded_image_data(struct w2c_env* env, u32 p, u32 w, u32 h) { (void)env; (void)p; (void)w; (void)h; return 0; }
u32 w2c_env_emscripten_get_preloaded_image_data_from_FILE(struct w2c_env* env, u32 f, u32 w, u32 h) { (void)env; (void)f; (void)w; (void)h; return 0; }

u32 w2c_env_emscripten_set_beforeunload_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c) { (void)e;(void)a;(void)b;(void)c; return 0; }
u32 w2c_env_emscripten_set_blur_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }
u32 w2c_env_emscripten_set_devicemotion_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32 w2c_env_emscripten_set_focus_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }
u32 w2c_env_emscripten_set_fullscreenchange_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }
u32 w2c_env_emscripten_set_orientationchange_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32 w2c_env_emscripten_set_pointerlockchange_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }
u32 w2c_env_emscripten_set_resize_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }
u32 w2c_env_emscripten_set_visibilitychange_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32 w2c_env_emscripten_set_wheel_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d, u32 f) { (void)e;(void)a;(void)b;(void)c;(void)d;(void)f; return 0; }

/* Discord Activity & WebSocket stubs */
void w2c_env_clawActivityConnect(struct w2c_env* e) { (void)e; }
void w2c_env_clawActivityDisconnect(struct w2c_env* e) { (void)e; }
void w2c_env_clawActivityError(struct w2c_env* e, u32 a, u32 b) { (void)e;(void)a;(void)b; }
void w2c_env_clawActivityPresence(struct w2c_env* e, u32 a, u32 b) { (void)e;(void)a;(void)b; }
u32  w2c_env_clawActivityStatus(struct w2c_env* e) { (void)e; return 0; }
u32  w2c_env_clawLobbyResult(struct w2c_env* e, u32 a) { (void)e;(void)a; return 0; }
u32  w2c_env_clawLobbySnapshot(struct w2c_env* e) { (void)e; return 0; }
u32  w2c_env_clawLobbyStart(struct w2c_env* e, u32 a, u32 b) { (void)e;(void)a;(void)b; return 0; }

u32  w2c_env_emscripten_websocket_is_supported(struct w2c_env* e) { (void)e; return 0; }
u32  w2c_env_emscripten_websocket_new(struct w2c_env* e, u32 a) { (void)e;(void)a; return 0; }
u32  w2c_env_emscripten_websocket_close(struct w2c_env* e, u32 a, u32 b, u32 c) { (void)e;(void)a;(void)b;(void)c; return 0; }
u32  w2c_env_emscripten_websocket_delete(struct w2c_env* e, u32 a) { (void)e;(void)a; return 0; }
u32  w2c_env_emscripten_websocket_get_buffered_amount(struct w2c_env* e, u32 a, u32 b) { (void)e;(void)a;(void)b; return 0; }
u32  w2c_env_emscripten_websocket_send_binary(struct w2c_env* e, u32 a, u32 b, u32 c) { (void)e;(void)a;(void)b;(void)c; return 0; }
u32  w2c_env_emscripten_websocket_send_utf8_text(struct w2c_env* e, u32 a, u32 b) { (void)e;(void)a;(void)b; return 0; }
u32  w2c_env_emscripten_websocket_set_onclose_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32  w2c_env_emscripten_websocket_set_onerror_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32  w2c_env_emscripten_websocket_set_onmessage_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }
u32  w2c_env_emscripten_websocket_set_onopen_callback_on_thread(struct w2c_env* e, u32 a, u32 b, u32 c, u32 d) { (void)e;(void)a;(void)b;(void)c;(void)d; return 0; }

void w2c_env_syncTouchTextInput(struct w2c_env* e, u32 a, u32 b, f32 c, f32 d, f32 f, f32 g, f32 h, f32 i, u32 j) {
    (void)e;(void)a;(void)b;(void)c;(void)d;(void)f;(void)g;(void)h;(void)i;(void)j;
}
