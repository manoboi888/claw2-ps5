/*
 * PS5 persistent storage resolution (/data/claw2 via ShadowMountPlus or
 * Lapy JB Daemon, with /download0/claw2 fallback), one-time migration, and
 * claw2-ps5.ini video/renderer configuration.
 */
#include "claw_host.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

ClawConfig g_cfg = {
    .aspect_16_9 = true,
    .filter_linear = true,
    .use_vulkan = true,
    .perf_log = false,
    .cursor_speed = 340,
};

#ifdef __PROSPERO__
static bool is_dir(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool file_exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}
#endif

static void mkdir_recursive(const char* path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return;
    if (tmp[len - 1] == '/') tmp[len - 1] = 0;
    for (char* p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

#ifdef __PROSPERO__
static bool probe_data_writable(void) {
    DIR* d = opendir("/data");
    if (!d) return false;
    closedir(d);

    mkdir("/data/claw2", 0755);
    if (!is_dir("/data/claw2")) return false;

    FILE* f = fopen("/data/claw2/.probe", "wb");
    if (!f) return false;
    fclose(f);
    unlink("/data/claw2/.probe");
    return true;
}

static bool try_lapy_elevation(void) {
    pid_t pid = getpid();
    char tmp_path[128];
    const char* req_path = "/download0/elevate_proc";
    snprintf(tmp_path, sizeof(tmp_path), "/download0/.elevate_proc.%ld", (long)pid);

    FILE* f = fopen(tmp_path, "wb");
    if (!f) return false;
    fprintf(f, "{\"PID\":%ld}\n", (long)pid);
    fclose(f);

    if (rename(tmp_path, req_path) != 0) {
        unlink(tmp_path);
        return false;
    }

    bool granted = false;
    for (int i = 0; i < 30; i++) {
        usleep(100000); /* 100 ms */
        if (probe_data_writable()) {
            granted = true;
            break;
        }
    }
    unlink(req_path);
    return granted;
}

static void rediscover_assets_root(void) {
    static const char* const candidates[] = {
        "/app0/assets",
        "/system_ex/app/PPSA99743/assets",
        "/data/homebrew/PPSA99743/assets",
        "/mnt/sandbox/PPSA99743_000/app0/assets",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        char check[576];
        snprintf(check, sizeof(check), "%s/BaseAssets", candidates[i]);
        if (is_dir(check)) {
            snprintf(g_assets_root, sizeof(g_assets_root), "%s", candidates[i]);
            return;
        }
    }
}

static bool copy_file_if_missing(const char* src, const char* dst) {
    if (file_exists(dst)) return true;
    FILE* in = fopen(src, "rb");
    if (!in) return false;
    FILE* out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    fclose(in);
    fclose(out);
    if (!ok) unlink(dst);
    return ok;
}

static bool copy_tree_if_missing(const char* src_dir, const char* dst_dir) {
    DIR* d = opendir(src_dir);
    if (!d) return true;
    mkdir_recursive(dst_dir);
    struct dirent* ent;
    bool ok = true;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        size_t len = strlen(ent->d_name);
        if ((len >= 4 && strcmp(ent->d_name + len - 4, ".tmp") == 0) ||
            (len >= 4 && strcmp(ent->d_name + len - 4, ".log") == 0)) {
            continue;
        }
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", src_dir, ent->d_name);
        snprintf(dp, sizeof(dp), "%s/%s", dst_dir, ent->d_name);
        if (is_dir(sp)) {
            if (!copy_tree_if_missing(sp, dp)) ok = false;
        } else {
            if (!copy_file_if_missing(sp, dp)) ok = false;
        }
    }
    closedir(d);
    return ok;
}

static void migrate_legacy_saves_to_data(void) {
    if (file_exists("/data/claw2/.migrated") || file_exists("/data/claw2/settings.ini")) {
        return;
    }
    static const char* const legacy_dirs[] = {
        "/data/claw2/save",
        "/download0/claw2/save",
        "/download0/claw2",
        "/mnt/sandbox/PPSA99743_000/download0/claw2/save",
        "/mnt/sandbox/PPSA99743_000/download0/claw2",
    };
    bool ok = true;
    for (size_t i = 0; i < sizeof(legacy_dirs) / sizeof(legacy_dirs[0]); i++) {
        if (!is_dir(legacy_dirs[i])) continue;
        char s_ini[512], s_usr[512], s_players[512];
        snprintf(s_ini, sizeof(s_ini), "%s/settings.ini", legacy_dirs[i]);
        snprintf(s_usr, sizeof(s_usr), "%s/CLAW.USR", legacy_dirs[i]);
        snprintf(s_players, sizeof(s_players), "%s/Players", legacy_dirs[i]);
        if (file_exists(s_ini) && !copy_file_if_missing(s_ini, "/data/claw2/settings.ini")) ok = false;
        if (file_exists(s_usr) && !copy_file_if_missing(s_usr, "/data/claw2/CLAW.USR")) ok = false;
        if (is_dir(s_players) && !copy_tree_if_missing(s_players, "/data/claw2/Players")) ok = false;
    }
    if (ok) {
        FILE* m = fopen("/data/claw2/.migrated", "wb");
        if (m) fclose(m);
    }
}
#endif

static void trim_ws(char* s) {
    char* p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = 0;
    }
}

void claw_config_save(void) {
    char path[576];
    snprintf(path, sizeof(path), "%s/claw2-ps5.ini", g_save_root);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f,
        "[Video]\n"
        "# AspectRatio: 16:9 (widescreen TV) or 4:3 (original pillarboxed)\n"
        "AspectRatio=%s\n"
        "# Filter: linear (smooth) or nearest (sharp pixels)\n"
        "Filter=%s\n"
        "# Renderer: vulkan (RADV hardware GPU) or software (SDL2 fallback)\n"
        "Renderer=%s\n"
        "\n"
        "[Input]\n"
        "# CursorSpeed: Right Stick menu cursor speed in pixels/sec (100-800, default 340)\n"
        "CursorSpeed=%d\n"
        "\n"
        "[Debug]\n"
        "# PerfLog: off (default) or on (log slow frames >= 17ms to claw2-ps5.log)\n"
        "PerfLog=%s\n",
        g_cfg.aspect_16_9 ? "16:9" : "4:3",
        g_cfg.filter_linear ? "linear" : "nearest",
        g_cfg.use_vulkan ? "vulkan" : "software",
        g_cfg.cursor_speed,
        g_cfg.perf_log ? "on" : "off");
    fclose(f);
}

void claw_config_load(void) {
    char path[576];
    snprintf(path, sizeof(path), "%s/claw2-ps5.ini", g_save_root);
    FILE* f = fopen(path, "rb");
    if (!f) {
        claw_config_save();
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        trim_ws(line);
        if (line[0] == 0 || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char* k = line;
        char* v = eq + 1;
        trim_ws(k);
        trim_ws(v);
        if (strcasecmp(k, "AspectRatio") == 0) {
            g_cfg.aspect_16_9 = (strcmp(v, "4:3") != 0);
        } else if (strcasecmp(k, "Filter") == 0) {
            g_cfg.filter_linear = (strcasecmp(v, "nearest") != 0);
        } else if (strcasecmp(k, "Renderer") == 0) {
            g_cfg.use_vulkan = (strcasecmp(v, "software") != 0);
        } else if (strcasecmp(k, "PerfLog") == 0) {
            g_cfg.perf_log = (strcasecmp(v, "on") == 0 || strcasecmp(v, "true") == 0 ||
                              strcmp(v, "1") == 0 || strcasecmp(v, "yes") == 0);
        } else if (strcasecmp(k, "CursorSpeed") == 0) {
            int sp = atoi(v);
            if (sp < 100) sp = 100;
            if (sp > 800) sp = 800;
            g_cfg.cursor_speed = sp;
        }
    }
    fclose(f);
}

void claw_config_toggle_aspect(void) {
    g_cfg.aspect_16_9 = !g_cfg.aspect_16_9;
    claw_config_save();
    fprintf(stderr, "[claw2-ps5] AspectRatio toggled to %s (saved to %s/claw2-ps5.ini)\n",
            g_cfg.aspect_16_9 ? "16:9" : "4:3", g_save_root);
}

void claw_storage_init(void) {
    const char* route = "host";
#ifdef __PROSPERO__
    rediscover_assets_root();
    if (probe_data_writable()) {
        route = "existing";
    } else if (try_lapy_elevation()) {
        route = "resident";
        rediscover_assets_root();
    } else {
        route = "none";
        unlink("/download0/elevate_proc");
    }

    if (strcmp(route, "existing") == 0 || strcmp(route, "resident") == 0) {
        snprintf(g_save_root, sizeof(g_save_root), "/data/claw2");
        mkdir_recursive(g_save_root);
        migrate_legacy_saves_to_data();
    } else {
        snprintf(g_save_root, sizeof(g_save_root), "/download0/claw2");
        mkdir_recursive(g_save_root);
    }
#else
    mkdir_recursive(g_save_root);
#endif
    claw_config_load();
    fprintf(stderr, "[claw2-ps5] storage route=%s data=%s assets=%s aspect=%s filter=%s renderer=%s cursor_speed=%d perf_log=%s\n",
            route, g_save_root, g_assets_root,
            g_cfg.aspect_16_9 ? "16:9" : "4:3",
            g_cfg.filter_linear ? "linear" : "nearest",
            g_cfg.use_vulkan ? "vulkan" : "software",
            g_cfg.cursor_speed,
            g_cfg.perf_log ? "on" : "off");
}
