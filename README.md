# M5StickC Plus2 鱼缸

六条鱼以不同速度在 240 × 135 的横屏上来回穿过画面，背景有上浮的气泡和摆动的水草。
鱼从屏幕一侧游出后，会从另一侧重新出现。
每帧先在 TFT_eSprite 缓冲区绘制，再整屏刷新，目标帧率约为 30 FPS。

```sh
pio run -e M5STICK_PLUS2
pio run -e M5STICK_PLUS2 -t upload
```
