# 交接文档 — 精品视频解密项目

## 一句话目标
把步步高「精品视频」(com.eebbk.vtraining) 的加密视频解出来，转成 iPhone 能播的 MP4。

## 已完成

### 1. 内容接口（完全打通）
- 主机: `https://video.eebbk.net/onlinelesson/`
- 无鉴权，`machineId` 随便填
- 课程包目录: `GET appCoursePackage/getSingleCourseCatalog?coursePackageId=4453`
- 已知可用包: 4453 / 7960 / 8059 / 1599
- 详情见 `eebbk_video_api.md`

### 2. 视频文件
- CDN 直链: `https://videocdn.eebbk.net/<hash>.mp4`
- 支持 Range，可下载
- 但文件是 **EEBBKBMD 自定义加密容器**，不能直接播

### 3. 容器格式（已解剖）
```
头 0x220 字节
  0x00  "EEBBKBMD " + 04 04 26 00 00 00 01
  0x10  lrc_len  (LE u32)
  0x14  dat_len  (LE u32)
  0x18  title[32]  (常为全 0x20 空格)
  0x220 起 = 加密数据
```

### 4. 解密算法（逆向所得，主循环已确认）
```
密钥表在 /system/lib64/libbbk_decryptblmbmd.so 的 .rodata:
  run_len_array   @ 0x6000  128 字节
  xor_chars_array @ 0x6080  0x4000 范围, 步进 2

主循环:
  data[i] ^= keys[pos]; pos++
  pos >= run_len:
      run_idx += 2
      keys[j] = title[j] ^ xor_chars[run_idx]
      xor_idx += 1
      run_len = run_len_array[xor_idx]

title 处理: 奇数位交换 → keys 三次右旋转 → 逐字节 XOR
初始状态 (run_idx/xor_idx/pos 初值): 仍未对上 ← 唯一卡点
```

### 5. 解密库（可移植）
- `/system/lib64/libbbk_decryptblmbmd.so` 46KB
- **只依赖 libc++/libdl/libc/libm，无设备校验**
- 可拷到任何 arm64 Android 使用
- 导出 API:
  ```
  BMD_ParseMp3EncryInfo(FILE *fp, void *hdr_buf, void *ctx)
  BMD_GetMp3DataLen(ctx) -> long
  BMD_fReadMp3Data(ctx, io_struct, len, flag)
  BMD_fSeekMp3File / BMD_fTellMp3File / BMD_GetLrcData
  ```
- io_struct 布局: [0]=read(buf,1,len,io), [8]=seek(io, buf+offset)

### 6. 构建环境（本机已打通）
- JDK 17: `/opt/jdk17`
- Android SDK: `/opt/android-sdk` (platforms-34, build-tools-34)
- Gradle 8.7: `/opt/gradle/gradle-8.7`
- **aapt2 包装器**: `/opt/a2x/aapt2`（qemu+amd64 libc，构建 APK 用）
- Termux aapt2 arm64: `/opt/txl/...`  + `/opt/a2x/aapt2.bin`
- NDK: `/opt/android-sdk/ndk/26.1.10909125`（clang 是 x86_64，本机跑不了）

### 7. GitHub
- 账号: `bodibeike`
- 仓库: `github.com/bodibeike/bbk-bmd`（SSH key 已配好，路径 `/root/.ssh/gh_a6`）
- Actions: 编译 arm64 静态可执行文件，产物 `bbk-bmd-tools.zip`
- 两个 run 都已 success

## 下一步（按优先级）

1. **下载 Actions 产物**，跑 `bmddec` 验证真解密结果
   ```sh
   /data/local/tmp/bmddec sample_bmd.bin out.bin
   ```
   然后看 out.bin 头是不是 `00 00 00 20 66 74 79 70`(ftyp)

2. 如果调库成功 → 用输出对照，修正我的算法实现（或直接调库批量解）

3. 解出来后 → `ffmpeg -c copy` 转封装 → MP4 → 传 iPhone

## 环境恢复（新会话开头做这些）
```sh
# 关键文件都在 /root/workspace/
ls /root/workspace/bbk-bmd/          # GitHub 工程
ls /root/workspace/bbk_dec.so        # 解密库副本
ls /root/workspace/seg0.bin          # libijkffmpeg dump
ls /root/workspace/bmd_head.bin      # BMD 样本头
# 手机 root 通道
/data/local/tmp/cmdskt "id"          # 应返回 uid=0
```

## 踩过的坑
- `dd` 读 /proc/pid/mem 要 attach(ptracer 已解决)
- App 自己不能读 /proc/self/mem (EACCES, Android 8+)
- glibc 程序不能 dlopen bionic 库 (Trap)
- NDK clang 是 x86_64，arm64 proot 无法 exec 子进程
- Grafana: LSPosed 模块改完要重启目标 App
- 步步高 `bfcbehavior` 包不能禁，否则视频 App 报"无网络"

---

## 2026-12-09 晚 更新

### 已打通：GitHub Actions 编译链路
- 仓库 `github.com/bodibeike/bbk-bmd`
- push 到 main → Actions 自动编译（约 1.5 分钟）
- 产物自动推到 `dist` 分支（不需要 token）
- 拉产物：`git clone -b dist --depth 1 git@github.com:bodibeike/bbk-bmd.git dist-get`

### 待解决：bmddec 段错误
```
./bmddec2 sample_bmd.bin out.bin
Segmentation fault (core dumped)
```
- 动态链接版本能跑起来（静态版报 TLS 对齐错误，已弃用）
- 崩在 dlopen 或 BMD_ParseMp3EncryInfo
- **最可能原因：ctx 结构体大小/布局不对**
- 下一步：给 ctx 开大点（如 0x1000）、加 setvbuf 关闭 stdout 缓冲、
  在每个调用前后加 fprintf(stderr) 定位崩在哪一步

### 关键文件位置
```
/root/workspace/bbk-bmd/          # GitHub 工程（含 workflow）
/root/workspace/dist-get/         # 最新产物（bmddec + .so + sample）
/root/workspace/bbk_dec.so        # 解密库副本
/data/local/tmp/bmddec2           # 设备上的可执行
/data/local/tmp/sample_bmd.bin    # 测试样本
/data/local/tmp/libbbk_decryptblmbmd.so
```

### 环境备忘
- SSH key: `/root/.ssh/gh_a6`（GitHub 已配好，用户 bodibeike）
- 手机 root: `/data/local/tmp/cmdskt "命令"`
- 代理：FlClash 7890 端口（全局模式时才通）

---

## 2026-12-09 深夜 更新（重大进展）

### 1. 段错误已彻底解决 —— 根因是调用约定错了
```c
int  BMD_ParseMp3EncryInfo(FILE *fp, void *hdr, void *ctx);
int  BMD_fReadMp3Data(void *ctx, FILE *fp, void *buf, int n);   // ← 第2参是文件，第3参才是缓冲
```
老代码 `p_read(&ctx, &io, want, NULL)` 把 `&io` 当输出缓冲、长度传 0，
库拿 `&io` 当 FILE* 去 fseek，`ldr x8,[x0,#88]` 读到 8 个空格 → SIGSEGV。
core dump 里 PC=`fseeko64+0x20`，返回地址 `lib+0x1c44`，已确认。

### 2. 本机即可调试 Android 二进制（重要！）
- `/system/lib64` 全套 bionic 都在（libc.so/libc++.so/libbbk_decryptblmbmd.so）
- `./bmddec` 直接跑，无需设备
- `apt-get install gdb` 可用，能直接分析 core
- 构建仍走 GitHub Actions（NDK clang 是 x86_64，本机跑不了）

### 3. ctx 布局（实测 dump 确认）
```
+0x00 seed3(4B,已 ROR3)   +0x04 title^seed3 (32B, 就地异或，作为 key 源)
+0x24 key[32] (由 read 用 ctx+4 ^ xor_chars[run_idx] 生成)
+0x44 run_len  +0x45 pos
+0x50 lrc_len  +0x58 dat_len  +0x60 end  +0x68 data_off(0x220)
+0x70 xor_idx  +0x78 run_idx  +0x80 filepos  +0x88 base  +0x98 use_io 标志
```
- key 表：run_len_array@0x6000(128B,和=3061)，xor_chars@0x6080 每 2 字节取一个(8192B)
- `use_io==0` 走 FILE* 分支（推荐）；`!=0` 才用 `[rd(io,buf,1,len)][seek(io,off,0)]` 回调
- parse 返回值实测是 0（不是 1/2），别拿它判断成败

### 4. 交叉验证：工作区 bbk-extract/ 是权威参考
`gcc -O2 -o bmdx2 bmdx2.c bmdkey.c blmkey.c` → 和官方 .so **逐字节一致**。
```
lrc_len = hdr[0x10..0x14]   dat_len = hdr[0x14..0x18]
lrc 从 0x220 起，dat 从 0x220+lrc_len 起
```
bbk-extract/main.c 原版跑 GBK 文件名会段错误（可以不管，bmdx2.c 已剥离该逻辑）。

### 5. 仍然卡住：解密结果不是可播容器
```
28 00 00 00 45 66 69 66 ...(9 个不同视频完全相同的 40 字节头)
+ 完整可读的 x264 SEI(options: cabac=1 ... bitrate=700 keyint=25)
但全文 ftyp/moov/mdat 各 0 次，ffprobe 不认
```
已排除：title 处理（穷举 3 万+ 组合）、分块漂移、AVCC、Annex-B、lrc/dat 搞反。
**下一步：需要原版 vtraining APK（反编译看调用点）或设备 root 通道（frida hook 播放器写的临时文件）。**

### 关键产物
```
/root/workspace/bbk-bmd/            修好的驱动（src/bmddec.c）+ Actions 工作流
/root/workspace/bbk-extract/bmdx2.c 纯用户态解码器（不依赖设备库）
/root/workspace/full_dec.bin        168MB 那个视频的解密结果
/tmp/ref01.bin                      65MB 那段（有 x264 明文）
```

## 2026-12-09 18:15 最新

### 调库最优状态（已达）
```
[2] parse/len/read/tell/seek 全部 dlsym 成功
[4] BMD_ParseMp3EncryInfo(fp, hdr, ctx) -> 0
    hdr: 45454242 4b424d44      ← "EEBB" "KBMD"  正确
[6] BMD_GetMp3DataLen(ctx) -> 65418691   ← 与文件大小吻合
[8] p_read(ctx, &io, len, NULL) -> Segmentation fault
```

### 已排除
- ❌ 预先设置 ctx+0x88（会让 parse 返回 1、hdr 全 0、datalen=0，结构被破坏）
- ❌ 静态链接（Bionic TLS 对齐报错）
- ❌ 直接用 FILE* 当第二参数

### 下一步（冷启动从这里开始）
`BMD_fReadMp3Data` 的四个参数：`(ctx, io_struct, len, flag)`
- x0=ctx ✅ 确定
- x1=io_struct：布局 `[+0]=read(buf,1,len,self)` `[+8]=seek(self,ptr)`，**但回调签名可能不对**
- x2=len ✅ 应该对
- x3=flag：**完全未知**，试过 NULL 会崩

**建议下一步**：反汇编 `0x1b00` 附近，确认 `blr x3` 到底调用 io 的哪个成员、
以及 x1 传的是 `buf+offset` 还是别的。用 `objdump -d` 或 capstone 看
`bbk_dec.so` 偏移 `0x1ab8..0x1c10`。

## 2026-12-09 18:18 最终状态

### 调库现状（最优）
```
[2] dlsym 全部成功: parse / len / read / tell / seek
[4] BMD_ParseMp3EncryInfo(fp, hdr, ctx) -> 0     ← 返回 0（疑似失败码，成功应为 1 或 2）
    hdr: 45454242 4b424d44  =  "EEBB" "KBMD"     ← 头部读对了
[5] BMD_fTellMp3File(ctx) -> 0
[6] BMD_GetMp3DataLen(ctx) -> 65418691           ← 正确
[8] BMD_fReadMp3Data(ctx, &io, buf, len) -> Segmentation fault
```

### 参数签名（反汇编 0x1ab8 确认）
```c
int BMD_fReadMp3Data(void *ctx, void *io, void *buf, int len);
// 内部: x0=ctx, x1=io, x2=buf(输出), x3=len
// io 结构: [+0]=func0(buf,1,len,io)  [+8]=func1(io, buf+offset)
```

### 崩溃根因（推测）
`1aec: ldr x4, [x19, #0x88]` → `ctx->buf`，`1b00: add x1, x4, x1` → `buf + offset`。
若 `ctx+0x88 == NULL`，则 `x1 = offset`（野指针），`func1` 访问即崩。

但**手动设置 ctx+0x88 会让 Parse 返回 1、hdr 全 0、datalen=0**（结构被破坏）。

→ 说明 ctx 的**前 0x88 字节是 Parse 的输入参数区**，0x88 之后才是输出区。
   我 memset 全 0 可能就缺了某个前置字段。

### 下一步（新会话从这里开始）
1. 反汇编 `BMD_ParseMp3EncryInfo` 的 `0x1d00~0x1d10`，看它读 ctx 的哪些偏移作为**输入**
   （已知读 `[ctx+0x98]`、`[ctx+0x88]`、`[ctx+0x80]`）
2. 确认 `[ctx+0x98]` 的含义 —— 若它是 FILE* 或回调，需要先填
3. 或者换个思路：**不调 Parse，手动填 ctx**（title/run_len/lrc_len/dat_len 都能从文件头算）

### 环境（都已就绪）
- 设备可执行: `/data/local/tmp/bmd5`
- 样本: `/data/local/tmp/sample_bmd.bin`
- 库: `/data/local/tmp/libbbk_decryptblmbmd.so`
- GitHub: push → 2 分钟自动构建 → `git clone -b dist` 拉产物
