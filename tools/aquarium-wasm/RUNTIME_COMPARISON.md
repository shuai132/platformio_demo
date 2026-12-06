# M5StickC Plus2 绘制运行时对比

## 测试条件

- 同一块 M5StickC Plus2，ESP32 单核负责绘制，CPU 为 240 MHz。显示路径均为 240×135 RGB565、80 MHz SPI 和 DMA。
- 各路径使用同一份鱼缸 C++ 绘制代码。wasm3 使用 Zig 0.16.0 生成的 WASM，QuickJS 和 Lua 从该模块转换为各自的字节码，RV32 直接交叉编译为 RISC-V 指令。宿主读取像素缓冲区并提交给 DMA。
- 每个实验固件先测原生，再测对应运行时。每轮提交相同的 24 个近景帧，动画时间依次为 0 至 23 秒，覆盖 18 秒开始的鱼钩事件。动画时间只用于选择样本，真实耗时用 ESP32 的微秒计时器测量。FPS 是 24 帧除以总耗时，包含每帧的提交和 `delay(1)`。绘制耗时包括运行时调用和获取帧缓冲区的开销。
- 逐像素比较另外取近景和全景各 6 帧，共 388,800 个 RGB565 像素。P95 在每轮 24 帧中取最近秩。

## M5 实测

| 绘制路径 | 24 帧总耗时 | 平均 FPS | 平均绘制耗时 | P95 绘制耗时 | 平均提交耗时 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 原生 C++ | 0.414 s | **57.901** | 14.438 ms | 15.808 ms | 1.676 ms |
| wasm3 0.5.0 | 15.720 s | **1.527** | 649.907 ms | 703.919 ms | 3.914 ms |
| QuickJS 2024-01-13 | 64.258 s | **0.373** | 2672.163 ms | 2852.848 ms | 4.022 ms |
| RV32 / mini-rv32ima | 184.561 s | **0.130** | 7685.061 ms | 8193.791 ms | 3.844 ms |
| Lua 5.4.8 | 242.493 s | **0.099** | 10098.165 ms | 10748.242 ms | 4.324 ms |

表中的原生基线取自 wasm3 实验固件。每个固件也各自测了一轮原生绘制，wasm3 固件为 57.901 FPS，QuickJS 固件为 53.869 FPS，Lua 固件为 57.718 FPS，RV32 固件为 57.800 FPS。

M5 上抽样的差异像素数为 wasm3 0.5.0 0/388,800、QuickJS 2024-01-13 0/388,800、Lua 5.4.8 0/388,800、RV32 0/388,800。在主机上另外将两份转译结果与原 WASM 对照，覆盖近景和全景各 24 帧，两条路径均与 WASM 逐像素一致。RV32 在主机上也用同一模拟器做了 12 帧对照，像素与原 WASM 相同。

### 存储与 PSRAM

| 实验运行时 | 模块、字节码或客户机镜像 | 实验固件 Flash | 加载阶段可用 PSRAM 减少量 |
| --- | ---: | ---: | ---: |
| wasm3 0.5.0 | 121.5 KiB | 569.2 KiB | 407.1 KiB |
| QuickJS 2024-01-13 | 221.6 KiB | 985.1 KiB | 374.0 KiB |
| RV32 / mini-rv32ima | 166.4 KiB | 555.1 KiB | 256.0 KiB |
| Lua 5.4.8 | 485.5 KiB | 995.2 KiB | 672.7 KiB |

PSRAM 一栏是设备报告的可用量差值。wasm3 的终点在第一帧预热后，QuickJS 和 Lua 的终点在模块加载完成时，RV32 的终点在分配 256 KiB 客户机 RAM 并装载镜像后。

### 耗时在哪里

按平均绘制耗时比较，RV32 是 wasm3 的 11.8 倍，QuickJS 是 4.1 倍，Lua 是 15.5 倍。四条解释执行路径的帧提交都在毫秒级，主要耗时集中在整帧绘制。RV32 的首个近景帧执行了 17,679,116 条客户机指令，包括软件浮点运算。

## 转译和复测

- **wasm3 0.5.0** 使用已有的 Xtensa 调度适配和 PSRAM。独立固件的构建和串口基准见 [wasm3 测试报告](TEST_REPORT.md)。该报告使用 96 帧，这里的 24 帧数据来自同一方法的新一轮实测。 [wasm3](https://github.com/wasm3/wasm3)
- **QuickJS 2024-01-13** 使用 Binaryen 125 的 `wasm2js -O3 --pedantic`，再在主机用同版本 `qjsc -c` 生成字节码。转换后的 JavaScript 使用 TypedArray 读写线性内存。ESP32 移植关闭了原子操作，并适配了分配大小与时区接口。 [QuickJS](https://bellard.org/quickjs/) · [Binaryen](https://github.com/WebAssembly/binaryen)
- **Lua 5.4.8** 使用 wasm2lua 的提交 `00f26cce8880ec993d591951d2e9fb06f9c52f8a` 转换同一模块，由 Lua 5.4.8 的 `luac -s` 生成字节码。通过 C 绑定提供边界检查后的线性内存读写和单精度舍入。转译时补上 WASM 的 f32 舍入，并修正浮点位转换和符号复制。C 侧继续负责 DMA，几何遍历和绘制计算在 Lua 字节码中执行。 [Lua 5.4.8](https://www.lua.org/versions.html#5.4) · [wasm2lua](https://github.com/SwadicalRag/wasm2lua)
- **RV32 / mini-rv32ima** 使用提交 `84858f58cb41899705e2ff2d6ee3b2d5c0795bfe`。相同的 C++ 绘制代码用 GCC 8.4.0 以 `-march=rv32im -mabi=ilp32 -O3 -fno-inline-functions` 构建为裸机客户机镜像，链接 RV32I newlib 和软件浮点。M5 将镜像加载到 PSRAM，客户机通过一次 MMIO 写入交回 RGB565 缓冲区地址，宿主校验后提交给同一条 DMA 路径。[mini-rv32ima](https://github.com/cnlohr/mini-rv32ima)
- QuickJS、Lua 和 RV32 使用临时实验固件测量。仓库里的常用构建入口仍是 `M5STICK_PLUS2` 和 `M5STICK_PLUS2_WASM`。这些数字衡量当前鱼缸在上述转译和内存适配下的整帧开销。手写脚本、把栅格化移回 C 或采用其他内存接口，都会改变测试的工作量。
