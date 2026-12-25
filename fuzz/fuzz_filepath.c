#include <filepath.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check_terminated(const char* buf, size_t cap) {
    if (cap == 0) return;
    for (size_t i = 0; i < cap; i++) {
        if (buf[i] == '\0') return;
    }
    abort();
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 1024) return 0;

    size_t plen = size;
    char* path = (char*)malloc(plen + 1);
    if (!path) return 0;
    for (size_t i = 0; i < plen; i++) path[i] = data[i] ? (char)data[i] : 'x';
    path[plen] = '\0';

    static const size_t caps[] = {0, 1, 2, 4, 16, 64, 257, 2048};
    for (size_t ci = 0; ci < sizeof(caps) / sizeof(caps[0]); ci++) {
        size_t cap = caps[ci];
        char* buf = (char*)malloc(cap ? cap : 1);
        if (!buf) continue;

        memset(buf, 0x7f, cap ? cap : 1);
        filepath_basename(path, cap ? buf : NULL, cap);
        check_terminated(buf, cap);

        memset(buf, 0x7f, cap ? cap : 1);
        filepath_dirname(path, cap ? buf : NULL, cap);
        check_terminated(buf, cap);

        memset(buf, 0x7f, cap ? cap : 1);
        filepath_extension(path, cap ? buf : NULL, cap);
        check_terminated(buf, cap);

        memset(buf, 0x7f, cap ? cap : 1);
        filepath_nameonly(path, cap ? buf : NULL, cap);
        check_terminated(buf, cap);

        char* dir = (char*)malloc(cap ? cap : 1);
        if (dir) {
            memset(buf, 0x7f, cap ? cap : 1);
            memset(dir, 0x7f, cap ? cap : 1);
            filepath_split(path, cap ? dir : NULL, cap ? buf : NULL, cap, cap);
            check_terminated(buf, cap);
            check_terminated(dir, cap);
            free(dir);
        }
        free(buf);
    }

    size_t mid = plen / 2;
    char* p1 = (char*)malloc(mid + 1);
    char* p2 = (char*)malloc(plen - mid + 1);
    if (p1 && p2) {
        memcpy(p1, path, mid);
        p1[mid] = '\0';
        memcpy(p2, path + mid, plen - mid);
        p2[plen - mid] = '\0';

        char* joined = filepath_join(p1, p2);
        if (joined) {
            size_t jlen = strlen(joined);
            for (size_t cap = 0; cap <= jlen + 2; cap++) {
                char* small = (char*)malloc(cap ? cap : 1);
                if (!small) continue;
                memset(small, 0x7f, cap ? cap : 1);
                bool ok = filepath_join_buf(p1, p2, cap ? small : NULL, cap);
                if (cap > 0) check_terminated(small, cap);
                if (ok && strcmp(small, joined) != 0) abort();
                free(small);
            }
            free(joined);
        }
    }
    free(p1);
    free(p2);
    free(path);
    return 0;
}
