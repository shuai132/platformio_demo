# M5 手写整帧绘制基准

默认基准使用[正式 C++ 鱼缸](../../lib/AquariumScene/src/aquarium_scene.cpp)作为原生参照。[JavaScript](full_scene.js) 和 [Lua](full_scene.lua) 手写同一套动画、几何、裁剪、图层顺序和 RGB565 栅格化，逐帧绘制完整角色、海草、鱼群、水母、气泡、3D 鲨鱼、捕网和鱼钩事件。

- 原生 C++ 直接写帧缓冲区。同一份 C++ 也直接编译为 WebAssembly 和 RV32IM，在客户机内生成 RGB565 帧。
- JavaScript 用 `Uint16Array` 直接写入宿主提供的帧缓冲区。
- Lua 用同一份绘制代码测试两种缓冲区。像素表方案用标准库打包整帧，宿主接收并复制。直写方案由宿主提供 RGB565 缓冲区对象，Lua 通过索引直接读写单个像素。气泡混色等计算均在 Lua 内完成。
- 所有路径共用 80 MHz SPI + DMA 的整帧发送代码。

同一固件预热后，依次绘制并提交动画时间第 0 至 23 秒的 24 帧。串口分别报告绘制、导出和提交时间。像素表方案的导出计入 Lua 打包及宿主整帧复制。直写方案的逐像素写入已经计入绘制耗时。运行时加载在计时之外。随后在 M5 上用原生实现逐像素核对各运行时的 24 帧。

完整鱼缸实测、历史移植实验和简化缓冲区基准都记录在[对比文档](../aquarium-wasm/RUNTIME_COMPARISON.md)。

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

用 `--simple` 可运行原先的简化缓冲区基准。主测试默认取 M5 开机时的近景。

## QuickJS 单精度实验

在默认的正式场景构建命令上加 `--quickjs-float32`，会在 M5 上测试原生和实验版 QuickJS。实验版用 binary32 存储普通的小范围小数，常用算术、比较和部分 `Math` 函数走 `float` 路径，保留原来的整数表示以及大数的 binary64 表示，避免破坏鱼群路线的 32 位种子。显示接口和 JS 场景源码沿用主测试。这个模式会改变 `Number` 的舍入行为，仅用于基准。

加 `--quickjs-only` 可在同样的两条测试路径中运行默认 QuickJS。默认构建继续使用标准的 QuickJS 数值行为。

## Mac 桌面基准

安装 SDL2 开发包后，在同一条 `prepare.py` 命令上加 `--desktop`，使用单独的工作目录，例如 `.pio/script-scene-mac`。它用本机 C/C++ 编译器构建运行时，启动 SDL2 窗口并跑完同一组 240×135 近景帧。普通模拟器的 240×240 设置独立于这组硬件对比。桌面按绘制耗时和 M5 比较，SDL 提交单独计时。
