PROJECT_NAME := aquarium
PROJECT_PATH := $(abspath .)
PROJECT_BOARD := evb
CONFIG_CHIP_NAME := BL808
CPU_ID := D0
export PROJECT_PATH PROJECT_BOARD CONFIG_CHIP_NAME CPU_ID

ifeq ($(strip $(BL_SDK_PATH)),)
$(error Set BL_SDK_PATH to the Sipeed M1s BL808 SDK)
endif

include proj_config.mk

BUILD_DIR_BASE ?= $(abspath ../../.pio/m1s/build)

INCLUDE_COMPONENTS += aquarium bl808_c906_freertos bl808 bl808_std newlibc hosal yloop cli utils blog
INCLUDE_COMPONENTS += vfs blfdt romfs fatfs sdh_helper lwip freertos_posix bl_os_adapter
INCLUDE_COMPONENTS += bl808_ring bl808_xram m1s_start m1s_tools lfs m1s_lfs_c906 m1s_common_xram m1s_c906_xram
INCLUDE_COMPONENTS += dsp2 bl_mm sensor venc_device venc_framework freetype
CFLAGS += -DROMFS_STATIC_ROOTADDR=0x582f0000
include $(BL_SDK_PATH)/make_scripts_riscv/project_common.mk

.PHONY: otg
otg: all
	cp $(BUILD_DIR_BASE)/$(PROJECT_NAME).bin $(BUILD_DIR_BASE)/d0fw.bin
