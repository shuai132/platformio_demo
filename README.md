# M5StickC Plus2 屏幕模板

启动后在 240 × 135 的横屏上居中显示 `Hello, World!`。
内置 ST7789V2 TFT 屏幕由 TFT_eSPI 驱动，引脚配置在 `include/tft_setup.h`。
从 `src/main.cpp` 的 `setup()` 开始添加绘图代码。

```sh
pio run -e M5STICK_PLUS2
pio run -e M5STICK_PLUS2 -t upload
```
