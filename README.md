# bbk-bmd

步步高学习机视频容器 `EEBBKBMD` 的解密工具。

## 背景

精品视频（`com.eebbk.vtraining`）的内容接口是公开的，视频走 CDN 直链，
但文件是 `EEBBKBMD` 自定义加密容器：

```
45 45 42 42 4B 42 4D 44 20 04 04 26 00 00 00 01   "EEBBKBMD "
```

解密由系统库 `/system/lib64/libbbk_decryptblmbmd.so` 完成，该库：
- 只依赖 `libc++` / `libdl` / `libc` / `libm`
- **无设备校验**，可移植到任何 arm64 Android

## 算法（逆向所得）

```
头部 0x220 字节
  [+0x10] lrc_len (LE u32)
  [+0x14] dat_len (LE u32)
  [+0x18] title[32]  —— 奇数位交换 → keys 三次右旋 → 逐字节 XOR

主循环:
  data[i] ^= keys[pos];  pos++
  pos >= run_len 时:
      run_idx += 2         ← 注意是 +2
      keys[j] = title[j] ^ xor_chars[run_idx]
      xor_idx += 1
      run_len = run_len_array[xor_idx]

密钥表（在本库 .rodata 内）:
  run_len_array    @ 0x6000   (128 字节)
  xor_chars_array  @ 0x6080   (0x4000 字节范围, 步进 2 取样)
```

主循环已完全确认，**初始状态（run_idx/xor_idx/pos 初值）仍在确认中**。

## 库导出的 API

```c
int  BMD_ParseMp3EncryInfo(FILE *fp, void *header_buf, void *ctx);
long BMD_GetMp3DataLen(void *ctx);
int  BMD_fReadMp3Data(void *ctx, void *io_struct, int len, void *flag);
int  BMD_fSeekMp3File(void *ctx, long off, int whence);
long BMD_fTellMp3File(void *ctx);
int  BMD_GetLrcDataLen / BMD_GetLrcData
```

`BMD_fReadMp3Data` 的第二个参数是一个**含函数指针的结构体**（FFmpeg 风格
AVIOContext），需要调用方实现读/定位回调。布局仍在逆向中。

## 构建

推送到 GitHub，Actions 自动用 NDK 编译出 arm64 静态可执行文件。

## 参考

- https://github.com/tu-ghgoso/bbk-video-extract —— 2013 版算法（旧密钥表）
- 52pojie 相关讨论帖

## 状态

| 项 | 状态 |
|---|---|
| 容器格式识别 | ✅ |
| 主循环算法 | ✅ |
| 密钥表提取 | ✅ |
| 初始状态 | 🟡 |
| 库 API 调用 | 🟡 签名部分确认 |
