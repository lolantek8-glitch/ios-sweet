#pragma once
#include <stdint.h>

#define FB_BASE		0x7cdb0000UL	/* merlin: reserved-memory mblock-15-framebuffer, buffer 0 */
#define FB_W		1080
#define FB_H		2340
#define FB_STRIDE	(1088 * 4)	/* LK pads lines to 32 px: fb0 virtual 1088x7104 */
#define FB_BUF		(FB_STRIDE * 2368)	/* 3 buffers of 2368 lines in the region */

#define RED	0xffff0000U
#define BLUE	0xff0000a0U
#define WHITE	0xffffffffU
#define YELLOW	0xffffff00U
#define GREEN	0xff00ff00U

extern volatile uint32_t *con_fb;
extern uint32_t con_stride;

void con_clear(uint32_t bg);
void con_skip(void);
void con_str(const char *label, const char *s);
void con_hex(const char *label, uint64_t v);
/* label, then "a=xxxxxxxx b=xxxxxxxx" style pairs of 32-bit values */
void con_hex2(const char *label, const char *a, uint32_t va, const char *b, uint32_t vb);
/* Returns the current row; r >= 0 moves the cursor there first. */
int con_row(int r);
