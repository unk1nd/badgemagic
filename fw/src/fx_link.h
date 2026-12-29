/* The end of the show: where to find it all, https://github.com/unk1nd/badgemagic
 * Part of fx.c, after fx_logo3d.h. The address comes in five pieces that fill the
 * display; each flies apart in space and its points build the next one. */

enum { LINK_WORDS = 5, LINK_IN = 2500, LINK_EACH = 2000, LINK_FLY = 750,
	LINK_OUT = LINK_IN + LINK_WORDS * LINK_EACH };

/* 44 columns each, top = bit 0 */
static const uint16_t link_word[LINK_WORDS][FX_W] = {
	{ 0, 0, 0, 0, 240, 1528, 1288, 1288, 2040, 1008, 0, 506, 506, 0, 8, 254, 510, 264, 0, 511, 511, 8, 8, 504, 496, 0, 248, 504, 256, 256, 504, 504, 0, 511, 511, 264, 264, 504, 240, 0, 0, 0, 0, 0 }, // github
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 384, 384, 0, 240, 504, 264, 264, 264, 0, 240, 504, 264, 264, 504, 240, 0, 504, 504, 8, 8, 504, 504, 8, 8, 504, 496, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, // .com
	{ 1792, 480, 60, 7, 0, 248, 504, 256, 256, 504, 504, 0, 504, 504, 8, 8, 504, 496, 0, 511, 511, 112, 216, 396, 260, 0, 2, 511, 511, 0, 504, 504, 8, 8, 504, 496, 0, 240, 504, 264, 264, 511, 511, 0 }, // /unk1nd
	{ 0, 0, 1792, 480, 60, 7, 0, 511, 511, 264, 264, 504, 240, 0, 192, 488, 296, 296, 504, 496, 0, 240, 504, 264, 264, 511, 511, 0, 240, 1528, 1288, 1288, 2040, 1008, 0, 240, 504, 296, 296, 312, 48, 0, 0, 0 }, // /badge
	{ 0, 0, 0, 0, 0, 504, 504, 8, 8, 504, 504, 8, 8, 504, 496, 0, 192, 488, 296, 296, 504, 496, 0, 240, 1528, 1288, 1288, 2040, 1008, 0, 506, 506, 0, 240, 504, 264, 264, 264, 0, 0, 0, 0, 0, 0 }, // magic
};
/* a cat in a disc, a column a number, top = bit 0 */
static const uint16_t link_cat[11] = { 508, 766, 642, 1287, 271, 15, 271, 1799, 898, 1022, 508 };

/* how many LEDs are lit in each word, and in the cat */
static const uint8_t link_lit[LINK_WORDS + 1] = { 151, 83, 171, 155, 124, 63 };

/* the next lit LED of a picture after (x, y), column by column */
static int link_next(const uint16_t *d, int w, int at)
{
	do
		at++;
	while (at < w * FX_H && !(d[at / FX_H] >> (at % FX_H) & 1));
	return at;
}

/* The points of picture a on their way to picture b; e: 0 to 256. Each has a
 * place of its own in space that it passes half way, by the kind of flight. */
static void link_fly(int from, int to, int kind, int e, uint8_t *out)
{
	const uint16_t *a = from == LINK_WORDS ? link_cat : link_word[from], *b = link_word[to];
	int aw = from == LINK_WORDS ? 11 : FX_W, bw = FX_W;
	int na = link_lit[from], nb = link_lit[to], n = na > nb ? na : nb;
	n = n > 130 ? 130 : n;                                 // more would take too long to draw
	int ia = link_next(a, aw, -1), ib = link_next(b, bw, -1), ka = 0, kb = 0;
	int far = fx_sin(e * 2) >> 6;                          // 0, 256 half way, 0
	int turn = ease(e, 0, 256) * 4, s = fx_sin(turn), c = fx_cos(turn);

	for (int k = 0; k < n; k++) {
		for (; ka < k * na / n; ka++)
			ia = link_next(a, aw, ia);
		for (; kb < k * nb / n; kb++)
			ib = link_next(b, bw, ib);
		uint32_t dice = hash32(k * 77 + kind);
		int ax = (ia / FX_H) * 16 + 8 + (FX_W - aw) * 8 - 352, ay = (ia % FX_H) * 16 + 8 - 88;
		int bx = (ib / FX_H) * 16 + 8 + (FX_W - bw) * 8 - 352, by = (ib % FX_H) * 16 + 8 - 88;
		int x = ax + ((bx - ax) * e >> 8), y = ay + ((by - ay) * e >> 8), z = 0, u;

		if (kind == 0) {                               // a ball of sparks bursts
			int w = dice & 1023, r = 120 + (dice >> 10 & 255);
			x += (r * fx_cos(w) >> 14) * far >> 7, y += (r * fx_sin(w) >> 14) * far >> 9;
			z = ((int)(dice >> 18 & 511) - 300) * far >> 8;
		} else if (kind == 1) {                        // the whole word whirls round once
			u = (x * c - z * s) >> 14, z = (x * s + z * c) >> 14, x = u;
			z += ((int)(dice & 255) - 128) * far >> 8;
			y += ((int)(dice >> 8 & 127) - 64) * far >> 8;
		} else if (kind == 2) {                        // a tornado
			int w = turn * 2 + (dice & 1023), r = 60 + (y + 88) * 2;
			u = r * fx_cos(w) >> 14, z = (r * fx_sin(w) >> 14) * far >> 8;
			x += (u - x) * far >> 8;
			y += ((int)(dice >> 10 & 63) - 32) * far >> 8;
		} else if (kind == 3) {                        // straight at us, and back
			z = -(int)(dice & 255) * far >> 8;
			x += ((int)(dice >> 8 & 255) - 128) * far >> 8;
			y += (fx_sin((dice >> 16 & 1023) + e * 3) * 60 >> 14) * far >> 8;
		} else {                                       // down a hole, and out of it
			int w = far * 3, keep = 256 - far * 15 / 16;
			u = (x * fx_cos(w) - y * 2 * fx_sin(w)) >> 14;
			y = ((x * fx_sin(w) >> 1) + y * fx_cos(w)) >> 14;
			x = u * keep >> 8, y = y * keep >> 8, z = far;
		}
		if (z < -330)
			continue;                              // past us
		int near = 256 * 420 / (420 + z), px = 352 + (x * near >> 8), py = 88 + (y * near >> 8);
		int l = 55 - z / 10;
		l = l < 12 ? 12 : l > 63 ? 63 : l;
		if (z >= -170) {
			dotf(out, px, py, l);
			continue;
		}
		px = (px - 8) >> 4, py = (py - 8) >> 4;        // close: a big one, 2 x 2
		if ((unsigned)px < FX_W - 1 && (unsigned)py < FX_H - 1) {
			uint8_t *o = out + py * FX_W + px;
			o[0] = o[1] = o[FX_W] = o[FX_W + 1] = l;
		}
	}
}

/* the disc with the cat, turned by a about its upright axis; size 256 = 11 LEDs */
static void link_coin(int a, int size, int l, uint8_t *out)
{
	int c = fx_cos(a), wide = (c < 0 ? -c : c) * size >> 14, edge = size * (fx_sin(a) < 0 ? -fx_sin(a) : fx_sin(a)) >> 16;
	wide = wide < 20 ? 20 : wide;
	for (int x = 0; x < FX_W; x++) {
		int dx = x * 16 + 8 - 352, u = (dx * 256 / wide) + 88;
		for (int y = 0; y < FX_H; y++) {
			int v = ((y * 16 + 8 - 88) * 256 / size) + 88;
			if (v < 0 || v >= 176)
				continue;
			int i = y * FX_W + x;
			if (u >= 0 && u < 176) {
				int lit = link_cat[u >> 4] >> (v >> 4) & 1, sheen = (u + v / 2 - (a & 511)) & 511;
				int in = v >= 32 && v < 160 && u >= 16 && u < 160;
				if (lit)
					out[i] = sheen < 64 ? 63 - (sheen < 32 ? 32 - sheen : sheen - 32) * (63 - l) / 32 : l;
				else if (in)
					out[i] = 0;                // the cat is dark, whatever is behind
			} else if (u >= -edge * 256 / wide && u < 176 + edge * 256 / wide && v > 40 && v < 136)
				out[i] = 17;                       // its rim
		}
	}
}

/* 14.2 s */
static void link_show(int t, uint8_t *out)
{
	uint8_t *front = scratch.bytes[0], *beams = scratch.bytes[1];
	int k = t < LINK_IN ? -1 : (t - LINK_IN) / LINK_EACH, u = t - LINK_IN - k * LINK_EACH;

	fine = 1;
	if (!polar_ok)
		polar_init();
	if (t < LINK_IN) {
		/* the coin comes spinning out of the deep, and stops with a flash */
		int left = 1500 - t, size = t < 1500 ? 30 + (int)(226LL * t * t / 2250000) : 256;
		bg_warp(t * 2, 38, out);
		if (t >= 1500 && t < 1900)
			for (int y = 0; y < FX_H; y++)
				for (int x = 0; x < FX_W; x++) {
					int dx = x * 2 - 43, dy = (y * 2 - 10) * 2, r = (int)root(dx * dx + dy * dy), q = r - (t - 1500) / 7;
					q = 63 - (q < 0 ? -q : q) * 9;
					if (q > out[y * FX_W + x])
						out[y * FX_W + x] = q;
				}
		link_coin(left > 0 ? left * left / 900 : (t - 1500) / 40, size, 54, out);
		return;
	}
	if (t >= LINK_OUT) {
		/* all of it falls into one point, which bursts */
		u = t - LINK_OUT;
		if (u < 600)
			link_fly(LINK_WORDS - 1, LINK_WORDS - 1, 4, u * 128 / 600, out);
		if (u >= 450 && u < 800)
			disc(352, 88, 10 + (u - 450) / 8, 15, out);
		if (u >= 800) {
			int r0 = (u - 800) / 8;
			for (int y = 0; y < FX_H; y++)
				for (int x = 0; x < FX_W; x++) {
					int dx = x * 2 - 43, dy = y * 2 - 10, r = (int)root(dx * dx + dy * dy * 4), q = r0 - r;
					int l = q < 0 ? 0 : q < 4 ? 63 : 58 - q * 2 - (u - 800) / 24;
					if (l > 0)
						out[y * FX_W + x] = l;
				}
			for (int j = 0; j < 6; j++)
				sparks(22, 5, 8, u - 800 - j * 40, burst_seed + j, out);
		}
		fade_all(t, LINK_OUT + 1300, LINK_OUT + 1700, out);
		return;
	}

	switch (k) {
	case 0: bg_warp(t, 63, out); break;
	case 1: bg_vortex(t, 63, out); break;
	case 2: bg_storm(t, 63, out); break;
	case 3: bg_fire(t, 63, out); break;
	default: bg_rays(t, 63, out);
	}
	memset(&scratch, 0, sizeof(scratch));
	scratch_logo = 0;
	if (u < LINK_FLY) {
		link_fly(k ? k - 1 : LINK_WORDS, k, k, ease(u, 0, LINK_FLY), beams);
	} else {
		/* it stands: a flash as it locks in, then a light that runs over it */
		int on = u - LINK_FLY, run = on / 12 - 12;
		for (int x = 0; x < FX_W; x++)
			for (int y = 0; y < FX_H; y++)
				if (link_word[k][x] >> y & 1) {
					int q = x + y - run;
					q = 13 - (q < 0 ? -q : q) * 3;          // the light
					front[y * FX_W + x] = on < 240 ? 63 - on / 20 : 50 + (q < 0 ? 0 : q);
				}
		for (int j = 0; j < 4; j++)                    // sparks at both ends
			sparks(j & 1 ? FX_W - 1 : 0, 3 + j, 6, on, burst_seed + k * 9 + j, beams);
	}
	compose(front, beams, u < LINK_FLY ? 3 : 5, out);
}
