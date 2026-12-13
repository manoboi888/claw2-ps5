/*
 * Native PS5 & Host entry point for Claw2 (wasm2c + SDL2).
 */
#include "claw_host.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef __PROSPERO__
#include "ps5runtime.h"
#endif

w2c_Claw2 g_claw;
struct w2c_env g_env;
struct w2c_wasi__snapshot__preview1 g_wasi;

char g_assets_root[512] = "./assets";
char g_save_root[512] = "./save";
bool g_quit_requested = false;
uint32_t g_rendered_frames = 0;
bool g_claw_started = false;
const char* g_dump_frame_path = NULL;

static SDL_Window* g_window = NULL;
static SDL_Renderer* g_renderer = NULL;
static SDL_Texture* g_texture = NULL;
static u32 g_tex_w = 0, g_tex_h = 0;
static bool g_vk_active = false;
static uint64_t g_frame_present_us = 0;

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static void dump_ppm_if_requested(u32 w, u32 h, const u8* rgba) {
    if (!g_dump_frame_path || !rgba || w == 0 || h == 0) return;
    if (g_rendered_frames != 20 && g_rendered_frames != 540) return;
    char path[512];
    snprintf(path, sizeof(path), "%s.%u.ppm", g_dump_frame_path, g_rendered_frames);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (u32 i = 0; i < w * h; i++) {
        fwrite(&rgba[i * 4 + 0], 1, 3, f);
    }
    fclose(f);
}

void claw_video_present(u32 w, u32 h, u32 pixels_ptr) {
    if (w == 0 || h == 0) return;
    const void* pixels = mem_ptr(pixels_ptr);
    if (!pixels) return;

#ifdef __PROSPERO__
    if (g_vk_active) {
        uint64_t pt0 = now_us();
        ps5_vk_present(w, h, pixels);
        g_frame_present_us += now_us() - pt0;
        g_rendered_frames++;
        dump_ppm_if_requested(w, h, (const u8*)pixels);
        return;
    }
#endif

    if (!g_renderer) return;
    if (!g_texture || g_tex_w != w || g_tex_h != h) {
        if (g_texture) SDL_DestroyTexture(g_texture);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, g_cfg.filter_linear ? "1" : "0");
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888,
                                      SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
        g_tex_w = w;
        g_tex_h = h;
    }
    if (g_texture) {
        SDL_UpdateTexture(g_texture, NULL, pixels, (int)(w * 4));
        SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
        SDL_RenderClear(g_renderer);

        int win_w = 0, win_h = 0;
        SDL_GetRendererOutputSize(g_renderer, &win_w, &win_h);
        if (!g_cfg.aspect_16_9 && win_w > 0 && win_h > 0) {
            double scale_x = (double)win_w / (double)w;
            double scale_y = (double)h > 0 ? (double)win_h / (double)h : 1.0;
            double scale = scale_x < scale_y ? scale_x : scale_y;
            SDL_Rect dst;
            dst.w = (int)((double)w * scale);
            dst.h = (int)((double)h * scale);
            dst.x = (win_w - dst.w) / 2;
            dst.y = (win_h - dst.h) / 2;
            SDL_RenderCopy(g_renderer, g_texture, NULL, &dst);
        } else {
            SDL_RenderCopy(g_renderer, g_texture, NULL, NULL);
        }
        SDL_RenderPresent(g_renderer);
    }
    g_rendered_frames++;
    dump_ppm_if_requested(w, h, (const u8*)pixels);
}

int main(int argc, char** argv) {
    uint32_t smoke_frames = 0;
    bool test_gamepad = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assets") == 0 && i + 1 < argc) {
            snprintf(g_assets_root, sizeof(g_assets_root), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            snprintf(g_save_root, sizeof(g_save_root), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--smoke-frames") == 0 && i + 1 < argc) {
            smoke_frames = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--dump-frame") == 0 && i + 1 < argc) {
            g_dump_frame_path = argv[++i];
        } else if (strcmp(argv[i], "--test-gamepad") == 0) {
            test_gamepad = true;
        }
    }

    claw_storage_init();

#ifdef __PROSPERO__
    {
        char log_path[576];
        snprintf(log_path, sizeof(log_path), "%s/claw2-ps5.log", g_save_root);
        const char* log_paths[] = { log_path, "/data/claw2/claw2-ps5.log", "/download0/claw2/claw2-ps5.log" };
        ps5_log_open(log_paths, 3);
        fprintf(stderr, "[claw2-ps5] startup: assets=%s save=%s vulkan=%d aspect16_9=%d\n",
                g_assets_root, g_save_root, (int)g_cfg.use_vulkan, (int)g_cfg.aspect_16_9);
    }
    if (g_cfg.use_vulkan) {
        fprintf(stderr, "[claw2-ps5] calling ps5_vk_init...\n");
        g_vk_active = ps5_vk_init();
        fprintf(stderr, "[claw2-ps5] ps5_vk_init -> %d\n", (int)g_vk_active);
        if (!g_vk_active) {
            fprintf(stderr, "[claw2-ps5] RADV Vulkan init failed; falling back to SDL2 software\n");
        }
    }
    Uint32 sdl_flags = SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS;
    if (!g_vk_active) sdl_flags |= SDL_INIT_VIDEO;
    fprintf(stderr, "[claw2-ps5] calling SDL_Init(0x%x)...\n", (unsigned)sdl_flags);
    if (SDL_Init(sdl_flags) != 0) {
        fprintf(stderr, "[claw2-ps5] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    fprintf(stderr, "[claw2-ps5] SDL_Init OK\n");
    if (!g_vk_active) {
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
        g_window = SDL_CreateWindow("Claw 2", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    1920, 1080, SDL_WINDOW_FULLSCREEN_DESKTOP);
        if (!g_window) {
            fprintf(stderr, "[claw2-ps5] SDL_CreateWindow failed: %s\n", SDL_GetError());
            return 1;
        }
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
        if (!g_renderer) {
            fprintf(stderr, "[claw2-ps5] SDL_CreateRenderer failed: %s\n", SDL_GetError());
            return 1;
        }
    }
#else
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "[claw2-ps5] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    int win_w = g_cfg.aspect_16_9 ? 1280 : 1280;
    int win_h = g_cfg.aspect_16_9 ? 720 : 960;
    g_window = SDL_CreateWindow("Claw 2", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                win_w, win_h, SDL_WINDOW_RESIZABLE);
    if (!g_window) {
        fprintf(stderr, "[claw2-ps5] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    if (!g_renderer) {
        fprintf(stderr, "[claw2-ps5] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return 1;
    }
#endif

    claw_posix_init(g_assets_root, g_save_root);

    SDL_Joystick* virt_pad = NULL;
    if (test_gamepad) {
        int idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                            SDL_CONTROLLER_AXIS_MAX,
                                            SDL_CONTROLLER_BUTTON_MAX, 0);
        if (idx >= 0) {
            virt_pad = SDL_JoystickOpen(idx);
            fprintf(stderr, "[claw2-ps5] Attached virtual gamepad idx=%d\n", idx);
        }
    }

    fprintf(stderr, "[claw2-ps5] calling claw_input_init...\n");
    claw_input_init();

    fprintf(stderr, "[claw2-ps5] calling wasm_rt_init + instantiate...\n");
    wasm_rt_init();
    memset(&g_claw, 0, sizeof(g_claw));
    memset(&g_env, 0, sizeof(g_env));
    memset(&g_wasi, 0, sizeof(g_wasi));

    wasm2c_Claw2_instantiate(&g_claw, &g_env, &g_wasi);
    w2c_Claw2_0x5F_wasm_call_ctors(&g_claw);

    /* Call main(0, NULL) */
    fprintf(stderr, "[claw2-ps5] calling Claw2 main()...\n");
    u32 rc = w2c_Claw2_0x5F_main_argc_argv(&g_claw, 0, 0);
    fprintf(stderr, "[claw2-ps5] main() returned %u (main_loop_running=%d)\n",
            rc, (int)g_main_loop_running);

    uint32_t frame_count = 0;
    uint32_t last_perf_log_frame = 0;
    while (!g_quit_requested && g_main_loop_running) {
        Uint32 frame_start = SDL_GetTicks();
        uint64_t t0 = now_us();
        g_frame_present_us = 0;
        g_frame_shader_us = 0;
        g_frame_shader_calls = 0;
        g_frame_invoke_calls = 0;

        if (virt_pad) {
            if (frame_count == 30) SDL_JoystickSetVirtualButton(virt_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1);
            else if (frame_count == 35) SDL_JoystickSetVirtualButton(virt_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0);
            else if (frame_count == 60 || frame_count == 160 || frame_count == 220 || frame_count == 280 || frame_count == 340)
                SDL_JoystickSetVirtualButton(virt_pad, SDL_CONTROLLER_BUTTON_A, 1);
            else if (frame_count == 65 || frame_count == 165 || frame_count == 225 || frame_count == 285 || frame_count == 345)
                SDL_JoystickSetVirtualButton(virt_pad, SDL_CONTROLLER_BUTTON_A, 0);
        }

        claw_input_poll();
        uint64_t t1 = now_us();

        const wasm_rt_funcref_t* loop_ref = claw_table_get(g_main_loop_func_idx);
        if (!loop_ref || !loop_ref->func) break;
        typedef void (*loop_fn_t)(void*);
        ((loop_fn_t)loop_ref->func)(loop_ref->module_instance);
        uint64_t t2 = now_us();

        claw_audio_pump();
        uint64_t t3 = now_us();

        uint64_t total_us = t3 - t0;
        if (g_cfg.perf_log && total_us >= 17000 && (frame_count - last_perf_log_frame) >= 30) {
            uint64_t input_us = t1 - t0;
            uint64_t loop_us = t2 - t1;
            uint64_t sim_us = loop_us > g_frame_present_us ? (loop_us - g_frame_present_us) : 0;
            uint64_t audio_us = t3 - t2;
            fprintf(stderr, "[perf] frame=%u total=%.2fms (sim=%.2fms sh=%.2fms/%u inv=%u present=%.2fms audio=%.2fms input=%.2fms)\n",
                    frame_count, total_us / 1000.0, sim_us / 1000.0,
                    g_frame_shader_us / 1000.0, g_frame_shader_calls, g_frame_invoke_calls,
                    g_frame_present_us / 1000.0, audio_us / 1000.0, input_us / 1000.0);
            last_perf_log_frame = frame_count;
        }

        frame_count++;
        if (smoke_frames > 0 && frame_count >= smoke_frames) {
            break;
        }

        if (!g_vk_active) {
            Uint32 elapsed = SDL_GetTicks() - frame_start;
            if (elapsed < 16) {
                SDL_Delay(16 - elapsed);
            }
        }
    }

    fprintf(stderr, "[claw2-ps5] Exiting after %u loop iterations (%u rendered frames, started=%d)\n",
            frame_count, g_rendered_frames, (int)g_claw_started);

    claw_audio_shutdown();
    claw_input_shutdown();
#ifdef __PROSPERO__
    if (g_vk_active) ps5_vk_shutdown();
#endif
    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    SDL_Quit();
    wasm2c_Claw2_free(&g_claw);
    wasm_rt_free();
    return 0;
}
