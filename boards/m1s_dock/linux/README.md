# M1s Dock Linux 5.10.4

板载 280×240 ST7789V 接在 SPI1 上，SCK 为 GPIO19，MOSI 为 GPIO25，CS 为 GPIO12，D/C 为 GPIO13，复位为 GPIO24，背光为 GPIO11（高电平点亮）。内核提供 RGB565 framebuffer，Linux 版用它绘制深色背景的像素海底动画。海绵宝宝和派大星会先后看向游鱼、短暂对视，再迈步追赶水母。每轮的领头角色会变化，偶尔有人扑空，同伴看到后会跟上补捞。水母偶尔会在网口收伞侧闪，被捞住后会在网袋里弹两下，等持网的人停稳再放走。两人偶尔一起追着水母跑向鱼缸另一侧，领跑的人会回头看同伴。平时两人沿短路线闲逛，行走间偶尔穿插小跳，两人的步幅、跳高与落点各自变化。鱼缸按真实时间播放，每次写入一帧后立即请求刷新，帧率取决于渲染和 SPI 传输。托气泡穿插在这些动作之间，神仙鱼、小丑鱼、蓝倒吊、长吻蝶鱼和小鱼群向前游过屏幕，完全游出后从另一侧入场，气泡通过球面明暗和高光呈现立体感。

紫色长须、青色斑点和金色小水母在深浅不同的海草之间漂动。鱼钩事件中，派大星会凑过去咬钩，被拉到屏幕上沿后松钩缓降，海绵宝宝在下方受到惊吓。PC 上可按 H 预览这段动作，详见[模拟器和移植接口](../../../README.md#pc-实时模拟与动画移植)。

## 编译

在区分大小写的 Linux 文件系统中检出 SDK。安装 Sipeed SDK 列出的构建依赖和玄铁 Linux 工具链，并安装 `curl`、`patch`、`python3` 和支持 `unsquashfs -pf` 的 `squashfs-tools`。下例假设工具链已解压到 `toolchain`，Sipeed 官方 Linux Demo 的 `whole_img_linux@0xD2000.bin` 已解压到当前目录。

```sh
git clone https://github.com/sipeed/M1s_BL808_Linux_SDK.git m1s-linux-sdk
git -C m1s-linux-sdk checkout baee2020e4dc418363205ac94a2d80deb9477cc2
export SDK="$(realpath m1s-linux-sdk)"
export CROSS_COMPILE="$(realpath toolchain)/bin/riscv64-unknown-linux-gnu-"
export DEMO_IMAGE="$(realpath whole_img_linux@0xD2000.bin)"
make -C boards/m1s_dock/linux prepare
make -C boards/m1s_dock/linux image
```

每次检出干净的 SDK 后只需运行一次 `prepare`。它会下载固定版本的 Bouffalo SPI 和 pinctrl 源码，应用 Linux 5.10 兼容补丁，并合并屏幕所需的内核配置。

## 烧录与运行

板子已刷入官方 Linux Demo 时，将 UART 口连到电脑，按住 BOOT、短按 RST 后松开 BOOT。在 DevCube 的 **IoT → Single Download** 中把 `.pio/m1s-linux/build/m1s-dock-linux.bin` 写到 Flash 地址 `0xD2000`。镜像包含 Demo 的 OpenSBI、新编译的内核和设备树，以及加了 `/aquarium` 的 Demo 根文件系统。

也可用命令行烧录并在校验后自动复位。进入下载模式后，将下面的串口名换成实际的 BL808 下载串口。

```sh
python3 -m pip install bflb-iot-tool==1.10.0
python3 boards/m1s_dock/linux/flash-image.py .pio/m1s-linux/build/m1s-dock-linux.bin /dev/cu.usbmodemXXXXX
```

默认更新 Linux 和根文件系统。若只更新设备树，可追加 `--part dtb`；`--part kernel` 更新设备树和内核所在的镜像段，`--part rootfs` 只更新根文件系统。脚本启用 `cpu_reset_after_load`，刷完后鱼缸随 Linux 自动启动。

复位时，Linux 内核日志同时输出到 UART 和板载屏。板载屏在驱动初始化后显示文字。BusyBox 的系统初始化完成后立即启动 `/aquarium` 接管画面。C906 串口保持 2000000 波特率，可照常登录。

```sh
uname -r
cat /proc/fb
cat /proc/consoles
ps | grep '[a]quarium'
```

要单独测试色条，可先停止正在运行的鱼缸，再执行以下命令。

```sh
/aquarium --test-bars
```

色条从左到右应为红、绿、蓝、白。

板载屏的 SPI1 像素写入使用 DMA2 的通道 0 和 1，时钟为 80 MHz。小传输和 DMA 回退使用 20 MHz 的中断路径。可在 `/sys/kernel/debug/bflb-spi/30008000.spi/stats` 查看 DMA 传输次数和字节数，也可用 `dmesg | grep 'SPI1 DMA'` 查看启用和回退信息。
