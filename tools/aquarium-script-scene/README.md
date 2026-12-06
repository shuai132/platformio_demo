# M5 手写整帧绘制基准

[scene.cpp](scene.cpp)、[scene.js](scene.js) 和 [scene.lua](scene.lua) 各自实现同一个程序化鱼缸场景。三份实现都负责动画、形状绘制、裁剪、图层顺序和 RGB565 像素写入。鱼、水母、水草、气泡和背景均逐帧绘制。

- 原生 C++ 直接写帧缓冲区。同一份 C++ 也直接编译为 WebAssembly 和 RV32IM，在客户机内生成 RGB565 帧。
- JavaScript 用 `Uint16Array` 直接写入宿主提供的帧缓冲区。
- Lua 用同一份绘制代码测试两种缓冲区。像素表方案用标准库打包整帧，宿主接收并复制。直写方案由宿主提供 RGB565 缓冲区对象，Lua 每次索引赋值直接写一个像素。
- 所有路径共用 80 MHz SPI + DMA 的整帧发送代码。

同一固件预热后，依次绘制并提交动画时间第 0 至 23 秒的 24 帧。串口分别报告绘制、导出和提交时间。像素表方案的导出计入 Lua 打包及宿主整帧复制。直写方案的逐像素写入已经计入绘制耗时。运行时加载在计时之外。随后在 M5 上用原生实现逐像素核对各运行时的 24 帧。

手写场景和完整鱼缸移植实验的结果均记录在[对比文档](../aquarium-wasm/RUNTIME_COMPARISON.md)。

## 构建

需要 Zig 0.16.0、PlatformIO 的 ESP32 RISC-V GCC 工具链、QuickJS 2024-01-13 和 Lua 5.4.8 的解压源码，以及 mini-rv32ima 提交 `84858f58cb41899705e2ff2d6ee3b2d5c0795bfe` 的头文件。先构建项目的 wasm3 实验环境以准备已经适配 Xtensa 的 wasm3 0.5.0。然后从仓库根目录运行以下命令，按本机位置填写 RISC-V 工具链前缀。

```sh
pio run -e M5STICK_PLUS2_WASM

python3 tools/aquarium-script-scene/prepare.py .pio/script-scene \
  --quickjs .pio/quickjs-2024-01-13 \
  --lua .pio/lua-5.4.8 \
  --rv32 .pio/mini-rv32ima/mini-rv32ima/mini-rv32ima.h \
  --riscv-prefix "$PLATFORMIO_RISCV_PREFIX"
```

`--riscv-prefix` 指向工具链的命令前缀，例如已在 PATH 上的 `riscv32-esp-elf-`。加 `--upload-port <串口>` 烧录到 M5。打开 115200 波特的串口监视器后复位设备，等候 `SCENE complete`。
