/*
 * bmddec - EEBBKBMD / BBKBMD 解密器
 * 直接调用 /system/lib64/libbbk_decryptblmbmd.so
 *
 * 真实 API（反汇编确认）：
 *   int  BMD_ParseMp3EncryInfo(FILE *fp, void *hdr, void *ctx);
 *   long BMD_GetMp3DataLen(void *ctx);
 *   int  BMD_fReadMp3Data(void *ctx, FILE *fp, void *buf, int n);
 *   long BMD_fTellMp3File(void *ctx);
 *   long BMD_fSeekMp3File(void *ctx, FILE *fp, long off, int whence);
 *
 * ctx 布局：
 *   0x00 seed[4]   0x04 标题(就地异或, 当密钥源)  0x24 key[32]
 *   0x44 run_len   0x45 pos     0x48 bs     0x50 dat_len
 *   0x58 lrc_len   0x60 end    0x68 data_off(0x220)
 *   0x70 xor_idx   0x78 run_idx
 *   0x80 filepos   0x88 base     0x98 use_io_flag
 *
 * 用法: bmddec <in.bmd> <out.bin>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <stdint.h>

#define CTX_SIZE 0x200
#define DATA_OFF 0x220

typedef int  (*fn_parse)(FILE *, void *, void *);
typedef long (*fn_len)(void *);
typedef int  (*fn_read)(void *, FILE *, void *, int);
typedef long (*fn_tell)(void *);

static void *ctx_new(void) {
    void *p = calloc(1, CTX_SIZE);
    return p;
}
static unsigned long long C64(void *c, int off) {
    unsigned long long v;
    memcpy(&v, (char *)c + off, 8);
    return v;
}
static void S64(void *c, int off, unsigned long long v) {
    memcpy((char *)c + off, &v, 8);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s in.bmd out.bin\n", argv[0]); return 1; }
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    void *H = dlopen("/system/lib64/libbbk_decryptblmbmd.so", RTLD_NOW);
    if (!H) H = dlopen("libbbk_decryptblmbmd.so", RTLD_NOW);
    if (!H) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    fprintf(stderr, "[1] dlopen ok\n");

    fn_parse p_parse = (fn_parse)dlsym(H, "BMD_ParseMp3EncryInfo");
    fn_len   p_len   = (fn_len)  dlsym(H, "BMD_GetMp3DataLen");
    fn_read  p_read  = (fn_read) dlsym(H, "BMD_fReadMp3Data");
    fn_tell  p_tell  = (fn_tell) dlsym(H, "BMD_fTellMp3File");
    if (!p_parse || !p_len || !p_read) { fprintf(stderr, "missing symbols\n"); return 3; }
    fprintf(stderr, "[2] symbols ok parse=%p len=%p read=%p tell=%p\n",
            (void *)p_parse, (void *)p_len, (void *)p_read, (void *)p_tell);

    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror("open in"); return 4; }

    void *ctx = ctx_new();
    unsigned char *hdr = calloc(1, 0x400);

    Dl_info di; memset(&di, 0, sizeof di);
    if (dladdr((void *)p_parse, &di) && di.dli_fbase)
        fprintf(stderr, "[2b] lib base=%p  parse off=0x%lx len off=0x%lx read off=0x%lx\n",
                di.dli_fbase, (unsigned long)((char *)p_parse - (char *)di.dli_fbase),
                (unsigned long)((char *)p_len - (char *)di.dli_fbase),
                (unsigned long)((char *)p_read - (char *)di.dli_fbase));

    int r = p_parse(fp, hdr, ctx);
    fprintf(stderr, "[3] parse -> %d  hdr16=%02x%02x%02x%02x hdr20=%02x%02x%02x%02x title=%.32s\n",
            r, hdr[16], hdr[17], hdr[18], hdr[19], hdr[20], hdr[21], hdr[22], hdr[23],
            (char *)hdr + 0x18);
    fprintf(stderr, "    ctx: seed=%02x%02x%02x%02x key0=%02x%02x%02x%02x runlen=%d pos=%d\n",
            *(unsigned char *)((char *)ctx + 0), *(unsigned char *)((char *)ctx + 1),
            *(unsigned char *)((char *)ctx + 2), *(unsigned char *)((char *)ctx + 3),
            *(unsigned char *)((char *)ctx + 0x24), *(unsigned char *)((char *)ctx + 0x25),
            *(unsigned char *)((char *)ctx + 0x26), *(unsigned char *)((char *)ctx + 0x27),
            *(unsigned char *)((char *)ctx + 0x44), *(unsigned char *)((char *)ctx + 0x45));
    if (r == 0) { fprintf(stderr, "parse returned 0 (unexpected) -- continue anyway\n"); }

    fprintf(stderr, "    dat_len=%llu lrc_len=%llu end=%llu dataoff=%llu pos=%llu\n",
            C64(ctx, 0x50), C64(ctx, 0x58), C64(ctx, 0x60), C64(ctx, 0x68), C64(ctx, 0x80));

    /* parse 末尾的 fSeek 会把 filepos 设成 end(=dat_len+0x220)，
       dat_len 为 0 时正好等于 0x220；统一强制回数据起点。 */
    S64(ctx, 0x80, DATA_OFF);
    if (p_tell) fprintf(stderr, "[4] tell=%ld\n", p_tell(ctx));

    long len = p_len(ctx);
    fprintf(stderr, "[5] datalen=%ld\n", len);

    FILE *out = fopen(argv[2], "wb");
    if (!out) { perror("open out"); return 6; }

    unsigned char *buf = malloc(1 << 16);
    long done = 0;
    int firstcall = 1;
    while (len <= 0 || done < len) {
        int want = (int)((1 << 16));
        int n = p_read(ctx, fp, buf, want);
        if (firstcall) {
            fprintf(stderr, "[6] first read n=%d head:", n);
            for (int i = 0; i < (n < 16 ? n : 16); i++) fprintf(stderr, " %02x", buf[i]);
            fprintf(stderr, "\n");
            firstcall = 0;
        }
        if (n <= 0) { fprintf(stderr, "[7] read stop at %ld (n=%d)\n", done, n); break; }
        fwrite(buf, 1, n, out);
        done += n;
        if (len > 0 && done >= len) break;
        if (len <= 0 && n < want) break;   /* 长度未知: 读到短读为止 */
    }
    fprintf(stderr, "[8] wrote %ld\n", done);
    fclose(out); fclose(fp);
    return 0;
}
