/*
 * bmdio - 按 libijkffmpeg 的真实调用方式驱动 BMD 解密库
 *
 * 依据 initBmdAVIOwithdef (libijkffmpeg.so @0x279870) 反汇编：
 *   1. blk = av_malloc(728);           // 连续块：hdr 在前，ctx 在后
 *      memset(blk,      0, 0x220);     //   hdr = 544 字节
 *      memset(blk+0x220,0, 0xa0);      //   ctx = 160 字节
 *   2. io = malloc(0x28); memcpy(io, default_io_table, 0x28);
 *      io[32] = userdata;
 *   3. ctx[0x98] = 1;                 // 走 IO 回调路径
 *   4. parse(x0=io, x1=hdr, x2=ctx)
 *   5. datalen = GetMp3DataLen(ctx)
 *   6. loop: n = fReadMp3Data(ctx, io, buf, size)
 *
 * io 结构（40 字节）：
 *   +0  read(buf, size, n, io) -> int
 *   +8  seek(io, offset, whence) -> int
 *   +16 .. +31 未知（默认表里是别的回调）
 *   +32 userdata
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#define HDR_SZ 0x220
#define CTX_SZ 0xA0

typedef struct Io Io;
struct Io {
    int   (*read)(void *buf, int size, int n, Io *self);
    int   (*seek)(Io *self, long off, int whence);
    void  (*pad1)(void);
    void  (*pad2)(void);
    void   *user;                 /* +32 */
};

typedef int  (*fn_parse)(Io *, void *, void *);
typedef long (*fn_len)(void *);
typedef int  (*fn_read)(void *, Io *, void *, int);

typedef struct {
    FILE *fp;
    long  base;      /* 文件里 BMD 头起始偏移 */
} IoData;

static int io_read(void *buf, int size, int n, Io *self) {
    IoData *d = (IoData *)self->user;
    size_t want = (size_t)size * (size_t)n;
    size_t got  = fread(buf, 1, want, d->fp);
    return (int)got;
}
static int io_seek(Io *self, long off, int whence) {
    IoData *d = (IoData *)self->user;
    return fseek(d->fp, off, whence);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s in.bmd out.bin\n", argv[0]); return 1; }
    setvbuf(stderr, NULL, _IONBF, 0);

    void *H = dlopen("/system/lib64/libbbk_decryptblmbmd.so", RTLD_NOW);
    if (!H) H = dlopen("libbbk_decryptblmbmd.so", RTLD_NOW);
    if (!H) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }

    fn_parse p_parse = (fn_parse)dlsym(H, "BMD_ParseMp3EncryInfo");
    fn_len   p_len   = (fn_len)  dlsym(H, "BMD_GetMp3DataLen");
    fn_read  p_read  = (fn_read) dlsym(H, "BMD_fReadMp3Data");
    if (!p_parse || !p_len || !p_read) { fprintf(stderr, "missing symbols\n"); return 3; }

    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror("open in"); return 4; }

    /* 连续块：hdr(0x220) + ctx(0xA0)，与 ijk 完全一致 */
    unsigned char *blk = calloc(1, HDR_SZ + CTX_SZ);
    void *hdr = blk;
    void *ctx = blk + HDR_SZ;

    IoData *d = calloc(1, sizeof *d);
    d->fp = fp; d->base = 0;

    Io *io = calloc(1, sizeof *io);
    io->read = io_read;
    io->seek = io_seek;
    io->user = d;

    *(unsigned char *)((char *)ctx + 0x98) = 1;   /* 走 IO 路径 */

    int r = p_parse(io, hdr, ctx);
    fprintf(stderr, "parse -> %d  magic=%02x%02x%02x%02x\n",
            r, blk[0], blk[1], blk[2], blk[3]);

    long len = p_len(ctx);
    fprintf(stderr, "datalen -> %ld\n", len);
    if (len <= 0) { fclose(fp); return 5; }

    FILE *out = fopen(argv[2], "wb");
    if (!out) { perror("open out"); return 6; }

    unsigned char *buf = malloc(1 << 16);
    long done = 0;
    int first = 1;
    while (done < len) {
        int want = (int)((len - done) > (1 << 16) ? (1 << 16) : (len - done));
        int n = p_read(ctx, io, buf, want);
        if (first) {
            fprintf(stderr, "first read n=%d head:", n);
            for (int i = 0; i < (n < 16 ? n : 16); i++) fprintf(stderr, " %02x", buf[i]);
            fprintf(stderr, "\n");
            first = 0;
        }
        if (n <= 0) break;
        fwrite(buf, 1, n, out);
        done += n;
    }
    fprintf(stderr, "wrote %ld / %ld\n", done, len);
    fclose(out); fclose(fp);
    return 0;
}
