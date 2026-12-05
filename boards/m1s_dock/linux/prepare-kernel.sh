#!/usr/bin/env bash
set -euo pipefail

board_dir=$(cd "$(dirname "$0")" && pwd)
kernel_dir=${1:?Pass a clean Sipeed Linux 5.10.4 kernel source directory}
driver_revision=408a11c49a7600d97cbf37391e689af7d3b6b74b

cd "$kernel_dir"
test -f c906.config
if grep -q '^config PINCTRL_BFLB$' drivers/pinctrl/Kconfig; then
    echo 'The BL808 sources are already prepared. Use the image target to rebuild.' >&2
    exit 1
fi
for file in drivers/pinctrl/pinctrl-bflb.c include/dt-bindings/pinctrl/pinctrl-bflb.h \
    drivers/spi/spi-bflb.c drivers/spi/spi-bflb.h; do
    curl -fsSL "https://raw.githubusercontent.com/bouffalolab/linux-dev/$driver_revision/$file" -o "$file"
done
patch -p1 < "$board_dir/bl808-linux-5.10.patch"

cat >> drivers/pinctrl/Kconfig <<'CONFIG'

config PINCTRL_BFLB
	bool "Bouffalo BL808 pin controller"
	depends on OF && GPIOLIB
	select PINMUX
	select GENERIC_PINCONF
	select REGMAP_MMIO
CONFIG
printf '%s\n' 'obj-$(CONFIG_PINCTRL_BFLB) += pinctrl-bflb.o' >> drivers/pinctrl/Makefile

cat >> drivers/spi/Kconfig <<'CONFIG'

config SPI_BFLB
	bool "Bouffalo BL808 SPI controller"
	depends on SPI_MASTER && COMMON_CLK && MFD_SYSCON
CONFIG
printf '%s\n' 'obj-$(CONFIG_SPI_BFLB) += spi-bflb.o' >> drivers/spi/Makefile

cat >> drivers/staging/fbtft/Kconfig <<'CONFIG'

config FB_TFT_M1S_DOCK
	bool "Sipeed M1s Dock ST7789V screen"
	depends on FB_TFT
CONFIG
printf '%s\n' 'obj-$(CONFIG_FB_TFT_M1S_DOCK) += fb_m1s_dock.o' >> drivers/staging/fbtft/Makefile

scripts/kconfig/merge_config.sh -m c906.config "$board_dir/kernel.config"
