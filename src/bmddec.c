/*
 * bmddec - EEBBKBMD 解密器
 *
 * 直接调用系统库 libbbk_decryptblmbmd.so 解密。
 * 库只依赖 libc/libdl/libc++/libm，无设备校验，可移植到任何 arm64 Android。
 *
 * 用法: bmddec <input.bmd> <output.mp4>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#define LIB_PATH "/system/lib64/libbbk_decryptblmbmd.so"

typedef int   (*fn_parse)(FILE *, void *, void *);
typedef long  (*fn_datalen)(void *);
typedef int   (*fn_read)(void *, void *, int, void *);
typedef int   (*fn_seek)(void *, long, int);
typedef long  (*fn_tell)(void *);
typedef int   (*fn_getlrc)(void *, void *);

/* ctx 布局（从反汇编推断，0xa0 字节以上） */
typedef struct { unsigned char raw[0x200]; } Ctx;

static void *H;
static fn_parse    p_parse;
static fn_datalen  p_len;
static fn_read     p_read;
static fn_seek     p_seek;
static fn_tell     p_tell;

static int load_lib(void) {
    H = dlopen(LIB_PATH, RTLD_NOW);
    if (!H) {
        H = dlopen("libbbk_decryptblmbmd.so", RTLD_NOW);
    }
    if (!H) { fprintf(stderr, "dlopen fail: %s\n", dlerror()); return 0; }
    p_parse = (fn_parse)   dlsym(H, "BMD_ParseMp3EncryInfo");
    p_len   = (fn_datalen) dlsym(H, "BMD_GetMp3DataLen");
    p_read  = (fn_read)    dlsym(H, "BMD_fReadMp3Data");
    p_seek  = (fn_seek)    dlsym(H, "BMD_fSeekMp3File");
    p_tell  = (fn_tell)    dlsym(H, "BMD_fTellMp3File");
    printf("parse=%p len=%p read=%p seek=%p tell=%p\n",
           (void*)p_parse, (void*)p_len, (void*)p_read, (void*)p_seek, (void*)p_tell);
    return p_parse && p_len && p_read;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s in.bmd out.mp4\n", argv[0]); return 1; }
    if (!load_lib()) return 2;

    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror("open input"); return 3; }

    Ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    unsigned char hdr[0x400];
    memset(hdr, 0, sizeof hdr);

    int r = p_parse(fp, hdr, &ctx);
    printf("parse returned %d\n", r);
    printf("hdr magic: %02x %02x %02x %02x %02x %02x %02x %02x\n",
           hdr[0],hdr[1],hdr[2],hdr[3],hdr[4],hdr[5],hdr[6],hdr[7]);

    long len = p_len(&ctx);
    printf("data len = %ld\n", len);
    if (len <= 0) { fclose(fp); return 4; }

    FILE *out = fopen(argv[2], "wb");
    if (!out) { perror("open output"); fclose(fp); return 5; }

    unsigned char buf[65536];
    long done = 0;
    /* 注意: 第三、四参数的确切含义仍在确认中，先按 (ctx, buf, len, NULL) 试 */
    while (done < len) {
        int want = (int)((len - done) > (long)sizeof buf ? sizeof buf : (len - done));
        int n = p_read(&ctx, buf, want, NULL);
        if (n <= 0) { fprintf(stderr, "read stopped at %ld (n=%d)\n", done, n); break; }
        fwrite(buf, 1, n, out);
        done += n;
    }
    printf("wrote %ld bytes\n", done);
    fclose(out); fclose(fp);
    return done == len ? 0 : 6;
}
