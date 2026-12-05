# TFT 鱼缸

六条鱼以不同速度来回穿过画面，背景有上浮的气泡和摆动的水草。
鱼游过屏幕边缘时，越过边缘的部分会从另一侧继续出现。
每帧先在 TFT_eSprite 缓冲区绘制，再整屏刷新。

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
