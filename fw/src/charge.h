/* The charging screen: "Charging" or "Full", and a bar three LEDs high that
 * fills from left to right. No hardware in here, so that a PC can draw it too
 * (tools/chargesim.c). lv: levels 0 to 15, row by row. */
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
					lv[row * FX_W + x + i] = 13;
	}
}

/* ms: a clock, for the light that runs along the bar */
static void charge_frame(int percent, int full, uint32_t ms, uint8_t *lv)
{
	static const uint8_t shade[3] = { 9, 12, 7 };

	memset(lv, 0, FX_W * FX_H);
	percent = full ? 100 : percent < 0 ? 0 : percent > 97 ? 97 : percent; // the last LED is for "Full"
	charge_text(full ? "Full" : "Charging", 0, lv);

	int fill = percent * FX_W * 16 / 100, run = (int)(ms % 2200) * (FX_W + 20) / 2200 - 10;
	for (int x = 0; x < FX_W; x++) {
		int part = fill - x * 16, d = x > run ? x - run : run - x;
		part = part < 0 ? 0 : part > 16 ? 16 : part;   // where it ends an LED is lit in part
		for (int row = 0; row < 3; row++) {
			int l = shade[row] + (d < 6 ? 6 - d : 0);
			l = l > 15 ? 15 : l;
			lv[(FX_H - 3 + row) * FX_W + x] = 1 + ((l - 1) * part >> 4);
		}
	}
}

#endif
