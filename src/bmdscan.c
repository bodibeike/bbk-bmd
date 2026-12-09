/*
 * bmdscan - 用 libijkffmpeg 的 av_probe_input_format3 暴力搜索
 *           在「偏移 + 字节变换」空间里找能让 ffmpeg 认出格式的组合
 *
 * 用法: bmdscan <libijkffmpeg.so> <file>
 *
 * 思路：正统解出来是 `28 00 00 00 45 66 69 66 ...`，ffmpeg 认不出。
 * 那就假设对方在容器上做了手脚，用他自己的探测器暴力试：
 *   - 跳过前 N 字节（0..SCAN_MAX）
 *   - 4 字节字内逆序（小端存大端值，`00 00 00 28` -> `28 00 00 00`）
 *   - 2 字节字内逆序
 *   - 整段逆序
 *   - 每 0x220 块内 4 字节逆序
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

typedef struct AVProbeData {
    const char *filename;
    unsigned char *buf;
    int buf_size;
    const char *mime_type;
} AVProbeData;
typedef void *(*fn_probe3)(AVProbeData *, int, int *);

#define PROBE_LEN   (256 * 1024)
#define SCAN_MAX    65536

static unsigned char raw[1 << 22];
static unsigned char tmp[PROBE_LEN];

int main(int argc, char **argv) {
    void *H, *fmt;
    fn_probe3 p3;
    FILE *f;
    size_t n;
    int score, best_score = 0, hits = 0;

    if (argc < 3) { fprintf(stderr, "usage: %s <libijkffmpeg.so> <file>\n", argv[0]); return 1; }

    H = dlopen(argv[1], RTLD_NOW);
    if (!H) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    p3 = (fn_probe3)dlsym(H, "av_probe_input_format3");
    if (!p3) { fprintf(stderr, "no probe3\n"); return 3; }

    f = fopen(argv[2], "rb");
    if (!f) { perror("open"); return 4; }
    n = fread(raw, 1, sizeof raw, f);
    fclose(f);
    fprintf(stderr, "loaded %zu bytes\n\n", n);

#define TRY(off, bufptr, len, tag) do {                       \
        AVProbeData pd;                                        \
        pd.filename = argv[2];                                 \
        pd.buf = (unsigned char *)(bufptr);                    \
        pd.buf_size = (int)(len);                              \
        pd.mime_type = NULL;                                   \
        score = 0;                                             \
        fmt = p3(&pd, 1, &score);                              \
        if (fmt) {                                             \
            const char *nm = *(const char **)fmt;              \
            printf("HIT %-28s off=%-6d len=%-7d fmt=%-12s score=%d\n", \
                   tag, (int)(off), (int)(len), nm ? nm : "?", score); \
            hits++;                                            \
            if (score > best_score) best_score = score;        \
        }                                                      \
    } while (0)

    /* 1) 原始偏移扫描 */
    for (size_t off = 0; off < SCAN_MAX && off + 2048 < n; off++) {
        size_t len = n - off; if (len > PROBE_LEN) len = PROBE_LEN;
        TRY(off, raw + off, len, "raw");
    }
    fprintf(stderr, "phase1 (raw offsets) done\n");

    /* 2) 4 字节字内逆序 */
    for (size_t off = 0; off < 4096 && off + 2048 < n; off++) {
        size_t len = n - off; if (len > PROBE_LEN) len = PROBE_LEN;
        len &= ~3UL;
        memcpy(tmp, raw + off, len);
        for (size_t i = 0; i + 4 <= len; i += 4) {
            unsigned char a = tmp[i], b = tmp[i+1];
            tmp[i] = tmp[i+3]; tmp[i+1] = tmp[i+2]; tmp[i+2] = b; tmp[i+3] = a;
        }
        TRY(off, tmp, len, "rev4");
    }
    fprintf(stderr, "phase2 (rev4) done\n");

    /* 3) 2 字节字内逆序 */
    for (size_t off = 0; off < 4096 && off + 2048 < n; off++) {
        size_t len = n - off; if (len > PROBE_LEN) len = PROBE_LEN;
        len &= ~1UL;
        memcpy(tmp, raw + off, len);
        for (size_t i = 0; i + 2 <= len; i += 2) {
            unsigned char a = tmp[i]; tmp[i] = tmp[i+1]; tmp[i+1] = a;
        }
        TRY(off, tmp, len, "rev2");
    }
    fprintf(stderr, "phase3 (rev2) done\n");

    /* 4) 整段逆序（常见混淆） */
    for (size_t off = 0; off < 4096 && off + 2048 < n; off++) {
        size_t len = n - off; if (len > PROBE_LEN) len = PROBE_LEN;
        memcpy(tmp, raw + off, len);
        for (size_t i = 0, j = len - 1; i < j; i++, j--) {
            unsigned char c = tmp[i]; tmp[i] = tmp[j]; tmp[j] = c;
        }
        TRY(off, tmp, len, "revFull");
    }
    fprintf(stderr, "phase4 (revFull) done\n");

    /* 5) 每 0x220 块内 4 字节逆序（分块封装） */
    for (size_t off = 0; off < 1024 && off + 2048 < n; off++) {
        size_t len = n - off; if (len > PROBE_LEN) len = PROBE_LEN;
        memcpy(tmp, raw + off, len);
        for (size_t blk = 0; blk + 4 <= len; blk += 0x220) {
            size_t end = blk + 0x220; if (end > len) end = len;
            for (size_t i = blk; i + 4 <= end; i += 4) {
                unsigned char a = tmp[i], b = tmp[i+1];
                tmp[i] = tmp[i+3]; tmp[i+1] = tmp[i+2]; tmp[i+2] = b; tmp[i+3] = a;
            }
        }
        TRY(off, tmp, len, "rev4/0x220");
    }
    fprintf(stderr, "phase5 done\n");

    printf("\n==== hits=%d best_score=%d ====\n", hits, best_score);
    return hits ? 0 : 5;
}
