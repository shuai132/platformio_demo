# M5StickC Plus2 鱼缸

六条鱼以不同速度在 240 × 135 的横屏上来回穿过画面，背景有上浮的气泡和摆动的水草。
鱼游过屏幕边缘时，越过边缘的部分会从另一侧继续出现。
每帧先在 TFT_eSprite 缓冲区绘制，再整屏刷新，目标帧率约为 60 FPS。

```sh
pio run -e M5STICK_PLUS2
pio run -e M5STICK_PLUS2 -t upload
```
