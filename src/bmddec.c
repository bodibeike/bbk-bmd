/*
 * bmddec - EEBBKBMD 解密器
 * 调用系统库 libbbk_decryptblmbmd.so（仅依赖 libc/libdl/libc++/libm，无设备校验）
 *
 * 用法: bmddec <in.bmd> <out.bin>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#define LIB_PATH "/system/lib64/libbbk_decryptblmbmd.so"

typedef int  (*fn_parse)(FILE *, void *, void *);
typedef long (*fn_datalen)(void *);
typedef int  (*fn_read)(void *, void *, int, void *);
typedef long (*fn_tell)(void *);
typedef int  (*fn_seek)(void *, long, int);

typedef struct { unsigned char raw[0x400]; } Ctx;

/* 仿 FILE 的 IO 结构（布局来自反汇编: +0 read, +8 seek/填充） */
typedef struct Io Io;
struct Io {
    int  (*read)(void *buf, int size, int n, Io *self);
    int  (*seek)(Io *self, void *ptr);
    FILE *fp;
    long  pos;
};

static int io_read(void *buf, int size, int n, Io *self) {
    size_t want = (size_t)size * (size_t)n;
    size_t got = fread(buf, 1, want, self->fp);
    self->pos += (long)got;
    return (int)got;
}
static int io_seek(Io *self, void *ptr) {
    /* 语义未知：先当作“把文件指针移到 ptr 相对位置”处理 */
    (void)ptr;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s in.bmd out.bin\n", argv[0]); return 1; }

    void *H = dlopen(LIB_PATH, RTLD_NOW);
    if (!H) H = dlopen("libbbk_decryptblmbmd.so", RTLD_NOW);
    if (!H) { fprintf(stderr, "dlopen fail: %s\n", dlerror()); return 2; }

    fn_parse   p_parse = (fn_parse)  dlsym(H, "BMD_ParseMp3EncryInfo");
    fn_datalen p_len   = (fn_datalen)dlsym(H, "BMD_GetMp3DataLen");
    fn_read    p_read  = (fn_read)   dlsym(H, "BMD_fReadMp3Data");
    fn_tell    p_tell  = (fn_tell)   dlsym(H, "BMD_fTellMp3File");
    fn_seek    p_seek  = (fn_seek)   dlsym(H, "BMD_fSeekMp3File");

    printf("symbols: parse=%p len=%p read=%p tell=%p seek=%p\n",
           (void*)p_parse,(void*)p_len,(void*)p_read,(void*)p_tell,(void*)p_seek);
    if (!p_parse || !p_len || !p_read) { fprintf(stderr,"missing symbols\n"); return 3; }

    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror("open in"); return 4; }

    Ctx ctx; memset(&ctx,0,sizeof ctx);
    unsigned char hdr[0x400]; memset(hdr,0,sizeof hdr);

    int r = p_parse(fp, hdr, &ctx);
    printf("parse -> %d\n", r);
    printf("hdr: %02x%02x%02x%02x %02x%02x%02x%02x\n",
           hdr[0],hdr[1],hdr[2],hdr[3],hdr[4],hdr[5],hdr[6],hdr[7]);
    if (p_tell) printf("tell -> %ld\n", p_tell(&ctx));

    long len = p_len(&ctx);
    printf("datalen -> %ld\n", len);
    if (len <= 0) { fclose(fp); return 5; }

    FILE *out = fopen(argv[2], "wb");
    if (!out) { perror("open out"); fclose(fp); return 6; }

    /* 方式 A: 传自定义 IO 结构 */
    Io io; memset(&io,0,sizeof io);
    io.read = io_read; io.seek = io_seek; io.fp = fp;

    unsigned char buf[65536];
    long done = 0;
    while (done < len) {
        int want = (int)((len-done) > (long)sizeof buf ? sizeof buf : (len-done));
        int n = p_read(&ctx, &io, want, NULL);
        if (n <= 0) { fprintf(stderr,"read stop at %ld (n=%d)\n", done, n); break; }
        fwrite(buf,1,n,out);
        done += n;
    }
    printf("wrote %ld / %ld\n", done, len);
    fclose(out); fclose(fp);
    return done==len?0:7;
}
