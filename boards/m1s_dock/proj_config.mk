CONFIG_BOARD_FLASH_SIZE := 2
CONFIG_CPU_C906 := 1
CONFIG_ENABLE_PSM_RAM := 1
CONFIG_ENABLE_VFS_ROMFS := 1
CONFIG_ENABLE_DBG_UARTID_0 := 1
CONFIG_FREERTOS_TICKLESS_MODE := 0
# The vendor HOSAL compiles its BL808 camera source as part of the display BSP.
CONFIG_ENABLE_YUV_CAM := 1
# C906 implements RVV 0.7.1. Link scalar Newlib to avoid its RVV 1.0 memcpy.
EXTRA_LDFLAGS := -Wl,--cref -nostartfiles -march=rv64gcxthead
