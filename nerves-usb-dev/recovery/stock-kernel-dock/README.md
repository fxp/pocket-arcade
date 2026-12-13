# 原厂内核适配与真机诊断

测试机使用 RG40XXV 原厂 Linux 4.9.170 初始化屏幕和 TF1。这里的 `dmenu.bin` 是 Bash 脚本。它校验本地文件，启动手柄适配和 USB 诊断服务，自动运行《码头班次》第一关，随后按 Menu 进入 Pocket Arcade 游戏库。测试进程退出后可回到原厂菜单。

- [pad.py](PCHK/DockRescue/pad.py) 将 ANBERNIC-keys 转换为 Linux 虚拟手柄，处理摇杆、方向键、音量和 Menu 的重复事件。[按键验证](../../../verification/controls-20261204/)
- [gallery.sh](PCHK/DockRescue/gallery.sh) 在独立挂载空间中读取自行构建的 `/mnt/mmc/PCHK/RUNTIME.SQ`。其中需包含播放器、模拟器核心、界面资源和相应运行库。存在 `/mnt/mmc/PocketArcade/Roms` 时，游戏库和存档使用 TF1 的持久目录。
- [link.sh](PCHK/DockRescue/link.sh) 和 [usb-test-link.c](usb-test-link.c) 组成 FunctionFS 诊断桥，设备侧的 SSH 只监听环回地址。诊断会话使用开发者提供的 `approved.pub` 和匹配的主机端 USB 传输程序。仓库内的 `pocket.py` 面向 Nerves 版 USB 网络。

## 构建诊断程序

先按固件说明编译《码头班次》。在本目录用 Linux 编译器运行以下命令，目标机使用兼容原厂用户空间的 AArch64 工具链。默认的主机编译可以在 Linux 上运行无屏幕验证。

```sh
make -C ../../player dock-panel usb-test-link
work=$(mktemp -d)
PCHK/DockRescue/dock-panel "$PWD/../../../dock-shift/DockShift.gb" "$work" --headless
cat "$work/result.json"
```

实际部署还需要与设备匹配的运行时、原厂启动环境和个人开发公钥。以下命令仅在本地生成校验清单，需先设置 `RG40XXV_SSH_PUBLIC_KEY`。

```sh
cp ../../../dock-shift/DockShift.gb PCHK/DockRescue/
cp "$RG40XXV_SSH_PUBLIC_KEY" PCHK/DockRescue/approved.pub
cd PCHK/DockRescue
sha256sum DockShift.gb dock-panel pad.py gallery.sh link.sh usb-test-link approved.pub > SHA256SUMS
```
