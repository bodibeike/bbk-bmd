/*
 * memhunt - ptrace attach 后遍历目标进程所有 rw 段，搜索媒体魔数
 *
 * 用法: memhunt <pid> [min_seg_kb]
 *
 * 搜: H.264 起始码(SPS/PPS/IDR)、ftyp、moov、RIFF、BMD/Efif
 * 命中就打印地址 + 前后 hex，不落盘（避免大文件传输）
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ptrace.h>
#include <sys/wait.h>

static const struct { const char *name; unsigned char pat[8]; int len; } PATS[] = {
    { "SPS 0000000167", {0x00,0x00,0x00,0x01,0x67}, 5 },
    { "PPS 0000000168", {0x00,0x00,0x00,0x01,0x68}, 5 },
    { "IDR 0000000165", {0x00,0x00,0x00,0x01,0x65}, 5 },
    { "SEI 0000000106", {0x00,0x00,0x00,0x01,0x06}, 5 },
    { "AVCC 67",        {0x00,0x00,0x00,0x00,0x67}, 5 },
    { "ftyp",           {'f','t','y','p'}, 4 },
    { "moov",           {'m','o','o','v'}, 4 },
    { "RIFF",           {'R','I','F','F'}, 4 },
    { "EEBBKBMD",       {'E','E','B','B','K','B','M','D'}, 8 },
    { "Efif",           {0x28,0x00,0x00,0x00,'E','f','i','f'}, 8 },
};
#define NPATS (int)(sizeof(PATS)/sizeof(PATS[0]))

static int hits[NPATS];
static const char *dump_dir = NULL;
static int dumped = 0;
#define DUMP_MAX 3
#define DUMP_SIZE (8L*1024*1024)
#define DUMP_BACK (1024L*1024)

int main(int argc, char **argv) {
    int pid, min_kb = 64;
    char path[64], line[512];
    FILE *maps, *mem;
    unsigned char *buf;
    long total = 0;

    if (argc < 2) { fprintf(stderr, "usage: %s <pid> [min_seg_kb]\n", argv[0]); return 1; }
    pid = atoi(argv[1]);
    if (argc > 2) min_kb = atoi(argv[2]);
    if (argc > 3) dump_dir = argv[3];

    if (ptrace(PTRACE_ATTACH, pid, 0, 0) < 0) { perror("PTRACE_ATTACH"); return 2; }
    waitpid(pid, NULL, 0);

    snprintf(path, sizeof path, "/proc/%d/maps", pid);
    maps = fopen(path, "r");
    if (!maps) { perror("maps"); ptrace(PTRACE_DETACH, pid, 0, 0); return 3; }

    snprintf(path, sizeof path, "/proc/%d/mem", pid);
    mem = fopen(path, "r");       /* 用 stdio 方便 pread */
    if (!mem) mem = NULL;
    int mfd = mem ? fileno(mem) : -1;
    if (!mem) {
        mfd = open(path, O_RDONLY);
        if (mfd < 0) { perror("open mem"); fclose(maps); ptrace(PTRACE_DETACH, pid, 0, 0); return 4; }
    }

    buf = malloc(1 << 20);
    if (!buf) return 5;

    while (fgets(line, sizeof line, maps)) {
        unsigned long a, b;
        char perms[8], rest[400];
        long len, done = 0;
        if (sscanf(line, "%lx-%lx %7s %*s %*s %*s %399[^\n]", &a, &b, perms, rest) < 3)
            continue;
        if (strncmp(perms, "rw", 2) != 0) continue;
        len = (long)(b - a);
        if (len < (long)min_kb * 1024) continue;
        if (len > 256L * 1024 * 1024) continue;

        printf("--- seg %08lx-%08lx (%ld KB) %s\n", a, b, len/1024, rest);
        while (done < len) {
            size_t want = (size_t)((len - done) > (1 << 20) ? (1 << 20) : (len - done));
            ssize_t n = pread(mfd, buf, want, (off_t)(a + done));
            if (n <= 0) break;
            for (int p = 0; p < NPATS; p++) {
                for (ssize_t i = 0; i + PATS[p].len <= n; i++) {
                    if (memcmp(buf + i, PATS[p].pat, PATS[p].len) == 0) {
                        if (hits[p] < 6) {
                            unsigned long addr = a + done + (unsigned long)i;
                            printf("  HIT %-16s @%08lx :", PATS[p].name, addr);
                            for (int k = 0; k < 24 && i + k < n; k++) printf(" %02x", buf[i+k]);
                            printf("\n");
                        }
                        hits[p]++;
                        /* 命中 SPS / IDR 时立刻落盘（内存随时会被复用，必须当场抓） */
                        int real_sps = 0;
                        if (p == 0 && i + 5 < n) {
                            unsigned char prof = buf[i + 5];
                            real_sps = (prof==0x42||prof==0x4d||prof==0x64||
                                        prof==0x6e||prof==0x58||prof==0x7a||
                                        prof==0xf4||prof==0x0f||prof==0x2c);
                        }
                        if (dump_dir && dumped < DUMP_MAX &&
                            (real_sps || p == 2)) {
                            unsigned long hit_addr = a + done + (unsigned long)i;
                            unsigned long start = hit_addr > (unsigned long)DUMP_BACK
                                ? hit_addr - (unsigned long)DUMP_BACK : 0;
                            long want = DUMP_SIZE;
                            if (start + want > b) want = (long)(b - start);
                            char fn[256];
                            snprintf(fn, sizeof fn, "%s/sps_%d_%08lx.bin", dump_dir, dumped, hit_addr);
                            int fd = open(fn, O_WRONLY|O_CREAT|O_TRUNC, 0644);
                            if (fd >= 0) {
                                long got = 0;
                                while (got < want) {
                                    size_t chunk = (size_t)((want - got) > (1<<20) ? (1<<20) : (want - got));
                                    ssize_t r = pread(mfd, buf, chunk, (off_t)(start + got));
                                    if (r <= 0) break;
                                    if (write(fd, buf, r) != r) break;
                                    got += r;
                                }
                                close(fd);
                                printf("  DUMP %s (%ld bytes)\n", fn, got);
                                dumped++;
                            }
                        }
                    }
                }
            }
            done += n;
            total += n;
        }
    }
    free(buf);
    if (mem) fclose(mem); else close(mfd);
    fclose(maps);
    ptrace(PTRACE_DETACH, pid, 0, 0);

    printf("\n==== scanned %ld MB ====\n", total / (1024*1024));
    for (int p = 0; p < NPATS; p++)
        if (hits[p]) printf("  %-16s %d\n", PATS[p].name, hits[p]);
    return 0;
}
