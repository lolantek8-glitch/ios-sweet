/*
 * merlin keys probe: power + volume up on the MT6358 PMIC (TOPSTATUS 0x28,
 * PWRKEY_DEB bit 1, HOMEKEY_DEB bit 3, 0 = pressed), read through the
 * MT6768 PMIC wrapper's WACS2 channel; volume down = keypad key 0
 * (KP_MEM1 bit 0, 0 = pressed). Read-only: the only writes issue PMIC
 * reads (WACS2_CMD) and acknowledge them (WACS2_VLDCLR). WACS2 offsets
 * as Linux mt6765_regs (same MT676x wrapper generation), checked here by
 * reading the MT6358 SWCID (0x58xx). Redraws live until the phone resets.
 */
#include <stdint.h>
#include "console.h"
#include "keys.h"

#define PWRAP		0x1000d000UL
#define WACS2_EN	0x09c
#define INIT_DONE2	0x0a0
#define WACS2_CMD	0xc20
#define WACS2_RDATA	0xc24
#define WACS2_VLDCLR	0xc28
#define FSM(x)		(((x) >> 16) & 7u)
#define FSM_IDLE	0u
#define FSM_WFVLDCLR	6u

#define KPD		0x10010000UL
#define KP_STA		0x00
#define KP_MEM1		0x04

#define MT6358_SWCID	0x000a
#define MT6358_TOPSTATUS 0x0028

static inline uint32_t rd(uintptr_t a) { return *(volatile uint32_t *)a; }
static inline void wr(uintptr_t a, uint32_t v) { *(volatile uint32_t *)a = v; }

static uint32_t last_rdata;

/* 16-bit PMIC register read; 0 = ok, 1 = not idle, 2 = no data. */
static int pmic_read(uint32_t reg, uint32_t *val)
{
	uint32_t n;

	for (n = 0; FSM(rd(PWRAP + WACS2_RDATA)) != FSM_IDLE; n++)
		if (n > 1000000)
			return 1;
	wr(PWRAP + WACS2_CMD, (reg >> 1) << 16);
	for (n = 0; FSM(last_rdata = rd(PWRAP + WACS2_RDATA)) != FSM_WFVLDCLR; n++)
		if (n > 1000000)
			return 2;
	*val = last_rdata & 0xffff;
	wr(PWRAP + WACS2_VLDCLR, 1);
	return 0;
}

static inline uint64_t ticks(void)
{
	uint64_t t;
	__asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t));
	return t;
}

void test_keys(void)
{
	uint32_t id = 0, top = 0;
	int rc;

	con_hex2("PWRAP", "init2=", rd(PWRAP + INIT_DONE2), "wacs2en=", rd(PWRAP + WACS2_EN));
	rc = pmic_read(MT6358_SWCID, &id);
	con_hex2("PMIC ID", "rc=", rc, "swcid=", id);	/* 0x58xx = MT6358 */
	if (rc || (id >> 8) != 0x58) {
		con_hex("PMIC BAD", last_rdata);
		return;
	}
	con_str("KEYS", "press power, vol up, vol down");
	con_str("", "(hold power ~10s to restart)");
	int top_row = con_row(-1);
	for (uint32_t loop = 0;; loop++) {
		rc = pmic_read(MT6358_TOPSTATUS, &top);
		uint32_t kp = rd(KPD + KP_MEM1);
		con_row(top_row);
		con_hex2("TOPSTAT", "rc=", rc, "val=", top);
		con_hex2("KP", "sta=", rd(KPD + KP_STA), "mem1=", kp);
		con_str("POWER", (top & 2) ? "up  " : "DOWN");
		con_str("VOL UP", (top & 8) ? "up  " : "DOWN");
		con_str("VOL DN", (kp & 1) ? "up  " : "DOWN");
		con_hex("LOOP", loop);
		uint64_t t = ticks();
		while (ticks() - t < 1300000)	/* ~100 ms at 13 MHz */
			;
	}
}
