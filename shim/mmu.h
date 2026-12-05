#pragma once
#include <stdint.h>

#define FB_PHYS	0x7cdb0000UL	/* buffer 0 ends 0x7d784000: same 32MB block, below TEE at 0x7f000000 */

struct mmu_info {
	uint64_t img_lo, img_hi, ttbr;
	uint64_t sctlr_before, sctlr_after;
	int n_l3;
};

int mmu_enable(struct mmu_info *info);
uint64_t mmu_probe(uintptr_t va);
