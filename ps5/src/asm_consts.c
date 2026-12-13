/*
 * Dispatcher for Emscripten ASM_CONSTS (emscripten_asm_const_int/ptr/double).
 * Reads varargs from Wasm linear memory using Emscripten's aligned argbuf ABI.
 */
#include "claw_host.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    u32 i[16];
    f64 d[16];
} EmAsmArgs;

static void parse_asm_args(u32 sig_ptr, u32 argbuf, EmAsmArgs* out) {
    memset(out, 0, sizeof(*out));
    if (!sig_ptr || !argbuf) return;
    const char* sig = mem_cstr(sig_ptr);
    u32 p = argbuf;
    for (int idx = 0; sig[idx] && idx < 16; idx++) {
        char ch = sig[idx];
        bool wide = (ch != 'i' && ch != 'p');
        if (wide && (p & 7u)) p += 4;
        if (ch == 'd' || ch == 'f') {
            f64 v = 0;
            if ((size_t)p + 8 <= mem_size()) memcpy(&v, mem_base() + p, 8);
            out->d[idx] = v;
            out->i[idx] = (u32)v;
            p += 8;
        } else if (ch == 'j') {
            u64 v = mem_read_u64(p);
            out->i[idx] = (u32)v;
            out->d[idx] = (f64)v;
            p += 8;
        } else {
            out->i[idx] = mem_read_u32(p);
            out->d[idx] = (f64)(s32)out->i[idx];
            p += 4;
        }
    }
}

static u32 dispatch_asm_const(u32 id, const EmAsmArgs* a, f64* out_dbl) {
    if (out_dbl) *out_dbl = 0.0;

    /* Audio ASM_CONSTS */
    u32 audio_ret = 0;
    if (claw_audio_asm_const(id, a->i, &audio_ret)) {
        if (out_dbl) *out_dbl = (f64)audio_ret;
        return audio_ret;
    }

    switch (id) {
        /* Lifecycle & callbacks */
        case 924991: /* clawHideCursor */
        case 925054: /* clawRedrawScreen */
        case 925121: /* clawResizeScreen */
        case 925215: /* clawUpdateBackgroundAudio */
            return 0;

        case 924555: /* page hidden / unfocused -> always visible & focused */
            return 0;

        case 925821: /* clawStarted */
            if (!g_claw_started) {
                g_claw_started = true;
                fprintf(stderr, "[claw2-ps5] Game started!\n");
            }
            return 0;

        case 925755: /* startup error */
        case 926089: /* clawFail */
            fprintf(stderr, "[claw2-ps5] Game error: %s\n", mem_cstr(a->i[0]));
            return 0;

        case 925884: /* runtime error */
            fprintf(stderr, "[claw2-ps5] Runtime error code=%u res=%u\n", a->i[0], a->i[1]);
            return 0;

        case 926019:
        case 924869:
            fprintf(stderr, "[claw2-ps5] Startup/loop error (%u)\n", id);
            return 0;

        /* Text & Palette shaders */
        case 926189: claw_shader_reset_text(); return 0;
        case 926223: claw_shader_reset_text(); return 0;
        case 926257: return (u32)claw_shader_render_text(a->i[0], a->i[1], a->i[2], a->i[3]);
        case 926410: claw_shader_set_uniform4f(mem_cstr(a->i[0]), (f32)a->d[1], (f32)a->d[2], (f32)a->d[3], (f32)a->d[4]); return 0;
        case 926475: claw_shader_set_uniform1f(mem_cstr(a->i[0]), (f32)a->d[1]); return 0;
        case 926529: claw_shader_set_uniform2f(mem_cstr(a->i[0]), (f32)a->d[1], (f32)a->d[2]); return 0;
        case 928174: return 0;
        case 928209: return (u32)claw_shader_render_palette(a->i[0], a->i[1], a->i[2], a->i[3], a->i[4], a->i[5], a->i[6], a->i[7]);

        /* On-demand level & language downloads -> all bundled locally, always ready! */
        case 926588: /* clawRequestLevel */
        case 926764: /* delete level */
        case 928646: /* clawRequestLanguage */
        case 928970: /* clawRequestLanguage */
            return 0;
        case 926639: /* level status */
        case 926723: /* level status */
        case 928456: /* language status */
        case 928583: /* language status */
        case 928903: /* language === 1 */
        case 929130: /* language status */
            return 1;
        case 926680: /* level progress */
            if (out_dbl) *out_dbl = 1.0;
            return 1;

        /* Save sync & quit */
        case 926128: /* clawSync */
            return 0;
        case 929321: /* analytics applicationQuit */
            return 0;
        case 929372: /* clawQuit */
            fprintf(stderr, "[claw2-ps5] Quit requested by game menu\n");
            g_quit_requested = true;
            g_main_loop_running = false;
            return 0;

        /* Touch controls -> disabled on PS5 (native DualSense) */
        case 927915: /* clawTakeTouchKey */
            return (u32)-1;
        case 932377: /* clawTouchMode */
            return 0;

        /* Gamepad queries & rumble */
        case 943358: return 0; /* trigger-rumble */
        case 943604: return 0x054c; /* Sony Vendor ID */
        case 944069: return 0x0ce6; /* DualSense Product ID */
        case 944541: return 0; /* not XInput */
        case 944894: claw_input_get_name(a->i[0], a->i[1], a->i[2]); return 0;
        case 945572: return (u32)claw_input_has_rumble(a->i[0]);
        case 945700: return (u32)claw_input_rumble(a->i[0], a->i[1], a->i[2], a->i[3], a->i[4]);

        /* Locale */
        case 946013:
            mem_write_str(a->i[0], "en-US", a->i[1]);
            return 0;

        /* SDL3 Software Renderer Framebuffer Blit */
        case 946721:
            claw_video_present(a->i[0], a->i[1], a->i[2]);
            return 1;

        /* SDL3 Window / Canvas / Mouse / Theme / Fullscreen stubs */
        case 947470: /* init mouse */
        case 948158: /* set cursor */
        case 948816: /* set cursor style */
        case 948899: /* hide cursor */
            return 0;
        case 948968: return claw_mouse_get_x();
        case 949006: return claw_mouse_get_y();
        case 949044: return claw_mouse_get_button(a->i[0]);
        case 949730: /* register global pointerup */
            claw_mouse_register_global_up(a->i[0]);
            return 0;
        case 950091: /* register pointer event C struct size */
            claw_mouse_register_struct_size(a->i[0]);
            return 0;
        case 951281: /* unregister global pointerup */
            claw_mouse_register_global_up(0);
            return 0;
        case 951724: /* register pointerenter/leave/down/move/up */
            claw_mouse_register_window(a->i[0]);
            return 0;
        case 949092: case 949646:
        case 951083:
        case 951662: case 951693:
        case 953112: case 955479: case 956309:
        case 957252: case 957566: case 957675: case 958168:
        case 958303: case 959001: case 959560:
            return 0;

        case 951249: /* document.hasFocus() */
            return 1;
        case 951463: case 951540: case 951601: case 957505: case 958242:
            return 640;
        case 951501: case 951570: case 951631: case 957535: case 958272:
            return 480;
        case 957043: /* dark mode */
            return 1;

        /* Analytics / Discord / File Picker / URL / Browser dialogs -> no-ops */
        default:
            return 0;
    }
}

u32 w2c_env_emscripten_asm_const_int(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    (void)env;
    EmAsmArgs a;
    parse_asm_args(sig_ptr, argbuf, &a);
    return dispatch_asm_const(code, &a, NULL);
}

u32 w2c_env_emscripten_asm_const_ptr(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    return w2c_env_emscripten_asm_const_int(env, code, sig_ptr, argbuf);
}

f64 w2c_env_emscripten_asm_const_double(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    (void)env;
    EmAsmArgs a;
    parse_asm_args(sig_ptr, argbuf, &a);
    f64 res = 0.0;
    dispatch_asm_const(code, &a, &res);
    return res;
}

u32 w2c_env_emscripten_asm_const_int_sync_on_main_thread(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    return w2c_env_emscripten_asm_const_int(env, code, sig_ptr, argbuf);
}

u32 w2c_env_emscripten_asm_const_ptr_sync_on_main_thread(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    return w2c_env_emscripten_asm_const_int(env, code, sig_ptr, argbuf);
}

f64 w2c_env_emscripten_asm_const_double_sync_on_main_thread(struct w2c_env* env, u32 code, u32 sig_ptr, u32 argbuf) {
    return w2c_env_emscripten_asm_const_double(env, code, sig_ptr, argbuf);
}
