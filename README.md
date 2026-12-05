# TFT 鱼缸

六条鱼以不同速度来回穿过画面，背景有上浮的气泡和摆动的水草。
鱼游过屏幕边缘时，越过边缘的部分会从另一侧继续出现。
每帧先在 TFT_eSprite 缓冲区绘制，再整屏刷新。

## PC 实时模拟与动画移植

M1s Dock Linux 和 PC 模拟器直接编译同一份 [C++11 动画库](lib/AquariumScene/src/aquarium_scene.h)。模拟器需要 CMake、C++ 编译器和 SDL2 开发包。在项目根目录执行：

```sh
cmake -S tools/aquarium-sim -B .pio/aquarium-sim -DCMAKE_BUILD_TYPE=Release
cmake --build .pio/aquarium-sim --config Release
.pio/aquarium-sim/aquarium-sim
```

Windows 使用 Visual Studio 的多配置构建时运行 `.pio/aquarium-sim/Release/aquarium-sim.exe`。空格切换暂停，左右方向键逐帧前进或后退，H 触发鱼钩，R 回到开头，Esc 关闭。调试时定格在同一帧就能重复比对动作。

动画库接收调用方提供的、紧密排列的本机字节序 RGB565 缓冲区，以及从零开始的秒数。时间相同会得到相同画面。默认画布为 280×240；移植到小屏时，给整个目标统一定义 `AQUARIUM_FRAME_WIDTH` 和 `AQUARIUM_FRAME_HEIGHT`，渲染器会按比例居中绘制。240×135 的像素缓冲区占 64,800 字节，240×240 占 115,200 字节。渲染直接写入目标缓冲区，适配层负责计时、发送像素和面板所需的字节序。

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

使用内置 240 × 135 屏幕，目标帧率为 60 FPS。

- 三只水母昼夜轮流漂过，画面里始终有水母。按侧面的 B 键切换白天和夜游，夜里鱼变成剪影，水母发光更明显。
- 按正面的 A 键撒一颗鱼食，短促地晃一下会撒出七颗。轻轻左右倾斜，鱼食会往较低的一侧漂。
- 鱼食先漂约 1.8 秒，鱼群会提前追上，吃到时会冒出金色光点。
- 大鱼偶尔从背景游过，小鱼会加速散开，等它游远再慢慢回到各自的路线。

```sh
pio run -e M5STICK_PLUS2
pio run -e M5STICK_PLUS2 -t upload
```

## ESP32-C3 NodeMCU + 1.3 英寸 ST7789

使用 4 MB Flash 的 ESP32-C3 NodeMCU 和 240 × 240 的 SPI ST7789 模块。上电后自动播放白天鱼缸动画，屏幕 SPI 时钟为 10 MHz。按键投喂、夜游切换和体感交互由 M5StickC Plus2 提供。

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
