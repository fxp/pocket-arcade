# Pocket Arcade 固件构建

Pocket Arcade 0.7.0 基于 Nerves 构建，面向 ANBERNIC RG40XXV。板级支持包使用 [nerves_system_rg40xxv v0.2.0](https://github.com/kek/nerves_system_rg40xxv/tree/v0.2.0)。这台测试机曾在恢复系统后出现启动黑屏，后来使用[原厂内核适配](recovery/stock-kernel-dock/)运行 Pocket Arcade。构建成功只能确认产物生成，具体屏幕和内存修订仍需实机验证。

## 在 Linux 上构建

准备 Elixir 1.20、OTP 29、Nerves Bootstrap 1.17、fwup、Git、Make、C/C++ 编译器、CMake、Python 3.11+、Pillow 和 GBDK-2020 4.6.0。界面打包脚本在 Debian 上使用 `fonts-noto-cjk` 与 `fonts-dejavu-core`。也可先在 macOS 上运行 `python3 player/art/build-gallery.py`，将生成的 `gallery.pak` 一起带入 Linux 构建环境。

从本目录运行以下命令。指定构建用的 SSH **公钥**路径，私钥由开发机保管。

```sh
export GBDK_HOME=/opt/gbdk
export RG40XXV_SSH_PUBLIC_KEY="$HOME/.ssh/id_ed25519.pub"
./build-firmware.sh
```

脚本构建两个初始游戏，拉取并验证五个外部模拟器核心的源码，安装 Mix 依赖，然后交叉编译播放器并执行 `mix firmware`。目标工具链默认从 `~/.nerves/artifacts` 发现，也可用 `CC` 指定 Nerves AArch64 GCC。输出文件是 Mix 显示的 `nerves/images/usb_dev.fw`。构建脚本只生成固件，写卡会覆盖卡上数据，请使用可清空的备用卡。

播放器内置的 Game Boy 实现基于 [Peanut-GB 和 MiniGB APU](https://github.com/deltabeard/Peanut-GB/tree/d0bcca771c83a2638c93a9ae61f3d51f226dc905)。其余核心的提交和 SHA-256 见 [fetch-sources.py](player/fetch-sources.py)。重新生成画面资源请运行 `python3 player/art/build-gallery.py`。如本机有私有的 `stock-support/catalog/games.tsv`，脚本会为该目录中的额外汉字生成字形。

## 在 Linux 主机上测试游戏库

以下命令只需要本机 C 工具链、Make、Python、Pillow、字体和 GBDK。目录里只有两款示例游戏，便于按固定顺序验证启动、移动、声音输出和退出。

```sh
make -C ../dock-shift
make -C ../starline-courier
python3 player/art/build-gallery.py
make -C player playtest
work=$(mktemp -d)
mkdir -p "$work/Roms/GB"
cp ../dock-shift/DockShift.gb ../starline-courier/StarlineCourier.gb "$work/Roms/GB/"
export POCKET_GALLERY="$PWD/rootfs_overlay/usr/local/share/pocket-ui/gallery.pak"
player/playtest "$work/Roms/GB" "$work/output.pcm"
test -s "$work/output.pcm"
```

## 连接与安装

Nerves 版在 DC/OTG 上提供 USB CDC-ECM 网络，连接地址为 `root@rg40xxv.local`。首次启动会在持久分区生成 SSH 主机密钥。允许登录的开发机公钥由构建时的 `RG40XXV_SSH_PUBLIC_KEY` 决定。使用自定义 SSH 配置时可设置 `POCKET_ARCADE_SSH_CONFIG`。

在仓库根目录用 `python3 pocket.py build dock-shift --push` 编译并部署。客户端检查设备标识，使用 SFTP 暂存文件，设备端验证文件名、格式和 SHA-256 后原子替换，客户端再下载最终文件复核。存档与卡带分开保存。游戏库定期刷新，运行中的游戏在下次启动时加载新版本。

- 默认游戏目录为 `/data/pocket-arcade/Roms/{GB,FC,SFC,MD,GBA,PCE}`。
- 商店支持 A 下载、Start 刷新和 Select 查看成绩榜。联网后系统可上传签名的个人最佳成绩。开发机可用 `python3 pocket.py scores` 代为同步。
- 双卡目录依赖本地制作的目录和兼容包。相关代码及说明见 [stock-support](../stock-support/)。
