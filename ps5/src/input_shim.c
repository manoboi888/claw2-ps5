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

#define MAX_PADS 4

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

typedef struct {
    SDL_GameController* ctrl;
    SDL_JoystickID instance_id;
    bool connected;
    PadState state;
    f64 ts;
} PadSlot;

static PadSlot g_pads[MAX_PADS];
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

static void fill_gamepad_struct(u32 addr, int slot) {
    if (!addr || slot < 0 || slot >= MAX_PADS) return;
    const PadSlot* p = &g_pads[slot];
    memset(mem_base() + addr, 0, 1240);
    mem_write_f64(addr + 0, p->ts);
    mem_write_u32(addr + 8, 4);   /* numAxes */
    mem_write_u32(addr + 12, 16); /* numButtons */
    for (int i = 0; i < 4; i++) {
        mem_write_f64(addr + 16 + (u32)(i * 8), p->state.axes[i]);
    }
    for (int i = 0; i < 16; i++) {
        mem_write_f64(addr + 528 + (u32)(i * 8), p->state.button_vals[i]);
        mem_write_u8(addr + 1040 + (u32)i, p->state.buttons[i]);
    }
    mem_write_u8(addr + 1104, p->connected ? 1 : 0);
    mem_write_u32(addr + 1108, (u32)slot); /* index */
    mem_write_str(addr + 1112, "DualSense Wireless Controller", 64);
    mem_write_str(addr + 1176, "standard", 64);
}

static void fire_gamepad_event(u32 cb_idx, u32 ud, u32 event_type, int slot) {
    if (!cb_idx || slot < 0 || slot >= MAX_PADS) return;
    const wasm_rt_funcref_t* ref = claw_table_get(cb_idx);
    if (!ref || !ref->func) return;
    if (!g_gp_event_buf) {
        g_gp_event_buf = w2c_Claw2_malloc(&g_claw, 1240);
    }
    fill_gamepad_struct(g_gp_event_buf, slot);
    fprintf(stderr, "[claw_input] Firing gamepad event=%u slot=%d cb=%u connected=%d\n",
            event_type, slot, cb_idx, (int)g_pads[slot].connected);
    typedef u32 (*cb_t)(void*, u32, u32, u32);
    ((cb_t)ref->func)(ref->module_instance, event_type, g_gp_event_buf, ud);
}

static f64 norm_axis(Sint16 v);

static void sample_pad_slot(int slot) {
    PadSlot* p = &g_pads[slot];
    if (!p->ctrl || !p->connected) return;

    p->ts += 1.0;
    p->state.axes[0] = norm_axis(SDL_GameControllerGetAxis(p->ctrl, SDL_CONTROLLER_AXIS_LEFTX));
    p->state.axes[1] = norm_axis(SDL_GameControllerGetAxis(p->ctrl, SDL_CONTROLLER_AXIS_LEFTY));
    p->state.axes[2] = norm_axis(SDL_GameControllerGetAxis(p->ctrl, SDL_CONTROLLER_AXIS_RIGHTX));
    p->state.axes[3] = norm_axis(SDL_GameControllerGetAxis(p->ctrl, SDL_CONTROLLER_AXIS_RIGHTY));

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
                p->ctrl, i == 6 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            f64 fv = (f64)tv / 32767.0;
            if (fv < 0.0) fv = 0.0;
            p->state.button_vals[i] = fv;
            p->state.buttons[i] = (fv > 0.25) ? 1 : 0;
        } else {
            u8 pressed = SDL_GameControllerGetButton(p->ctrl, map[i]) ? 1 : 0;
            if (i == 8 && !pressed) {
                pressed = SDL_GameControllerGetButton(p->ctrl, SDL_CONTROLLER_BUTTON_BACK) ? 1 : 0;
            }
            p->state.buttons[i] = pressed;
            p->state.button_vals[i] = pressed ? 1.0 : 0.0;
        }
    }
}

static void try_open_pads(void) {
    SDL_JoystickUpdate();
    SDL_GameControllerUpdate();

    for (int s = 0; s < MAX_PADS; s++) {
        if (g_pads[s].ctrl && !SDL_GameControllerGetAttached(g_pads[s].ctrl)) {
            if (g_pads[s].connected) {
                g_pads[s].connected = false;
                memset(&g_pads[s].state, 0, sizeof(g_pads[s].state));
                fprintf(stderr, "[claw_input] DualSense slot %d disconnected!\n", s);
                fire_gamepad_event(g_gp_disc_cb, g_gp_disc_ud, 27, s);
            }
            SDL_GameControllerClose(g_pads[s].ctrl);
            g_pads[s].ctrl = NULL;
            g_pads[s].instance_id = -1;
        }
    }

    int n = SDL_NumJoysticks();
    for (int i = 0; i < n; i++) {
        if (!SDL_IsGameController(i)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        bool already_open = false;
        for (int s = 0; s < MAX_PADS; s++) {
            if (g_pads[s].ctrl && g_pads[s].instance_id == id) {
                already_open = true;
                break;
            }
        }
        if (already_open) continue;

        int free_slot = -1;
        for (int s = 0; s < MAX_PADS; s++) {
            if (!g_pads[s].ctrl) {
                free_slot = s;
                break;
            }
        }
        if (free_slot < 0) break;

        SDL_GameController* ctrl = SDL_GameControllerOpen(i);
        fprintf(stderr, "[claw_input] SDL_GameControllerOpen(%d/%d) -> slot %d %p id=%d (%s)\n",
                i, n, free_slot, (void*)ctrl, (int)id, ctrl ? SDL_GameControllerName(ctrl) : SDL_GetError());
        if (ctrl) {
            g_pads[free_slot].ctrl = ctrl;
            g_pads[free_slot].instance_id = id;
            g_pads[free_slot].connected = false;
            g_pads[free_slot].ts = 1.0;
            memset(&g_pads[free_slot].state, 0, sizeof(g_pads[free_slot].state));
        }
    }

    for (int s = 0; s < MAX_PADS; s++) {
        bool now_conn = is_pad_physically_connected(g_pads[s].ctrl);
        if (now_conn && !g_pads[s].connected) {
            g_pads[s].connected = true;
            sample_pad_slot(s);
            fprintf(stderr, "[claw_input] DualSense slot %d connected!\n", s);
            fire_gamepad_event(g_gp_conn_cb, g_gp_conn_ud, 26, s);
        } else if (!now_conn && g_pads[s].connected) {
            g_pads[s].connected = false;
            memset(&g_pads[s].state, 0, sizeof(g_pads[s].state));
            fprintf(stderr, "[claw_input] DualSense slot %d disconnected!\n", s);
            fire_gamepad_event(g_gp_disc_cb, g_gp_disc_ud, 27, s);
        }
    }
}

void claw_input_init(void) {
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "[claw_input] SDL_INIT_GAMECONTROLLER failed: %s\n", SDL_GetError());
    }
    memset(g_pads, 0, sizeof(g_pads));
    for (int s = 0; s < MAX_PADS; s++) {
        g_pads[s].instance_id = -1;
        g_pads[s].ts = 1.0;
    }
    fprintf(stderr, "[claw_input] Init: numJoysticks=%d\n", SDL_NumJoysticks());
    try_open_pads();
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

static void update_all_pads(void) {
    for (int s = 0; s < MAX_PADS; s++) {
        if (g_pads[s].connected) {
            sample_pad_slot(s);
        }
    }

    if (!g_pads[0].connected) {
        g_aspect_combo_down = false;
        g_pad_mouse_buttons = 0;
        sync_mouse_buttons();
        return;
    }

    const PadState* st = &g_pads[0].state;

    /* Host-only Pad 0 shortcut: L1 + R1 toggles 16:9 <-> 4:3 aspect ratio */
    bool l1_now = (st->buttons[4] != 0);
    bool r1_now = (st->buttons[5] != 0);
    bool aspect_combo_now = l1_now && r1_now;
    if (aspect_combo_now && !g_aspect_combo_down) {
        claw_config_toggle_aspect();
    }
    g_aspect_combo_down = aspect_combo_now;

    /* Host-only Pad 0 Right Stick: move virtual cursor (640x480) at <= 125 Hz using true monotonic dt */
    uint64_t now_us = pad_now_us();
    if (g_last_cursor_us == 0) {
        g_last_cursor_us = now_us;
    }
    uint64_t elapsed_us = now_us - g_last_cursor_us;
    if (elapsed_us >= 8000ULL) {
        g_last_cursor_us = now_us;
        float dt = (float)elapsed_us / 1000000.0f;
        if (dt > 0.05f) dt = 0.05f;

        float rx = (float)st->axes[2];
        float ry = (float)st->axes[3];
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
    if (st->buttons[7] || st->buttons[11]) pad_btn |= 1u; /* R2 or R3 -> Left Click */
    if (st->buttons[6]) pad_btn |= 2u;                     /* L2 -> Right Click */
    g_pad_mouse_buttons = pad_btn;
    sync_mouse_buttons();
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
                try_open_pads();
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
    try_open_pads();
    update_all_pads();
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
    for (int s = 0; s < MAX_PADS; s++) {
        if (g_pads[s].ctrl) {
            SDL_GameControllerClose(g_pads[s].ctrl);
            g_pads[s].ctrl = NULL;
        }
        g_pads[s].instance_id = -1;
        g_pads[s].connected = false;
    }
}

u32 w2c_env_emscripten_sample_gamepad_data(struct w2c_env* env) {
    (void)env;
    if (!g_logged_sample) {
        g_logged_sample = true;
        int cnt = 0;
        for (int s = 0; s < MAX_PADS; s++) {
            if (g_pads[s].connected) cnt++;
        }
        fprintf(stderr, "[claw_input] emscripten_sample_gamepad_data called (connected=%d)\n", cnt);
    }
    return 0;
}

u32 w2c_env_emscripten_get_num_gamepads(struct w2c_env* env) {
    (void)env;
    return MAX_PADS;
}

u32 w2c_env_emscripten_get_gamepad_status(struct w2c_env* env, u32 index, u32 gamepad_state_ptr) {
    (void)env;
    if (index >= MAX_PADS || !g_pads[index].connected || !gamepad_state_ptr) {
        return (u32)-7;
    }
    fill_gamepad_struct(gamepad_state_ptr, (int)index);
    return 0u;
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
    if (pad_idx >= MAX_PADS || !g_pads[pad_idx].connected || !g_pads[pad_idx].ctrl) return 0;
    return SDL_GameControllerHasRumble(g_pads[pad_idx].ctrl) ? 1 : 0;
}

int claw_input_rumble(u32 pad_idx, u32 weak, u32 strong, u32 lt, u32 rt) {
    (void)lt; (void)rt;
    if (pad_idx >= MAX_PADS || !g_pads[pad_idx].connected || !g_pads[pad_idx].ctrl) return 0;
    return SDL_GameControllerRumble(g_pads[pad_idx].ctrl, (Uint16)strong, (Uint16)weak, 3000) == 0 ? 1 : 0;
}

void claw_input_get_name(u32 pad_idx, u32 buf_ptr, u32 buf_len) {
    if (pad_idx >= MAX_PADS || !g_pads[pad_idx].connected) {
        mem_write_str(buf_ptr, "", buf_len);
        return;
    }
    mem_write_str(buf_ptr, "DualSense Wireless Controller", buf_len);
}
