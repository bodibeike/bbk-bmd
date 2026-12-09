/*
 * ffprobe2 - 用 libijkffmpeg.so 自带的 av_probe_input_format3 判断格式
 *
 * 用法: ffprobe2 <libijkffmpeg.so 路径> <待测文件>
 *
 * 输出 FILE 的探测结果与 score，用来回答：
 *   解密出来的 `28 00 00 00 45 66 69 66 ...` 到底是什么容器。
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
typedef void *(*fn_probe2)(AVProbeData *, int);
typedef void *(*fn_probe1)(AVProbeData *);

int main(int argc, char **argv) {
    static unsigned char buf[1 << 21];
    FILE *f;
    size_t n;
    AVProbeData pd;
    int score = 0;
    void *H, *fmt;
    fn_probe3 p3;
    fn_probe2 p2;
    fn_probe1 p1;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <libijkffmpeg.so> <file>\n", argv[0]);
        return 1;
    }
    H = dlopen(argv[1], RTLD_NOW);
    if (!H) { fprintf(stderr, "dlopen failed: %s\n", dlerror()); return 2; }

    p3 = (fn_probe3)dlsym(H, "av_probe_input_format3");
    p2 = (fn_probe2)dlsym(H, "av_probe_input_format2");
    p1 = (fn_probe1)dlsym(H, "av_probe_input_format");
    fprintf(stderr, "sym: probe3=%p probe2=%p probe1=%p\n",
            (void *)p3, (void *)p2, (void *)p1);

    f = fopen(argv[2], "rb");
    if (!f) { perror("open"); return 3; }
    n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    fprintf(stderr, "read %zu bytes, head:", n);
    for (int i = 0; i < 16 && (size_t)i < n; i++) fprintf(stderr, " %02x", buf[i]);
    fprintf(stderr, "\n");

    pd.filename = argv[2];
    pd.buf = buf;
    pd.buf_size = (int)n;
    pd.mime_type = NULL;

    if (p3) {
        fmt = p3(&pd, 1, &score);
        if (fmt) {
            const char *name = *(const char **)fmt;
            fprintf(stderr, ">>> probe3 FORMAT = %s  (score %d)\n", name ? name : "?", score);
            return 0;
        }
    }
    if (p2) {
        fmt = p2(&pd, 1);
        if (fmt) {
            fprintf(stderr, ">>> probe2 FORMAT = %s\n", *(const char **)fmt);
            return 0;
        }
    }
    if (p1) {
        fmt = p1(&pd);
        if (fmt) {
            fprintf(stderr, ">>> probe1 FORMAT = %s\n", *(const char **)fmt);
            return 0;
        }
    }
    fprintf(stderr, ">>> no format detected (score %d)\n", score);
    return 4;
}
