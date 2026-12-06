# TFT 鱼缸

深色海底里有游鱼、气泡和摆动的海草，海绵宝宝和派大星会追赶水母，鱼钩也会定时出现。鱼会更换入场方向和游动深度。小丑鱼短促冲刺，蓝倒吊加速后继续滑行，银蓝色的快鱼会斜穿水域。
各平台默认播放同一套 RGB565 黑底动画。2.5D 大鱼会在不同时间从两侧的海草后出现，有时横穿水域，有时转向镜头短暂停留，有时下潜再转身。游鱼、气泡和海草分布到整块屏幕，角色保持原比例。动画按真实时间播放，帧率由渲染、屏幕刷新或传输速度决定。

| 平台 | 分辨率 | 构建入口 |
| --- | --- | --- |
| M5StickC Plus2（ESP32） | 240×135 | PlatformIO `M5STICK_PLUS2` |
| ESP32-C3 NodeMCU + ST7789 | 240×240 | PlatformIO `ESP32C3_NODEMCU_ST7789` |
| ESP8266 NodeMCU + ST7789 | 240×240 | PlatformIO `ESP8266_NODEMCU_ST7789` |
| M1s Dock FreeRTOS | 280×240 | PlatformIO `M1S_DOCK` |
| M1s Dock Linux | 280×240 | [Linux 镜像构建](boards/m1s_dock/linux/README.md) |
| PC 模拟器 | 240×240 | [PlatformIO `AQUARIUM_SIM` / CMake](#pc-实时模拟与动画移植) |

## PC 实时模拟与动画移植

固件、M1s Dock Linux 和 PC 模拟器直接编译同一份 [C++11 动画库](lib/AquariumScene/src/aquarium_scene.h)。模拟器需要 CMake、C++ 编译器和 SDL2 开发包。在项目根目录执行：

```sh
pio run -e AQUARIUM_SIM -t exec
```

选中 `AQUARIUM_SIM` 后，PlatformIO 的 Run（`exec`，也接受 `upload`）会先构建再启动。Build 和 `buildprog` 只构建。

也可以直接使用 CMake：

```sh
cmake -S tools/aquarium-sim -B .pio/aquarium-sim -DCMAKE_BUILD_TYPE=Release
cmake --build .pio/aquarium-sim --config Release --target run-aquarium-sim
```

模拟器使用 240×240 画布，启动时默认显示近景。模拟器优先使用显示器垂直同步，启动后的前 10 秒在画面右上角显示 PC 的 FPS。Z 切换近景和全景，空格切换暂停，左右方向键每次步进 1/60 秒，H 触发鱼钩，R 回到开头，Esc 关闭。

动画库接收调用方提供的、紧密排列的本机字节序 RGB565 缓冲区，以及从零开始的秒数。同一尺寸和时间会得到相同画面。默认画布为 280×240。移植时给整个目标统一定义 `AQUARIUM_FRAME_WIDTH` 和 `AQUARIUM_FRAME_HEIGHT`，渲染器会按宽高比扩展可见的水域。240×135 的像素缓冲区占 64,800 字节，240×240 占 115,200 字节。渲染直接写入目标缓冲区，适配层负责计时、发送像素和面板所需的字节序。

```cpp
#include <aquarium_scene.h>

static uint16_t pixels[aquarium::kWidth * aquarium::kHeight];
aquarium::Events events;

void onHookTriggered(float seconds) {
  events.triggerHook(seconds);
}

void draw(float seconds) {
  aquarium::renderFrame(pixels, seconds, events);
  // 将 pixels 发送给屏幕。异步 DMA 完成后再复用缓冲区。
}
```

使用双参数入口 `aquarium::renderFrame(pixels, seconds)` 会自动安排鱼钩事件：首次在第 18 秒触发，之后每隔 57 秒触发。三参数入口由应用控制事件，传入默认构造的 `Events` 即可关闭定时鱼钩。两种入口都支持跳帧。M1s Dock Linux 的启动和烧录方式见[板级说明](boards/m1s_dock/linux/README.md)。

## M5StickC Plus2

使用内置 240×135 屏幕，SPI 时钟为 80 MHz。DMA 发送上一帧时可以绘制下一帧。默认使用放大约 25% 的近景，开机后的前 10 秒在右上角显示 FPS。按侧面 B 键切换近景和全景。按正面的 A 键或短促地晃一下设备，可以立即触发鱼钩。

```sh
pio run -e M5STICK_PLUS2
pio run -e M5STICK_PLUS2 -t upload
```

WASM 绘制实验使用独立的 `M5STICK_PLUS2_WASM` 环境。构建需要 Zig，启动后直接播放 WASM 动画。通过串口发送 `b` 可以运行基准并获取原生与 WASM 绘制的对比结果。使用方法和实测数据见 [M5 WASM 测试报告](tools/aquarium-wasm/TEST_REPORT.md)。

## ESP32-C3 NodeMCU + 1.3 英寸 ST7789

使用 4 MB Flash 的 ESP32-C3 NodeMCU 和 240×240 的 SPI ST7789 模块。上电后自动播放动画和定时鱼钩。SPI2 以 40 MHz 通过 DMA 分段发送整帧，传输期间可以绘制下一帧。每次整屏像素传输的理论耗时约 23 毫秒。

| 屏幕丝印 | NodeMCU |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| SCL | IO3 |
| SDA | IO9 |
| RES | IO2 |
| DC | IO1 |
| BLK | IO0 |

SCL 和 SDA 分别是 SPI 时钟和数据输入。此配置用于无 CS 的七针模块，BLK 默认高电平点亮，适用于支持 3.3 V GPIO 控制的背光端。IO9 和 IO2 是启动配置引脚，正常上电或复位时避免屏幕模块将它们拉低。[乐鑫 ESP32-C3 硬件设计指南](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c3/schematic-checklist.html#strapping-pins)

```sh
pio run -e ESP32C3_NODEMCU_ST7789
pio run -e ESP32C3_NODEMCU_ST7789 -t upload
```

## ESP8266 NodeMCU + ST7789

接线沿用 SmallDesktopDisplay 的 NodeMCU 1.0（ESP-12E）和 240×240 ST7789。CPU 运行在 160 MHz，使用 40 MHz 硬件 SPI。背光为低电平点亮，在第一帧写完后开启。

| 屏幕丝印 | NodeMCU |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| SCL / SCK | D5（GPIO14） |
| SDA / MOSI | D7（GPIO13） |
| RES / RST | D4（GPIO2） |
| DC | D3（GPIO0） |
| CS | D8（GPIO15） |
| BLK / LCDBL | D1（GPIO5） |

上电自动播放鱼缸动画和定时鱼钩。RGB565 动画缓冲区为 120×120，占 28,800 字节。每个渲染像素扩展为屏幕上的 2×2 像素，使用 480 字节行缓冲逐行发送。渲染任务预留 8 KiB 栈空间供角色和 2.5D 大鱼绘制使用。

```sh
pio run -e ESP8266_NODEMCU_ST7789
pio run -e ESP8266_NODEMCU_ST7789 -t upload
```

如果 USB 上传停在 `Connecting...`，在 esptool 等待连接时短按板上的 RST。

## Sipeed M1s Dock

BL808 的 C906（D0）核心驱动板载 1.69 英寸 ST7789V 屏幕，分辨率为 280 × 240，启动后自动播放鱼缸动画。使用原厂 E907 固件提供启动、背光控制和 OTG 烧录功能。

此板使用 Sipeed 的 FreeRTOS SDK。将 SDK 放到 `.pio/m1s/M1s_BL808_SDK`，将玄铁 ELF/Newlib 工具链解压到 `.pio/m1s/toolchain`，使编译器位于 `.pio/m1s/toolchain/bin/riscv64-unknown-elf-gcc`。这里使用 SDK `bf7e689cf49d57dd529e2492e5264ef602ed5b3c` 和玄铁工具链 V2.6.1。[Sipeed SDK](https://github.com/sipeed/M1s_BL808_SDK/tree/bf7e689cf49d57dd529e2492e5264ef602ed5b3c) [玄铁工具链下载](https://occ-oss-prod.oss-cn-hangzhou.aliyuncs.com/resource//1663142243961/Xuantie-900-gcc-elf-newlib-x86_64-V2.6.1-20220906.tar.gz)

在项目根目录运行 PlatformIO 构建。Linux x86_64 直接调用 GNU Make。macOS 使用 Podman 的 Linux x86_64 容器，需要先启动 Podman 虚拟机，首次构建会生成容器镜像。

```sh
pio run -e M1S_DOCK
```

在 Linux x86_64 上也可以直接调用同一个 Makefile。

```sh
export BL_SDK_PATH="$PWD/.pio/m1s/M1s_BL808_SDK"
export CONFIG_TOOLPREFIX="$PWD/.pio/m1s/toolchain/bin/riscv64-unknown-elf-"
make -C boards/m1s_dock -j4 otg
```

也可以在 IDE 中单独打开 `boards/m1s_dock` 作为 CMake 工程，构建 `firmware` 目标。此入口需要 CMake 3.16 和 Python 3.9 或更新版本，调用同一个 SDK Makefile。

```sh
cmake -S boards/m1s_dock -B .pio/m1s/cmake
cmake --build .pio/m1s/cmake --target firmware
```

固件生成在 `.pio/m1s/build/d0fw.bin`。保持 USB 连接到板子的 OTG 口，按住两颗侧边用户按键并短按 RST，松开 RST 后再松开侧键。虚拟盘出现后，将 `d0fw.bin` 复制到盘根目录，等待烧录完成。[Sipeed M1s Dock 上手指南](https://wiki.sipeed.com/hardware/zh/maix/m1s/other/start.html)

板载屏、Linux 版鱼缸和 UART 烧录方式见 [M1s Dock Linux 5.10.4 构建说明](boards/m1s_dock/linux/README.md)。
