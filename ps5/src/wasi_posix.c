/*
 * WASI (wasi_snapshot_preview1) + Emscripten __syscall_* POSIX VFS layer.
 * Maps /BaseAssets and /LangAssets -> g_assets_root, and /save -> g_save_root.
 */
#define _GNU_SOURCE
#include "claw_host.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define MAX_VFS_FDS 512
#define EMSCRIPTEN_AT_FDCWD (-100)

typedef struct {
    bool used;
    bool is_dir;
    int host_fd;
    DIR* dir;
    off_t dir_off;
    char vpath[512];
    char hpath[512];
} VfsFd;

static VfsFd g_fds[MAX_VFS_FDS];
static char g_cwd[512] = "/";
volatile bool g_in_menu = true;

static void track_menu_state_from_log(const char* buf, size_t len) {
    if (!buf || len == 0 || len >= 512) return;
    char tmp[512];
    memcpy(tmp, buf, len);
    tmp[len] = '\0';
    if (strstr(tmp, "Game state active: main-menu") ||
        strstr(tmp, "Game state active: attract") ||
        strstr(tmp, "Pause menu: layout ready")) {
        g_in_menu = true;
    } else if (strstr(tmp, "Game state active: single-player") ||
               strstr(tmp, "Game state active: multi-player")) {
        g_in_menu = false;
    }
}

void claw_on_state_refresh(u32 claw_mgr_ptr) {
    if (!claw_mgr_ptr) return;
    u32 state_ptr = mem_read_u32(claw_mgr_ptr + 156u);
    if (!state_ptr) return;
    u32 vtbl = mem_read_u32(state_ptr);
    u32 fn_idx = vtbl ? mem_read_u32(vtbl + 24u) : 0u;
    const wasm_rt_funcref_t* ref = fn_idx ? claw_table_get(fn_idx) : NULL;
    if (ref && ref->func) {
        typedef u32 (*get_state_id_fn)(void*, u32);
        u32 state_id = ((get_state_id_fn)ref->func)(ref->module_instance, state_ptr);
        /* 3 = single-player, 4 = multiplayer; all other states are menus/overlays */
        g_in_menu = (state_id != 3u && state_id != 4u);
    }
}

static const char* g_env_vars[] = {
    "SDL_RENDER_DRIVER=software",
    "HOME=/save",
    "LANG=en_US.UTF-8",
    NULL
};

static int map_errno(int e) {
    /* Linux / FreeBSD common errnos; Emscripten musl expects Linux-ish errno */
    switch (e) {
        case ENOENT: return 44; /* WASI / musl ENOENT in Emscripten JS is 44 */
        case EACCES: return 2;
        case EBADF:  return 8;
        case EEXIST: return 20;
        case EINVAL: return 28;
        case EISDIR: return 31;
        case ENOTDIR: return 54;
        case ENOTEMPTY: return 55;
        default: return 28;
    }
}

static void normalize_vpath(int dirfd, const char* path, char* out, size_t out_sz) {
    char raw[1024];
    if (!path || !path[0]) {
        snprintf(out, out_sz, "%s", g_cwd);
        return;
    }
    if (path[0] == '/') {
        snprintf(raw, sizeof(raw), "%s", path);
    } else if (dirfd != EMSCRIPTEN_AT_FDCWD && dirfd >= 3 && dirfd < MAX_VFS_FDS && g_fds[dirfd].used) {
        snprintf(raw, sizeof(raw), "%s/%s", g_fds[dirfd].vpath, path);
    } else {
        if (strcmp(g_cwd, "/") == 0) {
            snprintf(raw, sizeof(raw), "/%s", path);
        } else {
            snprintf(raw, sizeof(raw), "%s/%s", g_cwd, path);
        }
    }

    /* Collapse . and .. */
    const char* parts[64];
    int depth = 0;
    char* p = raw;
    char* tok;
    char* saveptr = NULL;
    while ((tok = strtok_r(p, "/", &saveptr)) != NULL) {
        p = NULL;
        if (strcmp(tok, ".") == 0 || tok[0] == '\0') continue;
        if (strcmp(tok, "..") == 0) {
            if (depth > 0) depth--;
        } else if (depth < 64) {
            parts[depth++] = tok;
        }
    }
    if (depth == 0) {
        snprintf(out, out_sz, "/");
        return;
    }
    size_t pos = 0;
    for (int i = 0; i < depth && pos + 2 < out_sz; i++) {
        pos += (size_t)snprintf(out + pos, out_sz - pos, "/%s", parts[i]);
    }
}

static void vpath_to_host(const char* vpath, char* hpath, size_t hpath_sz) {
    if (strcmp(vpath, "/save") == 0) {
        snprintf(hpath, hpath_sz, "%s", g_save_root);
    } else if (strncmp(vpath, "/save/", 6) == 0) {
        snprintf(hpath, hpath_sz, "%s/%s", g_save_root, vpath + 6);
    } else if (strcmp(vpath, "/") == 0) {
        snprintf(hpath, hpath_sz, "%s", g_assets_root);
    } else {
        snprintf(hpath, hpath_sz, "%s%s", g_assets_root, vpath);
    }
}

static void mkdir_p(const char* path) {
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

void claw_posix_init(const char* assets_root, const char* save_root) {
    memset(g_fds, 0, sizeof(g_fds));
    g_fds[0].used = true; g_fds[0].host_fd = STDIN_FILENO;
    g_fds[1].used = true; g_fds[1].host_fd = STDOUT_FILENO;
    g_fds[2].used = true; g_fds[2].host_fd = STDERR_FILENO;
    (void)assets_root;
    mkdir_p(save_root);

    char ini_path[600];
    snprintf(ini_path, sizeof(ini_path), "%s/settings.ini", save_root);
    FILE* f = fopen(ini_path, "rb");
    if (!f) {
        f = fopen(ini_path, "wb");
        if (f) {
            fprintf(f, "[General]\nLanguage=EN\nAudioLanguage=EN\n");
            fclose(f);
        }
    } else {
        fclose(f);
    }
}

static int alloc_fd(void) {
    for (int i = 3; i < MAX_VFS_FDS; i++) {
        if (!g_fds[i].used) return i;
    }
    return -1;
}

static void write_wasm_stat(u32 buf, const struct stat* st) {
    mem_write_u32(buf + 0, (u32)st->st_dev);
    mem_write_u32(buf + 4, (u32)st->st_mode);
    mem_write_u32(buf + 8, (u32)st->st_nlink);
    mem_write_u32(buf + 12, (u32)st->st_uid);
    mem_write_u32(buf + 16, (u32)st->st_gid);
    mem_write_u32(buf + 20, (u32)st->st_rdev);
    mem_write_u64(buf + 24, (u64)st->st_size);
    mem_write_u32(buf + 32, 4096);
    mem_write_u32(buf + 36, (u32)st->st_blocks);
    mem_write_u64(buf + 40, (u64)st->st_atime);
    mem_write_u32(buf + 48, 0);
    mem_write_u64(buf + 56, (u64)st->st_mtime);
    mem_write_u32(buf + 64, 0);
    mem_write_u64(buf + 72, (u64)st->st_ctime);
    mem_write_u32(buf + 80, 0);
    mem_write_u64(buf + 88, (u64)(st->st_ino ? st->st_ino : 1));
}

/* ---------------- WASI ---------------- */

u32 w2c_wasi__snapshot__preview1_environ_sizes_get(struct w2c_wasi__snapshot__preview1* w,
                                                   u32 count_ptr, u32 buf_size_ptr) {
    (void)w;
    u32 count = 0;
    u32 total = 0;
    for (int i = 0; g_env_vars[i]; i++) {
        count++;
        total += (u32)strlen(g_env_vars[i]) + 1;
    }
    mem_write_u32(count_ptr, count);
    mem_write_u32(buf_size_ptr, total);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_environ_get(struct w2c_wasi__snapshot__preview1* w,
                                             u32 environ_ptr, u32 environ_buf_ptr) {
    (void)w;
    u32 off = 0;
    for (int i = 0; g_env_vars[i]; i++) {
        size_t len = strlen(g_env_vars[i]) + 1;
        mem_write_u32(environ_ptr + (u32)(i * 4), environ_buf_ptr + off);
        memcpy(mem_base() + environ_buf_ptr + off, g_env_vars[i], len);
        off += (u32)len;
    }
    return 0;
}

u32 w2c_wasi__snapshot__preview1_clock_time_get(struct w2c_wasi__snapshot__preview1* w,
                                                u32 clk_id, u64 precision, u32 time_ptr) {
    (void)w; (void)precision;
    struct timespec ts;
    clock_gettime(clk_id == 0 ? CLOCK_REALTIME : CLOCK_MONOTONIC, &ts);
    u64 ns = (u64)ts.tv_sec * 1000000000ULL + (u64)ts.tv_nsec;
    mem_write_u64(time_ptr, ns);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_fd_close(struct w2c_wasi__snapshot__preview1* w, u32 fd) {
    (void)w;
    if (fd < 3 || fd >= MAX_VFS_FDS || !g_fds[fd].used) return 8;
    if (g_fds[fd].dir) closedir(g_fds[fd].dir);
    if (g_fds[fd].host_fd >= 0) close(g_fds[fd].host_fd);
    memset(&g_fds[fd], 0, sizeof(g_fds[fd]));
    return 0;
}

u32 w2c_wasi__snapshot__preview1_fd_fdstat_get(struct w2c_wasi__snapshot__preview1* w,
                                               u32 fd, u32 buf) {
    (void)w;
    if (fd >= MAX_VFS_FDS || !g_fds[fd].used) return 8;
    memset(mem_base() + buf, 0, 24);
    u8 filetype = (fd < 3) ? 2 : (g_fds[fd].is_dir ? 3 : 4);
    mem_write_u8(buf + 0, filetype);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_fd_read(struct w2c_wasi__snapshot__preview1* w,
                                         u32 fd, u32 iovs, u32 iovs_len, u32 nread_ptr) {
    (void)w;
    if (fd >= MAX_VFS_FDS || !g_fds[fd].used || g_fds[fd].host_fd < 0) return 8;
    u32 total = 0;
    for (u32 i = 0; i < iovs_len; i++) {
        u32 ptr = mem_read_u32(iovs + i * 8);
        u32 len = mem_read_u32(iovs + i * 8 + 4);
        if (len == 0) continue;
        ssize_t n = read(g_fds[fd].host_fd, mem_base() + ptr, len);
        if (n < 0) return (u32)map_errno(errno);
        total += (u32)n;
        if ((u32)n < len) break;
    }
    mem_write_u32(nread_ptr, total);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_fd_write(struct w2c_wasi__snapshot__preview1* w,
                                          u32 fd, u32 iovs, u32 iovs_len, u32 nwritten_ptr) {
    (void)w;
    if (fd >= MAX_VFS_FDS || !g_fds[fd].used || g_fds[fd].host_fd < 0) return 8;
    u32 total = 0;
    for (u32 i = 0; i < iovs_len; i++) {
        u32 ptr = mem_read_u32(iovs + i * 8);
        u32 len = mem_read_u32(iovs + i * 8 + 4);
        if (len == 0) continue;
        if (fd == 1 || fd == 2) {
            FILE* out = (fd == 1) ? stdout : stderr;
            track_menu_state_from_log((const char*)(mem_base() + ptr), len);
            size_t n = fwrite(mem_base() + ptr, 1, len, out);
            fflush(out);
            total += (u32)n;
        } else {
            ssize_t n = write(g_fds[fd].host_fd, mem_base() + ptr, len);
            if (n < 0) return (u32)map_errno(errno);
            total += (u32)n;
        }
    }
    mem_write_u32(nwritten_ptr, total);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_fd_seek(struct w2c_wasi__snapshot__preview1* w,
                                         u32 fd, u64 offset, u32 whence, u32 newoffset_ptr) {
    (void)w;
    if (fd >= MAX_VFS_FDS || !g_fds[fd].used || g_fds[fd].host_fd < 0) return 8;
    int hw = (whence == 0) ? SEEK_SET : (whence == 1 ? SEEK_CUR : SEEK_END);
    off_t res = lseek(g_fds[fd].host_fd, (off_t)(int64_t)offset, hw);
    if (res < 0) return (u32)map_errno(errno);
    mem_write_u64(newoffset_ptr, (u64)res);
    return 0;
}

u32 w2c_wasi__snapshot__preview1_random_get(struct w2c_wasi__snapshot__preview1* w,
                                            u32 buf, u32 buf_len) {
    (void)w;
    static uint32_t seed = 0x12345678u;
    for (u32 i = 0; i < buf_len; i++) {
        seed = seed * 1664525u + 1013904223u;
        mem_base()[buf + i] = (uint8_t)(seed >> 24);
    }
    return 0;
}

/* ---------------- Emscripten __syscall_* ---------------- */

u32 w2c_env_0x5F_syscall_openat(struct w2c_env* env, u32 dirfd, u32 path_ptr, u32 flags, u32 varargs) {
    (void)env;
    const char* raw_path = mem_cstr(path_ptr);
    char vpath[512], hpath[512];
    normalize_vpath((int32_t)dirfd, raw_path, vpath, sizeof(vpath));
    vpath_to_host(vpath, hpath, sizeof(hpath));

    int fd = alloc_fd();
    if (fd < 0) return (u32)-24;

    /* Translate Linux/Emscripten O_* flags to host flags */
    int acc = flags & 3;
    int hflags = (acc == 0) ? O_RDONLY : (acc == 1 ? O_WRONLY : O_RDWR);
    if (flags & 0100) hflags |= O_CREAT;
    if (flags & 0200) hflags |= O_EXCL;
    if (flags & 01000) hflags |= O_TRUNC;
    if (flags & 02000) hflags |= O_APPEND;

    mode_t mode = 0644;
    if ((hflags & O_CREAT) && varargs) {
        mode = (mode_t)mem_read_u32(varargs);
    }

    struct stat st;
    if (stat(hpath, &st) == 0 && S_ISDIR(st.st_mode)) {
        DIR* d = opendir(hpath);
        if (!d) return (u32)-map_errno(errno);
        g_fds[fd].used = true;
        g_fds[fd].is_dir = true;
        g_fds[fd].host_fd = -1;
        g_fds[fd].dir = d;
        g_fds[fd].dir_off = 0;
        snprintf(g_fds[fd].vpath, sizeof(g_fds[fd].vpath), "%s", vpath);
        snprintf(g_fds[fd].hpath, sizeof(g_fds[fd].hpath), "%s", hpath);
        return (u32)fd;
    }

    int hfd = open(hpath, hflags, mode);
    if (hfd < 0) {
        return (u32)-map_errno(errno);
    }
    g_fds[fd].used = true;
    g_fds[fd].is_dir = false;
    g_fds[fd].host_fd = hfd;
    g_fds[fd].dir = NULL;
    snprintf(g_fds[fd].vpath, sizeof(g_fds[fd].vpath), "%s", vpath);
    snprintf(g_fds[fd].hpath, sizeof(g_fds[fd].hpath), "%s", hpath);
    return (u32)fd;
}

u32 w2c_env_0x5F_syscall_stat64(struct w2c_env* env, u32 path_ptr, u32 buf) {
    (void)env;
    char vpath[512], hpath[512];
    normalize_vpath(EMSCRIPTEN_AT_FDCWD, mem_cstr(path_ptr), vpath, sizeof(vpath));
    vpath_to_host(vpath, hpath, sizeof(hpath));
    struct stat st;
    if (stat(hpath, &st) != 0) return (u32)-map_errno(errno);
    write_wasm_stat(buf, &st);
    return 0;
}

u32 w2c_env_0x5F_syscall_lstat64(struct w2c_env* env, u32 path_ptr, u32 buf) {
    return w2c_env_0x5F_syscall_stat64(env, path_ptr, buf);
}

u32 w2c_env_0x5F_syscall_fstat64(struct w2c_env* env, u32 fd, u32 buf) {
    (void)env;
    if (fd >= MAX_VFS_FDS || !g_fds[fd].used) return (u32)-8;
    struct stat st;
    if (g_fds[fd].host_fd >= 0) {
        if (fstat(g_fds[fd].host_fd, &st) != 0) return (u32)-map_errno(errno);
    } else {
        if (stat(g_fds[fd].hpath, &st) != 0) return (u32)-map_errno(errno);
    }
    write_wasm_stat(buf, &st);
    return 0;
}

u32 w2c_env_0x5F_syscall_newfstatat(struct w2c_env* env, u32 dirfd, u32 path_ptr, u32 buf, u32 flags) {
    (void)env; (void)flags;
    char vpath[512], hpath[512];
    normalize_vpath((int32_t)dirfd, mem_cstr(path_ptr), vpath, sizeof(vpath));
    vpath_to_host(vpath, hpath, sizeof(hpath));
    struct stat st;
    if (stat(hpath, &st) != 0) return (u32)-map_errno(errno);
    write_wasm_stat(buf, &st);
    return 0;
}

u32 w2c_env_0x5F_syscall_getdents64(struct w2c_env* env, u32 fd, u32 dirp, u32 count) {
    (void)env;
    if (fd < 3 || fd >= MAX_VFS_FDS || !g_fds[fd].used || !g_fds[fd].dir) return (u32)-8;
    const u32 struct_size = 280;
    u32 pos = 0;
    struct dirent* ent;
    while (pos + struct_size <= count && (ent = readdir(g_fds[fd].dir)) != NULL) {
        u64 id = (u64)(ent->d_ino ? ent->d_ino : (g_fds[fd].dir_off + 1));
        u8 dtype = 8;
        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", g_fds[fd].hpath, ent->d_name);
        struct stat st;
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) dtype = 4;
        g_fds[fd].dir_off++;
        mem_write_u64(dirp + pos + 0, id);
        mem_write_u64(dirp + pos + 8, (u64)(g_fds[fd].dir_off * struct_size));
        mem_write_u16(dirp + pos + 16, (u16)struct_size);
        mem_write_u8(dirp + pos + 18, dtype);
        mem_write_str(dirp + pos + 19, ent->d_name, 256);
        pos += struct_size;
    }
    return pos;
}

u32 w2c_env_0x5F_syscall_getcwd(struct w2c_env* env, u32 buf, u32 size) {
    (void)env;
    size_t len = strlen(g_cwd) + 1;
    if (size < len) return (u32)-68;
    memcpy(mem_base() + buf, g_cwd, len);
    return (u32)len;
}

u32 w2c_env_0x5F_syscall_mkdirat(struct w2c_env* env, u32 dirfd, u32 path_ptr, u32 mode) {
    (void)env; (void)mode;
    char vpath[512], hpath[512];
    normalize_vpath((int32_t)dirfd, mem_cstr(path_ptr), vpath, sizeof(vpath));
    vpath_to_host(vpath, hpath, sizeof(hpath));
    if (mkdir(hpath, 0755) != 0) return (u32)-map_errno(errno);
    return 0;
}

u32 w2c_env_0x5F_syscall_unlinkat(struct w2c_env* env, u32 dirfd, u32 path_ptr, u32 flags) {
    (void)env;
    char vpath[512], hpath[512];
    normalize_vpath((int32_t)dirfd, mem_cstr(path_ptr), vpath, sizeof(vpath));
    vpath_to_host(vpath, hpath, sizeof(hpath));
    int rc = (flags & 512) ? rmdir(hpath) : unlink(hpath);
    if (rc != 0) return (u32)-map_errno(errno);
    return 0;
}

u32 w2c_env_0x5F_syscall_rmdir(struct w2c_env* env, u32 path_ptr) {
    return w2c_env_0x5F_syscall_unlinkat(env, EMSCRIPTEN_AT_FDCWD, path_ptr, 512);
}

u32 w2c_env_0x5F_syscall_renameat(struct w2c_env* env, u32 olddirfd, u32 oldpath_ptr,
                                   u32 newdirfd, u32 newpath_ptr) {
    (void)env;
    char ov[512], oh[512], nv[512], nh[512];
    normalize_vpath((int32_t)olddirfd, mem_cstr(oldpath_ptr), ov, sizeof(ov));
    normalize_vpath((int32_t)newdirfd, mem_cstr(newpath_ptr), nv, sizeof(nv));
    vpath_to_host(ov, oh, sizeof(oh));
    vpath_to_host(nv, nh, sizeof(nh));
    if (rename(oh, nh) != 0) return (u32)-map_errno(errno);
    return 0;
}

u32 w2c_env_0x5F_syscall_fcntl64(struct w2c_env* env, u32 fd, u32 cmd, u32 varargs) {
    (void)env; (void)fd; (void)cmd; (void)varargs;
    return 0;
}

u32 w2c_env_0x5F_syscall_ioctl(struct w2c_env* env, u32 fd, u32 op, u32 varargs) {
    (void)env; (void)fd; (void)op; (void)varargs;
    return (u32)-59; /* ENOTTY */
}

u32 w2c_env_0x5F_syscall_fdatasync(struct w2c_env* env, u32 fd) {
    (void)env;
    if (fd < 3 || fd >= MAX_VFS_FDS || !g_fds[fd].used || g_fds[fd].host_fd < 0) return 0;
    fsync(g_fds[fd].host_fd);
    return 0;
}

u32 w2c_env_0x5F_syscall_ftruncate64(struct w2c_env* env, u32 fd, u64 length) {
    (void)env;
    if (fd < 3 || fd >= MAX_VFS_FDS || !g_fds[fd].used || g_fds[fd].host_fd < 0) return (u32)-8;
    if (ftruncate(g_fds[fd].host_fd, (off_t)length) != 0) return (u32)-map_errno(errno);
    return 0;
}

u32 w2c_env_0x5F_syscall_chmod(struct w2c_env* env, u32 path_ptr, u32 mode) {
    (void)env; (void)path_ptr; (void)mode;
    return 0;
}

u32 w2c_env_0x5F_syscall_fchmod(struct w2c_env* env, u32 fd, u32 mode) {
    (void)env; (void)fd; (void)mode;
    return 0;
}
