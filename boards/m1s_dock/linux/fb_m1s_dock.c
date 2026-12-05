// SPDX-License-Identifier: GPL-2.0-only
#include <linux/console.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/sizes.h>
#include <video/mipi_display.h>

#include "fbtft.h"

#define DOCK_WIDTH 280
#define DOCK_HEIGHT 240

static bool large_transfers = true;
module_param(large_transfers, bool, 0644);
MODULE_PARM_DESC(large_transfers, "Use 64 KiB pixel transfers instead of 16 KiB");

static void dock_set_addr_win(struct fbtft_par *par, int xs, int ys, int xe, int ye)
{
	/* Landscape mode uses columns 20 through 299 in the 320-column GRAM. */
	xs += 20;
	xe += 20;
	write_reg(par, MIPI_DCS_SET_COLUMN_ADDRESS, xs >> 8, xs & 0xff,
		  xe >> 8, xe & 0xff);
	write_reg(par, MIPI_DCS_SET_PAGE_ADDRESS, ys >> 8, ys & 0xff,
		  ye >> 8, ye & 0xff);
	write_reg(par, MIPI_DCS_WRITE_MEMORY_START);
}

static void dock_register_backlight(struct fbtft_par *par)
{
	/* FBTFT determines the polarity by reading the inactive LED. */
	if (par->gpio.led[0])
		gpiod_set_value_cansleep(par->gpio.led[0], 0);
	fbtft_register_backlight(par);
}

static int dock_write_vmem(struct fbtft_par *par, size_t offset, size_t len)
{
	const u16 *source = (u16 *)(par->info->screen_buffer + offset);
	__be16 *snapshot = par->txbuf.buf;
	size_t transfer_size = READ_ONCE(large_transfers) ? SZ_64K : SZ_16K;
	bool timed = par->debug & DEBUG_TIME_EACH_UPDATE;
	u64 started = 0, snapped = 0;
	size_t pos;
	int ret;

	if (len > par->txbuf.len)
		return -EINVAL;

	/* Snapshot fbcon drawing and userspace writes before sending scanlines. */
	if (timed)
		started = ktime_get_ns();
	console_lock();
	mutex_lock(&par->vmem_lock);
	for (pos = 0; pos < len / sizeof(*source); pos++)
		snapshot[pos] = cpu_to_be16(source[pos]);
	mutex_unlock(&par->vmem_lock);
	console_unlock();
	if (timed)
		snapped = ktime_get_ns();

	gpiod_set_value_cansleep(par->gpio.dc, 1);
	for (pos = 0; pos < len; pos += transfer_size) {
		ret = par->fbtftops.write(par, (u8 *)snapshot + pos,
					 min_t(size_t, len - pos, transfer_size));
		if (ret < 0)
			return ret;
	}
	if (timed)
		dev_info(par->info->dev, "Display phases: %zu bytes, snapshot %llu us, SPI %llu us\n",
			 len, div_u64(snapped - started, 1000),
			 div_u64(ktime_get_ns() - snapped, 1000));
	return 0;
}

static struct fbtft_display display = {
	.regwidth = 8,
	.buswidth = 8,
	.width = DOCK_WIDTH,
	.height = DOCK_HEIGHT,
	.txbuflen = DOCK_WIDTH * DOCK_HEIGHT * sizeof(u16),
	.fbtftops = {
		.set_addr_win = dock_set_addr_win,
		.write_vmem = dock_write_vmem,
		.register_backlight = dock_register_backlight,
	},
};

FBTFT_REGISTER_DRIVER("fb_m1s_dock", "sipeed,m1s-dock-lcd", &display);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Sipeed M1s Dock ST7789V framebuffer");
