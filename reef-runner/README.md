# Reef Runner · 珊瑚潜航

驾驶潜艇穿过三片礁区。每次成功移动消耗一格氧气，集齐本区三颗珍珠后进入带上箭头的信标即可浮出水面。每关的氧气比最短路线分别多 8、5、3 格，撞到珊瑚不会消耗氧气。

方向键移动，Start 重新开始当前关。标题、救援和过关画面接受 A、B、C 或 Start。

## 构建

在本目录执行 `make`，生成 256 KiB 的 `ReefRunner.md`。需要 Python 3、Pillow 和 GNU m68k binutils。macOS 使用 Homebrew 的 `m68k-elf-binutils`。Debian 的工具包名为 `binutils-m68k-linux-gnu`，其他前缀可通过 `M68K_PREFIX` 指定。素材生成复用项目内 Starline Courier 的字模。

## 真机播放器接口

游戏原生使用 Mega Drive H40 的 320 × 224 像素。68000 地址 `$FF0700` 的一个字节记录此次潜水已完成的礁区数，取值为 0 到 3。Genesis Plus GX 在小端主机的 libretro 系统 RAM 缓冲区中通过偏移 `0x701` 提供这个字节。

在 Genesis Plus GX 上通过手柄输入完成了三关，确认气尽救援、重试、胜利和重玩。商店图 `cover.png` 取自核心实际输出的标题画面。
