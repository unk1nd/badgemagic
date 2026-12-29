/* Brightness of the grey levels, corrected for how the LEDs behave.
 *
 * The LEDs of a column pair share one driving pin, so each gives less light
 * the more of them are lit with it: a lone LED gives about 1.9 times the
 * light of one among 22. And the eye tells dark levels apart far better than
 * bright ones, so equal steps of light look crowded at the bright end.
 *
 * The on-times come from measurements with a camera on one B1144C-type badge
 * (USB-C, two keys, LED line T on PB6), made by the badgefun project:
 *   https://github.com/taxfromdk/badgefun  (src/gray_cal.h, commit 371cd57)
 *   Apache License 2.0
 * Changed here: badgefun lights eight periods in powers of two. This lights
 * one step per level in use instead, on top of each other, so a higher level is
 * always lit longer than a lower one. The time of a step is taken from the
 * four longest periods of that table, which are in line with each other.
 *
 * No hardware in here, so that a PC can check it too (tools/greycheck.c). */
#ifndef __GREYCAL_H__
#define __GREYCAL_H__

#include <stdint.h>

#define GREY_LEVELS  (64)
#define GREY_PAIR    (22)            // LEDs in a column pair
#define GREY_PINS    (23)
/* The tables are read by the display interrupt all the time: keep them in RAM.
 * Without this the compiler sees they never change and leaves them in flash. */
#ifdef __riscv
#define GREY_RAM     __attribute__((section(".data.grey")))
#else
#define GREY_RAM
#endif

#define GREY_MHZ     (60)            // timer counts in 1 us

/* One column pair, lit part and dark rest together. The same for every
 * picture, so the brightness of an LED does not depend on the others:
 * 22 x 578 us = 12.7 ms, about 78 sweeps a second. */
#define GREY_PERIOD  (578 * GREY_MHZ)
#define GREY_REST    (12 * GREY_MHZ) // at least this long dark, to work out the next pair

#define GREY_SHORT   (6 * GREY_MHZ)  // a step shorter than this is waited out

/* Light of each level, full = 1020. It looks like even steps (light = seen x
 * seen); level 4 is the darkest that shows well, below it goes evenly to 0. */
static uint16_t grey_light[GREY_LEVELS] GREY_RAM = {
	0, 5, 10, 14, 19, 24, 29, 34, 39, 46, 52, 59, 66, 74, 82, 91,
	100, 110, 120, 130, 141, 152, 164, 176, 189, 202, 215, 229, 244, 258, 274, 289,
	305, 322, 339, 356, 374, 392, 411, 430, 450, 470, 490, 511, 532, 554, 576, 599,
	622, 646, 669, 694, 719, 744, 769, 796, 822, 849, 876, 904, 933, 961, 990, 1020
};

/* Timer counts for four units of light with n LEDs lit together. Up to 5 the
 * pins drive with normal strength, from 6 on with full strength. */
static uint8_t grey_time[GREY_PAIR + 1] GREY_RAM = {
	0, 66, 81, 97, 112, 122,
	69, 74, 79, 83, 83, 90, 92, 97, 102, 106, 109, 113, 115, 120, 122, 124, 129
};

/* A step: these pins of port A and B are on, for so many timer counts */
typedef struct {
	uint32_t a, b;               // the pin that drives the pair among them
	uint16_t time;
	uint8_t strong;
} grey_step_t;

typedef struct {
	int n;                       // steps in use, 0: the pair stays dark
	uint32_t rest;               // timer counts dark after them
	grey_step_t s[GREY_PAIR];
} grey_plan_t;

/* Work out the steps of column pair d of the picture lv (levels row by row,
 * "wide" LEDs a row). pin: port A and B masks of the 23 LED pins. Pin d drives
 * the pair; the others light, in order, row 0 left, row 0 right, row 1 left ...
 * (in the first pair the two LEDs of row 0 are switched). The brightest LEDs
 * first, then the others join. */
static inline __attribute__((always_inline))
void grey_plan(const volatile uint8_t *lv, int wide, int d, const uint32_t (*pin)[2], grey_plan_t *p)
{
	union { uint8_t b[GREY_LEVELS]; uint32_t w[GREY_LEVELS / 4]; } head; // LEDs of a level: the first + 1 ...
	uint8_t next[GREY_PAIR + 1];                                         // ... and the one after each
	uint32_t on_a = pin[d][0], on_b = pin[d][1], used = 0;
	int lit = 0, was = 0;
	grey_step_t *s = p->s;

	for (int i = 0; i < GREY_LEVELS / 4; i++)
		head.w[i] = 0;
	lv += d * 2;
	for (int k = 0; k < GREY_PAIR; k += 2, lv += wide) {
		int first = d == 0 && k == 0, l = lv[first] & 63, r = lv[!first] & 63;
		next[k + 1] = head.b[l], head.b[l] = k + 1;
		next[k + 2] = head.b[r], head.b[r] = k + 2;
	}
	for (int l = GREY_LEVELS - 1; l > 0; l--) {
		int k = head.b[l];
		if (!k)
			continue;
		if (lit) {                   // the step before lasts for the light between the two
			uint32_t t = ((uint32_t)(was - grey_light[l]) * grey_time[lit] + 2) >> 2;
			s->time = t;
			used += t;
			s++;
		}
		for (; k; k = next[k]) {
			const uint32_t *m = pin[k - 1 < d ? k - 1 : k];
			on_a |= m[0];
			on_b |= m[1];
			lit++;
		}
		was = grey_light[l];
		s->a = on_a;
		s->b = on_b;
		s->strong = lit > 5;
	}
	if (lit) {
		uint32_t t = ((uint32_t)was * grey_time[lit] + 2) >> 2;
		s->time = t;
		used += t;
		s++;
	}
	p->n = s - p->s;
	p->rest = used + GREY_REST < GREY_PERIOD ? GREY_PERIOD - used : GREY_REST;
}

#endif
