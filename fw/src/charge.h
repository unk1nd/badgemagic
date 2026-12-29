/* The charging screen: "Charging" or "Full", and a bar three LEDs high that
 * fills from left to right. No hardware in here, so that a PC can draw it too
 * (tools/chargesim.c). lv: levels 0 to 63, row by row. */
#ifndef __CHARGE_H__
#define __CHARGE_H__

#include "font3x5.h"

static void charge_text(const char *s, int x, uint8_t *lv)
{
	static const uint8_t a[4] = { 0x1a, 0x16, 0x1c, 0 };   // the font's own looks like an o
	for (; *s; s++, x += 4) {
		const uint8_t *g = *s == 'a' ? a : font3x5[*s - ' '];
		for (int i = 0; i < 4; i++)
			for (int row = 0; row < 5; row++)
				if (x + i < FX_W && (g[i] >> row & 1))
					lv[row * FX_W + x + i] = 54;
	}
}

/* ms: a clock, for the light that runs along the bar. The bar is a tube: its
 * middle row is the brightest, and it gets brighter towards the end it has
 * reached. Lengths along it are in 1/16 LED, so nothing moves in jumps. */
static void charge_frame(int percent, int full, uint32_t ms, uint8_t *lv)
{
	enum { EMPTY = 4, GLOW = 9 * 16 };                     // the light reaches 9 LEDs to each side
	static const uint8_t shade[3] = { 30, 46, 20 };

	memset(lv, 0, FX_W * FX_H);
	percent = full ? 100 : percent < 0 ? 0 : percent > 97 ? 97 : percent; // the last LED is for "Full"
	charge_text(full ? "Full" : "Charging", 0, lv);

	int fill = percent * FX_W * 16 / 100, run = (int)(ms % 2200) * (FX_W * 16 + 2 * GLOW) / 2200 - GLOW;
	for (int x = 0; x < FX_W; x++) {
		int at = x * 16 + 8, part = fill - x * 16, d = at > run ? at - run : run - at;
		part = part < 0 ? 0 : part > 16 ? 16 : part;   // where it ends an LED is lit in part
		int along = full ? 256 : fill ? 90 + 166 * (at < fill ? at : fill) / fill : 0;
		int glow = d < GLOW ? (GLOW - d) * (GLOW - d) * 34 / (GLOW * GLOW) : 0;
		for (int row = 0; row < 3; row++) {
			int l = (shade[row] * along >> 8) + (row == 1 ? glow : glow * 3 / 4);
			l = l > 63 ? 63 : l < EMPTY ? EMPTY : l;
			lv[(FX_H - 3 + row) * FX_W + x] = EMPTY + ((l - EMPTY) * part >> 4);
		}
	}
}

#endif
