/*
 * merlin eMMC probe: MediaTek MSDC0 (0x11230000), left running by LK (it just
 * read this image from the same chip). Polled PIO, single-block reads, no
 * interrupts, no DMA, read-only. Register layout from Linux
 * drivers/mmc/host/mtk-sd.c. Prints the controller state, the card status
 * (CMD13), the GPT signature and the large partitions with their first LBA.
 */
#include <stdint.h>
#include "console.h"
#include "emmc.h"

#define MSDC0		0x11230000UL
#define MSDC_CFG	0x00
#define MSDC_IOCON	0x04
#define MSDC_INT	0x0c
#define MSDC_INTEN	0x10
#define MSDC_FIFOCS	0x14
#define MSDC_RXDATA	0x1c
#define SDC_CFG		0x30
#define SDC_CMD		0x34
#define SDC_ARG		0x38
#define SDC_STS		0x3c
#define SDC_RESP0	0x40
#define SDC_BLK_NUM	0x50

#define CFG_PIO		(1u << 3)
#define FIFOCS_RXCNT	0xffu
#define FIFOCS_CLR	(1u << 31)
#define INT_CMDRDY	(1u << 8)
#define INT_CMDTMO	(1u << 9)
#define INT_RSPCRCERR	(1u << 10)
#define INT_XFER_COMPL	(1u << 12)
#define INT_DATTMO	(1u << 14)
#define INT_DATCRCERR	(1u << 15)
#define STS_SDCBUSY	(1u << 0)
#define STS_CMDBUSY	(1u << 1)

#define RSP_R1		(1u << 7)
#define RSP_R1B		(7u << 7)
#define DTYPE_SINGLE	(1u << 11)
#define DTYPE_MULTI	(2u << 11)
#define CMD_STOP	(1u << 14)
#define BLKLEN(n)	((uint32_t)(n) << 16)

#define RCA		1u	/* Linux and MTK LK give the eMMC RCA 1 */
#define SPINS		20000000u

static inline uint32_t rd(uint32_t off) { return *(volatile uint32_t *)(MSDC0 + off); }
static inline void wr(uint32_t off, uint32_t v) { *(volatile uint32_t *)(MSDC0 + off) = v; }

static uint32_t last_int;

/* Returns 0 or the MSDC_INT error bits (0xffffffff = timeout waiting). */
static uint32_t cmd(uint32_t raw, uint32_t arg)
{
	uint32_t n;

	for (n = 0; (rd(SDC_STS) & (STS_SDCBUSY | STS_CMDBUSY)) && n < SPINS; n++)
		;
	if (n == SPINS)
		return 0xfffffffe;
	wr(MSDC_INT, rd(MSDC_INT));		/* write-1-to-clear */
	wr(SDC_ARG, arg);
	wr(SDC_CMD, raw);
	for (n = 0; n < SPINS; n++) {
		uint32_t i = rd(MSDC_INT);
		if (i & (INT_CMDRDY | INT_CMDTMO | INT_RSPCRCERR)) {
			wr(MSDC_INT, i & (INT_CMDRDY | INT_CMDTMO | INT_RSPCRCERR));
			last_int = i;
			return i & (INT_CMDTMO | INT_RSPCRCERR);
		}
	}
	return 0xffffffff;
}

/* CMD17 READ_SINGLE_BLOCK by PIO into buf (512 bytes). 0 = ok. */
int emmc_read(uint32_t lba, uint8_t *buf)
{
	uint32_t *w = (uint32_t *)buf, got = 0, n;

	wr(MSDC_FIFOCS, rd(MSDC_FIFOCS) | FIFOCS_CLR);
	for (n = 0; (rd(MSDC_FIFOCS) & FIFOCS_CLR) && n < SPINS; n++)
		;
	wr(SDC_BLK_NUM, 1);
	uint32_t e = cmd(17 | RSP_R1 | DTYPE_SINGLE | BLKLEN(512), lba);
	if (e)
		return 1;
	for (n = 0; got < 128 && n < SPINS; n++) {
		uint32_t i = rd(MSDC_INT);
		if (i & (INT_DATTMO | INT_DATCRCERR)) {
			last_int = i;
			return 2;
		}
		if ((rd(MSDC_FIFOCS) & FIFOCS_RXCNT) >= 4) {
			w[got++] = rd(MSDC_RXDATA);
			n = 0;
		}
	}
	if (got < 128)
		return 3;
	for (n = 0; !(rd(MSDC_INT) & INT_XFER_COMPL) && n < SPINS; n++)
		;
	last_int = rd(MSDC_INT);
	wr(MSDC_INT, last_int);
	return (last_int & INT_XFER_COMPL) ? 0 : 4;
}

static inline uint64_t ticks(void)
{
	uint64_t t;
	__asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t));
	return t;
}

/*
 * CMD18 READ_MULTIPLE_BLOCK of n blocks by PIO, then CMD12 STOP (R1b).
 * Data is only summed (no buffer): this measures the speed and lets the sum be
 * compared with the CMD17 path. 0 = ok.
 */
static int emmc_read_multi_sum(uint32_t lba, uint32_t n, uint32_t *sum)
{
	uint32_t got = 0, want = n * 128, k;

	wr(MSDC_FIFOCS, rd(MSDC_FIFOCS) | FIFOCS_CLR);
	for (k = 0; (rd(MSDC_FIFOCS) & FIFOCS_CLR) && k < SPINS; k++)
		;
	wr(SDC_BLK_NUM, n);
	if (cmd(18 | RSP_R1 | DTYPE_MULTI | BLKLEN(512), lba))
		return 1;
	for (k = 0; got < want && k < SPINS; k++) {
		uint32_t i = rd(MSDC_INT);
		if (i & (INT_DATTMO | INT_DATCRCERR)) {
			last_int = i;
			return 2;
		}
		uint32_t c = (rd(MSDC_FIFOCS) & FIFOCS_RXCNT) / 4;
		for (; c && got < want; c--, got++)
			*sum += rd(MSDC_RXDATA);
		if (c == 0)
			k = got ? 0 : k;
	}
	if (got < want)
		return 3;
	for (k = 0; !(rd(MSDC_INT) & INT_XFER_COMPL) && k < SPINS; k++)
		;
	last_int = rd(MSDC_INT);
	wr(MSDC_INT, last_int);
	if (cmd(12 | RSP_R1B | CMD_STOP, 0))
		return 5;
	for (k = 0; (rd(SDC_STS) & (STS_SDCBUSY | STS_CMDBUSY)) && k < SPINS; k++)
		;
	return (last_int & INT_XFER_COMPL) ? 0 : 4;
}

static uint8_t blk[512] __attribute__((aligned(64)));

/* 4 MiB from the start of userdata both ways: speed in KiB/s and the sums. */
static void emmc_speed(uint32_t lba)
{
	const uint32_t n = 8192;	/* 512-byte blocks */
	uint64_t f = 0;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));

	uint32_t s1 = 0, t0 = (uint32_t)ticks(), b;
	for (b = 0; b < n; b++) {
		if (emmc_read(lba + b, blk))
			break;
		for (int w = 0; w < 128; w++)
			s1 += ((uint32_t *)blk)[w];
	}
	uint64_t d1 = ticks() - t0;
	con_hex2("CMD17 4M", "blocks=", b, "KiB/s=", (uint32_t)((uint64_t)b / 2 * f / (d1 ? d1 : 1)));

	uint32_t s2 = 0, rc = 0;
	t0 = (uint32_t)ticks();
	for (b = 0; b < n && !rc; b += 256)	/* 128 KiB per command */
		rc = emmc_read_multi_sum(lba + b, 256, &s2);
	uint64_t d2 = ticks() - t0;
	con_hex2("CMD18 4M", "rc=", rc, "KiB/s=", (uint32_t)((uint64_t)n / 2 * f / (d2 ? d2 : 1)));
	con_hex2("SUMS", "cmd17=", s1, "cmd18=", s2);
}

static uint64_t le64(const uint8_t *p)
{
	uint64_t v = 0;
	for (int i = 7; i >= 0; i--)
		v = v << 8 | p[i];
	return v;
}

void test_emmc(void)
{
	con_hex2("MSDC CFG", "cfg=", rd(MSDC_CFG), "iocon=", rd(MSDC_IOCON));
	con_hex2("MSDC INT", "int=", rd(MSDC_INT), "inten=", rd(MSDC_INTEN));
	con_hex2("MSDC SDC", "cfg=", rd(SDC_CFG), "sts=", rd(SDC_STS));
	con_hex2("MSDC FIFO", "cs=", rd(MSDC_FIFOCS), "blk=", rd(SDC_BLK_NUM));

	wr(MSDC_INTEN, 0);			/* polled: no IRQs to the GIC */
	wr(MSDC_CFG, rd(MSDC_CFG) | CFG_PIO);	/* LK may have left DMA mode */

	uint32_t e = cmd(13 | RSP_R1, RCA << 16);
	con_hex2("CMD13", "err=", e, "resp=", rd(SDC_RESP0));	/* R1 state bits 12:9, 4 = tran */

	int rc = emmc_read(1, blk);
	con_hex2("READ 1", "rc=", rc, "int=", last_int);
	if (rc)
		return;
	char sig[9];
	for (int i = 0; i < 8; i++)
		sig[i] = (blk[i] >= 32 && blk[i] < 127) ? blk[i] : '.';
	sig[8] = 0;
	con_str("GPT", sig);
	uint32_t elba = (uint32_t)le64(blk + 72), nent = blk[80] | blk[81] << 8, esz = blk[84] | blk[85] << 8;
	con_hex2("GPT", "entries=", nent, "lba=", elba);
	if (esz != 128 || nent > 256)
		return;

	/* Entries of at least 256 MiB: name, first LBA (512 B), size in MiB. */
	uint32_t userdata = 0;
	for (uint32_t s = 0; s < (nent + 3) / 4; s++) {
		if (emmc_read(elba + s, blk))
			return;
		for (int k = 0; k < 4; k++) {
			const uint8_t *ent = blk + k * 128;
			uint64_t first = le64(ent + 32), last = le64(ent + 40);
			if (!first || last - first + 1 < (256u << 11))
				continue;
			char name[17];
			for (int c = 0; c < 16; c++) {
				uint8_t ch = ent[56 + 2 * c];
				name[c] = (ch >= 32 && ch < 127) ? ch : (ch ? '?' : 0);
			}
			name[16] = 0;
			con_hex2(name, "lba=", (uint32_t)first, "MiB=", (uint32_t)((last - first + 1) >> 11));
			if (name[0] == 'u' && name[4] == 'd' && name[7] == 'a' && name[8] == 0)	/* "userdata" */
				userdata = (uint32_t)first;
		}
	}
	if (userdata)
		emmc_speed(userdata);
}
