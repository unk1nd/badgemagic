/* Checks fw/src/greycal.h on a PC: for made-up column pairs, that every LED is
 * lit as long as its level asks for, and that no level is darker than the one
 * below. Build: cc -O2 -Ifw/src -o greycheck tools/greycheck.c */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "greycal.h"

int main(void)
{
	uint32_t pin[GREY_PINS][2], seed = 1;
	int bad = 0, most = 0, most_time = 0, least_time = 1 << 30;
	double worst = 0;

	/* each LED pin on its own bit, some on port A and some on B */
	for (int i = 0; i < GREY_PINS; i++) {
		pin[i][0] = i % 3 ? 0 : 1u << i;
		pin[i][1] = i % 3 ? 1u << i : 0;
	}
	for (int l = 1; l < GREY_LEVELS; l++)
		bad += grey_light[l] <= grey_light[l - 1];
	for (int t = 0; t < 2000000; t++) {
		uint8_t lv[11 * 44], want[GREY_PAIR];
		int d = t % 22, kind = t / 22 % 4;
		for (int r = 0; r < 11; r++) {
			seed = seed * 1664525u + 1013904223u;
			uint32_t x = seed >> 12;
			int l = x & 63, q = x >> 6 & 63;
			if (kind == 1 && (x & 0x7000))
				l = q = 0;
			if (kind == 2)
				l = q = t / 88 % 64;
			if (kind == 3)
				l = l > 31 ? 63 : 0, q = q % 5;
			want[2 * r] = lv[r * 44 + d * 2] = l;
			want[2 * r + 1] = lv[r * 44 + d * 2 + 1] = q;
		}
		if (d == 0) {
			uint8_t s = want[0];
			want[0] = want[1];
			want[1] = s;
		}
		grey_plan_t p;
		grey_plan(lv, 44, d, (const uint32_t (*)[2])pin, &p);
		double got[GREY_PAIR] = { 0 };
		uint32_t used = 0;
		for (int i = 0; i < p.n; i++) {
			uint32_t on = p.s[i].a | p.s[i].b;
			int n = __builtin_popcount(on) - 1;
			if (!(on >> d & 1) || p.s[i].strong != (n > 5) || n > GREY_PAIR)
				bad++;
			for (int k = 0; k < GREY_PAIR; k++)
				if (on >> (k < d ? k : k + 1) & 1)
					got[k] += (double)p.s[i].time * 4 / grey_time[n];
			used += p.s[i].time;
			most_time = p.s[i].time > most_time ? p.s[i].time : most_time;
			least_time = p.s[i].time < least_time ? p.s[i].time : least_time;
		}
		if (used + p.rest != GREY_PERIOD || p.rest < GREY_REST)
			bad++;
		most = p.n > most ? p.n : most;
		for (int k = 0; k < GREY_PAIR; k++) {
			double e = fabs(got[k] - grey_light[want[k]]);
			worst = e > worst ? e : worst;
		}
	}
	printf("%d wrong, largest error in light %.3f of 1020, at most %d steps, steps last %.1f to %.1f us\n",
		bad, worst, most, least_time / 60.0, most_time / 60.0);
	return bad || worst > 1.5;
}
