/* Thirty scenes for the 40th Chaos Communication Congress, "Model Citizens";
 * part of fx.c, after fx_scenes.h. The first nine use its name or its design
 * (events.ccc.de/congress/2026/infos/styleguide, CC0), the others are effects. */

/* 4, 0, C and 3, each 9 wide and 11 high */
enum { ALL_ = 0x1ff, SIDES = 0x1c7, LEFT = 0x1c0, RIGHT = 7, ARM = 0x7f };
static const uint16_t c3_rows[4][11] = {
	{ SIDES, SIDES, SIDES, SIDES, SIDES, ALL_, ALL_, RIGHT, RIGHT, RIGHT, RIGHT },
	{ ALL_, ALL_, SIDES, SIDES, SIDES, SIDES, SIDES, SIDES, SIDES, ALL_, ALL_ },
	{ ALL_, ALL_, LEFT, LEFT, LEFT, LEFT, LEFT, LEFT, LEFT, ALL_, ALL_ },
	{ ALL_, ALL_, RIGHT, RIGHT, ARM, ARM, ARM, RIGHT, RIGHT, ALL_, ALL_ } };

/* is there light at x (0 to 41), y (0 to 10) of the four together? */
static int c3_at(int x, int y)
{
	if ((unsigned)x >= 42 || (unsigned)y >= 11 || x % 11 > 8)
		return 0;
	return c3_rows[x / 11][y] >> (8 - x % 11) & 1;
}

/* one of them, its middle at (cx, cy) in 1/16 LED, size 256 = as it is */
static void c3_letter(int n, int cx, int cy, int size, int a, int l, uint8_t *out)
{
	int inv = 65536 / (size < 8 ? 8 : size), s = fx_sin(a), c = fx_cos(a);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = (x * 16 + 8 - cx) * inv >> 8, dy = (y * 16 + 8 - cy) * inv >> 8;
			if (dx < -130 || dx > 130)
				continue;
			int u = ((dx * c + dy * s) >> 14) + 72, v = ((dy * c - dx * s) >> 14) + 88;
			if (u >= 0 && v >= 0 && u < 144 && v < 176 && (c3_rows[n][v >> 4] >> (8 - (u >> 4)) & 1))
				out[y * FX_W + x] = l;
		}
}

static void c3_word(int l, int gleam, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < 42; x++)
			if (c3_at(x, y))
				out[y * FX_W + x + 1] = x + y / 2 - gleam > -3 && x + y / 2 - gleam < 3 ? 15 : l;
}

/* The cube of the logo: first the eye on its top, then its two sides. 8.5 s */
static void c_cube(int t, uint8_t *out)
{
	int down = ease(t, 2600, 3700), corner = 352 + (fx_sin((t - 3700) / 6) * go(t, 3700, 4500, 0, 150) >> 14);
	int look = t < 900 ? 0 : t < 1700 ? -90 * ease(t, 900, 1100) >> 8 : -90 + (180 * ease(t, 1700, 1900) >> 8);
	int lid = t > 2250 && t < 2450 ? 4 : go(t, 100, 500, 1, 16);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int v = y * 16 + 8 - 88 + down, dx = x * 16 + 8 - corner, l = 0;
			if (v < 100) {                                // the top
				int ax = dx < 0 ? -dx : dx, ay = v < 0 ? -v : v;
				int px = dx - look, py = v;
				if (ax + ay * 4 * 16 / lid < 352)
					l = px * px + py * py * 9 / 4 < 60 * 60 ? 0 : 11;
				px += 20, py += 20;
				if (l == 0 && px * px + py * py < 200 && lid > 10)
					l = 15;
			} else {
				int left = dx < 0, wide = left ? corner : 704 - corner, off = left ? -dx : dx;
				int near = 230 - 46 * off / wide;     // the edge that comes at us is the longest
				int w = (v - 256 - 14 + 30 * off / wide) * 256 / near + 88, u = off * 21 / wide;
				if (w >= 0 && w < 176 && c3_at(left ? 20 - u : 21 + u, w >> 4))
					l = left ? 5 + 6 * wide / 704 : 9 + 9 * wide / 704;
				l = l > 15 ? 15 : l;
			}
			out[y * FX_W + x] = l;
		}
	fade_all(t, 8100, 8500, out);
}

/* The eye of the logo wakes, looks about, and lets us in. 8 s */
static void c_eye(int t, uint8_t *out)
{
	int in = t > 5000 ? (t - 5000) * (t - 5000) / 1500 : 0, size = 256 + in * 3, high = 66;
	int look = t < 1500 ? 0 : t < 2500 ? -62 * ease(t, 1500, 1680) >> 8 : t < 3700 ? -62 + (124 * ease(t, 2500, 2680) >> 8)
			: 62 - (62 * ease(t, 3700, 3900) >> 8);
	if ((t > 2300 && t < 2480) || (t > 4300 && t < 4430) || (t > 4560 && t < 4690))
		high = 8;
	else if (t < 1100)
		high = go(t, 500, 1100, 3, 66);
	if (t > 6000) {                                        // what it has inside
		int z = go(t, 6000, 6700, 60, 256);
		for (int k = 0; k < 4; k++)
			c3_letter(k, 352 + (k * 176 - 264) * z / 256, 88, z, 0, go(t, 6000, 6700, 3, 14), out);
		fade_all(t, 7600, 8000, out);
		return;
	}
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = (x * 16 + 8 - 352) * 256 / size, dy = (y * 16 + 8 - 104) * 256 / size;
			int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, px = dx - look, l = 0;
			if (ax * high + ay * 210 < 210 * high) {
				int q = px * px + dy * dy * 5 / 4;
				l = q < 42 * 42 ? 0 : q < 56 * 56 ? 6 : 13;
				if (!l && (px + 18) * (px + 18) + (dy + 16) * (dy + 16) < 90)
					l = 15;
			} else if (high > 40 && dy < -14) {           // its three lashes
				int slant = ax * 11 / 16 + dy;         // the outer ones stand at an angle
				if (ax < 13 && dy < -72)
					l = 10;
				else if (ax > 84 && ax < 150 && dy < -44 && slant < -8 + 26 && slant > -12 - 8)
					l = 10;
			}
			out[y * FX_W + x] = l;
		}
}

/* A model kit: the parts are cut from their frame and put together. 8 s */
static void c_kit(int t, uint8_t *out)
{
	int in = 704 - (704 * ease(t, 0, 1100) >> 8), gone = go(t, 4500, 5000, 0, 200);
	if (gone < 200)
		for (int x = 0; x < FX_W; x++) {                   // the frame
			int u = x * 16 - in;
			if (u < 0)
				continue;
			plot(out, x, 0 - (gone >> 4), 4), plot(out, x, 10 + (gone >> 4), 4);
			if (x % 11 == 10 && gone == 0)
				for (int y = 0; y < FX_H; y++)
					plot(out, x, y, 4);
		}
	for (int k = 0; k < 4; k++) {
		int cut = 1500 + k * 700, u = t - cut, cx = 88 + k * 176 + in, cy = 88;
		if (u < 0) {
			c3_letter(k, cx, cy, 170, 0, 5, out);
			if (!in)
				box(5 + k * 11, 1, 1, 1, 5, out), box(5 + k * 11, 9, 1, 1, 5, out);
		} else {
			int size = u < 260 ? go(u, 0, 260, 170, 400) : go(u, 260, 520, 400, 256);
			c3_letter(k, cx, cy, size, u < 520 ? 1024 * u / 520 : 0, u < 520 ? 9 : u < 640 ? 15 : 11, out);
		}
		for (int q = 0; q < 2; q++)
			sparks(5 + k * 11, 1 + q * 8, 5, u, burst_seed + k * 2 + q, out);
		for (int q = 0; q < 4; q++)
			sparks(2 + k * 11 + q * 2, 9, 4, u - 520, burst_seed + 40 + k * 4 + q, out);
	}
	if (t > 5000)
		c3_word(t < 5100 ? 15 : 11, (t - 5200) / 14 % 90, out);
	fade_all(t, 7600, 8000, out);
}

static const char *const rocket[] = {
	".aa...............", "..aaa.............", "...aaaaaaaaaa.....", ".55aaaaf0f0faaa...", ".55aaaafffffaaaac.",
	".55aaaaf000faaa...", "...aaaaaaaaaa.....", "..aaa.............", ".aa..............." };

/* The rocket flies by, and leaves something behind. 8 s */
static void c_rocket(int t, uint8_t *out)
{
	int x = t < 2600 ? -20 + 34 * ease(t, 200, 2600) / 256 : 14 + (t - 2600 > 900 ? (t - 3500) * (t - 3500) / 14000 : 0);
	int y = 1 + (fx_sin(t) * 9 >> 18), fast = t < 3500 ? 3 : 3 + (t - 3500) / 200;
	if (t > 3500 && x < 14)
		x = 14;
	for (int i = 0; i < 16; i++) {                        // stars drawn out by the speed
		uint32_t q = hash32(i + 60);
		int len = 1 + fast * (1 + i % 3) / 4, sx = (int)(((q & 0xffff) + (100000 - t) * (1 + i % 3) / 22) % (FX_W + 12)) - 6;
		if (t < 5000)
			for (int k = 0; k < len; k++)
				plot(out, sx + k, q >> 16 & 15, 2 + i % 3 * 2);
	}
	if (t > 3500)                                          // out of the smoke
		for (int yy = 0; yy < FX_H; yy++)
			for (int xx = 0; xx < 42; xx++) {
				int since = x - 2 - xx;
				if (since < 0 || x < 15)
					continue;
				int hot = 15 - since / 3 - (t > 4800 ? 15 : 0), l = c3_at(xx, yy) ? 12 : 0;
				int smoke = since < 14 ? (int)(hash32(yy * 64 + xx + t / 50 * 4096) % 9) * (14 - since) / 14 : 0;
				l = l > hot ? l : c3_at(xx, yy) ? hot : l;
				out[yy * FX_W + xx + 1] = l > smoke ? l : smoke;
			}
	for (int k = 0; k < 26 && x < 60; k++) {               // the flame
		int age = (t + k * 31) % 260, dy = (int)(hash32(k + t / 260 * 32) & 63) - 32;
		dot(out, x * 16 + 8 - age * (5 + fast) / 9, y * 16 + 72 + dy * (age + 60) / 240, 15 - age * 11 / 260);
	}
	if (x < FX_W)
		art(rocket, 9, x, y, out);
	if (t > 5600)
		c3_word(12, (t - 5600) / 12 % 90, out);
	fade_all(t, 7600, 8000, out);
}

/* one card: digit n, the next one falling over it; f: 0 to 255 */
static void flap(int x0, int n, int next, int f, int l, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int from = y, which = next;
		if (y < 5) {
			if (f < 128 && 5 - y <= 5 * (128 - f) / 128)
				from = 5 - (5 - y) * 128 / (128 - f), which = n;
		} else if (y > 5) {
			which = n;
			if (f > 128 && y - 5 <= 5 * (f - 128) / 128)
				from = 5 + (y - 5) * 128 / (f - 128), which = next;
		} else {
			which = f < 128 ? n : next;
		}
		from = from < 0 ? 0 : from > 10 ? 10 : from;
		for (int x = 0; x < 10; x++) {
			int lit = x > 1 && x < 8 && from > 0 && from < 10 && (big_digit[which][from - 1] >> (7 - x) & 1);
			out[y * FX_W + x0 + x] = lit ? (y == 5 ? l * 2 / 3 : l) : y == 5 ? 0 : 2;
		}
	}
}

/* All the congresses so far, on a board as in a railway station. 8.5 s */
static void c_flip(int t, uint8_t *out)
{
	int e = ease(t, 500, 5600), at = 256 + (39 * e), n = at >> 8, f = n >= 40 ? 0 : at & 255, m = n + 1;
	int l = n >= 40 ? 15 : 12;
	f = f < 100 ? 0 : (f - 100) * 256 / 156;               // it rests between two
	flap(1, n / 10, n >= 40 ? 4 : m / 10, n / 10 == m / 10 || n >= 40 ? 0 : f, l, out);
	flap(12, n % 10, n >= 40 ? 0 : m % 10, f, l, out);
	flap(23, 10, 10, 0, l, out);
	flap(34, 3, 3, 0, l, out);
	int u = t - 5600;
	for (int k = 0; k < 10; k++)
		sparks(2 + k * 4, 6, 7, u - (k * 7 % 5) * 90, burst_seed + k, out), sparks(2 + k * 4, 6, 7, u - 900 - (k * 3 % 5) * 90, burst_seed + k + 20, out);
	if (u > 0)
		for (int x = 0; x < FX_W; x++)                 // lamps run round it
			plot(out, x, 0, (x + t / 60) % 6 < 2 ? 13 : 0), plot(out, x, 10, (x + 60 - t / 60 % 6) % 6 < 2 ? 13 : 0);
	fade_all(t, 8100, 8500, out);
}

/* Dark letters before a wall of fire; then the fire is in the letters. 8 s */
static void c_fire(int t, uint8_t *out)
{
	int in = go(t, 3600, 5000, 0, 256), out_ = 256 - in;
	bg_fire(t, 14, out);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int i = y * FX_W + x, l = out[i], lit = c3_at(x - 1, y);
			int base = 5 + y * 2 / 3, wall = go(t, 0, 900, 0, 15) + y * 2 >= 15 ? (l > base ? l : base) + (int)(hash32(i + t / 80 * 512) & 1) : 0;
			int heat = 9 + (int)(hash32(i + t / 90 * 512) & 1) + l / 3;
			if (lit)
				l = heat * in >> 8;
			else if (c3_at(x, y) || c3_at(x - 2, y))
				l = wall * out_ >> 8;
			else
				l = wall * (out_ + 20) / 276;
			out[i] = l > 15 ? 15 : l;
		}
	for (int k = 0; k < 12; k++) {                        // embers
		int age = (t + k * 211) % 1500, x = hash32(k + (t + k * 211) / 1500 * 16) % 44;
		dot(out, x * 16 + (fx_sin(age + k * 99) * 14 >> 14), 176 - age / 8, 12 - age / 140);
	}
	fade_all(t, 7600, 8000, out);
}

/* Dust from a galaxy settles into letters, and the wind takes it. 8 s */
static void c_dust(int t, uint8_t *out)
{
	enum { WIND = 5400 };
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < 42; x++) {
			if (!c3_at(x, y))
				continue;
			uint32_t q = hash32(y * 64 + x + 5);
			int late = 1200 + (q & 1023), px = x * 16 + 24, py = y * 16 + 8, l = 12, e = ease(t, late, late + 1500);
			if (e < 256) {
				int r = 40 + (q >> 10 & 255) * 5 / 4, a = (q >> 18 & 511) * 2 / 8 * 4 + r * 2 + t / 3;
				a += (q >> 20 & 1) * 512;
				int sx = 352 + (r * fx_cos(a) >> 14), sy = 88 + (r * fx_sin(a) * 5 / 16 >> 14);
				px = sx + ((px - sx) * e >> 8), py = sy + ((py - sy) * e >> 8);
				l = 5 + (e * 7 >> 8) + (q >> 28) / 4;
				if (q % 3 && e < 70)                   // not all of them are seen from afar
					continue;
			}
			int u = t - WIND - x * 22 - (int)(q >> 22 & 255);
			if (u > 0) {
				px += u * u / 1800 + u / 9, py += (fx_sin(u + (q & 1023)) * u / 28 >> 14) - u / 30;
				l = 13 - u / 110;
			}
			if (l > 0 && px < 720 && (e == 256 && u <= 0))
				out[y * FX_W + x + 1] = l;
			else if (l > 0 && px < 720)
				dot(out, px, py, l);
		}
}

static const char *const citizen[3][10] = {
	{ ".aaaaa.", ".a0a0a.", ".aaaaa.", "...a...", "aaaaaaa", "a.aaa.a", "a.aaa.a", "..aaa..", "..a.a..", ".aa.aa." },
	{ ".aaaaa.", ".a0a0a.", ".aaaaa.", "...a...", "aaaaaaa", "a.aaa.a", "a.aaa.a", "..aaa..", ".a..a..", ".a...a." },
	{ ".aaaaa.", "aa0a0aa", "a.aaa.a", "a..a..a", "aaaaaaa", "..aaa..", "..aaa..", "..aaa..", ".a...a.", "a.....a" } };

/* Model citizens walk in step. One of them has another idea. 9 s */
static void c_citizens(int t, uint8_t *out)
{
	enum { HALT = 3300, DANCE = 4000, ALL = 5300 };
	int gone = t < HALT ? 15 + t * 45 / HALT : 60, end = t > 8300 ? (t - 8300) / 12 : 0;
	for (int k = 0; k < 5; k++) {
		int x = 0 + k * 9 + 60 - gone, other = k == 2, pose = t < HALT ? (t / 190) & 1 : 0, hop = 0, l = 5;
		int far = k < 2 ? 2 - k : k - 2, since = t - (other ? DANCE : ALL + far * 260);
		if (since > 0) {
			int u = since % 460;
			hop = u < 330 ? u * (330 - u) / 6800 : 0;
			pose = u < 330 ? 2 : 0, l = other ? 14 : 10;
		}
		if (other && t > HALT)
			l = 14;
		for (int y = 0; y < 10; y++)
			for (int i = 0; i < 7; i++) {
				char c = citizen[pose][y][i];
				if (c != '.')
					box(x + i, y + 1 - hop + end, 1, 1, c == '0' ? 0 : y < 3 ? l + 1 : l, out);
			}
		if (other)
			box(x + 3, 0 - hop + end, 1, 1, 15, out);      // a horn, as unicorns have
		if (t > HALT && !other && since <= 0) {            // they turn their eyes
			box(x + 2, 2, 3, 1, l + 1, out);
			box(k < 2 ? x + 3 : x + 1, 2, 1, 1, 0, out), box(k < 2 ? x + 5 : x + 3, 2, 1, 1, 0, out);
		}
	}
	if (t > ALL)
		for (int k = 0; k < 18; k++) {                // confetti
			int age = t - ALL - k * 90, y = age * (3 + k % 3) / 60;
			if (age > 0)
				dot(out, (hash32(k + age / 1000) % 44) * 16 + (fx_sin(age + k * 100) * 12 >> 14), y % 190, 6 + k % 3 * 4);
		}
	fade_all(t, 8600, 9000, out);
}

/* Letters pressed into metal, and a lamp that wanders over them. 8 s */
static void c_bump(int t, uint8_t *out)
{
	int lx = 352 + (fx_sin(t / 5) * 330 >> 14), ly = 88 + (fx_sin(t / 3 + 100) * 90 >> 14);
	int8_t high[FX_H + 2][FX_W + 2];
	fine = 1;
	for (int y = 0; y < FX_H + 2; y++)
		for (int x = 0; x < FX_W + 2; x++)
			high[y][x] = c3_at(x - 2, y - 1) * 4 + c3_at(x - 3, y - 1) + c3_at(x - 1, y - 1) + c3_at(x - 2, y) + c3_at(x - 2, y - 2);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = lx - x * 16 - 8, dy = ly - y * 16 - 8, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			int far = ax > ay ? ax + ay / 2 : ay + ax / 2, near = 256 - far * 2 / 3;
			int sx = high[y + 1][x + 2] - high[y + 1][x], sy = high[y + 2][x + 1] - high[y][x + 1];
			near = near < 0 ? 0 : near;
			// the letters stand out; what is behind them only shows by the lamp
			int l = high[y + 1][x + 1] > 4 ? (near + 90) * 63 / 400 : near > 90 ? (near - 90) / 20 : 0;
			l -= (sx * dx + sy * dy) * near / (far + 40) / 31;
			out[y * FX_W + x] = l < 0 ? 0 : l > 63 ? 63 : l;
		}
	fade_all(t, 7600, 8000, out);
}

/* ---- effects ---- */

/* a ball of 3 x 3 LEDs with its depth; deep: what is nearer than that stays */
static void bead(int x, int y, int z, int l, int16_t *deep, uint8_t *out)
{
	int cx = x >> 4, cy = y >> 4;
	for (int j = -1; j <= 1; j++)
		for (int i = -1; i <= 1; i++) {
			int px = cx + i, py = cy + j, k = py * FX_W + px, m = i || j ? 1 : l;
			if ((unsigned)px >= FX_W || (unsigned)py >= FX_H || z - (i || j ? 0 : 60) >= deep[k])
				continue;
			deep[k] = z - (i || j ? 0 : 60);
			out[k] = m < 1 ? 1 : m > 15 ? 15 : m;
		}
}

/* A rope tied in a trefoil knot, tumbling. */
static void e_knot(int t, uint8_t *out)
{
	int16_t *deep = scratch.deep;
	scratch_logo = 0;
	int s = fx_sin(t / 5), c = fx_cos(t / 5);
	for (int i = 0; i < FX_W * FX_H; i++)
		deep[i] = 32767;
	for (int k = 0; k < 128; k++) {
		int a = k * 8, x = fx_sin(a + t / 9) + 2 * fx_sin(2 * a + t / 9), y = fx_cos(a + t / 9) - 2 * fx_cos(2 * a + t / 9), z = -fx_sin(3 * a) * 3 / 2;
		int v = (y >> 7) * (c >> 7) >> 7, w = (y >> 7) * (s >> 7) >> 7;      // tilt about the long axis
		v -= (z >> 7) * (s >> 7) >> 7, w += (z >> 7) * (c >> 7) >> 7;
		int l = 9 - w / 40 + ((k + t / 60) % 16 < 3 ? 4 : 0);              // light runs along it
		bead(352 + (x >> 7) * 260 / 384, 88 + v * 78 / 384, w, l < 3 ? 3 : l, deep, out);
	}
}

/* Drops of mercury melt into each other. */
static void e_metaballs(int t, uint8_t *out)
{
	int16_t *f = scratch.deep;
	scratch_logo = 0;
	int bx[5], by[5];
	for (int k = 0; k < 5; k++)
		bx[k] = 352 + (fx_sin(t / (5 + k) + k * 200) * (300 - k * 20) >> 14), by[k] = 88 + (fx_sin(t / (4 + k % 3) + k * 330) * 66 >> 14);
	for (int i = 0; i < FX_W * FX_H; i++) {
		int x = i % FX_W * 16 + 8, y = i / FX_W * 16 + 8, sum = 0;
		for (int k = 0; k < 5; k++) {
			int dx = x - bx[k], dy = y - by[k];
			sum += (380 + k * 60) * 512 / (dx * dx + dy * dy + 260);
		}
		f[i] = sum;
	}
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int i = y * FX_W + x, v = f[i];
			if (v < 60)
				continue;
			int gx = f[x < FX_W - 1 ? i + 1 : i] - f[x ? i - 1 : i], gy = f[y < FX_H - 1 ? i + FX_W : i] - f[y ? i - FX_W : i];
			int l = 6 + (gx + gy * 2) * 7 / (v + 60);             // lit from the upper left
			if (v < 74)
				l = l * 2 / 3;
			out[i] = l < 1 ? 1 : l > 15 ? 15 : l;
		}
}

/* By night over a city, its windows lit. */
static void e_city(int t, uint8_t *out)
{
	int px = t * 5 / 16 + 77, py = 128 + 20 * 256 + (fx_sin(t / 9) * 60 >> 14), turn = fx_sin(t / 8) * 60 >> 14;
	int c = fx_cos(turn), s = fx_sin(turn);
	stars(10, 2024, t, out);
	for (int x = 0; x < FX_W; x++) {
		int cam = (2 * x + 1 - FX_W) * 330 / FX_W, rx = c - (s * cam >> 8), ry = s + (c * cam >> 8);
		int mx = px >> 8, my = py >> 8, low = FX_H, side = 0;
		int gx = rx > -8 && rx < 8 ? 1 << 19 : (1 << 22) / (rx < 0 ? -rx : rx), gy = ry > -8 && ry < 8 ? 1 << 19 : (1 << 22) / (ry < 0 ? -ry : ry);
		int nx = (rx < 0 ? px & 255 : 256 - (px & 255)) * gx >> 8, ny = (ry < 0 ? py & 255 : 256 - (py & 255)) * gy >> 8;
		for (int k = 0; k < 15 && low > 0; k++) {
			int d;
			if (nx < ny)
				d = nx, nx += gx, mx += rx < 0 ? -1 : 1, side = 0;
			else
				d = ny, ny += gy, my += ry < 0 ? -1 : 1, side = 1;
			uint32_t q = hash32(mx * 71 + my * 1013);
			if (my == 20 || (q & 3) == 0 || d < 40)
				continue;                              // a street, or a park
			int tall = 40 + (q >> 4) % 330, top = 64 + (270 - tall) * 150 / d, foot = 64 + 270 * 150 / d;
			int u = (side ? px + (int)((int64_t)d * rx >> 14) : py + (int)((int64_t)d * ry >> 14)) & 255;
			int y0 = top < 0 ? 0 : (top + 8) >> 4, unit = 150 * 44 / d;       // one floor
			for (int y = y0; y < low && y * 16 < foot; y++) {
				int floor = ((y * 16 + 8 - top) * d / 150) / 44, room = u >> 5;
				int l = side ? 1 : 2;
				if (y == y0)
					l = d < 1300 ? 5 : 3;          // the edge of the roof
				else if (unit > 10 ? (((y * 16 + 8 - top) * d / 150) % 44 > 14 && (u & 31) > 9) : 1) {
					uint32_t w = hash32(q + floor * 9 + room * 131 + side);
					if ((w & 3) == 0)
						l = d < 500 ? 15 : d < 1100 ? 11 : 7;
				}
				out[y * FX_W + x] = l;
			}
			low = y0 < low ? y0 : low;
		}
	}
}

/* one point of a body, v from 0 to 1 is k of n; about 100 across, Q0 */
static void body(int which, int su, int cu, int u, int v, int n, int *p)
{
	int b = which == 1 ? v * 1024 / n : (2 * v + 1) * 256 / n, sb = fx_sin(b) >> 6, cb = fx_cos(b) >> 6;      // Q8
	int r = which == 1 ? 86 + (40 * cb >> 8) : 104 * sb >> 8;
	p[2] = which == 1 ? 40 * sb >> 8 : 104 * cb >> 8;
	p[0] = r * cu >> 8, p[1] = r * su >> 8;
	if (which < 2)
		return;
	int m = 160 + (fx_sin(u * 4) * 60 >> 14) + (fx_cos(b * 6) * 50 >> 14);
	if (which == 2) {                                      // pushed out until it touches a box
		int x = p[0] < 0 ? -p[0] : p[0], y = p[1] < 0 ? -p[1] : p[1], z = p[2] < 0 ? -p[2] : p[2];
		m = x > y ? x : y, m = m > z ? m : z;
		m = (76 << 8) / (m + 1);
	}
	p[0] = p[0] * m >> 8, p[1] = p[1] * m >> 8, p[2] = p[2] * m >> 8;
}

/* A solid body that is a ball, a ring, a box and a thorny thing in turn. 10 s */
static void e_morph(int t, uint8_t *out)
{
	enum { U = 20, V = 12 };
	int16_t *deep = scratch.deep;
	scratch_logo = 0;
	int from = t / 2500 & 3, to = (from + 1) & 3, e = ease(t % 2500, 1400, 2400);
	int s = fx_sin(t / 4) >> 6, c = fx_cos(t / 4) >> 6, s2 = fx_sin(t / 6) >> 6, c2 = fx_cos(t / 6) >> 6;
	for (int i = 0; i < FX_W * FX_H; i++)
		deep[i] = 32767;
	for (int k = 0; k < U / 2; k++) {                      // the other half is the same, turned over
		int u = k * 1024 / U, su = fx_sin(u) >> 6, cu = fx_cos(u) >> 6;
		for (int v = 0; v < V; v++) {
			int q[3], p[3], w;
			body(from, su, cu, u, v, V, q);
			if (e) {                                       // on the way to the next one
				body(to, su, cu, u, v, V, p);
				for (int d = 0; d < 3; d++)
					q[d] += (p[d] - q[d]) * e >> 8;
			}
			w = (q[0] * c - q[2] * s) >> 8, q[2] = (q[2] * c + q[0] * s) >> 8, q[0] = w;
			w = (q[1] * c2 - q[2] * s2) >> 8, q[2] = (q[2] * c2 + q[1] * s2) >> 8, q[1] = w;
			for (int side = 0; side < 2; side++, q[0] = -q[0], q[1] = -q[1], q[2] = -q[2]) {
				if (q[2] > 40)
					continue;                      // at the back
				int l = 5 - ((q[2] * 4 + q[1] * 7 + q[0] * 6) * 5 >> 9), px = (352 + (q[0] * 13 >> 3) - 16) >> 4, py = (88 + (q[1] * 3 >> 2) - 8) >> 4;
				l = l < 1 ? 1 : l > 15 ? 15 : l;
				for (int y = py; y < py + 2; y++)
					for (int x = px; x < px + 3; x++)
						if ((unsigned)x < FX_W && (unsigned)y < FX_H && q[2] < deep[y * FX_W + x])
							deep[y * FX_W + x] = q[2], out[y * FX_W + x] = l;
			}
		}
	}
}

/* Shiny balls: a box of them opens into a ring and closes again. */
static void e_balls(int t, uint8_t *out)
{
	enum { N = 14 };
	int px[N], py[N], pz[N], e = (16384 - fx_cos(t / 7)) >> 7, s = fx_sin(t / 4), c = fx_cos(t / 4), s2 = fx_sin(t / 6), c2 = fx_cos(t / 6);
	for (int k = 0; k < N; k++) {
		int x, y, z, a = k * 1024 / N + t / 6, u;
		if (k < 8)
			x = k & 1 ? 62 : -62, y = k & 2 ? 62 : -62, z = k & 4 ? 62 : -62;
		else
			x = k == 8 ? 90 : k == 9 ? -90 : 0, y = k == 10 ? 90 : k == 11 ? -90 : 0, z = k == 12 ? 90 : k == 13 ? -90 : 0;
		u = (x * c - z * s) >> 14, z = (z * c + x * s) >> 14, x = u;
		u = (y * c2 - z * s2) >> 14, z = (z * c2 + y * s2) >> 14, y = u;
		x += ((150 * fx_cos(a) >> 14) - x) * e >> 8, z += ((150 * fx_sin(a) >> 14) - z) * e >> 8;
		y += ((fx_sin(a * 3) * 40 >> 14) - y) * e >> 8;
		int near = 256 * 480 / (480 + z);
		px[k] = 352 + (x * near * 7 / 4 >> 8), py[k] = 88 + (y * near * 9 / 16 >> 8), pz[k] = z;
	}
	for (int n = 0; n < N; n++) {                         // the farthest first
		int f = 0;
		for (int k = 1; k < N; k++)
			if (pz[k] > pz[f])
				f = k;
		int r = 38 - pz[f] / 11, l = 11 - pz[f] / 28;
		for (int y = (py[f] - r) >> 4; y <= (py[f] + r) >> 4; y++)
			for (int x = (px[f] - r) >> 4; x <= (px[f] + r) >> 4; x++) {
				int dx = x * 16 + 8 - px[f], dy = y * 16 + 8 - py[f], q = dx * dx + dy * dy;
				if (q > r * r || (unsigned)x >= FX_W || (unsigned)y >= FX_H)
					continue;
				int hx = dx + r / 3, hy = dy + r / 3, m = l - (hx * hx + hy * hy) * 11 / (r * r);
				if (hx * hx + hy * hy < 90)
					m = 15;
				out[y * FX_W + x] = q > (r - 9) * (r - 9) ? 1 : m < 2 ? 2 : m > 15 ? 15 : m;
			}
		pz[f] = -9999;
	}
}

/* A body of coloured glass: what lies behind shines through. */
static void e_glenz(int t, uint8_t *out)
{
	static const int8_t at[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	int px[6], py[6], s = fx_sin(t / 4), c = fx_cos(t / 4), s2 = fx_sin(t / 7), c2 = fx_cos(t / 7);
	int s3 = fx_sin(t / 5), c3 = fx_cos(t / 5), big = 105 + (fx_sin(t / 2) * 12 >> 14);
	for (int k = 0; k < 6; k++) {
		int x = at[k][0] * big, y = at[k][1] * big, z = at[k][2] * big, u;
		u = (x * c - y * s) >> 14, y = (y * c + x * s) >> 14, x = u;
		u = (y * c2 - z * s2) >> 14, z = (z * c2 + y * s2) >> 14, y = u;
		u = (x * c3 - z * s3) >> 14, z = (z * c3 + x * s3) >> 14, x = u;
		int near = 256 * 380 / (380 + z);
		px[k] = 352 + (x * near * 9 / 4 >> 8), py[k] = 88 + (y * near * 7 / 8 >> 8);
	}
	for (int f = 0; f < 8; f++) {
		int a = f & 1, b = 2 + (f >> 1 & 1), d = 4 + (f >> 2), white = (f ^ f >> 1 ^ f >> 2) & 1;
		int area = (px[b] - px[a]) * (py[d] - py[a]) - (py[b] - py[a]) * (px[d] - px[a]), way = area < 0 ? -1 : 1;
		int front = (area > 0) == !white, l = white ? (front ? 8 : 3) : (front ? 2 : 1);
		int e0 = (px[b] - px[a]) * way, f0 = (py[b] - py[a]) * way, e1 = (px[d] - px[b]) * way, f1 = (py[d] - py[b]) * way,
				e2 = (px[a] - px[d]) * way, f2 = (py[a] - py[d]) * way;
		for (int y = 0; y < FX_H; y++) {
			int qy = y * 16 + 8, u = e0 * (qy - py[a]) - f0 * (8 - px[a]), v = e1 * (qy - py[b]) - f1 * (8 - px[b]),
					w = e2 * (qy - py[d]) - f2 * (8 - px[d]);
			for (int x = 0; x < FX_W; x++, u -= f0 * 16, v -= f1 * 16, w -= f2 * 16)
				if ((u | v | w) >= 0) {
					int m = out[y * FX_W + x] + l;
					out[y * FX_W + x] = m > 15 ? 15 : m;
				}
		}
	}
	for (int a = 0; a < 6; a++)                           // bright edges
		for (int b = a + 1; b < 6; b++)
			if (a / 2 != b / 2)
				line(out, px[a], py[a], px[b], py[b], 7);
}

/* Balls without end in every direction; each LED sends out its ray. */
FX_RAM
static void sphere_points(int ox, int oy, int oz, int s, int c, uint8_t *out)
{
	enum { R = 74 };
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = (2 * x + 1 - FX_W) * 4, dy = (2 * y + 1 - FX_H) * 4, dz = 150, u;
			u = (dx * c - dy * s) >> 14, dy = (dy * c + dx * s) >> 14, dx = u;
			int len = root(dx * dx + dy * dy + dz * dz), far = 0, l = 0;
			dx = dx * 256 / len, dy = dy * 256 / len, dz = dz * 256 / len;
			for (int k = 0; k < 9 && far < 1500; k++) {
				int qx = ((ox + (dx * far >> 8)) & 255) - 128, qy = ((oy + (dy * far >> 8)) & 255) - 128, qz = ((oz + (dz * far >> 8)) & 255) - 128;
				int d = (int)root(qx * qx + qy * qy + qz * qz) - R;
				if (d < 7) {
					l = -(qx * 5 + qy * 8 + qz * 9) / 60;     // lit from the upper left, behind us
					l = l < 1 ? 1 : l;
					l = l * (1500 - far) / 1300;
					break;
				}
				far += d;
			}
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
}

/* The triangle that is made of itself; one falls into it for ever. */
static void e_sierpinski(int t, uint8_t *out)
{
	int zoom = 256 + (((int)(fx_exp2(t % 1600 * 256 / 1600) >> 8)) - 256), lean = fx_sin(t / 9) * 50 >> 14;
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int v = (y * 16 + 4 + (k >> 1) * 8 + 10) * 2, u = x * 16 + 4 + (k & 1) * 8 - 352 + v * lean / 256;
				int a = (v + u) * 1024 / zoom, b = (v - u) * 1024 / zoom;   // along its two sides
				if (a < 0 || b < 0)
					continue;
				int hit = (a >> 7) & (b >> 7), fine = (a >> 6) & (b >> 6) & 1;
				if (!hit)
					sum += (a >> 8 ^ b >> 8) & 1 ? 9 : 15;
				if (!hit && fine)                      // the next size appears bit by bit
					sum -= (512 - zoom) * 9 / 256;
			}
			sum >>= 2;
			out[y * FX_W + x] = sum < 0 ? 0 : sum > 15 ? 15 : sum;
		}
}

/* Down into the valley of the sea horses. Numbers with 13 bits after the point. */
FX_RAM
static void mandel_points(int cx, int cy, int step, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int cr = cx + ((2 * x + 1 - FX_W) * step >> 9), ci = cy + ((2 * y + 1 - FX_H) * step >> 9), zr = 0, zi = 0, n = 0;
			uint32_t a = 0, b = 0;
			while (n < 46 && a + b < 4 << 13) {
				zi = (zr * zi >> 12) + ci;
				zr = (int)a - (int)b + cr;
				a = (uint32_t)zr * (uint32_t)zr >> 13, b = (uint32_t)zi * (uint32_t)zi >> 13;
				n++;
			}
			if (n < 46) {
				int l = n < 3 ? 0 : ((n * 8 + (32 << 13) / (int)(a + b)) >> 2) % 32;
				out[y * FX_W + x] = l < 16 ? l : 31 - l;
			}
		}
}

/* One line of cells, and one rule; time runs to the left. 9.6 s: rules 30, 150, 110 */
static void e_rule(int t, uint8_t *out)
{
	static const uint8_t rules[3] = { 30, 150, 110 };
	int which = t / 3200 % 3, gen = t % 3200 / 50, r = rules[which];
	uint32_t row = which == 2 ? 0x80000001u : 1u << 16;
	for (int g = 0; g <= gen; g++) {
		int x = FX_W - 1 - (gen - g);
		if (gen < FX_W)
			x = g;
		if (x >= 0)
			for (int y = 0; y < FX_H; y++)
				if (row >> (which == 2 ? (y + 20) : (y + 11)) & 1)
					out[y * FX_W + x] = g == gen ? 15 : g > gen - 6 ? 12 : 4 + (hash32(g + y * 99) & 3) ;
		uint32_t a = row << 1 | row >> 31, b = row, c = row >> 1 | row << 31, next = 0;
		for (int k = 0; k < 8; k++)
			if (r >> k & 1)
				next |= (k & 4 ? a : ~a) & (k & 2 ? b : ~b) & (k & 1 ? c : ~c);
		row = next;
	}
}

/* Six mirrors. */
static void e_kaleido(int t, uint8_t *out)
{
	if (!polar_ok)
		polar_init();
	int turn = t / 24;
	for (int i = 0; i < FX_W * FX_H; i++) {
		int r = polar_r[i], a = ((polar_a[i] + turn) & 255) * 6 & 511, b;
		a = a > 255 ? 511 - a : a;                             // 0..255 across one mirror, there and back
		b = a * r >> 7;
		int v = fx_sin_tab[(r * 4 + t / 7) & 255] + fx_sin_tab[(b * 4 - t / 5) & 255] + fx_sin_tab[(r * 3 - b * 3 + t / 9) & 255];
		v = (v - 1000) >> 11;
		v = v < 0 ? 0 : v;
		out[i] = v > 15 ? 15 : v;
	}
}

/* A lamp among columns: every LED looks whether it sees it. */
FX_RAM
static void shadow_points(int lx, int ly, const int16_t (*c)[2], int n, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int px = x * 16 + 8, py = y * 16 + 8, dx = lx - px, dy = ly - py, q = dx * dx + dy * dy + 1, seen = 16;
			int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, far = ax > ay ? (ax * 123 + ay * 51) >> 7 : (ay * 123 + ax * 51) >> 7;
			int l = 15 - far / 20, in = 0;
			for (int k = 0; k < n && seen; k++) {
				int ex = c[k][0] - px, ey = c[k][1] - py, dot_ = ex * dx + ey * dy;
				if (ex * ex + ey * ey < 23 * 23) {
					in = 1;
					break;
				}
				if (dot_ <= 0 || dot_ >= q)
					continue;                      // behind us, or behind the lamp
				int off = (ex * dy - ey * dx) / (far + 1);     // how far its middle is from the ray
				off = off < 0 ? -off : off;
				if (off < 30)
					seen = off < 18 ? 0 : seen < (off - 18) * 16 / 12 ? seen : (off - 18) * 16 / 12;
			}
			l = in ? 4 : (l < 1 ? 1 : l) * seen >> 4;
			out[y * FX_W + x] = far < 18 ? 15 : l > 12 ? 12 : l;
		}
}

static void e_shadow(int t, uint8_t *out)
{
	int16_t c[5][2];
	for (int k = 0; k < 5; k++)
		c[k][0] = 80 + k * 136, c[k][1] = 88 + (fx_sin(t / 9 + k * 370) * 46 >> 14);
	shadow_points(352 + (fx_sin(t / 7) * 330 >> 14), 88 + (fx_sin(t / 4 + 50) * 74 >> 14), c, 5, out);
}

/* The weather of Edward Lorenz: a path that never repeats. */
static void e_lorenz(int t, uint8_t *out)
{
	enum { TAIL = 170 };
	int x = 256, y = 256, z = 25 * 256, n = 200 + t / 11, s = fx_sin(t / 9), c = fx_cos(t / 9);
	for (int k = 0; k < n; k++) {                         // steps of 1/64
		int dx = 10 * (y - x), dy = x * (28 * 256 - z) / 256 - y, dz = x * y / 256 - z * 8 / 3;
		x += dx / 64, y += dy / 64, z += dz / 64;
		int age = n - 1 - k;
		if (age < TAIL) {
			int u = (x * c - y * s) >> 14, l = age < 6 ? 15 : 11 - age * 10 / TAIL;
			dot(out, 352 + u * 17 / 256, 172 - z * 13 / 1024, l);
		}
	}
	int u = (x * c - y * s) >> 14;
	disc(352 + u * 17 / 256, 172 - z * 13 / 1024, 14, 15, out);
}

/* Pendulums, each a little faster than the last: order, chaos, order. 12 s */
static void e_pendulum(int t, uint8_t *out)
{
	for (int k = 0; k < 22; k++)
		for (int age = 4; age >= 0; age--) {
			int u = t - age * 26, a = (int)((int64_t)u * (10 + k) * 1024 / 12000);
			int y = 88 + (fx_cos(a) * 72 >> 14), l = age ? 5 - age : 15;
			for (int q = 0; q < 2; q++)
				if (age)
					plot(out, k * 2 + q, y >> 4, l);
				else
					box(k * 2 + q, (y >> 4) - (y & 15 && (y & 15) < 8 ? 1 : 0), 1, 2, q ? 8 : 15, out);
		}
}

/* Bars are put in order, and one can watch. 9 s */
static void e_sorting(int t, uint8_t *out)
{
	uint8_t v[FX_W];
	int i = 0, gap = FX_W, moved = 1, left = t < 700 ? 0 : (t - 700) / 19, done = 0, at = -9;
	for (int k = 0; k < FX_W; k++)
		v[k] = k;
	for (int k = FX_W - 1; k > 0; k--) {
		int j = hash32(k + 77) % (k + 1), w = v[k];
		v[k] = v[j], v[j] = w;
	}
	while (left > 0) {                                    // comb sort, as many looks as there was time for
		if (i == 0) {
			if (gap == 1 && !moved) {
				done = left;
				break;
			}
			gap = gap * 10 / 13, moved = 0;
			gap = gap < 1 ? 1 : gap;
		}
		at = i;
		if (v[i] > v[i + gap]) {
			int w = v[i];
			v[i] = v[i + gap], v[i + gap] = w, moved = 1;
		}
		if (++i + gap >= FX_W)
			i = 0;
		left--;
	}
	for (int x = 0; x < FX_W; x++) {
		int high = 1 + v[x] * 11 / FX_W, look = !done && (x == at || x == at + gap), l = look ? 15 : 3 + v[x] * 6 / FX_W;
		int sweep = done ? (t - 700 - done * 19) / 16 - x : -1;
		if (sweep >= 0)
			l = sweep < 5 ? 15 : 5 + v[x] * 7 / FX_W;
		for (int y = FX_H - high; y < FX_H; y++)
			out[y * FX_W + x] = y == FX_H - high ? (l + 5 > 15 ? 15 : l + 5) : l;
	}
	fade_all(t, 8600, 9000, out);
}

/* A globe full of lightning, and a finger on the glass. */
static void e_plasmaball(int t, uint8_t *out)
{
	for (int a = 0; a < 1024; a += 9)
		dot(out, 352 + (fx_cos(a) * 340 >> 14), 88 + (fx_sin(a) * 82 >> 14), 2);
	uint32_t s = burst_seed + t / 55;
	int touch = t % 5000 > 1800, fa = 1024 * 3 / 4 + (fx_sin(t / 5) * 330 >> 14);
	for (int k = 0; k < 7; k++) {
		int a = k * 146 + (fx_sin(t / (5 + k % 3) + k * 210) * 110 >> 14), l = 8 + (hash32(s + k) & 3);
		if (touch && k < 4)
			a = fa + (k - 2) * 12, l = 12 + (k & 1) * 3;
		bolt(22, 5, 22 + (fx_cos(a) * 20 >> 14), 5 + (fx_sin(a) * 5 >> 14), 20, l, s + k * 7, out);
	}
	if (touch) {
		int x = 352 + (fx_cos(fa) * 340 >> 14), y = 88 + (fx_sin(fa) * 82 >> 14);
		disc(x, y, 22 + (hash32(s) & 7), 15, out);
	}
	disc(352, 88, 30 + (hash32(s + 3) & 7), 15, out);
	disc(352, 88, 12, 6, out);
}

/* A cube in four dimensions, turned in two planes at once. */
static void e_tesseract(int t, uint8_t *out)
{
	int px[16], py[16], pw[16], s = fx_sin(t / 6), c = fx_cos(t / 6), s2 = fx_sin(t / 9), c2 = fx_cos(t / 9);
	for (int k = 0; k < 16; k++) {
		int x = k & 1 ? 64 : -64, y = k & 2 ? 64 : -64, z = k & 4 ? 64 : -64, w = k & 8 ? 64 : -64, u;
		u = (x * c - w * s) >> 14, w = (w * c + x * s) >> 14, x = u;
		u = (y * c2 - z * s2) >> 14, z = (z * c2 + y * s2) >> 14, y = u;
		u = (z * c - w * s2) >> 14, w = (w * c + z * s2) >> 14, z = u;
		int near = 256 * 190 / (190 + w);                      // from four to three, and on to two
		x = x * near >> 8, y = y * near >> 8, z = z * near >> 8;
		near = 256 * 330 / (330 + z);
		px[k] = 352 + (x * near * 21 / 8 >> 8), py[k] = 88 + (y * near * 13 / 16 >> 8), pw[k] = w;
	}
	for (int pass = 0; pass < 2; pass++)                  // the far cube first
		for (int a = 0; a < 16; a++)
			for (int bit = 1; bit < 16; bit <<= 1) {
				int b = a | bit, w = pw[a] + pw[b];
				if (b == a || (w < 0) != pass)
					continue;
				int l = 7 - w / 18;
				line(out, px[a], py[a], px[b], py[b], l < 2 ? 2 : l > 15 ? 15 : l);
			}
}

/* Water that a stone has just hit, as a surface with light and shade. */
FX_RAM
static void surface_points(int t, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		int low = FX_H * 16, was = 0;
		for (int i = 0, z = -150; i < 21; i++, z += 16) {
			int d = z + 330, wx = (2 * x + 1 - FX_W) * d / 52, q = wx * wx + z * z, r = q < 65025 ? root(q) : 255;
			int amp = 84 - r / 3, high = amp > 0 ? (fx_sin_tab[((r * 5 / 2) - t / 4) & 255] * amp >> 14) : 0;
			int y = 30 + (125 - high) * 210 / d - 24;
			if (y < low && i) {
				int l = 2 + (high - was) * 2 / 7;
				l = l < 1 ? 1 : l > 15 ? 15 : l;
				for (int py = y < 0 ? 0 : y >> 4; py * 16 < low && py < FX_H; py++)
					if (py * 16 + 8 >= y)
						out[py * FX_W + x] = l;
				low = y;
			}
			was = high;
		}
	}
}

/* Dominoes. 8 s */
static void e_domino(int t, uint8_t *out)
{
	enum { N = 8, GO = 1300, EACH = 230, BACK = 5200 };
	for (int x = 0; x < FX_W; x++)
		out[(FX_H - 1) * FX_W + x] = 3;
	for (int k = N - 1; k >= 0; k--) {
		int u = t - GO - k * EACH, up = t - BACK - (N - 1 - k) * 130, x = (1 + k * 5) * 16, last = k == N - 1;
		int most = last ? 250 : 150, a = u < 0 ? 0 : u < 420 ? most * u / 420 * u / 420 : most;
		if (up > 0)
			a = up > 300 ? 0 : most * (300 - up) / 300;
		int s = fx_sin(a), c = fx_cos(a), l = a > 0 && a < most ? 15 : 9;
		for (int q = 0; q < 4; q++) {                         // each two LEDs thick, white with a dark side
			int ox = q * 7 * c >> 14, oy = q * 7 * s >> 14;
			line(out, x + ox, 158 + oy, x + ox + (125 * s >> 14), 158 + oy - (125 * c >> 14), q == 3 ? l / 2 : l);
		}
	}
	if (t < GO + 250 && t > 300) {                        // a finger
		int x = go(t, 300, GO, -8, 0) + (t > GO ? 1 : 0);
		box(x - 3, 2, 5, 2, 13, out);
	}
	int u = t - GO - N * EACH - 230;                       // the last one sets something off
	for (int k = 0; k < 9; k++)
		sparks(35 + k, 8, 8, u - k * 30, burst_seed + k, out);
	for (int q = 0; q < 2; q++) {
		int r = (u - q * 200) * 3 / 4;
		if (r > 0 && r < 700)
			for (int a = 512; a < 1024; a += 8)
				dot(out, 40 * 16 + (r * fx_cos(a) >> 14), 160 + (r * fx_sin(a) >> 14), 13 - r / 60);
	}
}

/* The two families of spirals in a sunflower: 5 one way, 8 the other, both turning. */
static void e_sunflower(int t, uint8_t *out)
{
	if (!polar_ok)
		polar_init();
	for (int i = 0; i < FX_W * FX_H; i++) {
		int a = polar_a[i], r = polar_r[i], in = t / 6;
		int one = fx_sin_tab[(a * 5 + r * 8 - in) & 255], two = fx_sin_tab[(a * 8 - r * 7 + in / 2) & 255];
		int l = (one + two - 3000) >> 11;                      // a seed where two of them cross
		l = l < 0 ? 0 : l + 1;
		if (r < 10)
			l = 15 - r / 3;
		out[i] = l > 15 ? 15 : l;
	}
}

/* Tiles with two arcs each, laid at random: they always make endless ribbons. */
static void truchet_points(int ox, int oy, int t, uint8_t *out)
{
	enum { SIDE = 112 };                                   // 7 LEDs
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int px = x * 16 + 8 + ox, py = y * 16 + 8 + oy, tx = px / SIDE, ty = py / SIDE;
			uint32_t v = tx * 7919u + ty * 104729u;
			v ^= v >> 16, v *= 0x7feb352dU, v ^= v >> 15, v *= 0x846ca68bU, v ^= v >> 16;
			int u = px % SIDE, w = py % SIDE;
			if (v & 1)
				u = SIDE - 1 - u;
			if (u + w > SIDE)                              // the nearer of the two corners
				u = SIDE - 1 - u, w = SIDE - 1 - w;
			int r = (int)root(u * u + w * w) - SIDE / 2, a = r < 0 ? -r : r;
			int l = a < 13 ? 15 : a < 24 ? 7 - (r > 0 ? 3 : 0) : 0;      // round, lit from inside
			int run = ((tx + ty) * 64 + u - w + t / 4) & 255;
			if (l == 15)
				l = run < 50 ? 15 : 9;
			out[y * FX_W + x] = l;
		}
}

/* n from 43 */
static void show_40c3(int n, int t, uint8_t *out)
{
	switch (n) {
	case 43: c_cube(t, out); break;
	case 44: c_eye(t, out); break;
	case 45: c_kit(t, out); break;
	case 46: c_rocket(t, out); break;
	case 47: c_flip(t, out); break;
	case 48: c_fire(t, out); break;
	case 49: c_dust(t, out); break;
	case 50: c_citizens(t, out); break;
	case 51: c_bump(t, out); break;
	case 52: e_knot(t, out); break;
	case 53: e_metaballs(t, out); break;
	case 54: e_city(t, out); break;
	case 55: e_morph(t, out); break;
	case 56: e_balls(t, out); break;
	case 57: e_glenz(t, out); break;
	case 58: sphere_points(fx_sin(t / 8) * 50 >> 14, fx_sin(t / 6) * 45 >> 14, t / 5, fx_sin(t / 12), fx_cos(t / 12), out); break;
	case 59: e_sierpinski(t, out); break;
	case 60: {
		int e = t < 8000 ? t : 16000 - t, step = (133000 << 8) / (int)(fx_exp2(e * 1569 / 8000) >> 8);  // in, and out again
		mandel_points(-4606 - (step - 1900) / 116, 5266 - (step - 1900) / 25, step, out);
		break;
	}
	case 61: e_rule(t, out); break;
	case 62: e_kaleido(t, out); break;
	case 63: e_shadow(t, out); break;
	case 64: e_lorenz(t, out); break;
	case 65: e_pendulum(t, out); break;
	case 66: e_sorting(t, out); break;
	case 67: e_plasmaball(t, out); break;
	case 68: e_tesseract(t, out); break;
	case 69: surface_points(t, out); break;
	case 70: e_domino(t, out); break;
	case 71: e_sunflower(t, out); break;
	case 72: truchet_points(20000 + t / 5, 20000 + (fx_sin(t / 12) * 90 >> 14), t, out); break;
	}
}

