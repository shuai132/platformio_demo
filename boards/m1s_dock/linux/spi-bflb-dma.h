/* SPDX-License-Identifier: GPL-2.0-only */
/* BL808 multimedia DMA2, dedicated to SPI1 by the board device tree. */
#include <linux/dma-mapping.h>
#include <linux/iopoll.h>
#include <linux/sizes.h>

#define BFLB_DMA_MAX_BYTES SZ_64K
#define BFLB_DMA_MIN_BYTES 64
#define BFLB_DMA_COUNT_MAX 4095
/* Size the chains for the 8-bit path, which consumes one count per byte. */
#define BFLB_DMA_DESCRIPTORS DIV_ROUND_UP(BFLB_DMA_MAX_BYTES, BFLB_DMA_COUNT_MAX)
#define BFLB_DMA_RAW_TC 0x14
#define BFLB_DMA_RAW_ERR 0x18
#define BFLB_DMA_CLEAR_TC 0x08
#define BFLB_DMA_CLEAR_ERR 0x10
#define BFLB_DMA_ENABLED 0x1c
#define BFLB_DMA_CONFIG 0x30
#define BFLB_DMA_ENABLE BIT(0)
#define BFLB_DMA_CHANNEL(n) (0x100 + 0x100 * (n))
#define BFLB_DMA_SRC 0x00
#define BFLB_DMA_DST 0x04
#define BFLB_DMA_LLI 0x08
#define BFLB_DMA_CONTROL 0x0c
#define BFLB_DMA_CHANNEL_CONFIG 0x10
#define BFLB_DMA_SRC_WIDTH GENMASK(19, 18)
#define BFLB_DMA_DST_WIDTH GENMASK(22, 21)
#define BFLB_DMA_WIDTH_32 2
#define BFLB_DMA_INC_SRC BIT(26)
#define BFLB_DMA_TC BIT(31)
#define BFLB_DMA_FLOW GENMASK(13, 11)
#define BFLB_DMA_DST_REQUEST GENMASK(10, 6)
#define BFLB_DMA_SRC_REQUEST GENMASK(5, 1)
#define BFLB_DMA_MEM_TO_DEV 1
#define BFLB_DMA_DEV_TO_MEM 2
#define BFLB_DMA_SPI1_RX 2
#define BFLB_DMA_SPI1_TX 3
#define BL808_CGEN_CFG0 0x580
#define BL808_CGEN_CFG2 0x588

struct bflb_dma_lli {
	__le32 source;
	__le32 dest;
	__le32 next;
	__le32 control;
};

struct bflb_dma_buffer {
	struct bflb_dma_lli tx[BFLB_DMA_DESCRIPTORS];
	struct bflb_dma_lli rx[BFLB_DMA_DESCRIPTORS];
	u8 pixels[BFLB_DMA_MAX_BYTES];
	u32 discard;
};

struct bflb_spi_dma {
	void __iomem *regs;
	struct bflb_dma_buffer *buf;
	dma_addr_t addr;
	u32 tx_fifo;
	u32 rx_fifo;
	u32 tx_channel;
	u32 rx_channel;
	bool word32;
	bool limit_40mhz;
	bool failed;
	atomic64_t transfers;
	atomic64_t bytes;
	atomic64_t word32_transfers;
	atomic64_t copy_ns;
	atomic64_t setup_ns;
	atomic64_t wait_ns;
};

static int bflb_spi_dma_init(struct bflb_spi *spi, struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct resource *resource;
	struct bflb_spi_dma *dma;
	u32 channels[2];
	int ret;

	resource = platform_get_resource_byname(pdev, IORESOURCE_MEM, "dma");
	if (!resource)
		return 0;

	ret = of_property_read_u32_array(dev->of_node, "bflb,dma-channels",
					 channels, ARRAY_SIZE(channels));
	if (ret)
		return ret;
	if (channels[0] >= 8 || channels[1] >= 8 || channels[0] == channels[1])
		return -EINVAL;

	dma = devm_kzalloc(dev, sizeof(*dma), GFP_KERNEL);
	if (!dma)
		return -ENOMEM;
	dma->regs = devm_ioremap_resource(dev, resource);
	if (IS_ERR(dma->regs))
		return PTR_ERR(dma->regs);

	resource = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (resource->start > U32_MAX - SPI_RXFIFO_REG_OFFSET)
		return -ERANGE;
	dma->tx_fifo = resource->start + SPI_TXFIFO_REG_OFFSET;
	dma->rx_fifo = resource->start + SPI_RXFIFO_REG_OFFSET;
	dma->tx_channel = channels[0];
	dma->rx_channel = channels[1];
	dma->word32 = of_property_read_bool(dev->of_node, "bflb,dma-32bit");

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;
	dma->buf = dmam_alloc_coherent(dev, sizeof(*dma->buf), &dma->addr, GFP_KERNEL);
	if (!dma->buf)
		return -ENOMEM;

	ret = regmap_update_bits(spi->syscon_regmap, BL808_CGEN_CFG0, BIT(3), BIT(3));
	if (ret)
		return ret;
	ret = regmap_update_bits(spi->syscon_regmap, BL808_CGEN_CFG2, BIT(24), BIT(24));
	if (ret)
		return ret;

	if (readl(dma->regs + BFLB_DMA_ENABLED) &
	    (BIT(dma->tx_channel) | BIT(dma->rx_channel)))
		return -EBUSY;
	writel(readl(dma->regs + BFLB_DMA_CONFIG) | BFLB_DMA_ENABLE,
	       dma->regs + BFLB_DMA_CONFIG);
	atomic64_set(&dma->transfers, 0);
	atomic64_set(&dma->bytes, 0);
	atomic64_set(&dma->word32_transfers, 0);
	atomic64_set(&dma->copy_ns, 0);
	atomic64_set(&dma->setup_ns, 0);
	atomic64_set(&dma->wait_ns, 0);
	spi->dma = dma;
	dev_info(dev, "SPI1 DMA2 ready (TX channel %u, RX channel %u)\n",
		 dma->tx_channel, dma->rx_channel);
	return 0;
}

static void bflb_dma_load(void __iomem *chan, const struct bflb_dma_lli *lli, u32 cfg)
{
	writel(le32_to_cpu(lli->source), chan + BFLB_DMA_SRC);
	writel(le32_to_cpu(lli->dest), chan + BFLB_DMA_DST);
	writel(le32_to_cpu(lli->next), chan + BFLB_DMA_LLI);
	writel(le32_to_cpu(lli->control), chan + BFLB_DMA_CONTROL);
	writel(cfg | BFLB_DMA_ENABLE, chan + BFLB_DMA_CHANNEL_CONFIG);
}

static int bflb_spi_dma_write(struct bflb_spi *spi, const struct spi_transfer *t)
{
	struct bflb_spi_dma *dma = spi->dma;
	struct bflb_dma_buffer *buf = dma->buf;
	void __iomem *tx = dma->regs + BFLB_DMA_CHANNEL(dma->tx_channel);
	void __iomem *rx = dma->regs + BFLB_DMA_CHANNEL(dma->rx_channel);
	u32 channels = BIT(dma->tx_channel) | BIT(dma->rx_channel);
	u32 tx_chain = dma->addr + offsetof(struct bflb_dma_buffer, tx);
	u32 rx_chain = dma->addr + offsetof(struct bflb_dma_buffer, rx);
	u32 pixel_addr = dma->addr + offsetof(struct bflb_dma_buffer, pixels);
	u32 discard = dma->addr + offsetof(struct bflb_dma_buffer, discard);
	u32 control, status, errors, config;
	unsigned int stride = READ_ONCE(dma->word32) && !(t->len % 4) ? 4 : 1;
	u32 width = stride == 4 ? FIELD_PREP(BFLB_DMA_SRC_WIDTH, BFLB_DMA_WIDTH_32) |
				 FIELD_PREP(BFLB_DMA_DST_WIDTH, BFLB_DMA_WIDTH_32) : 0;
	unsigned int len, offset, i;
	unsigned long timeout;
	u64 started, copied, armed, finished;
	int ret;

	started = ktime_get_ns();
	memcpy(buf->pixels, t->tx_buf, t->len);
	copied = ktime_get_ns();
	for (offset = 0, i = 0; offset < t->len; offset += len, i++) {
		len = min_t(unsigned int, t->len - offset, BFLB_DMA_COUNT_MAX * stride);
		control = width | len / stride;
		buf->tx[i].source = cpu_to_le32(pixel_addr + offset);
		buf->tx[i].dest = cpu_to_le32(dma->tx_fifo);
		buf->rx[i].source = cpu_to_le32(dma->rx_fifo);
		buf->rx[i].dest = cpu_to_le32(discard);
		if (offset + len == t->len) {
			buf->tx[i].next = 0;
			buf->rx[i].next = 0;
			control |= BFLB_DMA_TC;
		} else {
			buf->tx[i].next = cpu_to_le32(tx_chain + (i + 1) * sizeof(buf->tx[i]));
			buf->rx[i].next = cpu_to_le32(rx_chain + (i + 1) * sizeof(buf->rx[i]));
		}
		buf->tx[i].control = cpu_to_le32(control | BFLB_DMA_INC_SRC);
		buf->rx[i].control = cpu_to_le32(control);
	}

	/* The SPI API still takes bytes. BL808 sends the low byte of each LE word first. */
	config = readl(spi->regs + SPI_CONFIG_REG_OFFSET);
	writel((config & ~(SPI_CR_FRAME_LEN_MASK | SPI_CR_LSBYTE_FIRST)) |
	       FIELD_PREP(SPI_CR_FRAME_LEN_MASK, stride - 1),
	       spi->regs + SPI_CONFIG_REG_OFFSET);
	writel(channels, dma->regs + BFLB_DMA_CLEAR_TC);
	writel(channels, dma->regs + BFLB_DMA_CLEAR_ERR);
	dma_wmb();
	bflb_dma_load(rx, &buf->rx[0],
		      FIELD_PREP(BFLB_DMA_FLOW, BFLB_DMA_DEV_TO_MEM) |
		      FIELD_PREP(BFLB_DMA_SRC_REQUEST, BFLB_DMA_SPI1_RX));
	bflb_dma_load(tx, &buf->tx[0],
		      FIELD_PREP(BFLB_DMA_FLOW, BFLB_DMA_MEM_TO_DEV) |
		      FIELD_PREP(BFLB_DMA_DST_REQUEST, BFLB_DMA_SPI1_TX));
	writel(SPI_FIFO_DMA_TX_EN | SPI_FIFO_DMA_RX_EN,
	       spi->regs + SPI_FIFO_CFG0_REG_OFFSET);
	armed = ktime_get_ns();

	/* RX completes after the final SPI word really arrives, not just when TX is queued. */
	timeout = 25000 + DIV_ROUND_UP_ULL(16000000ULL * t->len, t->speed_hz);
	ret = readl_poll_timeout(dma->regs + BFLB_DMA_RAW_TC, status,
				 (status & channels) == channels ||
				 (readl(dma->regs + BFLB_DMA_RAW_ERR) & channels),
				 50, timeout);
	errors = readl(dma->regs + BFLB_DMA_RAW_ERR) & channels;
	if (!ret && errors)
		ret = -EIO;
	if (!ret)
		ret = readl_poll_timeout(spi->regs + SPI_BUS_BUSY_REG_OFFSET, status,
					 !(status & SPI_BUSY_BUSY), 10, 1000);
	finished = ktime_get_ns();

	writel(0, spi->regs + SPI_FIFO_CFG0_REG_OFFSET);
	if (ret) {
		/* Stop both channels before handing subsequent messages back to PIO. */
		writel(0, tx + BFLB_DMA_CHANNEL_CONFIG);
		writel(0, rx + BFLB_DMA_CHANNEL_CONFIG);
		dma->failed = true;
		dev_warn(spi->dev, "SPI1 DMA transfer failed (%d, error %#x), using PIO\n",
			 ret, errors);
	} else {
		if (atomic64_inc_return(&dma->transfers) == 1)
			dev_info(spi->dev, "SPI1 DMA transfer verified (%u bytes at %u Hz)\n",
				 t->len, t->speed_hz);
		atomic64_add(t->len, &dma->bytes);
		if (stride == 4)
			atomic64_inc(&dma->word32_transfers);
		atomic64_add(copied - started, &dma->copy_ns);
		atomic64_add(armed - copied, &dma->setup_ns);
		atomic64_add(finished - armed, &dma->wait_ns);
	}
	writel(channels, dma->regs + BFLB_DMA_CLEAR_TC);
	writel(channels, dma->regs + BFLB_DMA_CLEAR_ERR);
	return ret;
}
