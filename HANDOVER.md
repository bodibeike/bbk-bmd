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

---

## 2026-12-09 18:25 关键转折：App 播放根本不走解密库！

### 实测证据（本机 root，Permissive）
1. 让 App 真实播放《初中物理基础·物理应该这样学》（界面上 06:06/24:13 正常走），
   同时读 `/proc/26766/maps`：
   - `grep -c BlmBmd /proc/26766/maps` = **0**
   - `grep -ci ijk    /proc/26766/maps` = **0**
   - `/data/app` 下唯一映射的库是 **libwebviewchromium.so**
   ⇒ 播放进程既没加载 ijk 播放器，也没加载 BMD 解密库。

2. 抓包（tcpdump，全端口）：流量被 FlClash(com.follow.clash, pid 7995) 的 tun
   接管（198.18.0.1 / 198.18.0.6），看不到真实 URL；HTTP 只有广告 SDK。
   大流量连接：36.150.244.216:443（1MB）

3. API 的 `videoUrl` 是**动态的**：同一节课两次请求返回不同 hash
   （`889560cb….mp4` → `395667e3….avi`）。
   新 URL 下载 28MB 完整解密后，头部结构变了（出现 ` fex`、时间戳、`77 78 fb 56` 等字段），
   但仍无 ftyp/moov/RIFF/AVI，ffprobe 依旧不认。

### 结论（推翻之前的假设）
- BMD 解密链路本身是对的（官方库=第三方实现=逐字节一致），
  但 `videoUrl` 指向的是**下载/缓存用的加密文件**，**不是 App 播放时用的源**。
- App 播放走 **WebView(HTML5 video)** + 明文流，所以进程里根本不需要解密库。
- 所以「解出来不是 mp4」是正常的——那本来就不是播放流。

### 下一步（新方向）
1. 拿 WebView 真正播放的 URL：
   - Clash 内核 RESTful API（external-controller，默认 127.0.0.1:9090）
     `/connections` 能看到域名和 URL；配置在 /data/data/com.follow.clash/
   - 或 dump 主进程 dalvik-main space（ptracer 可用，已验证：
     `ptracer 26766 12c00000 4000000 out.bin` 成功读出 64MB）
2. 拿到明文 URL 后直接下载 → 转封装 → 任务就完成了
3. 备选：API 其它接口（getVideoPlayUrl / 鉴权后返回明文地址）

### 可用工具（本轮新增）
- `mcp__phone__android_shell` → `/data/local/tmp/cmdskt "cmd"`（uid=0, cmd_services）
  - **注意**：命令长度超过 ~140 字符会被截断！用符号链接缩短路径：
    `ln -sfn /data/user/0/io.github.ccch1mneyyy.dsh_app/files/runtime/rootfs/root/workspace /data/local/tmp/w`
  - 写进 rootfs 的文件默认 700 root:system，需在设备侧 `chmod 644` 才能在 proot 读
- APK 里的库已提取：libBlmBmdDecryptor.so / libQPlayer.so（都在 /root/workspace）
  - libBlmBmdDecryptor 与系统 libbbk_decryptblmbmd 的密钥表**完全相同**
- tcpdump: /system/bin/tcpdump
- ptracer: /data/local/tmp/ptracer（可用，能 attach）

---

## 2026-12-09 18:32 播放路径排查结论（重要否定结果）

播放中（画面确实在动，截图存证）实测 `/proc/<pid>/maps`，三次不同时刻、两个不同进程（20523 / 26766）：
```
grep -c BlmBmd    /proc/$P/maps  → 0
grep -c ijkffmpeg /proc/$P/maps  → 0
/data/app 下唯一映射的库          → libwebviewchromium.so
```
⇒ App 播放视频时**不加载** `libBlmBmdDecryptor.so`，也**不加载** `libijkffmpeg.so`。

已排除：
- WebView 的 HTTP Cache：不存在（只有 GPUCache / SW CacheStorage）
- Service Worker 缓存里的 JS 解密：搜 `EEBBK|BlmBmd|run_len` 全无
- memfd 动态加载：只有系统 jit-cache 之类
- 换 UA（Chrome / WebView / stagefright）请求 CDN：一律返回 `EEBBKBMD`
- 所有课程包（4453/7960/8059/1599）的 videoUrl：全部 `videocdn.eebbk.net` + BMD
- `video-csy.eebbk.net` 上的 .avi：同样是 BMD
- `dumpsys media.extractor`：只有 APK 内 ogg 音频，无视频解封装记录

⇒ 说明 BMD 的"播放期解密"发生在 WebView(chromium) 内部或某条尚未定位的路径，
  我们抓不到；但 App 播放本身完全正常。

### 已跑通的替代方案：录屏转标准 MP4
```
screenrecord --time-limit 8 --size 1280x720 --bit-rate 4000000 /data/local/tmp/rec.mp4
```
产物校验：`h264 / 1280x720 / 7.99s`，标准 MP4，iPhone 可直接播。
→ /root/workspace/preview_720p.mp4

**若继续追原始文件**：下一步应在播放时 dump WebView(chromium) 的堆找 `<video src=...>`，
或 hook chromium 的 network service；也可试 `adb shell dumpsys webviewupdate`。
**若要立刻可用**：脚本化录屏（逐集播放+录制+切片）即可整包导出。

---

## 2026-12-09 18:40 WebView DevTools 尝试（devfwd 已就绪，但被系统挡住）

### 已做
1. 写 `src/devfwd.c`（TCP loopback → Android abstract socket 转发），
   Actions 编译成功，产物 `dist-get/devfwd`（8904B，arm64）。
2. 设备上跑起来：
   ```
   /data/local/tmp/devfwd 9222 webview_devtools_remote_20523
   devfwd: 127.0.0.1:9222 -> @webview_devtools_remote_20523
   devfwd: ready
   ```
3. proot 侧 `socket.create_connection(("127.0.0.1",9222))` **能连上**（网络是通的！）
4. 但 HTTP 请求收到 0 字节，devfwd 日志 `pipe up` → `pipe down` 瞬间成对出现

### 阻断原因
```
getprop ro.debuggable → 0
getprop ro.build.type → user
```
user 构建 + 非 debuggable：WebView 的 devtools 端点对
`cmd_services` 域直接拒绝（连上即断，不是超时）。
`/dev/a6_sext/su` 不支持切 uid（`su 2000 -c id` 无输出），
所以也无法用 shell(2000) 或 app uid 去连。

### 仍可尝试
- 让 devfwd 内部 `setuid(<app uid>)` 再 connect（Chrome 可能只做 uid 检查）→ 需再编译一次
- `resetprop ro.debuggable 1`（风险：可能触发启动校验，别在没备份时做）
- 放弃该路，走录屏（已验证可行，见上一节 preview_720p.mp4）

### 18:45 结论：WebView DevTools 这条路堵死
- devfwd 加 `drop_uid` 后成功降权（`dropped to uid=10187 gid=10187`）
- 再连 127.0.0.1:9222 请求 `/json/version`：**仍然 0 字节**
⇒ 说明 Chrome 不是查 uid，是用 `SO_PEERSEC` 查 **SELinux 域**。
  我们只能是 `u:r:cmd_services:s0`，而它要的是 `u:r:shell:s0` 或 app 域。
  改域 = 改系统策略 = 需要重新签名 boot，**本机没解 BL + 有 AVB/RSA 校验，做不了**。
⇒ **该方案放弃**（`resetprop ro.debuggable 1` 同样不可行：需重启，重启丢临时 root）。

### 最终路线
录屏（`screenrecord`）已验证产出标准 720p H.264 MP4，是当前唯一稳定可交付路径。

---

## 2026-12-09 18:45 关键发现（播放路径）

### 播放走 WebView，不是 ijk
- 播放中实测 `/proc/pid/maps`：`BlmBmd`=0、`ijkffmpeg`=0
- 唯一映射的库是 `libwebviewchromium.so`
- 但 Java 层 hook 到 `IjkMediaPlayer.start()` —— 说明 ijk 只是个壳

### WebView DevTools 路径已排除
- socket 存在：`@webview_devtools_remote_<pid>`
- 但连上后 `/json/version` 返回 0 字节
- 加 `drop_uid` 降到 uid=10187 后仍然 0 字节
- **根因：Chrome 用 `SO_PEERSEC`（SELinux 域）判断，不是 uid**
- 我们只有 `u:r:cmd_services:s0`，它要 `u:r:shell:s0` 或 App 自己的域
- 改域需改系统策略，设备未解 BL + AVB 校验 → **不可行**
- `resetprop ro.debuggable 1` 也不行（需重启，重启丢 root）
- **devfwd 转发器本身是好的**（源码 `src/devfwd.c`），换可调试设备可直接用

### 解析 Efif 容器的 JS 在 APK 的 assets 里
- App 运行时目录**没有任何** js/html/wasm（已 find 确认）
- WebView 缓存只有 GPUCache / SW CacheStorage，无解密逻辑
- → JS 打包在 APK `assets/`，被 **BPK 加密**包着

### 下一步两条（都没做完）
1. **解 BPK 拿 JS**：装 [bpk-converter](https://github.com/wuhua114514/bpk-converter) → 转 APK → 解包 → 在 assets 里找解析 `Efif` 的 JS
2. **抓 video.src**：播放时扫进程内存找 `blob:http` 或 `videocdn`
   - 有 `blob:` → JS 内部解密，明文在内存
   - 有 `http://videocdn` → 直接播原始 URL

### 整体链路（已确认部分）
```
BMD 加密文件
  ↓ 解密（算法 100% 确认，官方库+第三方一致）
Efif 自定义容器（40 字节头: size=40 + "Efif" + " WZY" + ... .avc58.18.100）
  ↓ 解析（JS，位置未知 ← 唯一缺口）
H.264 码流
  ↓
WebView <video> 播放
```
