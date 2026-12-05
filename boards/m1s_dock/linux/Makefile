BOARD_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
PROJECT_DIR := $(abspath $(BOARD_DIR)/../../..)
BUILD_DIR ?= $(PROJECT_DIR)/.pio/m1s-linux/build
SCENE_DIR := $(PROJECT_DIR)/lib/AquariumScene/src
KERNEL_SRC ?= $(SDK)/linux-5.10.4-808
CROSS_COMPILE ?= riscv64-unknown-linux-gnu-
JOBS ?= 4

.PHONY: image kernel prepare
image: kernel $(BUILD_DIR)/m1s-dock.dtb $(BUILD_DIR)/aquarium
	lz4 -9 -f "$(KERNEL_SRC)/arch/riscv/boot/Image" "$(BUILD_DIR)/Image.lz4"
	python3 "$(BOARD_DIR)/pack-image.py" "$(DEMO_IMAGE)" "$(BUILD_DIR)/m1s-dock.dtb" \
		"$(BUILD_DIR)/Image.lz4" "$(BUILD_DIR)/aquarium" "$(BUILD_DIR)/m1s-dock-linux.bin"

prepare:
	"$(BOARD_DIR)/prepare-kernel.sh" "$(KERNEL_SRC)"

kernel:
	cd "$(KERNEL_SRC)" && (grep -q 'struct mutex vmem_lock;' drivers/staging/fbtft/fbtft.h || \
		patch -p1 < "$(BOARD_DIR)/fbtft-vmem-lock.patch")
	cd "$(KERNEL_SRC)" && (grep -q 'spi-bflb-dma.h' drivers/spi/spi-bflb.c || \
		patch -p1 < "$(BOARD_DIR)/bl808-spi-dma.patch")
	cd "$(KERNEL_SRC)" && (grep -q 'dma_limit_40mhz' drivers/spi/spi-bflb.c || \
		patch -p1 < "$(BOARD_DIR)/bl808-spi-dma-profile.patch")
	cmp -s "$(BOARD_DIR)/spi-bflb-dma.h" "$(KERNEL_SRC)/drivers/spi/spi-bflb-dma.h" || \
		cp "$(BOARD_DIR)/spi-bflb-dma.h" "$(KERNEL_SRC)/drivers/spi/"
	cmp -s "$(BOARD_DIR)/fb_m1s_dock.c" "$(KERNEL_SRC)/drivers/staging/fbtft/fb_m1s_dock.c" || \
		cp "$(BOARD_DIR)/fb_m1s_dock.c" "$(KERNEL_SRC)/drivers/staging/fbtft/"
	cd "$(KERNEL_SRC)" && scripts/kconfig/merge_config.sh -m c906.config "$(BOARD_DIR)/kernel.config"
	$(MAKE) -C "$(KERNEL_SRC)" ARCH=riscv CROSS_COMPILE="$(CROSS_COMPILE)" olddefconfig
	$(MAKE) -C "$(KERNEL_SRC)" ARCH=riscv CROSS_COMPILE="$(CROSS_COMPILE)" -j$(JOBS) Image

$(BUILD_DIR):
	mkdir -p "$@"

$(BUILD_DIR)/m1s-dock.dtb: $(SDK)/bl808_dts/hw808c.dts $(BOARD_DIR)/display.dtsi | $(BUILD_DIR)
	cat $^ | $(CROSS_COMPILE)cpp -E -P -x assembler-with-cpp -nostdinc -I "$(KERNEL_SRC)/include" - > "$@.dts"
	dtc -I dts -O dtb -o "$@" "$@.dts"

$(BUILD_DIR)/aquarium: $(SCENE_DIR)/aquarium_scene.cpp $(BOARD_DIR)/runtime.cpp $(SCENE_DIR)/aquarium_scene.h $(BOARD_DIR)/../aquarium/dock_frame.h | $(BUILD_DIR)
	$(CROSS_COMPILE)g++ -std=gnu++17 -march=rv64gc -mabi=lp64d -Os -Wall -Wextra \
		-fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -static -Wl,--gc-sections -s \
		-DAQUARIUM_M1S_DOCK_LINUX -I "$(SCENE_DIR)" -I "$(BOARD_DIR)/../aquarium" \
		"$(SCENE_DIR)/aquarium_scene.cpp" "$(BOARD_DIR)/runtime.cpp" -o "$@"
