/*
 * SDL3 WebAudio ASM_CONSTS bridged to SDL2 Audio (SDL_QueueAudio).
 * Pumping happens on the main thread once per frame so the single-threaded
 * wasm2c instance is never entered from SDL2's audio thread.
 */
#include "claw_host.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

static SDL_AudioDeviceID g_audio_dev = 0;
static bool g_audio_initialized = false;
static u32 g_audio_channels = 2;
static u32 g_audio_buf_frames = 1024;
static u32 g_audio_cb_idx = 0;
static u32 g_audio_userdata = 0;
static float* g_interleaved_buf = NULL;
static u32 g_interleaved_cap = 0;

void claw_audio_init(void) {
    if (g_audio_initialized) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "[claw_audio] SDL_INIT_AUDIO failed: %s\n", SDL_GetError());
        return;
    }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = NULL; /* Use SDL_QueueAudio */

    g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_audio_dev == 0) {
        fprintf(stderr, "[claw_audio] SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        return;
    }
    fprintf(stderr, "[claw_audio] Opened dev=%u freq=%d ch=%d samples=%d\n",
            g_audio_dev, have.freq, have.channels, have.samples);
    SDL_PauseAudioDevice(g_audio_dev, 0);
    g_audio_initialized = true;
}

void claw_audio_pump(void) {
    if (!g_audio_initialized || g_audio_dev == 0 || g_audio_cb_idx == 0) return;

    const wasm_rt_funcref_t* ref = claw_table_get(g_audio_cb_idx);
    if (!ref || !ref->func) return;

    /* Keep ~4 buffers (~85ms) queued to avoid underruns while staying low-latency */
    u32 frame_bytes = g_audio_buf_frames * g_audio_channels * sizeof(float);
    u32 target_queued = frame_bytes * 4;
    while (SDL_GetQueuedAudioSize(g_audio_dev) < target_queued) {
        u32 before = SDL_GetQueuedAudioSize(g_audio_dev);
        typedef u32 (*cb_t)(void*, u32);
        ((cb_t)ref->func)(ref->module_instance, g_audio_userdata);
        if (SDL_GetQueuedAudioSize(g_audio_dev) == before) break;
    }
}

void claw_audio_shutdown(void) {
    if (g_audio_dev != 0) {
        SDL_CloseAudioDevice(g_audio_dev);
        g_audio_dev = 0;
    }
    free(g_interleaved_buf);
    g_interleaved_buf = NULL;
    g_interleaved_cap = 0;
    g_audio_initialized = false;
}

int claw_audio_asm_const(u32 id, const u32* args, u32* out_ret) {
    switch (id) {
        case 931567: /* check if AudioContext !== running */
            *out_ret = 0;
            return 1;
        case 933327: /* dummy_audio init */
        case 933504: /* dummy_audio timer start */
        case 933696: /* dummy_audio timer stop */
            *out_ret = 0;
            return 1;
        case 933827: /* AudioContext supported? */
            *out_ret = 1;
            return 1;
        case 933974: /* getUserMedia supported? */
            *out_ret = 0;
            return 1;
        case 934128: /* init AudioContext */
            claw_audio_init();
            *out_ret = 1;
            return 1;
        case 934707: /* sampleRate */
            *out_ret = 48000;
            return 1;
        case 936449: /* start playback ($0=channels, $1=buf_size, $2=cb, $3=userdata) */
            g_audio_channels = args[0] ? args[0] : 2;
            g_audio_buf_frames = args[1] ? args[1] : 1024;
            g_audio_cb_idx = args[2];
            g_audio_userdata = args[3];
            fprintf(stderr, "[claw_audio] Playback started ch=%u frames=%u cb=%u\n",
                    g_audio_channels, g_audio_buf_frames, g_audio_cb_idx);
            *out_ret = 0;
            return 1;
        case 937866: /* close audio device ($0=iscapture) */
            if (args[0] == 0) {
                g_audio_cb_idx = 0;
            }
            *out_ret = 0;
            return 1;
        case 939085: { /* copy interleaved float buffer ($0=ptr, $1=num_samples) */
            if (!g_audio_initialized || g_audio_dev == 0) {
                *out_ret = 0;
                return 1;
            }
            u32 ptr = args[0];
            u32 samples = args[1];
            u32 ch = g_audio_channels;
            const float* src = (const float*)mem_ptr(ptr);
            if (!src || samples == 0) {
                *out_ret = 0;
                return 1;
            }
            if (ch == 2) {
                SDL_QueueAudio(g_audio_dev, src, samples * 2 * sizeof(float));
            } else {
                u32 need = samples * 2;
                if (need > g_interleaved_cap) {
                    g_interleaved_buf = (float*)realloc(g_interleaved_buf, need * sizeof(float));
                    g_interleaved_cap = need;
                }
                for (u32 i = 0; i < samples; i++) {
                    float s = src[i * ch];
                    g_interleaved_buf[i * 2 + 0] = s;
                    g_interleaved_buf[i * 2 + 1] = s;
                }
                SDL_QueueAudio(g_audio_dev, g_interleaved_buf, need * sizeof(float));
            }
            *out_ret = 0;
            return 1;
        }
        default:
            return 0;
    }
}
