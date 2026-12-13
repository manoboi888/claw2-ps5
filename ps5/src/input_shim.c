/*
 * DualSense (SDL_GameController / libScePad) + Keyboard input shim.
 * Bridges SDL2 controller & keyboard events to Claw2.wasm's Emscripten
 * Gamepad API and Keyboard callbacks, plus DualSense rumble.
 */
#include "claw_host.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef __PROSPERO__
extern SDL_bool SDL_PS5JoystickConnected(SDL_Joystick* joystick);
#endif

static SDL_GameController* g_pad = NULL;
static bool g_pad_connected = false;

static u32 g_gp_conn_cb = 0, g_gp_conn_ud = 0;
static u32 g_gp_disc_cb = 0, g_gp_disc_ud = 0;

#define MAX_KEY_CBS 8
typedef struct {
    u32 target;
    u32 cb;
    u32 ud;
} KeyCbSlot;

static KeyCbSlot g_keydown_cbs[MAX_KEY_CBS];
static KeyCbSlot g_keyup_cbs[MAX_KEY_CBS];
static KeyCbSlot g_keypress_cbs[MAX_KEY_CBS];
static u32 g_key_event_buf = 0;
static u32 g_gp_event_buf = 0;

typedef struct {
    f64 axes[4];
    u8 buttons[16];
    f64 button_vals[16];
} PadState;

static PadState g_pad_state;
static f64 g_gp_ts = 1.0;
static u32 g_prev_synth_mask = 0;
static bool g_circle_down = false;
static bool g_circle_sent_esc = false;
static bool g_aspect_combo_down = false;
static bool g_logged_sample = false;

static float g_cursor_x = 320.0f;
static float g_cursor_y = 240.0f;
static u32 g_ext_mouse_buttons = 0;
static u32 g_pad_mouse_buttons = 0;
static u32 g_prev_mouse_buttons = 0;
static uint64_t g_last_cursor_us = 0;

static uint64_t pad_now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000ULL);
}

static u32 g_pointer_struct_size = 64;
static u32 g_pointer_window_data = 0;
static u32 g_pointer_global_data = 0;
static bool g_pointer_entered = false;

static void emit_pointer_event(s32 button, u32 buttons, u32 down, float dx, float dy) {
    if (!g_pointer_window_data) return;
    u32 sz = g_pointer_struct_size >= 56 ? g_pointer_struct_size : 56;
    u32 d = w2c_Claw2_SDL_malloc(&g_claw, sz);
    if (!d) return;
    if ((size_t)d + sz <= mem_size()) {
        memset(mem_base() + d, 0, sz);
    }
    mem_write_u32(d + 0, 1u); /* ptrtype = mouse */
    mem_write_u32(d + 4, 1u); /* pointerId */
    mem_write_u32(d + 8, (u32)button);
    mem_write_u32(d + 12, buttons);
    mem_write_u32(d + 16, down);
    mem_write_f32(d + 20, dx);
    mem_write_f32(d + 24, dy);
    mem_write_f32(d + 28, g_cursor_x);
    mem_write_f32(d + 32, g_cursor_y);

    if (!g_pointer_entered) {
        g_pointer_entered = true;
        w2c_Claw2_Emscripten_HandlePointerEnter(&g_claw, g_pointer_window_data, d);
    }
    w2c_Claw2_Emscripten_HandlePointerGeneric(&g_claw, g_pointer_window_data, d);
    if (button >= 0 && down == 0 && g_pointer_global_data) {
        w2c_Claw2_Emscripten_HandleMouseButtonUpGlobal(&g_claw, g_pointer_global_data, d);
    }
    w2c_Claw2_SDL_free(&g_claw, d);
}

static void sync_mouse_buttons(void) {
    u32 now = g_ext_mouse_buttons | g_pad_mouse_buttons;
    u32 diff = now ^ g_prev_mouse_buttons;
    if (!diff) return;
    static const struct { u32 mask; s32 dom_btn; } bmap[3] = {
        { 1u, 0 }, /* Left */
        { 2u, 2 }, /* Right */
        { 4u, 1 }, /* Middle */
    };
    for (int i = 0; i < 3; i++) {
        if (diff & bmap[i].mask) {
            bool is_down = (now & bmap[i].mask) != 0;
            emit_pointer_event(bmap[i].dom_btn, now, is_down ? 1u : 0u, 0.0f, 0.0f);
        }
    }
    g_prev_mouse_buttons = now;
}

void claw_mouse_register_struct_size(u32 size) {
    if (size > 0) g_pointer_struct_size = size;
}

void claw_mouse_register_window(u32 window_data) {
    g_pointer_window_data = window_data;
    g_pointer_entered = false;
}

void claw_mouse_register_global_up(u32 global_data) {
    g_pointer_global_data = global_data;
}

void claw_mouse_add_delta(float dx, float dy) {
    g_cursor_x += dx;
    g_cursor_y += dy;
    if (g_cursor_x < 0.0f) g_cursor_x = 0.0f;
    if (g_cursor_x > 639.0f) g_cursor_x = 639.0f;
    if (g_cursor_y < 0.0f) g_cursor_y = 0.0f;
    if (g_cursor_y > 479.0f) g_cursor_y = 479.0f;
    if (dx != 0.0f || dy != 0.0f) {
        emit_pointer_event(-1, g_ext_mouse_buttons | g_pad_mouse_buttons, 0, dx, dy);
    }
}

void claw_mouse_set_ext_buttons(u32 mask) {
    g_ext_mouse_buttons = mask & 0x7u;
    sync_mouse_buttons();
}

u32 claw_mouse_get_x(void) { return (u32)(int)(g_cursor_x + 0.5f); }
u32 claw_mouse_get_y(void) { return (u32)(int)(g_cursor_y + 0.5f); }
u32 claw_mouse_get_buttons(void) { return g_ext_mouse_buttons | g_pad_mouse_buttons; }
u32 claw_mouse_get_button(u32 dom_button_idx) {
    u32 btns = g_ext_mouse_buttons | g_pad_mouse_buttons;
    switch (dom_button_idx) {
        case 0: return (btns & 1u) ? 1u : 0u; /* Left */
        case 1: return (btns & 4u) ? 1u : 0u; /* Middle */
        case 2: return (btns & 2u) ? 1u : 0u; /* Right */
        default: return 0u;
    }
}

static bool is_pad_physically_connected(SDL_GameController* pad) {
    if (!pad || !SDL_GameControllerGetAttached(pad)) return false;
#ifdef __PROSPERO__
    return SDL_PS5JoystickConnected(SDL_GameControllerGetJoystick(pad)) == SDL_TRUE;
#else
    return true;
#endif
}

static void fill_gamepad_struct(u32 addr) {
    if (!addr) return;
    memset(mem_base() + addr, 0, 1240);
    mem_write_f64(addr + 0, g_gp_ts);
    mem_write_u32(addr + 8, 4);   /* numAxes */
    mem_write_u32(addr + 12, 16); /* numButtons */
    for (int i = 0; i < 4; i++) {
        mem_write_f64(addr + 16 + (u32)(i * 8), g_pad_state.axes[i]);
    }
    for (int i = 0; i < 16; i++) {
        mem_write_f64(addr + 528 + (u32)(i * 8), g_pad_state.button_vals[i]);
        mem_write_u8(addr + 1040 + (u32)i, g_pad_state.buttons[i]);
    }
    mem_write_u8(addr + 1104, g_pad_connected ? 1 : 0);
    mem_write_u32(addr + 1108, 0); /* index */
    mem_write_str(addr + 1112, "DualSense Wireless Controller", 64);
    mem_write_str(addr + 1176, "standard", 64);
}

static void fire_gamepad_event(u32 cb_idx, u32 ud, u32 event_type) {
    if (!cb_idx) return;
    const wasm_rt_funcref_t* ref = claw_table_get(cb_idx);
    if (!ref || !ref->func) return;
    if (!g_gp_event_buf) {
        g_gp_event_buf = w2c_Claw2_malloc(&g_claw, 1240);
    }
    fill_gamepad_struct(g_gp_event_buf);
    fprintf(stderr, "[claw_input] Firing gamepad event=%u cb=%u connected=%d\n",
            event_type, cb_idx, (int)g_pad_connected);
    typedef u32 (*cb_t)(void*, u32, u32, u32);
    ((cb_t)ref->func)(ref->module_instance, event_type, g_gp_event_buf, ud);
}

static void try_open_pad(void) {
    SDL_JoystickUpdate();
    SDL_GameControllerUpdate();

    if (g_pad && !SDL_GameControllerGetAttached(g_pad)) {
        SDL_GameControllerClose(g_pad);
        g_pad = NULL;
    }
    if (!g_pad) {
        int n = SDL_NumJoysticks();
        for (int i = 0; i < n; i++) {
            if (SDL_IsGameController(i)) {
                g_pad = SDL_GameControllerOpen(i);
                fprintf(stderr, "[claw_input] SDL_GameControllerOpen(%d/%d) -> %p (%s)\n",
                        i, n, (void*)g_pad, g_pad ? SDL_GameControllerName(g_pad) : SDL_GetError());
                if (g_pad) break;
            }
        }
    }
    bool now_conn = is_pad_physically_connected(g_pad);
    if (now_conn && !g_pad_connected) {
        g_pad_connected = true;
        fprintf(stderr, "[claw_input] DualSense connected!\n");
        fire_gamepad_event(g_gp_conn_cb, g_gp_conn_ud, 26);
    } else if (!now_conn && g_pad_connected) {
        g_pad_connected = false;
        memset(&g_pad_state, 0, sizeof(g_pad_state));
        fprintf(stderr, "[claw_input] DualSense disconnected!\n");
        fire_gamepad_event(g_gp_disc_cb, g_gp_disc_ud, 27);
    }
}

void claw_input_init(void) {
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "[claw_input] SDL_INIT_GAMECONTROLLER failed: %s\n", SDL_GetError());
    }
    memset(&g_pad_state, 0, sizeof(g_pad_state));
    fprintf(stderr, "[claw_input] Init: numJoysticks=%d\n", SDL_NumJoysticks());
    try_open_pad();
#ifdef __PROSPERO__
    ps5_ext_input_init();
#endif
}

static void register_key_cb(KeyCbSlot* slots, u32 target, u32 ud, u32 cb) {
    for (int i = 0; i < MAX_KEY_CBS; i++) {
        if (slots[i].cb && slots[i].target == target) {
            slots[i].cb = cb;
            slots[i].ud = ud;
            return;
        }
    }
    if (!cb) return;
    for (int i = 0; i < MAX_KEY_CBS; i++) {
        if (!slots[i].cb) {
            slots[i].target = target;
            slots[i].cb = cb;
            slots[i].ud = ud;
            return;
        }
    }
}

void claw_input_send_key(u32 event_type, u32 keycode, const char* key, const char* code, u32 location) {
    KeyCbSlot* slots = (event_type == 2) ? g_keydown_cbs : (event_type == 3 ? g_keyup_cbs : g_keypress_cbs);
    if (!g_key_event_buf) {
        g_key_event_buf = w2c_Claw2_malloc(&g_claw, 160);
    }
    memset(mem_base() + g_key_event_buf, 0, 160);
    mem_write_f64(g_key_event_buf + 0, (f64)SDL_GetTicks());
    mem_write_u32(g_key_event_buf + 8, location);
    mem_write_u32(g_key_event_buf + 20, event_type == 1 ? keycode : 0);
    mem_write_u32(g_key_event_buf + 24, keycode);
    mem_write_u32(g_key_event_buf + 28, keycode);
    mem_write_str(g_key_event_buf + 32, key, 32);
    mem_write_str(g_key_event_buf + 64, code, 32);

    for (int i = 0; i < MAX_KEY_CBS; i++) {
        if (!slots[i].cb) continue;
        const wasm_rt_funcref_t* ref = claw_table_get(slots[i].cb);
        if (!ref || !ref->func) continue;
        typedef u32 (*cb_t)(void*, u32, u32, u32);
        ((cb_t)ref->func)(ref->module_instance, event_type, g_key_event_buf, slots[i].ud);
    }
}

static u32 sdl_key_to_dom_keycode(SDL_Keycode sym, const char** out_key, const char** out_code) {
    switch (sym) {
        case SDLK_RETURN: case SDLK_KP_ENTER: *out_key = "Enter"; *out_code = "Enter"; return 13;
        case SDLK_ESCAPE: *out_key = "Escape"; *out_code = "Escape"; return 27;
        case SDLK_SPACE:  *out_key = " "; *out_code = "Space"; return 32;
        case SDLK_LEFT:   *out_key = "ArrowLeft"; *out_code = "ArrowLeft"; return 37;
        case SDLK_UP:     *out_key = "ArrowUp"; *out_code = "ArrowUp"; return 38;
        case SDLK_RIGHT:  *out_key = "ArrowRight"; *out_code = "ArrowRight"; return 39;
        case SDLK_DOWN:   *out_key = "ArrowDown"; *out_code = "ArrowDown"; return 40;
        case SDLK_BACKSPACE: *out_key = "Backspace"; *out_code = "Backspace"; return 8;
        case SDLK_LCTRL: case SDLK_RCTRL: *out_key = "Control"; *out_code = "ControlLeft"; return 17;
        case SDLK_LALT: case SDLK_RALT: *out_key = "Alt"; *out_code = "AltLeft"; return 18;
        case SDLK_LSHIFT: case SDLK_RSHIFT: *out_key = "Shift"; *out_code = "ShiftLeft"; return 16;
        default:
            if (sym >= SDLK_a && sym <= SDLK_z) {
                static char k[2] = {0, 0};
                static char c[8] = "KeyA";
                k[0] = (char)sym;
                c[3] = (char)(sym - SDLK_a + 'A');
                *out_key = k; *out_code = c;
                return (u32)(sym - SDLK_a + 'A');
            }
            *out_key = ""; *out_code = "";
            return (u32)sym;
    }
}

static f64 norm_axis(Sint16 v) {
    f64 f = (f64)v / 32767.0;
    if (f < -1.0) f = -1.0;
    if (f > 1.0) f = 1.0;
    return (fabs(f) < 0.08) ? 0.0 : f;
}

static void update_pad_state_and_synth_keys(void) {
    if (!g_pad_connected || !g_pad) return;

    g_gp_ts += 1.0;
    g_pad_state.axes[0] = norm_axis(SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTX));
    g_pad_state.axes[1] = norm_axis(SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTY));
    g_pad_state.axes[2] = norm_axis(SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_RIGHTX));
    g_pad_state.axes[3] = norm_axis(SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_RIGHTY));

    static const SDL_GameControllerButton map[16] = {
        SDL_CONTROLLER_BUTTON_A,             /* 0: Cross */
        SDL_CONTROLLER_BUTTON_B,             /* 1: Circle */
        SDL_CONTROLLER_BUTTON_X,             /* 2: Square */
        SDL_CONTROLLER_BUTTON_Y,             /* 3: Triangle */
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,  /* 4: L1 */
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, /* 5: R1 */
        SDL_CONTROLLER_BUTTON_INVALID,       /* 6: L2 (axis) */
        SDL_CONTROLLER_BUTTON_INVALID,       /* 7: R2 (axis) */
        SDL_CONTROLLER_BUTTON_TOUCHPAD,      /* 8: Touchpad / Create */
        SDL_CONTROLLER_BUTTON_START,         /* 9: Options */
        SDL_CONTROLLER_BUTTON_LEFTSTICK,     /* 10: L3 */
        SDL_CONTROLLER_BUTTON_RIGHTSTICK,    /* 11: R3 */
        SDL_CONTROLLER_BUTTON_DPAD_UP,       /* 12: D-Pad Up */
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,     /* 13: D-Pad Down */
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,     /* 14: D-Pad Left */
        SDL_CONTROLLER_BUTTON_DPAD_RIGHT     /* 15: D-Pad Right */
    };

    for (int i = 0; i < 16; i++) {
        if (i == 6 || i == 7) {
            Sint16 tv = SDL_GameControllerGetAxis(
                g_pad, i == 6 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            f64 fv = (f64)tv / 32767.0;
            if (fv < 0.0) fv = 0.0;
            g_pad_state.button_vals[i] = fv;
            g_pad_state.buttons[i] = (fv > 0.25) ? 1 : 0;
        } else {
            u8 p = SDL_GameControllerGetButton(g_pad, map[i]) ? 1 : 0;
            if (i == 8 && !p) {
                p = SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_BACK) ? 1 : 0;
            }
            g_pad_state.buttons[i] = p;
            g_pad_state.button_vals[i] = p ? 1.0 : 0.0;
        }
    }

    /* Use pure keyboard synthesis for 1:1 single-step menu & gameplay control
     * without double-input from Emscripten Gamepad API. */
    u32 synth = 0;
    if (g_pad_state.buttons[12] || g_pad_state.axes[1] < -0.5) synth |= (1u << 0); /* Up */
    if (g_pad_state.buttons[13] || g_pad_state.axes[1] >  0.5) synth |= (1u << 1); /* Down */
    if (g_pad_state.buttons[14] || g_pad_state.axes[0] < -0.5) synth |= (1u << 2); /* Left */
    if (g_pad_state.buttons[15] || g_pad_state.axes[0] >  0.5) synth |= (1u << 3); /* Right */
    if (g_pad_state.buttons[0]) synth |= (1u << 4); /* Cross -> Space + Enter */
    if (g_pad_state.buttons[2]) synth |= (1u << 5); /* Square -> ControlLeft (Attack) */
    bool l1_now = (g_pad_state.buttons[4] != 0);
    bool r1_now = (g_pad_state.buttons[5] != 0);
    if (g_pad_state.buttons[3] || (r1_now && !l1_now)) synth |= (1u << 7); /* Triangle / R1 -> ShiftLeft */
    if (g_pad_state.buttons[9]) synth |= (1u << 8); /* Options -> Escape */
    if (g_pad_state.buttons[8]) synth |= (1u << 9); /* Touchpad -> Enter */

    /* Circle: Escape (Back) in menus, AltLeft (Special Attack) in gameplay */
    bool circle_now = (g_pad_state.buttons[1] != 0);
    if (circle_now && !g_circle_down) {
        g_circle_sent_esc = g_in_menu;
        if (g_circle_sent_esc) {
            claw_input_send_key(2, 27, "Escape", "Escape", 0);
        } else {
            claw_input_send_key(2, 18, "Alt", "AltLeft", 1);
        }
    } else if (!circle_now && g_circle_down) {
        if (g_circle_sent_esc) {
            claw_input_send_key(3, 27, "Escape", "Escape", 0);
        } else {
            claw_input_send_key(3, 18, "Alt", "AltLeft", 1);
        }
    }
    g_circle_down = circle_now;

    /* L1 + R1: toggle 16:9 <-> 4:3 aspect ratio */
    bool aspect_combo_now = l1_now && r1_now;
    if (aspect_combo_now && !g_aspect_combo_down) {
        claw_config_toggle_aspect();
    }
    g_aspect_combo_down = aspect_combo_now;

    /* Right Stick: move virtual cursor (640x480) at <= 125 Hz using true monotonic dt */
    uint64_t now_us = pad_now_us();
    if (g_last_cursor_us == 0) {
        g_last_cursor_us = now_us;
    }
    uint64_t elapsed_us = now_us - g_last_cursor_us;
    if (elapsed_us >= 8000ULL) {
        g_last_cursor_us = now_us;
        float dt = (float)elapsed_us / 1000000.0f;
        if (dt > 0.05f) dt = 0.05f;

        float rx = (float)g_pad_state.axes[2];
        float ry = (float)g_pad_state.axes[3];
        const float deadzone = 0.15f;
        float speed = (float)(g_cfg.cursor_speed > 0 ? g_cfg.cursor_speed : 340);
        float dx = 0.0f, dy = 0.0f;
        if (fabsf(rx) > deadzone) {
            float s = (fabsf(rx) - deadzone) / (1.0f - deadzone);
            if (rx < 0.0f) s = -s;
            dx = s * (0.35f + 0.65f * fabsf(s)) * speed * dt;
        }
        if (fabsf(ry) > deadzone) {
            float s = (fabsf(ry) - deadzone) / (1.0f - deadzone);
            if (ry < 0.0f) s = -s;
            dy = s * (0.35f + 0.65f * fabsf(s)) * speed * dt;
        }
        if (dx != 0.0f || dy != 0.0f) {
            claw_mouse_add_delta(dx, dy);
        }
    }

    u32 pad_btn = 0;
    if (g_pad_state.buttons[7] || g_pad_state.buttons[11]) pad_btn |= 1u; /* R2 or R3 -> Left Click */
    if (g_pad_state.buttons[6]) pad_btn |= 2u;                            /* L2 -> Right Click */
    g_pad_mouse_buttons = pad_btn;
    sync_mouse_buttons();

    typedef struct { u32 bit; u32 kc; const char* key; const char* code; u32 loc; } SynthMap;
    static const SynthMap smap[] = {
        { 0, 38, "ArrowUp",    "ArrowUp",     0 },
        { 1, 40, "ArrowDown",  "ArrowDown",   0 },
        { 2, 37, "ArrowLeft",  "ArrowLeft",   0 },
        { 3, 39, "ArrowRight", "ArrowRight",  0 },
        { 4, 32, " ",          "Space",       0 },
        { 4, 13, "Enter",      "Enter",       0 },
        { 5, 17, "Control",    "ControlLeft", 1 },
        { 7, 16, "Shift",      "ShiftLeft",   1 },
        { 8, 27, "Escape",     "Escape",      0 },
        { 9, 13, "Enter",      "Enter",       0 },
    };

    u32 diff = synth ^ g_prev_synth_mask;
    if (diff) {
        for (size_t i = 0; i < sizeof(smap) / sizeof(smap[0]); i++) {
            u32 mask = 1u << smap[i].bit;
            if (diff & mask) {
                bool down = (synth & mask) != 0;
                claw_input_send_key(down ? 2 : 3, smap[i].kc, smap[i].key, smap[i].code, smap[i].loc);
            }
        }
        g_prev_synth_mask = synth;
    }
}

void claw_input_poll(void) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                g_quit_requested = true;
                break;
            case SDL_CONTROLLERDEVICEADDED:
            case SDL_CONTROLLERDEVICEREMOVED:
                try_open_pad();
                break;
            case SDL_KEYDOWN:
            case SDL_KEYUP: {
                const char* key = "";
                const char* code = "";
                u32 dom = sdl_key_to_dom_keycode(ev.key.keysym.sym, &key, &code);
                claw_input_send_key(ev.type == SDL_KEYDOWN ? 2 : 3, dom, key, code, 0);
                break;
            }
            default:
                break;
        }
    }
    try_open_pad();
    update_pad_state_and_synth_keys();
#ifdef __PROSPERO__
    ps5_ext_input_poll();
#endif
    if (g_pointer_window_data && !g_pointer_entered) {
        emit_pointer_event(-1, 0, 0, 0.0f, 0.0f);
    }
}

void claw_input_shutdown(void) {
#ifdef __PROSPERO__
    ps5_ext_input_shutdown();
#endif
    if (g_pad) {
        SDL_GameControllerClose(g_pad);
        g_pad = NULL;
    }
    g_pad_connected = false;
}

u32 w2c_env_emscripten_sample_gamepad_data(struct w2c_env* env) {
    (void)env;
    if (!g_logged_sample) {
        g_logged_sample = true;
        fprintf(stderr, "[claw_input] emscripten_sample_gamepad_data called (connected=%d)\n",
                (int)g_pad_connected);
    }
    return 0;
}

u32 w2c_env_emscripten_get_num_gamepads(struct w2c_env* env) {
    (void)env;
    /* Keep 0 so SDL_Gamepad does not double-fire alongside keyboard synthesis */
    return 0u;
}

u32 w2c_env_emscripten_get_gamepad_status(struct w2c_env* env, u32 index, u32 gamepad_state_ptr) {
    (void)env; (void)index; (void)gamepad_state_ptr;
    return (u32)-7;
}

u32 w2c_env_emscripten_set_gamepadconnected_callback_on_thread(struct w2c_env* env, u32 ud, u32 uc, u32 cb, u32 tt) {
    (void)env; (void)uc; (void)tt;
    g_gp_conn_cb = cb; g_gp_conn_ud = ud;
    return 0;
}

u32 w2c_env_emscripten_set_gamepaddisconnected_callback_on_thread(struct w2c_env* env, u32 ud, u32 uc, u32 cb, u32 tt) {
    (void)env; (void)uc; (void)tt;
    g_gp_disc_cb = cb; g_gp_disc_ud = ud;
    return 0;
}

u32 w2c_env_emscripten_set_keydown_callback_on_thread(struct w2c_env* env, u32 t, u32 ud, u32 uc, u32 cb, u32 tt) {
    (void)env; (void)uc; (void)tt;
    fprintf(stderr, "[claw_input] Registered keydown target=%u cb=%u\n", t, cb);
    register_key_cb(g_keydown_cbs, t, ud, cb);
    return 0;
}

u32 w2c_env_emscripten_set_keyup_callback_on_thread(struct w2c_env* env, u32 t, u32 ud, u32 uc, u32 cb, u32 tt) {
    (void)env; (void)uc; (void)tt;
    fprintf(stderr, "[claw_input] Registered keyup target=%u cb=%u\n", t, cb);
    register_key_cb(g_keyup_cbs, t, ud, cb);
    return 0;
}

u32 w2c_env_emscripten_set_keypress_callback_on_thread(struct w2c_env* env, u32 t, u32 ud, u32 uc, u32 cb, u32 tt) {
    (void)env; (void)uc; (void)tt;
    register_key_cb(g_keypress_cbs, t, ud, cb);
    return 0;
}

int claw_input_has_rumble(u32 pad_idx) {
    if (pad_idx != 0 || !g_pad_connected || !g_pad) return 0;
    return SDL_GameControllerHasRumble(g_pad) ? 1 : 0;
}

int claw_input_rumble(u32 pad_idx, u32 weak, u32 strong, u32 lt, u32 rt) {
    (void)lt; (void)rt;
    if (pad_idx != 0 || !g_pad_connected || !g_pad) return 0;
    return SDL_GameControllerRumble(g_pad, (Uint16)strong, (Uint16)weak, 3000) == 0 ? 1 : 0;
}

void claw_input_get_name(u32 pad_idx, u32 buf_ptr, u32 buf_len) {
    if (pad_idx != 0 || !g_pad_connected) {
        mem_write_str(buf_ptr, "", buf_len);
        return;
    }
    mem_write_str(buf_ptr, "DualSense Wireless Controller", buf_len);
}
