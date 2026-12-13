# 仙剑奇侠传 98 的掌机运行核心

目录中提供适用于 AArch64 Linux 的核心补丁、校验值和构建脚本。引擎来自 SDLPAL 官方 libretro 移植，SDL 1.2 提供该移植所用的显示和声音接口。两份源码归档包含各自的许可文件。[SDLPAL 源码版本](https://github.com/sdlpal/sdlpal/tree/f4855538a28248aff38e6a420a8ce24438db56f9/libretro) · [SDL 1.2 源码版本](https://github.com/libsdl-org/SDL-1.2/tree/5e4a697ce85f31fd59579ccac7b7c416d454760e)

在本目录下载固定版本的源码并校验。

```sh
curl -fL https://codeload.github.com/sdlpal/sdlpal/tar.gz/f4855538a28248aff38e6a420a8ce24438db56f9 -o sdlpal-f485553.tar.gz
curl -fL https://codeload.github.com/libsdl-org/SDL-1.2/tar.gz/5e4a697ce85f31fd59579ccac7b7c416d454760e -o SDL-1.2-5e4a697.tar.gz
sha256sum -c SHA256SUMS
```

测试机当时使用的核心 SHA-256 为 `ced46bf173e5ece7df0839fcdda6748602e3523082202a6da684ad3515fe2cf3`。视频表面初始化与读取使用同一把互斥锁，启动时跳过尚未准备好的画面。原构建使用 AArch64 Debian、GCC/G++ 14.2.0-19、GNU ld 2.44 以及 CMake 3.31.6。运行 `./build.sh /tmp/pal-rebuilt.so` 可在 AArch64 Linux 从归档重建。所需运行库为 `libstdc++.so.6`、`libm.so.6`、`libgcc_s.so.1` 和 `libc.so.6`。

掌机使用卡内 `Roms/PORTS/01pal98/sdlpal.cfg` 作为内容入口。游戏资源放在同一目录。前端需处理 libretro 的 `RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK`，每次 `retro_run()` 前调用已登记的帧时间回调。原卡配置可以保留片头动画。已使用该核心和原卡数据在 RG40XXV 上验证 320×200 软件输出。`SHA256SUMS` 涵盖源码归档和补丁，游戏数据继续由玩家所持的原卡提供。
