# Pocket Arcade · 口袋游廊

为 ANBERNIC RG40XXV 开发的掌机系统。用方向键浏览中文游戏库，按 **A** 启动，按 **Menu** 回到刚才的游戏卡片。开发时通过 USB 安装游戏，播放器按文件类型选择模拟器。

| 首页 | 本机游戏 |
|:---:|:---:|
| ![RG40XXV 首页](verification/dock-shift-device-20261204/gallery-home.png) | ![本机游戏](verification/controls-20261204/library-final.png) |

## 从一个游戏开始

在开发机安装 Python 3.11+ 和 GBDK-2020 4.6.0。将 `GBDK_HOME` 指向包含 `bin/lcc` 的安装目录，在仓库根目录执行以下命令。

```sh
export GBDK_HOME=/opt/gbdk
python3 pocket.py build dock-shift
```

生成的 `dock-shift/DockShift.gb` 可以在 Game Boy 模拟器里直接打开。安装 PyBoy 后，运行 `python3 verification/dock-shift.py`，脚本会用方向键推箱子，核对五关的步数、通关提示和返回标题画面的结果。

连接已配置开发公钥的 **Nerves 版** 掌机后，可以直接更新游戏。

```sh
python3 pocket.py status
python3 pocket.py push dock-shift/DockShift.gb
python3 pocket.py list
```

## 两种运行方式

- [Nerves 固件](nerves-usb-dev/README.md) 以 Elixir 管理 USB 网络、应用启动、游戏安装和成绩同步，C 播放器负责画面、音频与按键。当前应用版本为 0.7.0，使用 RG40XXV BSP v0.2.0。
- [原厂内核适配](nerves-usb-dev/recovery/stock-kernel-dock/) 在原厂 Linux 4.9.170 上运行同一个游戏库，包含启动脚本、输入转换和 USB 诊断桥。最近一次真机验证使用这条路径，测试机原先直接启动 Nerves 时曾出现黑屏或停留在 Logo 的情况。两种路径的 USB 协议不同。

仓库提供源码和构建说明。固件构建时读取开发者自己的 SSH 公钥。原厂系统、BIOS、第三方游戏、存档和个人卡片目录由设备持有者在本地提供。

## 12 款自制游戏

| 平台 | 工程 | 所用核心 |
|---|---|---|
| GB | [码头班次](dock-shift/) · [星轨信使](starline-courier/) · [雾潮图鉴](mist-atlas/) · [灯火林间](lantern-grove/) · [回声浮标](echo-buoys/) · [果园盘蛇](orchard-coil/) · [潮汐节拍器](tide-tempo/) | Peanut-GB / MiniGB APU |
| FC | [潮港打砖块](harbor-breaker/) | FCEUmm |
| SFC | [棱光渡口](prism-crossing/) | Snes9x 2010 |
| Mega Drive | [珊瑚潜航](reef-runner/) | Genesis Plus GX |
| GBA | [逐日飞线](sunwire-sprint/) | mGBA |
| PC Engine | [月铃回路](moonbell-circuit/) | Beetle PCE Fast |

| 棱光渡口 | 珊瑚潜航 | 逐日飞线 |
|:---:|:---:|:---:|
| ![冰面滑行](verification/controls-20261204/prism-crossing-in-game.png) | ![珊瑚礁寻珠](verification/controls-20261204/reef-runner-in-game.png) | ![三轨竞速](verification/controls-20261204/sunwire-sprint-in-game.png) |

[游戏目录](game-center/data/games.json) 列出了操作说明和关卡信息。[真机按键验收](verification/controls-20261204/) 记录了六个平台的启动与返回、A/B 纠正、摇杆方向、音量回读和测试范围。

## 工程入口

- [C 播放器](nerves-usb-dev/player/) 包含图形界面、帧缓冲、输入、模拟器切换、存档和计分。
- [系统服务](nerves-usb-dev/lib/usb_dev/) 管理设备端游戏库、在线商店和成绩榜。[pocket.py](pocket.py) 是开发机上的命令行客户端。
- [双卡工具](stock-support/) 用于读取本地卡片目录、生成菜单和选择兼容核心。扩展平台依赖用户自己的卡片和运行环境。
- [掌机商店脚本](handheld-store/) 适用于原厂系统。这里收录了游戏元数据、图像和客户端，在线商店服务独立维护。

第三方组件保留各自的许可条款。可查阅[核心许可](nerves-usb-dev/rootfs_overlay/usr/share/licenses/pocket-player/)、[FCEUmm 许可](nerves-usb-dev/rootfs_overlay/usr/local/share/licenses/fceumm/) 和 [Unifont 许可](mist-atlas/FONT-LICENSE.txt)。
