#pragma once
#include <stdint.h>
void test_emmc(void);
int emmc_read(uint32_t lba, uint8_t *buf);
