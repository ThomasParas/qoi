// The comparison side of milestone D: the same jobs as the Rattle tool, done by the reference C
// implementation `qoi.h` (https://github.com/phoboslab/qoi, MIT licence), which isn't in this
// repository. Build it with
//
//     cc -O3 -I ../qoi-upstream -o compare tools/compare.c
//
// and use it as
//
//     compare decode IN.qoi OUT.pam    decode with qoi.h; the PAM has the file's own channel count
//     compare time IN.qoi              best of 10: qoi.h decoding to RGBA, and encoding that again

#define QOI_IMPLEMENTATION
#include "qoi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static unsigned char *slurp(const char *path, int *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *data = malloc(n > 0 ? n : 1);
    if (!data || fread(data, 1, n, f) != (size_t)n) {
        fclose(f);
        free(data);
        return NULL;
    }
    fclose(f);
    *size = (int)n;
    return data;
}

static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int decode(const char *in, const char *out) {
    qoi_desc d;
    unsigned char *px = qoi_read(in, &d, 0);
    if (!px) {
        fprintf(stderr, "compare: qoi.h rejects %s\n", in);
        return 1;
    }
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    fprintf(f, "P7\nWIDTH %u\nHEIGHT %u\nDEPTH %u\nMAXVAL 255\nTUPLTYPE %s\nENDHDR\n", d.width, d.height,
            (unsigned)d.channels, d.channels == 3 ? "RGB" : "RGB_ALPHA");
    fwrite(px, 1, (size_t)d.width * d.height * d.channels, f);
    fclose(f);
    free(px);
    return 0;
}

static int timing(const char *in) {
    int size;
    unsigned char *file = slurp(in, &size);
    if (!file) return 1;
    long long best_decode = -1, best_encode = -1;
    int same_bytes = 0;
    for (int k = 0; k < 10; k++) {
        qoi_desc d;
        long long t = now_ns();
        unsigned char *px = qoi_decode(file, size, &d, 4);
        long long n = now_ns() - t;
        if (!px) return 1;
        if (best_decode < 0 || n < best_decode) best_decode = n;
        // Encode RGBA pixels, as the Rattle encoder does, but keep the file's channel count in the header.
        qoi_desc e = d;
        unsigned char *rgba = px;
        unsigned char *packed = NULL;
        if (d.channels == 3) {
            size_t count = (size_t)d.width * d.height;
            packed = malloc(count * 3);
            for (size_t i = 0; i < count; i++) memcpy(packed + 3 * i, px + 4 * i, 3);
            rgba = packed;
        }
        int len;
        t = now_ns();
        unsigned char *again = qoi_encode(rgba, &e, &len);
        n = now_ns() - t;
        if (!again) return 1;
        if (best_encode < 0 || n < best_encode) best_encode = n;
        same_bytes = len == size && memcmp(again, file, size) == 0;
        free(again);
        free(packed);
        free(px);
    }
    printf("%s %lld %lld %s\n", in, best_decode, best_encode, same_bytes ? "same-bytes" : "other-bytes");
    free(file);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && strcmp(argv[1], "decode") == 0) return decode(argv[2], argv[3]);
    if (argc == 3 && strcmp(argv[1], "time") == 0) return timing(argv[2]);
    fprintf(stderr, "usage: compare decode IN.qoi OUT.pam | compare time IN.qoi\n");
    return 2;
}
