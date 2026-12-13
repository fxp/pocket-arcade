# 双卡目录

这部分是可选的本地扩展。基础固件的六个平台可以直接从本机游戏库启动。双卡模式另需与实际卡片相符的索引、游戏文件及相应运行库。

- `build-labels.py` 读取本地标题表及文件清单，生成 `games.tsv` 和 `labels.bin`。输入格式和参数见脚本开头。
- `build-routes.py` 读取 `catalog/install-manifest.json` 的 `entries`，为每个条目写出卡槽、平台、文件路径、大小和压缩包成员信息。设备端通过 `routes.tsv` 定位文件。
- `card-menu.c` 显示目录，`card-launch.c` 检查卡片并选择核心，`card-player.c` 和 `card-gl.c` 负责播放和图形输出。
- `make-*-pack.py` 从用户本地备份生成私有运行包。各平台的运行条件和测试覆盖不同。卡片文件、索引、固件资源与运行包都留在本地。

部分构建脚本调用 Docker。用 `NERVES_CONTAINER` 指向已运行的 Linux ARM64 构建容器，容器中的 `/project` 对应 `nerves-usb-dev`。编译 `card-launch` 需要 minizip 和 zlib 的开发文件。编译 `card-menu` 需要 Nerves AArch64 工具链。确认两者均为目标架构后，将它们放入 `nerves-usb-dev/rootfs_overlay/usr/local/bin/`，再构建固件。
