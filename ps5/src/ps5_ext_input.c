/*
 * PS5 external USB Keyboard & Mouse support via libSceKeyboard (0x0106) and
 * libSceMouse (0x00a9), using the hardware-verified ABI from fallout2-ce-ps5.
 */
#include "claw_host.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint64_t timestamp;
    uint8_t intercepted;
    uint8_t reserved1[7];
    uint8_t connected;
    uint8_t padding[3];
    int32_t length;
    uint32_t led;
    uint32_t modifiers;
    uint16_t codes[16];
    uint8_t reserved2[32];
} Ps5KeyboardState;
_Static_assert(sizeof(Ps5KeyboardState) == 96, "Ps5KeyboardState ABI");

typedef struct {
    uint64_t timestamp;
    uint8_t connected;
    uint8_t pad[3];
    uint32_t buttons;
    int32_t dx;
    int32_t dy;
    int32_t wheel;
    int32_t tilt;
    uint8_t reserved[8];
} Ps5MouseRecord;
_Static_assert(sizeof(Ps5MouseRecord) == 40, "Ps5MouseRecord ABI");

typedef struct {
    uint8_t mode;
    uint8_t reserved[7];
} Ps5MouseOpenParam;
_Static_assert(sizeof(Ps5MouseOpenParam) == 8, "Ps5MouseOpenParam ABI");

extern int sceSysmoduleLoadModuleInternal(uint32_t id);
extern int sceUserServiceGetInitialUser(int32_t* userId);
extern int sceKeyboardInit(void);
extern int sceKeyboardOpen(int32_t userId, int32_t type, int32_t index, const void* param);
extern int sceKeyboardReadState(int32_t handle, Ps5KeyboardState* state);
extern int sceKeyboardClose(int32_t handle);
extern int sceMouseInit(void);
extern int sceMouseOpen(int32_t userId, int32_t type, int32_t index, const Ps5MouseOpenParam* param);
extern int sceMouseRead(int32_t handle, Ps5MouseRecord* records, int32_t count);
extern int sceMouseClose(int32_t handle);

static int32_t g_kb_handle = -1;
static int32_t g_mouse_handle = -1;
static bool g_held_usages[256];

static int32_t g_mouse_x = 320;
static int32_t g_mouse_y = 240;
static u32 g_mouse_buttons = 0;

static bool hid_usage_to_dom(uint16_t usage, u32* out_kc, const char** out_key, const char** out_code, u32* out_loc) {
    *out_loc = 0;
    if (usage >= 0x04 && usage <= 0x1D) {
        static char keys[26][2];
        static char codes[26][5];
        int idx = (int)(usage - 0x04);
        keys[idx][0] = (char)('a' + idx);
        keys[idx][1] = 0;
        codes[idx][0] = 'K'; codes[idx][1] = 'e'; codes[idx][2] = 'y';
        codes[idx][3] = (char)('A' + idx);
        codes[idx][4] = 0;
        *out_kc = (u32)('A' + idx);
        *out_key = keys[idx];
        *out_code = codes[idx];
        return true;
    }
    if (usage >= 0x1E && usage <= 0x27) {
        static const char digits[] = "1234567890";
        static char keys[10][2];
        static char codes[10][7];
        int idx = (int)(usage - 0x1E);
        char d = digits[idx];
        keys[idx][0] = d; keys[idx][1] = 0;
        snprintf(codes[idx], sizeof(codes[idx]), "Digit%c", d);
        *out_kc = (u32)d;
        *out_key = keys[idx];
        *out_code = codes[idx];
        return true;
    }
    switch (usage) {
        case 0x28: *out_kc = 13; *out_key = "Enter"; *out_code = "Enter"; return true;
        case 0x29: *out_kc = 27; *out_key = "Escape"; *out_code = "Escape"; return true;
        case 0x2A: *out_kc = 8;  *out_key = "Backspace"; *out_code = "Backspace"; return true;
        case 0x2B: *out_kc = 9;  *out_key = "Tab"; *out_code = "Tab"; return true;
        case 0x2C: *out_kc = 32; *out_key = " "; *out_code = "Space"; return true;
        case 0x4F: *out_kc = 39; *out_key = "ArrowRight"; *out_code = "ArrowRight"; return true;
        case 0x50: *out_kc = 37; *out_key = "ArrowLeft"; *out_code = "ArrowLeft"; return true;
        case 0x51: *out_kc = 40; *out_key = "ArrowDown"; *out_code = "ArrowDown"; return true;
        case 0x52: *out_kc = 38; *out_key = "ArrowUp"; *out_code = "ArrowUp"; return true;
        case 0xE0: *out_kc = 17; *out_key = "Control"; *out_code = "ControlLeft"; *out_loc = 1; return true;
        case 0xE1: *out_kc = 16; *out_key = "Shift"; *out_code = "ShiftLeft"; *out_loc = 1; return true;
        case 0xE2: *out_kc = 18; *out_key = "Alt"; *out_code = "AltLeft"; *out_loc = 1; return true;
        case 0xE4: *out_kc = 17; *out_key = "Control"; *out_code = "ControlRight"; *out_loc = 2; return true;
        case 0xE5: *out_kc = 16; *out_key = "Shift"; *out_code = "ShiftRight"; *out_loc = 2; return true;
        case 0xE6: *out_kc = 18; *out_key = "Alt"; *out_code = "AltRight"; *out_loc = 2; return true;
        default: return false;
    }
}

static void emit_hid_key(uint16_t usage, bool down) {
    u32 kc = 0, loc = 0;
    const char* key = NULL;
    const char* code = NULL;
    if (hid_usage_to_dom(usage, &kc, &key, &code, &loc)) {
        claw_input_send_key(down ? 2 : 3, kc, key, code, loc);
    }
}

void ps5_ext_input_init(void) {
    int32_t uid = 0;
    if (sceUserServiceGetInitialUser(&uid) < 0) {
        fprintf(stderr, "[claw_ext] sceUserServiceGetInitialUser failed\n");
        return;
    }

    int kr = sceSysmoduleLoadModuleInternal(0x0106u);
    if (kr >= 0 && sceKeyboardInit() >= 0) {
        g_kb_handle = sceKeyboardOpen(uid, 0, 0, NULL);
    }
    int mr = sceSysmoduleLoadModuleInternal(0x00a9u);
    if (mr >= 0 && sceMouseInit() >= 0) {
        Ps5MouseOpenParam param;
        memset(&param, 0, sizeof(param));
        g_mouse_handle = sceMouseOpen(uid, 0, 0, &param);
    }
    fprintf(stderr, "[claw_ext] uid=0x%x kb_handle=%d mouse_handle=%d\n",
            (unsigned)uid, g_kb_handle, g_mouse_handle);
}

void ps5_ext_input_poll(void) {
    if (g_kb_handle >= 0) {
        Ps5KeyboardState st;
        memset(&st, 0, sizeof(st));
        if (sceKeyboardReadState(g_kb_handle, &st) >= 0) {
            bool now_usages[256];
            memset(now_usages, 0, sizeof(now_usages));
            if (st.connected && !st.intercepted && st.length >= 0 && st.length <= 16) {
                for (int32_t i = 0; i < st.length; i++) {
                    uint16_t u = st.codes[i];
                    if (u > 0 && u < 256) now_usages[u] = true;
                }
                /* Also track modifier bitmask (bits 0..7 -> usages 0xE0..0xE7) */
                for (uint32_t b = 0; b < 8; b++) {
                    if (st.modifiers & (1u << b)) now_usages[0xE0u + b] = true;
                }
            }

            for (uint16_t u = 1; u < 256; u++) {
                if (now_usages[u] != g_held_usages[u]) {
                    emit_hid_key(u, now_usages[u]);
                    g_held_usages[u] = now_usages[u];
                }
            }
        }
    }

    if (g_mouse_handle >= 0) {
        Ps5MouseRecord recs[16];
        int n = sceMouseRead(g_mouse_handle, recs, 16);
        if (n > 0) {
            for (int i = 0; i < n; i++) {
                if (!recs[i].connected) {
                    g_mouse_buttons = 0;
                    continue;
                }
                g_mouse_x += recs[i].dx;
                g_mouse_y += recs[i].dy;
                if (g_mouse_x < 0) g_mouse_x = 0;
                if (g_mouse_x > 639) g_mouse_x = 639;
                if (g_mouse_y < 0) g_mouse_y = 0;
                if (g_mouse_y > 479) g_mouse_y = 479;
                g_mouse_buttons = recs[i].buttons & 0x7u;
            }
        }
    }
}

void ps5_ext_input_shutdown(void) {
    if (g_kb_handle >= 0) {
        sceKeyboardClose(g_kb_handle);
        g_kb_handle = -1;
    }
    if (g_mouse_handle >= 0) {
        sceMouseClose(g_mouse_handle);
        g_mouse_handle = -1;
    }
}

u32 claw_mouse_get_x(void) { return (u32)g_mouse_x; }
u32 claw_mouse_get_y(void) { return (u32)g_mouse_y; }
u32 claw_mouse_get_buttons(void) { return g_mouse_buttons; }
