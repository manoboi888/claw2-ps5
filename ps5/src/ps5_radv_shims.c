/*
 * Runtime shims required by RADV (PS5_Mesa) inside a PS5 native folder title.
 * Modeled on parallax-browser/spikes/15-radv-only/src/radv_title.c.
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

FILE* open_memstream(char** bufp, size_t* sizep) {
    if (bufp) *bufp = NULL;
    if (sizep) *sizep = 0;
    errno = ENOSYS;
    return NULL;
}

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

ssize_t readlink(const char* path, char* buf, size_t size) {
    (void)path; (void)buf; (void)size;
    errno = EINVAL;
    return -1;
}

typedef struct dl_info Dl_info;
void* dlopen(const char* path, int mode) { (void)path; (void)mode; return NULL; }
void* dlsym(void* handle, const char* name) { (void)handle; (void)name; return NULL; }
int dlclose(void* handle) { (void)handle; return 0; }
int dladdr(const void* addr, Dl_info* info) { (void)addr; (void)info; return 0; }

/* BSD qsort_r used by Mesa util_qsort_r (shell sort, O(1) stack). */
static void swap_bytes(uint8_t* a, uint8_t* b, size_t sz) {
    for (size_t i = 0; i < sz; i++) {
        uint8_t t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

void qsort_r(void* base, size_t nmemb, size_t size, void* thunk,
             int (*compar)(void*, const void*, const void*)) {
    if (!base || nmemb < 2 || size == 0 || !compar) return;
    uint8_t* arr = (uint8_t*)base;
    for (size_t gap = nmemb / 2; gap > 0; gap /= 2) {
        for (size_t i = gap; i < nmemb; i++) {
            for (size_t j = i; j >= gap; j -= gap) {
                uint8_t* a = arr + (j - gap) * size;
                uint8_t* b = arr + j * size;
                if (compar(thunk, a, b) <= 0) break;
                swap_bytes(a, b, size);
            }
        }
    }
}

/* Unused debug / logging / drirc stubs */
FILE* popen(const char* cmd, const char* type) { (void)cmd; (void)type; errno = ENOSYS; return NULL; }
int pclose(FILE* stream) { (void)stream; return -1; }
int getpwuid_r(uid_t uid, void* pwd, char* buf, size_t buflen, void** result) {
    (void)uid; (void)pwd; (void)buf; (void)buflen;
    if (result) *result = NULL;
    return ENOENT;
}
int mkstemps(char* templ, int suffixlen) { (void)templ; (void)suffixlen; errno = ENOSYS; return -1; }
void openlog(const char* ident, int option, int facility) { (void)ident; (void)option; (void)facility; }
int __xuname(int namesize, void* namebuf) {
    if (namebuf && namesize > 0) memset(namebuf, 0, (size_t)namesize * 5);
    return 0;
}
int regcomp(void* preg, const char* regex, int cflags) { (void)preg; (void)regex; (void)cflags; return 1; }
int regexec(const void* preg, const char* str, size_t nmatch, void* pmatch, int eflags) {
    (void)preg; (void)str; (void)nmatch; (void)pmatch; (void)eflags;
    return 1;
}
void regfree(void* preg) { (void)preg; }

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
