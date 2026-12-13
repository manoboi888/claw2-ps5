/*
 * Runtime shims required by RADV (PS5_Mesa) inside a PS5 native folder title
 * that are not provided by libps5platform.a.
 */
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* Zen 2 AVX2 CPU feature bit for addrlib swizzler (__builtin_cpu_supports("avx2")). */
struct {
    unsigned vendor, type, subtype, features[1];
} __cpu_model = { 2 /* VENDOR_AMD */, 0, 0, { 1u << 10 } };
unsigned __cpu_features2[3];

int posix_fallocate(int fd, off_t offset, off_t len) {
    (void)fd; (void)offset; (void)len;
    return ENOSYS;
}

int fstatat(int fd, const char* path, struct stat* st, int flag) {
    if (fd != AT_FDCWD && !(path && path[0] == '/')) {
        errno = ENOSYS;
        return -1;
    }
    return (flag & AT_SYMLINK_NOFOLLOW) ? lstat(path, st) : stat(path, st);
}

void* dlopen(const char* path, int mode) { (void)path; (void)mode; return NULL; }
void* dlsym(void* handle, const char* name) { (void)handle; (void)name; return NULL; }
int dlclose(void* handle) { (void)handle; return 0; }

int getpwuid_r(uid_t uid, void* pwd, char* buf, size_t buflen, void** result) {
    (void)uid; (void)pwd; (void)buf; (void)buflen;
    if (result) *result = NULL;
    return ENOENT;
}

/* libelf stubs (only referenced by ac_rtld shader-dump/debugger paths) */
unsigned elf_version(unsigned v) { (void)v; return 0; }
void* elf_memory(char* image, size_t sz) { (void)image; (void)sz; return NULL; }
void* elf64_getehdr(void* elf) { (void)elf; return NULL; }
int elf_getshdrstrndx(void* elf, size_t* dst) { (void)elf; (void)dst; return -1; }
int elf_getshdrnum(void* elf, size_t* dst) { (void)elf; (void)dst; return -1; }
void* elf_nextscn(void* elf, void* scn) { (void)elf; (void)scn; return NULL; }
void* elf64_getshdr(void* scn) { (void)scn; return NULL; }
size_t elf_ndxscn(void* scn) { (void)scn; return 0; }
char* elf_strptr(void* elf, size_t index, size_t offset) { (void)elf; (void)index; (void)offset; return NULL; }
int elf_end(void* elf) { (void)elf; return 0; }
int elf_errno(void) { return 0; }
const char* elf_errmsg(int err) { (void)err; return "no libelf"; }
void* elf_getscn(void* elf, size_t index) { (void)elf; (void)index; return NULL; }
void* elf_getdata(void* scn, void* data) { (void)scn; (void)data; return NULL; }
