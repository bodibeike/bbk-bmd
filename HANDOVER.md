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
