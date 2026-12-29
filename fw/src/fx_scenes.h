/* Scenes that need no pictures; part of fx.c, which includes this file
 * once. First ten little stories, then ten classic demo effects, then the temperature. Each gets
 * the time t in ms on a clock of its own. What they have in common: one big
 * thing on black, and levels that lie far apart. */

/* Small pictures as text: '.' lets through what is behind, 0 to 9 and a to f
 * are levels (0 covers with black). */
static int art_level(char c)
{
	return c >= 'a' ? c - 'a' + 10 : c - '0';
}

static void art(const char *const *r, int n, int x0, int y0, uint8_t *out)
{
	for (int y = 0; y < n; y++)
		for (int x = 0; r[y][x]; x++)
			if (r[y][x] != '.' && (unsigned)(x + x0) < FX_W && (unsigned)(y + y0) < FX_H)
				out[(y + y0) * FX_W + x + x0] = art_level(r[y][x]);
}

/* the same, w wide, turned by "a" about its middle, that at (cx, cy) in 1/16 LEDs */
static void art_turned(const char *const *r, int w, int n, int cx, int cy, int a, uint8_t *out)
{
	int sn = fx_sin(a), cs = fx_cos(a);
	for (int y = 0; y < FX_H; y++)
		for (int x = (cx >> 4) - 10; x < (cx >> 4) + 11; x++) {
			int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - cy;
			int u = ((dx * cs + dy * sn) >> 14) + w * 8, v = ((dy * cs - dx * sn) >> 14) + n * 8;
			if ((unsigned)x < FX_W && u >= 0 && v >= 0 && u < w * 16 && v < n * 16 && r[v >> 4][u >> 4] != '.')
				out[y * FX_W + x] = art_level(r[v >> 4][u >> 4]);
		}
}

/* its points fly apart, "age" ms ago */
static void art_burst(const char *const *r, int n, int x0, int y0, int age, uint8_t *out)
{
	if (age < 0 || age >= 700)
		return;
	for (int y = 0; y < n; y++)
		for (int x = 0; r[y][x]; x++) {
			if (r[y][x] == '.' || r[y][x] == '0')
				continue;
			uint32_t q = hash32(burst_seed + y * 32 + x + x0 * 7);
			int vx = (int)(q & 31) - 16, vy = (int)((q >> 5) & 31) - 18;
			dot(out, (x + x0) * 16 + 8 + vx * age / 60, (y + y0) * 16 + 8 + vy * age / 60 + age * age / 2600,
					15 - age * 13 / 700);
		}
}

/* a round disc with a smooth edge, over what is there; all in 1/16 LEDs */
static void disc(int cx, int cy, int r, int l, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - cy, q = dx * dx + dy * dy;
			if (q >= (r + 8) * (r + 8))
				continue;
			int in = r + 8 - (int)root(q);
			uint8_t *p = &out[y * FX_W + x];
			*p = in >= 16 ? lev(l) : (lev(l) * in + *p * (16 - in) + 8) >> 4;
		}
}

static void stars(int n, uint32_t seed, int t, uint8_t *out)
{
	for (int i = 0; i < n; i++) {
		uint32_t s = hash32(seed + i);
		plot(out, s % FX_W, (s >> 8) % FX_H, (hash32(s + t / 260) & 7) ? 1 : 6);
	}
}

/* 0..256 with a gentle start and end while t goes from a to b */
static int ease(int t, int a, int b)
{
	return (16384 - fx_cos(go(t, a, b, 0, 512))) >> 7;
}

/* lightning from (x0, y0) to (x1, y1) in LEDs, another one every 45 ms */
static void bolt(int x0, int y0, int x1, int y1, int wild, int l, uint32_t seed, uint8_t *out)
{
	int n = (x1 > x0 ? x1 - x0 : x0 - x1) / 3 + 1, x = x0 * 16 + 8, y = y0 * 16 + 8;
	for (int k = 1; k <= n; k++) {
		int nx = (x0 * 16 + 8) + (x1 - x0) * 16 * k / n;
		int ny = (y0 * 16 + 8) + (y1 - y0) * 16 * k / n + (int)(hash32(seed * 32 + k) % (wild * 2 + 1)) - wild;
		line(out, x, y, nx, ny, l);
		x = nx, y = ny;
	}
}

/* ---- ten stories ---- */

static const char *const wolf_sits[] = {
	"....0.0...", "....0000..", "....0f0000", "....00000.", "...0000...", "..00000...", ".000000...", ".0000000..",
	"0000.000.." };
static const char *const wolf_howls[] = {
	"........0.", "...0...00.", "...00.000.", "....0000..", "...0000...", "..00000...", ".000000...", ".0000000..",
	"0000.000.." };

/* The moon comes up behind a wolf, and it howls. 8 s */
static void s_wolf(int t, uint8_t *out)
{
	int up = ease(t, 200, 2800), my = 19 * 16 - (13 * 16 * up >> 8), mx = 27 * 16;
	int howl = (t >= 3300 && t < 4700) || (t >= 5300 && t < 7100), since = t < 5000 ? t - 3300 : t - 5300;
	stars(16, 700, t, out);
	disc(mx, my, 136, 9, out);
	disc(mx - 84, my - 24, 24, 6, out);
	disc(mx + 92, my + 26, 20, 6, out);
	if (howl)
		for (int k = 0; k < 3; k++) { // its voice
			int age = since - k * 260, r = 24 + age / 5;
			if (age < 0 || age > 900)
				continue;
			for (int a = -110; a <= 60; a += 10)
				dot(out, 31 * 16 + (r * fx_cos(a) >> 14), 24 + (r * fx_sin(a) >> 14), 15 - age * 12 / 900);
		}
	for (int x = 0; x < FX_W; x++) { // the ridge it sits on
		int top = 10 + (x < 5 || x > 41);
		for (int y = top; y < FX_H; y++)
			out[y * FX_W + x] = y == top ? 2 : 0;
	}
	art(howl ? wolf_howls : wolf_sits, 9, 22, 1, out);
	if (t > 7600)
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = out[i] * (8000 - t) / 400;
}

static const char *const hammer[] = {
	"....2552....", ".....55.....", ".....55.....", ".....55.....", ".999999999..", "99b999999b99", "99fb9999bf99",
	"99b999999b99", ".9999999999." };

/* Thor's hammer comes down, and lightning runs from it. 7 s */
static void s_hammer(int t, uint8_t *out)
{
	enum { HIT = 1300, UP = 5900 };
	int cx = FX_W * 8, cy = 6 * 16 + 8, u = t - HIT;
	if (t < HIT) {
		int left = HIT - t;
		if (t > 300)
			art_turned(hammer, 12, 9, cx + left / 3, cy - left * left / 5200, -left * 3 / 2, out);
		return;
	}
	int blow = u < 1300 ? u : u < 2500 ? u - 1300 : u - 2500; // it strikes three times
	if (t < UP + 100 && blow < 620) {
		uint32_t s = burst_seed + t / 45;
		int l = 15 - blow * 9 / 620;
		bolt(16, 8, 0, 3 + s % 7, 40, l, s, out);
		bolt(27, 8, 43, 3 + (s >> 3) % 7, 40, l, s + 99, out);
		if (blow < 350) {
			bolt(16, 9, 1, 10, 20, l / 2, s + 7, out);
			bolt(27, 9, 42, 10, 20, l / 2, s + 8, out);
			bolt(18, 3, 9, 0, 30, l, s + 5, out);
			bolt(25, 3, 34, 0, 30, l, s + 6, out);
		}
		for (int k = 0; k < 6; k++)
			sparks(16 + k * 2, 10, 5, blow, burst_seed + k + u / 1300 * 8, out);
	}
	if (t < UP) {
		int shake = blow < 200 ? (blow / 30) & 1 : 0;
		art(hammer, 9, 16, 2 + (u < 100 && shake), out);
		if (blow < 700)       // its runes
			plot(out, 18, 8 + (u < 100 && shake), 15), plot(out, 25, 8 + (u < 100 && shake), 15);
		if (u < 60)
			for (int i = 0; i < FX_W * FX_H; i++)
				if (out[i] < 11)
					out[i] = 11;
	} else {
		int v = t - UP;
		art_turned(hammer, 12, 9, cx - v / 3, cy - v * v / 5200, -v * 3 / 2, out);
	}
}

/* to and fro between 0 and n */
static int swing(int s, int n)
{
	s %= 2 * n;
	return s < n ? s : 2 * n - s;
}

static void box(int x0, int y0, int w, int h, int l, uint8_t *out)
{
	l = lev(l);
	for (int y = y0; y < y0 + h; y++)
		for (int x = x0; x < x0 + w; x++)
			if ((unsigned)x < FX_W && (unsigned)y < FX_H)
				out[y * FX_W + x] = l;
}

/* A rally that gets faster and faster, until one is missed. 7.5 s */
static void s_pong(int t, uint8_t *out)
{
	enum { LEG = 36, LAST = LEG * 7 };
	int s = t / 40 + t * t / 400000, pad[2];
	for (int y = 0; y < FX_H; y += 3)
		box(21, y, 2, 2, 2, out);
	for (int p = 0; p < 2; p++) { // where each has hit last, and will hit next
		int next = ((s / LEG + 1 - p + 1) / 2) * 2 * LEG + p * LEG, was = next - 2 * LEG;
		int a = was < 0 ? 4 : swing(was * 9 / 13, 9) - 1, b = swing(next * 9 / 13, 9) - 1;
		if (next >= LAST)
			b = b > 4 ? b - 6 : b + 6;       // too late
		a = go(s, was + 7, next - 5, a, b);
		pad[p] = a < 0 ? 0 : a > 7 ? 7 : a;
	}
	int out_at = s - LAST;
	if (out_at < 0) {
		for (int k = 4; k >= 0; k--) {        // the ball and its tail
			int q = s - k * 2;
			if (q >= 0)
				box(3 + swing(q, LEG), swing(q * 9 / 13, 9), 2, 2, k ? 5 - k : 15, out);
		}
		box(1, pad[0], 2, 4, 9, out);
		box(41, pad[1], 2, 4, 9, out);
		return;
	}
	int u = t - 6210, y = swing(LAST * 9 / 13, 9);
	box(1, (u / 130) & 1 ? pad[0] - 1 : pad[0], 2, 4, (u / 130) & 1 ? 15 : 9, out); // it won
	if (u < 900 && (u / 90) & 1)
		box(41, pad[1], 2, 4, 4, out);
	for (int k = 0; k < 6; k++)
		sparks(42, y + (k & 1), 7, u - k * 20, burst_seed + k, out);
	if (u >= 0 && u < 500)
		for (int a = 256; a < 768; a += 16)
			dot(out, 43 * 16 + (u * fx_cos(a) >> 14), y * 16 + 16 + (u * fx_sin(a) >> 14), 13 - u * 11 / 500);
}

static void snake_at(int s, int *x, int *y)
{
	static const int8_t way[][2] = { { -3, 2 }, { 5, 2 }, { 5, 0 }, { 10, 0 }, { 10, 4 }, { 15, 4 }, { 15, 1 },
		{ 20, 1 }, { 20, 3 }, { 17, 3 }, { 17, 0 } };
	int i = 0, ax = way[0][0], ay = way[0][1];
	for (; i < 10; i++) {
		int dx = way[i + 1][0] - way[i][0], dy = way[i + 1][1] - way[i][1], n = dx + dy < 0 ? -dx - dy : dx + dy;
		ax = way[i][0], ay = way[i][1];
		if (s <= n) {
			ax += dx > 0 ? s : dx < 0 ? -s : 0;
			ay += dy > 0 ? s : dy < 0 ? -s : 0;
			break;
		}
		s -= n;
	}
	*x = ax, *y = ay;
}

/* A snake eats, grows, and bites itself. Everything is 2 x 2 LEDs. 7.5 s */
static void s_snake(int t, uint8_t *out)
{
	static const uint8_t food[] = { 5, 12, 18, 23, 30, 35 };
	int s = t / 130, len = 4, x, y, dead = t - 38 * 130;
	if (s > 38)
		s = 38;
	for (int k = 0; k < 6; k++) {
		if (s >= food[k]) {
			len += 3;
			continue;
		}
		snake_at(food[k], &x, &y);
		if (s >= (k ? food[k - 1] : 0))
			box(x * 2, y * 2, 2, 2, (t / 110) & 1 ? 15 : 6, out);
	}
	if (dead > 1000) { // it falls to pieces
		for (int k = 0; k < len && k <= s; k++) {
			snake_at(s - k, &x, &y);
			int u = dead - 1000 - k * 25;
			box(x * 2, y * 2 + (u > 0 ? u * u / 9000 : 0), 2, 2, k ? 6 : 15, out);
		}
		return;
	}
	if (dead > 0 && (dead / 125) & 1)
		return;
	for (int k = len - 1; k >= 0; k--) {
		if (s - k < 0)
			continue;
		snake_at(s - k, &x, &y);
		int l = (s - k) & 1 ? 7 : 4;
		for (int f = 0; f < 6; f++) // what it ate wanders through it
			if (s >= food[f] && k == (s - food[f]) * 2)
				l = 12;
		box(x * 2, y * 2, 2, 2, k ? l : 15, out);
	}
}

static const char *const alien1[] = {
	".9........9.", "..9.9999.9..", "..99999999..", ".999....999.", ".999.ff.999.", "..99999999..", ".9.9.99.9.9.",
	"9..9....9..9" };
static const char *const alien2[] = {
	"9..........9", ".9..9999..9.", "..99999999..", ".999....999.", ".999.ff.999.", "..99999999..", "..9.9..9.9..",
	"..9..99..9.." };
static const char *const cannon[] = { "...f...", "7777777" };

/* Three aliens; two are shot, the third one shoots first. 8 s */
static void s_alien(int t, uint8_t *out)
{
	static const int16_t shot[] = { 1500, 3000 };
	int step = t / 330, dx = step & 1;
	int gun = t < 1500 ? go(t, 200, 1200, 34, 4) : t < 3000 ? go(t, 1800, 2700, 4, 19) : go(t, 3300, 4100, 19, 34);
	for (int k = 0; k < 3; k++) {
		int x = 1 + k * 15 + dx, y = 0, hit = k < 2 ? t - shot[k] - 160 : -1;
		if (hit >= 0) {
			art_burst(alien1, 8, x, y, hit, out);
			continue;
		}
		if (k == 2 && t > 4900) {             // it is pleased, and leaves
			y = t < 7250 ? -((t / 160) & 1) : -(t - 7250) / 60;
			x = t < 5600 ? x : x - ease(t, 5600, 6500) * 15 / 256;
		}
		art(step & 1 ? alien2 : alien1, 8, x, y, out);
		if (k == 2 && t > 4900 && (t / 500) & 1)
			box(x + 5, y + 4, 2, 1, 0, out);
	}
	for (int k = 0; k < 2; k++)
		if (t >= shot[k] && t < shot[k] + 160)
			box(gun + 3, 8 - (t - shot[k]) / 20, 1, 3, 15, out);
	if (t < 4350)
		art(cannon, 2, gun, 9, out);
	if (t >= 4200 && t < 4350)                    // a beam from above
		box(gun + 2, 6, 3, 4, 15, out);
	art_burst(cannon, 2, 34, 9, t - 4350, out);
	for (int k = 0; k < 4; k++)
		sparks(35 + k * 2, 9, 7, t - 4350, burst_seed + k, out);
}

/* A fuse burns down to a bomb. 7 s */
static void s_bomb(int t, uint8_t *out)
{
	enum { LIT = 300, END = 4500, BANG = 5000 };
	int bx = 37 * 16, by = 6 * 16;
	fine = 1;
	if (t < BANG) {
		int at = go(t, LIT, END, 0, 31 * 16), fear = t > 3400 ? (t / 40) & 1 : 0;
		for (int x = at; x < 32 * 16; x += 8)
			dot(out, x, 88 - (fx_sin(x * 2) * 40 >> 14) * (31 * 16 - x) / (31 * 16), 4);
		disc(bx + fear * 8, by, 70, 1, out);           // its dark edge
		for (int y = 0; y < FX_H; y++)                 // a ball of iron, lit from the upper left
			for (int x = 30; x < FX_W; x++) {
				int dx = x * 16 + 8 - bx - fear * 8, dy = y * 16 + 8 - by, q = 68 * 68 - dx * dx - dy * dy;
				if (q <= 0)
					continue;
				int n = -dx * 26 - dy * 28 + (int)root(q) * 56, m;  // 1/68 of 68 at most: 4600
				n = n < 0 ? 0 : n;
				m = 5 + n * 23 / 4600;
				if (n > 4150)                   // the lamp in it
					m += (n - 4150) / 12;
				out[y * FX_W + x] = m > 60 ? 60 : m;
			}
		box(31 + fear, 4, 2, 3, 7, out);
		if (t < END) {
			int y = 88 - (fx_sin(at * 2) * 40 >> 14) * (31 * 16 - at) / (31 * 16), x = at >> 4;
			for (int k = 0; k < 7; k++)
				sparks(x, y >> 4, 4, k * 55 + t % 55, t / 55 - k, out);
			disc(at, y, 16 + (hash32(t / 40) & 7), 15, out);
		}
		return;
	}
	int u = t - BANG, front = u * 3 / 4 + 40;            // the fire ball
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - bx, dy = y * 16 + 8 - by, r; // root() ends at 255
			dx = dx < 0 ? -dx : dx, dy = dy < 0 ? -dy : dy;
			r = dx > dy ? (dx * 123 + dy * 51) >> 7 : (dy * 123 + dx * 51) >> 7;
			int in = front - r + (int)(hash32(y * 64 + x + u / 60 * 977) & 31) - 16;
			if (in < 0)
				continue;
			int l = 67 - in * 3 / 10 - u * 21 / 1100;
			if (l > 0)
				out[y * FX_W + x] = l > 63 ? 63 : l;
		}
	for (int k = 0; k < 40; k++) {                       // splinters
		uint32_t q = hash32(burst_seed + k);
		int a = 340 + q % 340, v = 30 + (q >> 10) % 50;
		dot(out, bx + (fx_cos(a) >> 7) * v * u / 14000, by + (fx_sin(a) >> 7) * v * u / 14000 + u * u / 14000,
				u < 1500 ? 15 - u / 110 : 0);
	}
}

static const char *const fin[] = {
	"......88..", "....8888..", "...88888..", "..888888..", ".8888888..", "88888888..", "888888888.", "888888888." };
static const char *const fin_back[] = {
	"..88......", "..8888....", "..88888...", "..888888..", "..8888888.", "..88888888", ".888888888", ".888888888" };

/* A fin goes by, comes back closer, and then there are only teeth. 8 s */
static void s_shark(int t, uint8_t *out)
{
	if (t < 5000) {
		if (t < 2400)
			art(fin, 8, go(t, 200, 2300, FX_W, -10), 4, out);
		else
			art(fin_back, 8, go(t, 2700, 4300, -11, FX_W), 1, out);
		int calm = t > 4300 ? go(t, 4300, 4800, 10, 2) : 10;
		for (int x = 0; x < FX_W; x++) {
			int top = 8 * 16 + 8 + (fx_sin(x * 40 + t / 2) * calm >> 14) + (fx_sin(x * 23 - t / 3) * calm / 2 >> 14);
			int row = top >> 4;
			for (int y = row; y < FX_H; y++)
				out[y * FX_W + x] = y == row ? 4 : 0;
		}
		return;
	}
	int u = t - 5000, bite = 700, edge; // how far the jaws reach in, 1/16 LEDs
	if (u < bite)
		edge = go(u, 0, 250, -7 * 16, 0) - (u > 520 ? (u - 520) / 9 : 0);
	else if (u < 1700)
		edge = u < bite + 60 ? 24 : 16 - ((u < bite + 260) && ((u / 40) & 1) ? 6 : 0);
	else
		edge = 16 - (u - 1700) * (u - 1700) / 3400;
	for (int x = 0; x < FX_W; x++)
		for (int j = 0; j < 2; j++) {
			int p = (x + j * 4 + 2) & 7, tooth = 100 - (p * 2 > 7 ? p * 2 - 7 : 7 - p * 2) * 13;
			for (int y = 0; y < FX_H; y++) {
				int in = (j ? FX_H - 1 - y : y) * 16 + 8;
				int l = in < edge ? 3 : in < edge + tooth ? 14 : 0;
				if (l > out[y * FX_W + x])
					out[y * FX_W + x] = l;
			}
		}
	for (int k = 0; k < 8; k++)
		sparks(3 + k * 5, 5, 4, u - bite, burst_seed + k, out);
}

static const char *const cup[] = {
	"a000000a..", "aaaaaaaaa.", "aaaaaaa.a.", "aaaffaa.a.", "aaaffaaaa.", ".aaaaaa...", ".aaaaaa..." };
static const char *const paw[] = { "..ddd..", "5ddd0dd", "5dddddd", "5ddd0dd", "..ddd.." };
static const char *const froste[] = {
	".2..............2.", ".52............25.", ".512..255552..215.", ".2555555555555552.", "255555555555555552",
	"255000055550000552", "255000055550000552", "255000055550000552", "125555dd11dd555521", ".1255ddd11ddd5521.",
	"..11222222222211.." };

/* A cat, a table and a cup. 9 s */
static void s_paw(int t, uint8_t *out)
{
	enum { EDGE = 30, FALL = 4750, CRASH = 5250 };
	static const int16_t push[] = { 1100, 2100, 3100, 4350 };
	int x = 15, tip = 6, reach = go(t, 300, 800, -8, 0);
	for (int k = 0; k < 4; k++) {
		int u = t - push[k], far = k == 3 ? 10 : 3;   // a last, real one
		if (u < 0)
			break;
		tip = u < 160 ? go(u, 0, 160, x - 9, x - 7) : u < 400 ? go(u, 160, 400, x - 7, x - 7 + far)
				: go(u, 500, 760, x - 7 + far, x + far - 9);
		x += go(u, 160, 400, 0, far);
	}
	box(0, 9, EDGE, 1, 4, out);
	if (t < FALL)
		art(cup, 7, x, 2, out);
	else if (t < CRASH) {
		int u = t - FALL;
		art_turned(cup, 10, 7, x * 16 + 80 + u / 8, 5 * 16 + 8 + u * u / 1500, u * 2 / 3, out);
	}
	for (int k = 0; k < 7; k++)
		sparks(30 + k * 2, FX_H - 1, 7, t - CRASH, burst_seed + k, out);
	if (t < 5300) {
		int px = tip + reach - (t > 4850 ? (t - 4850) / 20 : 0);
		box(0, 4, px, 3, 5, out);
		art(paw, 5, px, 3, out);
	}
	if (t >= 5800) { // it looks at what it did, then at you
		int up = go(t, 5800, 6200, 11, 0) + go(t, 8300, 8800, 0, 12), shut = (t > 7300 && t < 7420) || (t > 7600 && t < 7720);
		int gx = t < 6900 ? 3 : 1, gy = t < 6900 ? 2 : 1;
		art(froste, 11, 6, up, out);
		if (shut) {
			box(9, up + 5, 4, 3, 5, out), box(17, up + 5, 4, 3, 5, out);
			box(9, up + 6, 4, 1, 0, out), box(17, up + 6, 4, 1, 0, out);
		} else {
			box(9 + gx, up + 5 + gy, 1, 1, 15, out), box(17 + gx, up + 5 + gy, 1, 1, 15, out);
		}
	}
}

/* northern lights; in: 256 = full, lift: down by this much, 1/16 LED */
static void curtains(int t, int in, int lift, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++)
		for (int k = 0; k < 2; k++) {
			int foot = (k ? 4 : 7) * 16 + lift + (fx_sin(x * (k ? 17 : 23) + t / (k ? 9 : 7) + k * 300) * 26 >> 14);
			int a = fx_sin(x * 41 - t / 3 + k * 200), b = fx_sin(x * 15 + t / 5 + k * 500), c = fx_sin(x * 97 + t / 2);
			int light = 150 + (a * 60 >> 14) + (b * 90 >> 14) + (c * 36 >> 14); // 256 = full
			light = light < 0 ? 0 : light > 256 ? 256 : light;
			light = ((light * light >> 8) * light >> 8) * in >> 8;
			for (int y = 0; y < FX_H; y++) {
				int up = foot - (y * 16 + 8), l;
				if (up < -16)
					continue;
				l = up < 0 ? (16 + up) * 15 / 16 : 15 - up * 15 / (k ? 76 : 104);
				if (l > 0)
					plot(out, x, y, l * light >> 8);
			}
		}
}

/* Northern lights over the mountains. 9 s */
static void s_aurora(int t, uint8_t *out)
{
	static const uint8_t peak[] = { 8, 0, 10, 7, 9, 11, 6, 18, 10, 25, 8, 30, 10, 34, 7, 40, 9, 46, 9, 60 }; // row, column
	int in = t < 1200 ? t * 256 / 1200 : t > 8400 ? (9000 - t) * 256 / 600 : 256;
	stars(14, 300, t, out);
	curtains(t, in, 0, out);
	for (int x = 0; x < FX_W; x++) {
		int i = 0;
		while (x >= peak[i * 2 + 3])
			i++;
		int x0 = peak[i * 2 + 1], x1 = peak[i * 2 + 3], y0 = peak[i * 2], y1 = peak[i * 2 + 2];
		int top = y0 + ((y1 - y0) * (x - x0) * 2 + (y1 > y0 ? x1 - x0 : x0 - x1)) / (2 * (x1 - x0));
		for (int y = top; y < FX_H; y++)
			out[y * FX_W + x] = y == top ? 2 : 0;
	}
	int u = t - 5200;
	if (u >= 0 && u < 500)
		for (int k = 0; k < 9; k++)
			dot(out, (6 + u / 14 - k) * 16, 10 + (u / 14 - k) * 3, 15 - k * 3 / 2 > 0 ? 15 - k * 3 / 2 : 0);
}

enum { SX = FX_W * 8, SY = 88, R = 80 };                  // the sun

FX_RAM
static void eclipse_points(int off, int dark, int gain, int t, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - SX, dy = y * 16 + 8 - SY, q = dx * dx + dy * dy, m = dx - off, l;
			if (m * m + dy * dy < (R + 4) * (R + 4)) {
				if (q > R * R && dark < 40)
					continue;
				l = 0;
			} else if (q < R * R) {
				l = 13 * 16;
			} else { // the corona: far to the sides, in rays
				int ray = fx_sin_tab[(turn_of(dx, dy) * 7 / 4 + t / 40) & 255] + fx_sin_tab[(turn_of(dx, dy) * 11 / 4 - t / 30) & 255];
				int far = root(dx * dx / 3 + dy * dy * 3 / 2 + 1200);
				l = 15 * 16 * 70 / far - 70 + (ray * 45 >> 14);
				l = l < 0 ? 0 : (l > 240 ? 240 : l);
				l = (l * l / 200) * dark >> 8;
				int glow = 13 * 16 * R / (int)root(q) - 120; // what the open sun has round it
				glow = glow * (256 - dark) >> 9;
				l = l > glow ? l : glow;
			}
			l = l * gain >> 12;
			if (l > 0)
				out[y * FX_W + x] = l > 15 ? 15 : l;
		}
}

/* The moon goes before the sun. 8 s */
static void s_eclipse(int t, uint8_t *out)
{
	int off = t < 4000 ? 520 - (520 * ease(t, -2600, 3600) >> 8) : -(300 * ease(t, 5300, 9600) >> 8);
	int cover = 256 - (off < 0 ? -off : off) * 256 / (2 * R);
	cover = cover < 0 ? 0 : cover;
	int dark = cover > 200 ? (cover - 200) * 256 / 56 : 0;
	int gain = t < 500 ? t * 256 / 500 : t > 7500 ? (8000 - t) * 256 / 500 : 256;
	eclipse_points(off, dark, gain, t, out);
	int u = t - 5300;
	if (u > 0 && u < 1300) { // the diamond ring
		int s = u < 300 ? u : 300 - (u - 300) * 3 / 10, cx = SX + R - 2, cy = SY - 14;
		disc(cx, cy, 12 + s / 12, 15, out);
		line(out, cx, cy, cx + s, cy, 13);
		line(out, cx, cy - s / 2, cx, cy + s / 2, 9);
	}
}

/* ---- ten effects ---- */

/* A bar with four sides, twisted. */
static void d_twister(int t, uint8_t *out)
{
	int twist = (fx_sin(t / 6) * 34 >> 14), turn = t / 2 + (fx_sin(t / 5) * 300 >> 14);
	for (int x = 0; x < FX_W; x++) {
		int a = turn + (x - 22) * twist + (fx_sin(x * 14 + t / 3) * 60 >> 14), y[5];
		int r = 76 + (fx_sin(x * 20 - t / 2) * 12 >> 14);
		for (int k = 0; k < 5; k++)
			y[k] = 88 + (fx_sin(a + k * 256) * r >> 14);
		for (int k = 0; k < 4; k++) {
			if (y[k + 1] <= y[k])
				continue;
			int l = (y[k + 1] - y[k]) * (k & 1 ? 9 : 2) / 112 + (k & 1);
			for (int j = 0; j < FX_H; j++)
				if (j * 16 + 8 >= y[k] && j * 16 + 8 < y[k + 1])
					out[j * FX_W + x] = l;
		}
		for (int k = 0; k < 4; k++) // the edges that are in front
			if (y[k + 1] > y[k] || y[k] > y[(k + 3) & 3])
				plot(out, x, y[k] >> 4, 15);
	}
}

/* The ball with the checks. It bounces about, then comes at the viewer. */
FX_RAM
static void ball_points(int cx, int cy, int r, int spin, uint8_t *out)
{
	int inv = 65536 / r;
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int nx = ((x * 16 + 8 - cx) * inv) >> 8, ny = ((y * 16 + 8 - cy) * inv) >> 8, q = nx * nx + ny * ny;
			if (q >= 65536)
				continue;
			int u = (nx * 15 + ny * 5) >> 4, v = (ny * 15 - nx * 5) >> 4; // it leans
			int z = 256 - (q >> 9) - (int)(((q >> 8) * (q >> 8)) >> 11) - (q > 52000 ? (q - 52000) >> 7 : 0); // about sqrt(1 - q)
			z = z < 8 ? 8 : z;
			int lon = ((turn_of(z, u) + spin) & 1023) / 171, lat = v < -84 ? 0 : v < 84 ? 1 : 2;
			out[y * FX_W + x] = (lon + lat) & 1 ? 4 + (z * 11 >> 8) : 1;
		}
}

static void d_boing(int t, uint8_t *out)
{
	int r = 72, cx = FX_W * 8 + (fx_sin(t / 4) * 255 >> 14), hop = fx_sin((t * 512 / 900) & 511);
	int cy = 176 - r - (hop * 32 >> 14);
	if (t >= 5000) { // at the viewer, and back
		int s = fx_sin(go(t, 5000, 7000, 0, 512));
		r += (int)((int64_t)s * s >> 14) * 230 >> 14;
		cx += (FX_W * 8 - cx) * s >> 14;
		cy += (88 - cy) * s >> 14;
	}
	for (int x = 0; x < FX_W; x++) { // its shadow
		int dx = x * 16 + 8 - cx;
		if (r < 100 && dx * dx < (r - (hop * 30 >> 14)) * (r - (hop * 30 >> 14)))
			out[(FX_H - 1) * FX_W + x] = 2;
	}
	ball_points(cx, cy, r, t / 3, out);
}

/* A ring with a round body, turning; the nearest point counts for each LED. */
FX_RAM
static void donut_points(int a, int b, uint8_t *out)
{
	enum { BIG = 142, SMALL = 62, ROUND = 120, TUBE = 32 }; // radii, 1/16 LEDs, and numbers of points
	int16_t deep[FX_W * FX_H];
	int sa = fx_sin_tab[(a >> 2) & 255] >> 4, ca = fx_sin_tab[((a >> 2) + 64) & 255] >> 4; // Q10
	int sb = fx_sin_tab[(b >> 2) & 255] >> 4, cb = fx_sin_tab[((b >> 2) + 64) & 255] >> 4;
	for (int i = 0; i < FX_W * FX_H; i++)
		deep[i] = 32767;
	for (int j = 0; j < TUBE; j++) {
		int st = fx_sin_tab[(j * 256 / TUBE) & 255] >> 4, ct = fx_sin_tab[(j * 256 / TUBE + 64) & 255] >> 4;
		int far = (BIG << 4) + (SMALL * ct >> 6), high = SMALL * st >> 6; // 1/256 LEDs
		// what does not change round the ring
		int hy = high * ca >> 10, hz = high * sa >> 10, my = st * ca >> 10, mz = st * sa >> 10;
		for (int i = 0; i < ROUND; i++) {
			int sp = fx_sin_tab[(i * 546 >> 8) & 255] >> 4, cp = fx_sin_tab[((i * 546 >> 8) + 64) & 255] >> 4;
			int x = far * cp >> 10, z0 = far * sp >> 10;
			int y = hy - (z0 * sa >> 10), z = hz + (z0 * ca >> 10);
			int px = (x * cb - y * sb) >> 10, py = (x * sb + y * cb) >> 10;
			px = (px + FX_W * 128) >> 8, py = (py + FX_H * 128) >> 8;
			if ((unsigned)px >= FX_W || (unsigned)py >= FX_H || z >= deep[py * FX_W + px])
				continue;
			int nx = ct * cp >> 10, n0 = ct * sp >> 10, ny = my - (n0 * sa >> 10), nz = mz + (n0 * ca >> 10);
			int lx = (nx * cb - ny * sb) >> 10, ly = (nx * sb + ny * cb) >> 10;
			int l = -(lx * 5 + ly * 9 + nz * 10); // the light: from the left, above and in front
			l = l > 0 ? 1 + ((l >> 7) * (l >> 7) * 3 >> 11) : 1;
			deep[py * FX_W + px] = z;
			out[py * FX_W + px] = l > 15 ? 15 : l;
		}
	}
}

/* Two strands wound round each other, with their rungs. */
static void d_helix(int t, uint8_t *out)
{
	enum { PITCH = 30, RUNG = 128 };                      // 1/1024 turns a column, and from rung to rung
	int turn = t * 2 / 5;
	for (int pass = 0; pass < 3; pass++)                  // the far strand, the rungs, the near strand
		for (int x = 0; x < FX_W; x++) {
			int a = x * PITCH + turn, y = 88 + (fx_sin(a) * 70 >> 14), c = fx_cos(a);
			if (pass == 1) {
				if (a / RUNG != (a - PITCH) / RUNG) {
					line(out, x * 16 + 8, y, x * 16 + 8, 88, 5);
					line(out, x * 16 + 8, 88, x * 16 + 8, 176 - y, 2);
				}
				continue;
			}
			for (int s = 0; s < 2; s++, y = 176 - y, c = -c) {
				if ((c > 0) != (pass == 2))
					continue;
				int row = y >> 4, l = pass ? 9 + (c * 6 >> 14) : 3;
				if (pass)                         // dark round the near one
					box(x, row - 2, 1, 5, 0, out);
				box(x, row - (pass ? 1 : 0), 1, pass ? 3 : 2, l, out);
			}
		}
}

static int band_high(int b, int t)
{
	if (t < 0)
		return 0;
	int i = t / 125, f = t % 125, beat = t % 500;
	int p = hash32(b * 97 + i) % 100, q = hash32(b * 97 + i + 1) % 100, v = (p * (125 - f) + q * f) / 125;
	int kick = b < 4 ? 80 - beat / 5 : b > 7 ? 70 - ((t + 250) % 500) / 5 : 40 - beat / 12;
	v = v / 2 + (kick > 0 ? kick : 0) * (10 - (b & 1) * 2) / 10;
	if (t >= 4000 && t < 4900)
		v = v * (t < 4300 ? 4300 - t : 0) / 300;     // the music holds its breath
	if (t >= 4900 && t < 5400)
		v = 115 - (t - 4900) / 9;
	return v * 11 / 105 > 11 ? 11 : v * 11 / 105;
}

/* Eleven bars of three LEDs, and their peaks that fall slowly. */
static void d_equalizer(int t, uint8_t *out)
{
	for (int b = 0; b < 11; b++) {
		int h = band_high(b, t), top = h;
		for (int k = 1; k < 14; k++) {
			int p = band_high(b, t - k * 60) - k * k / 18;
			top = p > top ? p : top;
		}
		for (int y = 0; y < h; y++)
			box(b * 4, FX_H - 1 - y, 3, 1, y < 4 ? 3 : y < 8 ? 6 : 10, out);
		if (top > 0)
			box(b * 4, FX_H - top, 3, 1, 15, out);
	}
}

/* One bar a row, each over the ones before, which hang down and fade. */
static void d_kefrens(int t, uint8_t *out)
{
	static const uint8_t shade[] = { 3, 7, 12, 15, 12, 7, 3 };
	uint8_t row[FX_W];
	memset(row, 0, sizeof(row));
	for (int y = 0; y < FX_H; y++) {
		for (int x = 0; x < FX_W; x++)
			row[x] = row[x] * 11 >> 4;
		for (int k = 0; k < 2; k++) {
			int x = 22 + (fx_sin(y * 50 + t / 3 + k * 512) * 12 >> 14) + (fx_sin(y * 27 - t / 4 + k * 300) * 7 >> 14);
			for (int q = 0; q < 7; q++)
				if ((unsigned)(x + q - 3) < FX_W)
					row[x + q - 3] = shade[q];
		}
		memcpy(out + y * FX_W, row, FX_W);
	}
}

/* Three soft spots of light, and the glow that they leave behind. */
static void d_shadebobs(int t, uint8_t *out)
{
	static const uint8_t spot[5][5] = { { 0, 1, 2, 1, 0 }, { 1, 4, 6, 4, 1 }, { 2, 6, 8, 6, 2 }, { 1, 4, 6, 4, 1 }, { 0, 1, 2, 1, 0 } };
	uint16_t sum[FX_W * FX_H];
	memset(sum, 0, sizeof(sum));
	for (int b = 0; b < 3; b++)
		for (int k = 0; k < 22; k++) {
			int u = t - k * 24 + b * 1700;
			int x = 22 + (fx_sin(u * 2 / 7 + b * 341) * 20 >> 14), y = 5 + (fx_sin(u * (5 + b) / 11 + b * 200) * 5 >> 14);
			for (int j = 0; j < 5; j++)
				for (int i = 0; i < 5; i++)
					if ((unsigned)(x + i - 2) < FX_W && (unsigned)(y + j - 2) < FX_H)
						sum[(y + j - 2) * FX_W + x + i - 2] += spot[j][i] * (22 - k) * (k ? 1 : 3);
		}
	for (int i = 0; i < FX_W * FX_H; i++) {
		int v = sum[i] / 22;
		v = v > 30 ? 30 : v;
		out[i] = v * v / 60;
	}
}

FX_RAM
static void jump_points(int t, uint8_t *out)
{
	for (int i = 0; i < FX_W * FX_H; i++) {
		int a = polar_a[i], r = polar_r[i];
		uint32_t q = hash32((a + (fx_sin_tab[(t / 12) & 255] >> 12)) >> 2 & 63);
		int p = (r * 2 - t * (3 + (q & 1)) / 4 + (q >> 8)) & 255;
		int l = p < 130 ? p * 15 / 130 : 0;
		out[i] = (q & 6) ? l * (r > 60 ? 60 : r) / 60 : 0;
	}
}

/* Stars, the jump, the tunnel of light, and a planet on the other side. */
static void d_hyperspace(int t, uint8_t *out)
{
	enum { JUMP = 3000, THERE = 5800 };
	if (t < JUMP || t >= THERE) {
		int u = t < JUMP ? t : t - THERE, pull = t < JUMP ? (t > 1500 ? (t - 1500) * (t - 1500) / 2200 : 0) : (u < 260 ? (260 - u) * 3 : 0);
		if (t >= THERE) {
			disc(35 * 16, 9 * 16, 118, 7, out);
			disc(35 * 16 + 44, 9 * 16 + 30, 112, 1, out);
		}
		for (int i = 0; i < 34; i++) {
			uint32_t q = hash32(40 + i);
			int x = q % (FX_W * 16), y = (q >> 12) % (FX_H * 16), dx = x - FX_W * 8, dy = y - 88;
			if (t < JUMP)                         // drifting outwards
				x += dx * u / 24000, y += dy * u / 24000;
			if ((unsigned)(x >> 4) < FX_W && (unsigned)(y >> 4) < FX_H && t >= THERE && out[(y >> 4) * FX_W + (x >> 4)] > 0)
				continue;
			if (pull)
				line(out, x, y, x + dx * pull / 250, y + dy * pull / 250, 5 + (i % 3) * 5);
			else
				plot(out, x >> 4, y >> 4, 4 + (i % 3) * 5);
		}
	} else {
		if (!polar_ok)
			polar_init();
		jump_points(t, out);
	}
	int u = t - JUMP;
	if (u >= 0 && u < 70)
		for (int i = 0; i < FX_W * FX_H; i++)
			if (out[i] < 11)
				out[i] = 11;
}

/* A spiral galaxy, lying at an angle. */
FX_RAM
static void galaxy_points(int turn, int lean, int size, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - FX_W * 8, dy = y * 16 + 8 - FX_H * 8;
			dy = (dy * 256 + dx * lean) * 11 >> 10;       // flat: 2.75 times as far
			int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			int r = ax > ay ? (ax * 123 + ay * 51) >> 7 : (ay * 123 + ax * 51) >> 7; // about the distance
			r = r * size >> 8;
			int s = fx_sin_tab[((turn_of(dx, dy) * 2 - r * 4 + turn) >> 2) & 255];
			int arm = (s + 5000) >> 7, l;                 // dark between the arms
			arm = arm < 0 ? 0 : arm;
			l = (arm * arm >> 9) * (420 - r) >> 11;       // dimmer outside
			l = r > 420 ? 0 : l;
			int core = 20 - r / 4;
			l = core > l ? core : l;
			uint32_t q = (x * 7919u + y * 104729u) * 2654435761u >> 20;
			if (l > 1 && l < 10 && q % 9 == 0)
				l += 4;
			out[y * FX_W + x] = l > 15 ? 15 : l < 0 ? 0 : l;
		}
}

enum { N = 3, LIFE = 2600 };                             // rings at a time, and for how long

FX_RAM
static void water_points(const int *dropx, const int *dropz, const int *age, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int z = 9000 / (y + 14), wide = z * 10 / 300;            // how far away this row is
		for (int x = 0; x < FX_W; x++) {
			int px = (2 * x + 1 - FX_W) * wide / 2, sum = 0;
			for (int k = 0; k < N; k++) {
				if (age[k] <= 0 || age[k] > LIFE)
					continue;
				int dx = px - dropx[k], dy = z - dropz[k];
				dx = dx < 0 ? -dx : dx, dy = dy < 0 ? -dy : dy;
				int r = dx > dy ? (dx * 123 + dy * 51) >> 7 : (dy * 123 + dx * 51) >> 7;
				int in = age[k] / 3 - r;                // behind the first wave
				if (in < 0 || in > 192)
					continue;
				int one = (in < 64 ? fx_sin_tab[in * 2] >> 6 : in >= 128 ? fx_sin_tab[(in - 128) * 2] >> 7 : 0) * (LIFE - age[k]) / LIFE;
				sum = one > sum ? one : sum;
			}
			if (sum > 0) {
				int l = sum * sum >> 12;
				out[y * FX_W + x] = l > 15 ? 15 : l;
			}
		}
	}
}

/* Drops fall on dark water, seen from above at an angle. */
static void d_ripples(int t, uint8_t *out)
{
	enum { EACH = 1150 };
	static const int16_t at[][2] = { { 0, 450 }, { -230, 540 }, { 170, 410 }, { -120, 420 }, { 260, 560 }, { 40, 580 }, { -170, 440 } };
	int dropx[N], dropz[N], age[N];
	for (int k = 0; k < N; k++) {
		int i = t / EACH - k;
		age[k] = i < 0 ? -1 : t - i * EACH - 330;
		dropx[k] = at[(i + 70) % 7][0], dropz[k] = at[(i + 70) % 7][1];
	}
	water_points(dropx, dropz, age, out);
	for (int k = 0; k < 2; k++) // the drop itself, before it is there
		if (age[k] < 0 && age[k] > -330 && t > EACH) {
			int row = 9000 / dropz[k] - 14, wide = dropz[k] * 10 / 300, x = FX_W / 2 + dropx[k] / wide;
			int y = row + age[k] / 28;
			plot(out, x, y, 15);
			plot(out, x, y - 1, 8);
		}
}

/* ---- the temperature ---- */

/* 6 wide, 9 high, strokes of two LEDs; the last one is a C */
static const uint8_t big_digit[11][9] = {
	{ 30, 63, 51, 51, 51, 51, 51, 63, 30 }, { 12, 28, 60, 12, 12, 12, 12, 63, 63 },
	{ 30, 63, 51, 3, 6, 12, 24, 63, 63 },   { 62, 63, 3, 3, 30, 3, 3, 63, 62 },
	{ 6, 14, 30, 54, 54, 63, 63, 6, 6 },    { 63, 63, 48, 62, 63, 3, 3, 63, 62 },
	{ 30, 62, 48, 62, 63, 51, 51, 63, 30 }, { 63, 63, 3, 6, 6, 12, 12, 24, 24 },
	{ 30, 63, 51, 51, 30, 51, 51, 63, 30 }, { 30, 63, 51, 51, 63, 31, 3, 31, 30 },
	{ 30, 63, 51, 48, 48, 48, 51, 63, 30 } };

static void glyph(int n, int x0, int y0, int l, uint8_t *out)
{
	for (int pass = 0; pass < 2; pass++)          // first a dark rim, then the light
		for (int y = 0; y < 9; y++)
			for (int x = 0; x < 6; x++)
				if (big_digit[n][y] >> (5 - x) & 1) {
					if (pass)
						box(x0 + x, y0 + y, 1, 1, l, out);
					else
						box(x0 + x - 1, y0 + y - 1, 3, 3, 0, out);
				}
}

/* The liquid in a thermometer rises to the temperature of the badge, then
 * the number: in snow below 15 degrees, in fire from 30, else in sunshine.
 * It stays live: a new reading shows at once. 10 s */
static void s_temp(int t, int temp, uint8_t *out)
{
	enum { WIPE = 3000, TUBE = 11, WARM = 15, HOT = 30 };
	uint8_t tube[FX_W * FX_H];
	int front = go(t, WIPE, WIPE + 350, -2, FX_W + 2);
	temp = temp < -40 ? -40 : temp > 99 ? 99 : temp;

	memset(tube, 0, sizeof(tube));
	if (t < WIPE + 350) {
		int full = (temp + 10) * 8 + 16;              // -10 to 50 degrees on 30 LEDs, in 1/16
		full = full < 0 ? 0 : full > 31 * 16 ? 31 * 16 : full;
		int left = t < 1700 ? 0 : 2600 - t;           // it swings about its height
		int high = full * ease(t, 300, 1700) >> 8;
		if (left > 0)
			high += (fx_sin((t - 1700) * 5 / 2) * (left / 18) >> 14);
		box(TUBE - 1, 2, 32, 1, 4, tube), box(TUBE - 1, 8, 32, 1, 4, tube);
		box(TUBE + 31, 3, 1, 5, 4, tube);
		for (int k = 0; k < 7; k++)                   // every ten degrees
			box(TUBE + 1 + k * 5, 9, 1, 2, 4, tube);
		disc(5 * 16 + 8, 5 * 16 + 8, 88, 11, tube);
		disc(4 * 16, 3 * 16 + 8, 18, 15, tube);
		for (int x = 0; x < 31; x++) {
			int in = high - x * 16;
			if (in > 0)
				box(TUBE + x - 1, 4, 1, 3, in <= 16 ? 15 : 11, tube);
		}
	}
	if (t >= WIPE) {
		int shown = go(t, WIPE + 200, 4300, 0, temp), n = shown < 0 ? -shown : shown;
		int wide = (n > 9 ? 14 : 6) + (shown < 0 ? 6 : 0) + 12, x = (FX_W - wide) / 2;
		if (!polar_ok)
			polar_init();
		if (temp >= HOT)
			bg_fire(t, temp >= 40 ? 8 : 6, out);
		else if (temp < WARM)
			snow(0, 14, 6, t, out), snow(1, 9, 6, t, out);
		else
			bg_rays(t, 4, out);
		if (shown < 0) {
			box(x - 1, 4, 6, 4, 0, out), box(x, 5, 4, 2, 15, out);
			x += 6;
		}
		if (n > 9)
			glyph(n / 10, x, 1, 15, out), x += 8;
		glyph(n % 10, x, 1, 15, out), x += 7;
		box(x, 0, 5, 5, 0, out);
		box(x + 1, 1, 3, 3, 10, out), box(x + 2, 2, 1, 1, 0, out);
		glyph(10, x + 5, 1, 10, out);
	}
	if (front < FX_W)
		for (int y = 0; y < FX_H; y++)
			for (int x = 0; x < FX_W; x++)
				if (x >= front)
					out[y * FX_W + x] = x < front + 2 ? 15 : tube[y * FX_W + x];
	if (t > 9700)
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = out[i] * (10000 - t) / 300;
}

/* ---- ten more, for those who know ---- */

/* The Julia set of a c that wanders on a circle. The picture is the same upside
 * down and back to front, so half of it is worked out. */
FX_RAM
static void julia_points(int cr, int ci, int wide, uint8_t *out)
{
	for (int i = 0; i < FX_W * FX_H / 2; i++) {
		int l = 0;
		for (int k = 0; k < 2; k++) {                 // two samples to each LED
			int zr = (4 * (i % FX_W) + 1 + 2 * k - 2 * FX_W) * wide / (FX_W * 2);
			int zi = (4 * (i / FX_W) + 3 - 2 * k - 2 * FX_H) * wide * 5 / (FX_W * 8);
			int n = 0, a = zr * zr >> 12, b = zi * zi >> 12;
			while (n < 32 && a + b < 6 << 12) {
				zi = (zr * zi >> 11) + ci;
				zr = a - b + cr;
				a = zr * zr >> 12, b = zi * zi >> 12;
				n++;
			}
			if (n < 32) {                         // between two rounds by how far it got
				int v = n * 16 + (16 * 6 << 12) / (a + b) - 44;
				l += v < 0 ? 0 : v > 400 ? 240 : v * 3 / 5;
			}
		}
		l >>= 5;
		out[i] = out[FX_W * FX_H - 1 - i] = l;
	}
}

/* A black hole with its disc of glowing gas. The light of the far side is bent
 * over the top; the side that comes nearer is brighter. A star falls in. 9 s */
static void s_blackhole(int t, uint8_t *out)
{
	int flare = t > 6300 && t < 7500 ? (7500 - t) * 200 / 1200 : 0;
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - FX_W * 8, dy = y * 16 + 8 - 84, q = dx * dx + dy * dy, ax = dx < 0 ? -dx : dx;
			int r = q < 65025 ? (int)root(q) : 255, l = 0;
			int side = 256 - dx * 5 / 4, off = r - 74, band = dy < 0 ? 30 : 17;
			side = (side < 80 ? 80 : side > 400 ? 400 : side) + flare;
			off = off < 0 ? -off * 3 / 2 : off;
			if (off < band)
				l = 15 * (band - off) / band * side >> 8;
			int thick = 36 - ax / 13, yo = dy - 8;
			yo = yo < 0 ? -yo : yo;
			if (ax < 345 && yo < thick) {
				int gas = 200 + (fx_sin_tab[(dx * 3 / 4 - t / 5) & 255] * 50 >> 14) + (fx_sin_tab[(dx * 7 / 4 - t / 3) & 255] * 40 >> 14);
				int l2 = (5 + 14 * (345 - ax) / 345) * (thick - yo) / thick * gas >> 8;
				l2 = l2 * (side + 256) >> 9;
				l = l2 > l ? l2 : l;
			}
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	for (int i = 0; i < 18; i++) {                        // stars, pushed aside by it
		uint32_t s = hash32(900 + i);
		int x = (int)((s + t / 6) % (FX_W * 16)) - FX_W * 8, y = (int)((s >> 12) % (FX_H * 16)) - 84, q = x * x + y * y + 1;
		x += x * 7000 / (q + 2000), y += y * 7000 / (q + 2000);
		x = (x + FX_W * 8) >> 4, y = (y + 84) >> 4;
		if ((unsigned)x < FX_W && (unsigned)y < FX_H && !out[y * FX_W + x])
			out[y * FX_W + x] = 2 + i % 3 * 2;
	}
	if (t > 2500 && t < 6500)
		for (int k = 0; k < 16; k++) {                // it is drawn out into a thread
			int u = t - 2500 - k * k * 2;
			if (u < 0 || u > 3900)
				continue;
			int far = 370 - (u / 10) * (u / 10) / 500, a = 480 + u / 5 + (u / 10) * (u / 10) / 90;
			int x = far * fx_cos(a) >> 14, y = far * fx_sin(a) >> 16;
			if (fx_sin(a) < 0 && x > -62 && x < 62)
				continue;                     // behind it
			dot(out, FX_W * 8 + x, 90 + y, 15 - k * 3 / 4);
			if (!k)
				disc(FX_W * 8 + x, 90 + y, 14, 15, out);
		}
}

/* A walk through a maze, seen with one's own eyes. 10 s */
static void s_maze(int t, uint8_t *out)
{
	static const char *const map[] = {
		"##########", "#...#....#", "###.#.##.#", "#...#.#..#", "#.###.#.##", "#.....#..E", "##########" };
	static const uint8_t way[][2] = { { 1, 1 }, { 3, 1 }, { 3, 3 }, { 1, 3 }, { 1, 5 }, { 5, 5 }, { 5, 1 }, { 8, 1 },
		{ 8, 3 }, { 7, 3 }, { 7, 5 }, { 9, 5 } };
	enum { STEP = 280, TURN = 230 };
	int px = 0, py = 0, a = 0, left = t;
	for (int i = 0; i < 11; i++) {
		int dx = way[i + 1][0] - way[i][0], dy = way[i + 1][1] - way[i][1];
		int n = dx + dy < 0 ? -dx - dy : dx + dy, took = left < n * STEP ? left : n * STEP;
		px = way[i][0] * 256 + 128 + dx * 256 * took / (n * STEP);
		py = way[i][1] * 256 + 128 + dy * 256 * took / (n * STEP);
		a = dx > 0 ? 0 : dx < 0 ? 512 : dy > 0 ? 256 : 768;
		left -= took;
		if (!left || i == 10)
			break;
		dx = way[i + 2][0] - way[i + 1][0], dy = way[i + 2][1] - way[i + 1][1];
		int b = dx > 0 ? 0 : dx < 0 ? 512 : dy > 0 ? 256 : 768, by = ((b - a + 512) & 1023) - 512;
		if (left < TURN) {
			a += by * ease(left, 0, TURN) >> 8;
			break;
		}
		left -= TURN;
	}
	int c = fx_cos(a), s = fx_sin(a), bob = fx_sin(t * 1024 / (STEP * 2)) * 6 >> 14;
	for (int x = 0; x < FX_W; x++) {
		int cam = (2 * x + 1 - FX_W) * 400 / FX_W;    // 1/256: half the view is 1.5 wide
		int rx = c - (int)((int64_t)s * cam >> 8), ry = s + (int)((int64_t)c * cam >> 8);
		int mx = px >> 8, my = py >> 8, side = 0;
		int gx = rx > -8 && rx < 8 ? 1 << 19 : (1 << 22) / (rx < 0 ? -rx : rx);
		int gy = ry > -8 && ry < 8 ? 1 << 19 : (1 << 22) / (ry < 0 ? -ry : ry);
		int nx = (rx < 0 ? px & 255 : 256 - (px & 255)) * gx >> 8, ny = (ry < 0 ? py & 255 : 256 - (py & 255)) * gy >> 8;
		if (mx > 9)
			mx = 9;
		for (int k = 0; k < 20 && (map[my][mx] == '.' || !k); k++) {
			if (nx < ny)
				nx += gx, mx += rx < 0 ? -1 : 1, side = 0;
			else
				ny += gy, my += ry < 0 ? -1 : 1, side = 1;
			if (mx < 0 || mx > 9 || my < 0 || my > 6) {
				mx = 9, my = 5;
				break;
			}
		}
		int d = side ? ny - gy : nx - gx;
		d = d < 24 ? 24 : d;
		int u = (side ? px + (int)((int64_t)d * rx >> 14) : py + (int)((int64_t)d * ry >> 14)) & 255;
		int half = 88 * 230 / d, l = (side ? 8 : 14) - d / (side ? 130 : 75), light = map[my][mx] == 'E';
		l = l < 1 ? 1 : l;
		for (int y = 0; y < FX_H; y++) {
			int v = y * 16 + 8 - 88 - bob, av = v < 0 ? -v : v, p;
			if (av >= half) {                     // the floor, lit near the feet
				p = v > 60 ? 1 : 0;
			} else if (light) {
				p = 15;
			} else {
				p = l;
				int row = (v + half) * 3 / (2 * half + 1);       // three courses of stone
				int joint = ((u + (row & 1) * 64) & 127) * 88 * 230 / d >> 8; // LEDs from the joint, 1/16
				if (half > 60 && (joint < 16 || (v + half) * 3 % (2 * half) < 48))
					p = l / 4;
			}
			out[y * FX_W + x] = p;
		}
	}
	int glow = go(t, 9200, 9700, 0, 15);
	for (int i = 0; i < FX_W * FX_H; i++) {
		int l = out[i] > glow ? out[i] : glow;
		out[i] = t > 9750 ? l * (10000 - t) / 250 : l;
	}
}

/* A planet with rings, four samples to each LED. */
FX_RAM
static void saturn_points(int size, int flat, int lean, int turn, uint8_t *out)
{
	enum { R = 74 };
	int cs = fx_sin_tab[((lean >> 2) + 64) & 255], sn = fx_sin_tab[(lean >> 2) & 255];
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int dx = (x * 16 + 4 + (k & 1) * 8 - FX_W * 8) * size >> 8, dy = (y * 16 + 4 + (k >> 1) * 8 - 88) * size >> 8;
				int u = (dx * cs + dy * sn) >> 14, v = (dy * cs - dx * sn) >> 14, l = 0;
				int q = u * u + v * v, w = v * 256 / flat, e = u * u + w * w;
				if (w > -400 && w < 400 && e < 62000 && e > 102 * 102) {
					int r = root(e);
					l = r < 118 ? 24 : r < 178 ? 120 - ((r >> 3) & 1) * 30 : r < 194 ? 0 : r < 240 ? 60 : 0;
					if (v < 0 && u > 20 && u < 130)       // the planet's shadow on them
						l >>= 2;
				}
				if (q < R * R && !(l && v > 0)) {
					int z = R - q / R;                     // about how far it bulges
					int light = (-u * 5 - v * 5 + z * 8) >> 2;   // from the upper left
					int band = fx_sin_tab[((v * 9 + (u * u >> 8)) >> 1) & 255] >> 9;
					int storm = (u + turn) & 255;
					light = light < 6 ? 6 : light;
					l = light * (200 + band) >> 7;
					if (v > 18 && v < 34 && storm < 30)
						l += 60;
				}
				sum += l > 240 ? 240 : l;
			}
			if (sum >= 32)
				out[y * FX_W + x] = sum >> 6;
		}
}

static void s_saturn(int t, uint8_t *out)
{
	int size = 256 + (ease(t, 0, 2600) - 256) * -7, flat = 78 + (fx_sin(t / 9) * 34 >> 14);
	stars(20, 1300, t, out);
	for (int back = 1; back >= 0; back--) {               // two moons
		for (int k = 0; k < 2; k++) {
			int a = t / (k ? 7 : 11) + k * 400, s = fx_sin(a);
			if ((s < 0) == back)
				disc(FX_W * 8 + ((k ? 300 : 335) * 256 / size * fx_cos(a) >> 14), 88 + (s * 66 >> 14) * 256 / size, k ? 9 : 14, 13, out);
		}
		if (back)
			saturn_points(size, flat, -60, t / 14, out);
	}
}

/* Conway's Game of Life: the glider gun. A new generation every 85 ms */
enum { LIFE_H = 28 };
static uint64_t life_now[LIFE_H], life_old[FX_H];
static int life_gen = 1 << 20;

static void life_step(void)
{
	uint64_t above = 0;
	for (int y = 0; y < FX_H; y++)
		life_old[y] = life_now[y + 1];
	for (int y = 0; y < LIFE_H; y++) {
		uint64_t m = life_now[y], below = y < LIFE_H - 1 ? life_now[y + 1] : 0;
		uint64_t nb[8] = { above << 1, above, above >> 1, m << 1, m >> 1, below << 1, below, below >> 1 };
		uint64_t one = 0, two = 0, four = 0;          // counted in every column at once
		for (int k = 0; k < 8; k++) {
			uint64_t c = one & nb[k], c2 = two & c;
			one ^= nb[k], two ^= c, four |= c2;
		}
		life_now[y] = two & ~four & (one | m);
		above = m;
	}
}

static void d_life(int t, uint8_t *out)
{
	static const uint8_t gun[][2] = { { 24, 0 }, { 22, 1 }, { 24, 1 }, { 12, 2 }, { 13, 2 }, { 20, 2 }, { 21, 2 }, { 34, 2 },
		{ 35, 2 }, { 11, 3 }, { 15, 3 }, { 20, 3 }, { 21, 3 }, { 34, 3 }, { 35, 3 }, { 0, 4 }, { 1, 4 }, { 10, 4 },
		{ 16, 4 }, { 20, 4 }, { 21, 4 }, { 0, 5 }, { 1, 5 }, { 10, 5 }, { 14, 5 }, { 16, 5 }, { 17, 5 }, { 22, 5 },
		{ 24, 5 }, { 10, 6 }, { 16, 6 }, { 24, 6 }, { 11, 7 }, { 15, 7 }, { 12, 8 }, { 13, 8 } };
	int want = t < 1500 ? 0 : (t - 1500) / 85;
	if (life_gen > want) {
		memset(life_now, 0, sizeof(life_now)), memset(life_old, 0, sizeof(life_old));
		for (unsigned i = 0; i < sizeof(gun) / 2; i++)
			life_now[gun[i][1] + 1] |= 1ull << (gun[i][0] + 4);
		life_gen = 0;
	}
	for (; life_gen < want; life_gen++)
		life_step();
	int sweep = t / 24;                                   // it is written from left to right
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W && x <= sweep; x++)
			if (life_now[y + 1] >> x & 1)
				out[y * FX_W + x] = x == sweep || !(life_old[y] >> x & 1) ? 15 : 9;
			else if (life_old[y] >> x & 1)
				out[y * FX_W + x] = 3;
}

/* Wheels on wheels draw a wave that gets squarer with every wheel. */
static void d_fourier(int t, uint8_t *out)
{
	enum { CX = 6 * 16, CY = 88, FROM = 14 };
	int amp[5], x = CX, y = CY, a = t / 3;
	for (int k = 0; k < 5; k++)                           // 4/pi, a third of it, a fifth ...
		amp[k] = 78 * (k ? ease(t, k * 1500, k * 1500 + 500) : 256) / (2 * k + 1) >> 8;
	for (int k = 0; k < 5 && (amp[k] || !k); k++) {
		if (k < 2)
			for (int b = 0; b < 1024; b += k ? 64 : 24)
				dot(out, x + (amp[k] * fx_cos(b) >> 14), y + (amp[k] * fx_sin(b) >> 14), 3);
		int nx = x + (amp[k] * fx_cos(a * (2 * k + 1)) >> 14), ny = y + (amp[k] * fx_sin(a * (2 * k + 1)) >> 14);
		line(out, x, y, nx, ny, 9);
		x = nx, y = ny;
	}
	for (int q = (x >> 4) + 2; q < FROM; q++)
		plot(out, q, y >> 4, 3);
	int was = y;
	for (int k = 0; k < FX_W - FROM; k++) {
		int v = CY;
		for (int j = 0; j < 5; j++)
			v += amp[j] * fx_sin((a - k * 62) * (2 * j + 1)) >> 14;
		int l = 15 - k / 3;
		if (k)
			line(out, (FROM + k) * 16 - 8, was, (FROM + k) * 16 + 8, v, l);
		int lo = (was < v ? was : v) >> 4, hi = (was < v ? v : was) >> 4;
		for (int q = lo + 1; q < hi; q++)
			plot(out, FROM + k, q, l);
		was = v;
	}
	disc(x, y, 14, 15, out);
}

/* Down the trench, two shots into the one weak spot. 9 s */
static void s_trench(int t, uint8_t *out)
{
	enum { FIRE = 5200, HIT = 6000 };
	int cx = FX_W + (fx_sin(t / 5) * 7 >> 14);            // half LEDs; the ship weaves
	if (t < HIT) {
		stars(12, 77, t, out);
		for (int y = 0; y < FX_H; y++)
			for (int x = 0; x < FX_W; x++) {
				int dx = 2 * x + 1 - cx, dy = 2 * y - 6, ax = dx < 0 ? -dx : dx, z, lane, wall;
				ax = ax ? ax : 1;
				if (dy < 0 && -dy * 6 > ax)
					continue;                     // the sky
				wall = dy <= 0 || ax * 2 > dy * 3;
				z = wall ? 4200 / ax : 2800 / dy;
				lane = wall ? (dy * 12 / ax + 24) / 3 : dx * 2 / dy + 8;
				int p = z + t * 2 / 3, fade = 256 - z / 5;
				if (fade < 0)
					fade = 0;
				uint32_t s = hash32((p >> 6) * 31 + lane * 7 + (wall ? dx < 0 ? 100 : 200 : 0));
				int l = (p & 255) < 26 ? 13 : (s & 3) * (s & 3);
				if (!wall && (lane == 8 || lane == 7) && (p & 511) < 120)
					l = 13;                       // lamps along the middle
				l = l * fade >> 8;
				out[y * FX_W + x] = l;
			}
		for (int k = 0; k < 3; k++) {                 // they shoot back
			int u = (t + k * 370) % 1100, side = hash32((t + k * 370) / 1100 + k * 9) % 60 - 30;
			if (u < 420 && t < FIRE) {
				int n = 4200 / (440 - u), f = 4200 / (520 - (u > 60 ? u : 60));
				line(out, cx * 8 + side * f / 8, 48 - f, cx * 8 + side * n / 8, 48 - n / 2, 15);
			}
		}
		if (t >= FIRE) {                              // the two shots
			int u = t - FIRE, w = 160 - u / 5, h = 110 - u * 60 / 800;
			for (int k = -1; k <= 1; k += 2)
				disc(cx * 8 + k * w * (800 - u) / 800, 48 + h * (800 - u) / 800, 24 - u / 45, 15, out);
		}
		return;
	}
	int u = t - HIT, mx = FX_W * 8;                       // from far away
	stars(16, 88, t, out);
	if (u < 1100) {
		disc(mx, 88, 72, 7, out);
		for (int x = 0; x < FX_W; x++)                // the trench round it
			if (out[5 * FX_W + x] == 7)
				out[5 * FX_W + x] = 2;
		disc(mx - 28, 50, 18, 3, out);
		if (u > 500)                                  // light breaks out of it
			for (int k = 0; k < 7; k++) {
				int a = hash32(k + 5) & 1023, r = (u - 500) / 5;
				line(out, mx, 88, mx + (r * fx_cos(a) >> 14), 88 + (r * fx_sin(a) >> 14), 15);
			}
		return;
	}
	u -= 1100;
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - mx, dy = y * 16 + 8 - 88;
			dx = dx < 0 ? -dx : dx, dy = dy < 0 ? -dy : dy;
			int flat = dx + dy * 5, r = dx > dy ? (dx * 123 + dy * 51) >> 7 : (dy * 123 + dx * 51) >> 7;
			int ring = u * 2 / 3 - flat, l = 0;           // the ring runs far ahead of the ball
			if (ring > 0 && ring < 90)
				l = 15 - ring / 8;
			int ball = 60 + u / 4 - r - (int)(hash32(y * 64 + x + u / 70 * 31) & 31);
			int l2 = ball > 0 ? 15 - u / 90 : 0;
			l = l2 > l ? l2 : l;
			if (l > out[y * FX_W + x])
				out[y * FX_W + x] = l;
		}
	for (int k = 0; k < 26; k++) {
		uint32_t q = hash32(burst_seed + k);
		int a = q & 1023, v = 40 + (q >> 10) % 120, far = v * u / 700, l = 15 - u / 130;
		if (l > 0)
			dot(out, mx + (far * 2 * fx_cos(a) >> 14), 88 + (far * fx_sin(a) >> 14), l);
	}
}

/* a filled triangle, corners in 1/16 LEDs; s: 1 or -1, the way round it goes */
FX_RAM
static void tri(int ax, int ay, int bx, int by, int cx, int cy, int s, int l, uint8_t *out)
{
	int e0 = (bx - ax) * s, f0 = (by - ay) * s, e1 = (cx - bx) * s, f1 = (cy - by) * s, e2 = (ax - cx) * s, f2 = (ay - cy) * s;
	int x0 = ax < bx ? ax : bx, x1 = ax > bx ? ax : bx, y0 = ay < by ? ay : by, y1 = ay > by ? ay : by;     // only where it is
	x0 = (cx < x0 ? cx : x0) >> 4, x1 = (cx > x1 ? cx : x1) >> 4, y0 = (cy < y0 ? cy : y0) >> 4, y1 = (cy > y1 ? cy : y1) >> 4;
	x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 >= FX_W ? FX_W - 1 : x1, y1 = y1 >= FX_H ? FX_H - 1 : y1;
	for (int y = y0; y <= y1; y++) {
		int qy = y * 16 + 8, qx = x0 * 16 + 8;
		int a = e0 * (qy - ay) - f0 * (qx - ax), b = e1 * (qy - by) - f1 * (qx - bx), c = e2 * (qy - cy) - f2 * (qx - cx);
		for (int x = x0; x <= x1; x++, a -= f0 * 16, b -= f1 * 16, c -= f2 * 16)
			if ((a | b | c) >= 0)
				out[y * FX_W + x] = l;
	}
}

/* A die with twenty sides is rolled, and it is the best throw there is. 8 s */
static void s_d20(int t, uint8_t *out)
{
	static const int8_t at[12][3] = { { -10, 16, 0 }, { 10, 16, 0 }, { -10, -16, 0 }, { 10, -16, 0 }, { 0, -10, 16 },
		{ 0, 10, 16 }, { 0, -10, -16 }, { 0, 10, -16 }, { 16, 0, -10 }, { 16, 0, 10 }, { -16, 0, -10 }, { -16, 0, 10 } };
	static const uint8_t face[20][3] = { { 1, 5, 9 }, { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
		{ 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
		{ 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
	enum { STILL = 3600, NEAR = 4600 };
	int left = t < STILL ? STILL - t : 0, roll = (left / 8) * (left / 8) / 90;
	int size = 4 * 256 + ease(t, STILL + 200, NEAR) * 14; // 1/256 of 1/16 LED for each unit
	int cx = FX_W * 8 - left * left / 27000, hop = 0;
	if (left > 500) {                                     // it bounces, lower and lower
		int u = left - 500, arc = u % 800;
		hop = arc * (800 - arc) / 800 * u / 9000;
	}
	int ax = 100 + roll, ay = -128 + roll * 2, az = roll;
	int sa = fx_sin(ax), ca = fx_cos(ax), sb = fx_sin(ay), cb = fx_cos(ay), sg = fx_sin(az), cg = fx_cos(az);
	int px[12], py[12], pz[12];
	for (int i = 0; i < 12; i++) {
		int x = at[i][0] * 256, y = at[i][1] * 256, z = at[i][2] * 256, u;
		u = (x * cb + z * sb) >> 14, z = (z * cb - x * sb) >> 14, x = u;
		u = (y * ca - z * sa) >> 14, z = (y * sa + z * ca) >> 14, y = u;
		u = (x * cg - y * sg) >> 14, y = (x * sg + y * cg) >> 14, x = u;
		px[i] = cx + (x * (size >> 4) >> 12), py[i] = 88 - hop - (y * (size >> 4) >> 12), pz[i] = z;
	}
	for (int f = 0; f < 20; f++) {
		int a = face[f][0], b = face[f][1], c = face[f][2];
		int area = (px[b] - px[a]) * (py[c] - py[a]) - (py[b] - py[a]) * (px[c] - px[a]);
		if (pz[a] + pz[b] + pz[c] <= 0 || !area)
			continue;
		int s = area < 0 ? -1 : 1, nx = px[a] + px[b] + px[c] - 3 * cx, ny = py[a] + py[b] + py[c] - 3 * (88 - hop);
		int l = 6 - (nx * 3 + ny * 6) / (size / 12);  // light from the upper left
		l = l < 1 ? 1 : l > 12 ? 12 : l;
		if (t >= STILL)
			l = l + ((f ? 1 : 4) - l) * ease(t, STILL, NEAR) / 256;
		tri(px[a], py[a], px[b], py[b], px[c], py[c], s, l, out);
		if (t >= STILL + 200 && !f)
			for (int k = 0; k < 3; k++)
				line(out, px[face[0][k]], py[face[0][k]], px[face[0][(k + 1) % 3]], py[face[0][(k + 1) % 3]], 9);
	}
	if (t > NEAR) {
		int u = t - NEAR;
		if (u > 500)                                  // rays of glory
			for (int k = 0; k < 10; k++) {
				int a = k * 102 + u / 12, r0 = 150 + (fx_sin(u / 2 + k * 200) * 20 >> 14), r1 = r0 + 90;
				line(out, FX_W * 8 + (r0 * fx_cos(a) >> 14), 88 + (r0 * fx_sin(a) >> 15),
						FX_W * 8 + (r1 * fx_cos(a) >> 14), 88 + (r1 * fx_sin(a) >> 15), 7);
			}
		int l = u < 400 ? 4 + u * 11 / 400 : 15;
		glyph(2, 15, 1, l, out), glyph(0, 23, 1, l, out);
		for (int k = 0; k < 8; k++)
			sparks(8 + k * 4, 5, 7, u - 400 - (k & 1) * 700, burst_seed + k, out);
	}
	if (t > 7700)
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = out[i] * (8000 - t) / 300;
}

/* a block of 2 x 2 LEDs with a glint; column and row in blocks */
static void block(int c, int r, int l, uint8_t *out)
{
	box(c * 2, r * 2 + 1, 2, 2, l, out);
	box(c * 2, r * 2 + 1, 1, 1, l + 4, out);
}

/* Four pieces fit, then the long one, and four rows go at once. 8.5 s */
static void s_tetris(int t, uint8_t *out)
{
	enum { EACH = 1150, LONG = 4 * EACH, LAND = LONG + 1250, GONE = LAND + 700 };
	static const int8_t piece[5][4][2] = {                // column and row where they end up; row 1 is the top one
		{ { 3, 1 }, { 4, 1 }, { 3, 2 }, { 4, 2 } }, { { 8, 1 }, { 9, 1 }, { 10, 1 }, { 9, 2 } },
		{ { 16, 1 }, { 17, 1 }, { 18, 1 }, { 16, 2 } }, { { 20, 1 }, { 21, 1 }, { 21, 2 }, { 21, 3 } },
		{ { 13, 1 }, { 13, 2 }, { 13, 3 }, { 13, 4 } } };
	static const int8_t from[5] = { 7, -6, 5, -8, 6 };    // columns away from there
	static const uint8_t light[5] = { 10, 5, 8, 11, 11 };
	int n = t / EACH;
	n = n > 4 ? 4 : n;
	if (t < GONE)
		for (int r = 1; r < 5; r++)
			for (int c = 0; c < 22; c++) {
				int l = 2 + (hash32((c + r) / 3 * 5 + r * 77) % 3) * 2, empty = c == 13;
				for (int p = 0; p < 4; p++)
					for (int k = 0; k < 4; k++)
						if (piece[p][k][0] == c && piece[p][k][1] == r) {
							empty |= p >= n;
							l = light[p];
						}
				if (t >= LAND) {                      // from the middle outwards
					int far = c < 13 ? 13 - c : c - 13, u = (t - LAND) / 34;
					if (u > far + 5)
						continue;
					box(c * 2, r * 2 + 1, 2, 2, u > far ? 15 - (u - far) * 2 : c == 13 ? 15 : l, out);
				} else if (!empty) {
					block(c, r, l, out);
				}
			}
	if (t < LAND) {
		int u = t - n * EACH, side = go(u, 150, 750, from[n], 0), down;
		if (n < 4)
			down = u < 750 ? -2 + u / 400 : go(u, 750, 1000, -1, 0);
		else
			down = u < 1000 ? -5 + u / 500 : go(u, 1050, 1150, -3, 0);
		for (int k = 0; k < 4; k++)
			block(piece[n][k][0] + side, piece[n][k][1] + down, light[n], out);
	}
	for (int k = 0; k < 11; k++)
		sparks(k * 4 + 2, 3 + k % 3 * 3, 6, t - GONE + 350 - (k > 6 ? k - 6 : 6 - k) * 25, burst_seed + k, out);
	int v = t - GONE - 100;                               // two waves for the four rows
	for (int k = 0; k < 2; k++) {
		int r = (v - k * 350) / 2;
		if (r > 0 && r < 420)
			for (int a = 0; a < 1024; a += 12)
				dot(out, 27 * 16 + (r * fx_cos(a) >> 14), 88 + (r * fx_sin(a) >> 15), 14 - r / 34);
	}
}

static const char *const ghost[] = {
	"..aaaaa..", ".aaaaaaa.", "affaaffaa", "af0aaf0aa", "affaaffaa", "aaaaaaaaa", "aaaaaaaaa", "aaaaaaaaa", "aa.aaa.aa" };
static const char *const ghost2[] = {
	"..aaaaa..", ".aaaaaaa.", "affaaffaa", "af0aaf0aa", "affaaffaa", "aaaaaaaaa", "aaaaaaaaa", "aaaaaaaaa", "a.aa.aa.a" };
static const char *const afraid[] = {
	"..33333..", ".3333333.", "333333333", "33f333f33", "33f333f33", "333333333", "3f3f3f3f3", "33f3f3f33", "33.333.33" };

static void muncher(int cx, int left, int t, uint8_t *out)
{
	int open = fx_sin(t * 2 & 511) * 150 >> 14;           // of the mouth, 1/1024 turns
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - 88, a;
			if (dx * dx + dy * dy > 78 * 78)
				continue;
			a = turn_of(left ? -dx : dx, dy < 0 ? -dy : dy);
			if (a > open)
				out[y * FX_W + x] = 14;
			else
				out[y * FX_W + x] = 0;
		}
	int ex = (cx + (left ? -8 : 8)) >> 4;
	if ((unsigned)ex < FX_W)
		out[2 * FX_W + ex] = 0;
}

/* It is chased, finds the big pill, and then it is the one that hunts. 9 s */
static void s_pacman(int t, uint8_t *out)
{
	enum { BACK = 4400 };
	int wob = (t / 130) & 1;
	if (t < BACK) {
		int x = go(t, 0, 4200, -8 * 16, 62 * 16);     // to the right, two behind it
		for (int k = 0; k < 11; k++)
			if (k * 64 + 32 > x)
				box(k * 4 + 1, 5, 2, 2, 7, out);
		if ((t / 120) & 1 && x < 41 * 16)
			disc(41 * 16, 88, 34, 15, out);
		muncher(x, 0, t, out);
		for (int k = 0; k < 2; k++)
			art(wob ? ghost2 : ghost, 9, (x >> 4) - 19 - k * 11, 1, out);
		return;
	}
	int u = t - BACK, x = 50 * 16 - u * 64 * 16 / 4000;   // to the left, behind them
	for (int k = 0; k < 2; k++) {
		int gx = 30 - k * 12 - u * 30 / 4000;
		if (x >= gx * 16 + 100)
			art(afraid, 9, gx, 1 + (wob && k), out);
	}
	for (int k = 0; k < 2; k++) {                         // the moment of the bite
		int gx = 0, at = 0;
		for (at = 0; at < 4400; at += 20) {
			gx = 30 - k * 12 - at * 30 / 4000;
			if (50 * 16 - at * 64 * 16 / 4000 < gx * 16 + 100)
				break;
		}
		int age = u - at;
		if (age >= 0) {
			art_burst(afraid, 9, gx, 1, age, out);
			int ex = gx + age / 45;                   // its eyes flee
			if (age < 1600) {
				box(ex, 3, 3, 4, 15, out), box(ex + 4, 3, 3, 4, 15, out);
				box(ex + 1, 4, 1, 2, 0, out), box(ex + 5, 4, 1, 2, 0, out);
			}
		}
	}
	muncher(x, 1, t, out);
}

/* ---- the mountain of bendiksens.net ---- */

/* how high the logo is at u, both in 1/256 of its own units: 4 to 44 wide, 26 high */
static inline __attribute__((always_inline)) int logo_high(int u)
{
	if (u <= 4 * 256 || u >= 44 * 256)
		return 0;
	if (u < 17 * 256)
		return (u - 4 * 256) * 21 / 13;
	if (u < 24 * 256)
		return 21 * 256 - (u - 17 * 256) * 11 / 7;
	if (u < 30 * 256)
		return 10 * 256 + (u - 24 * 256) * 16 / 6;
	return 26 * 256 - (u - 30 * 256) * 26 / 14;
}

/* The logo as a real mountain: ridges run down from its two peaks, the left
 * sides in the light, the right ones in the shade, snow on top. One of its
 * units is sx wide and sy high (1/16 LED); its middle at cx, its foot at base.
 * light: 16 = normal; snow: how far down, in units */
FX_RAM
static void massif(int cx, int sx, int base, int sy, int light, int snowy, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		int u = (x * 16 + 8 - cx) * 256 / sx + 24 * 256, high = logo_high(u);
		if (!high)
			continue;
		int top = base - (high * sy >> 8), peak = u < 24 * 256 ? 17 * 256 : 30 * 256, tall = u < 24 * 256 ? 21 * 256 : 26 * 256;
		for (int y = top < 0 ? 0 : top >> 4; y < FX_H && y * 16 < base; y++) {
			int down = tall - (base - y * 16 - 8) * 256 / sy;      // below the summit
			int jag = fx_sin_tab[(down >> 4) & 255] >> 5, ridge = peak + jag + down / 7;
			int day = u < ridge, l = day ? 8 : 2;
			if (down < snowy * 256 + (fx_sin_tab[(u >> 3) & 255] >> 4))
				l = day ? 15 : 6;
			else if (down > 14 * 256)
				l = day ? 6 : 1;                       // darker towards the foot
			l = l * light >> 4;
			l = l > 15 ? 15 : l;
			int in = y * 16 + 16 - top;
			uint8_t *p = &out[y * FX_W + x];
			*p = in >= 16 ? l : (l * in + *p * (16 - in)) >> 4;
		}
	}
}

/* only the logo's line, l bright */
static void ridge_line(int cx, int sx, int base, int sy, int l, uint8_t *out)
{
	static const int8_t p[5][2] = { { 4, 0 }, { 17, 21 }, { 24, 10 }, { 30, 26 }, { 44, 0 } };
	for (int k = 0; k < 4; k++)
		for (int two = 0; two < 2; two++)
			line(out, cx + (p[k][0] - 24) * sx, base - p[k][1] * sy + two * 6, cx + (p[k + 1][0] - 24) * sx,
					base - p[k + 1][1] * sy + two * 6, l);
}

static void fade_all(int t, int from, int to, uint8_t *out)
{
	if (t > from)
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = t < to ? out[i] * (to - t) / (to - from) : 0;
}

/* An old television finds the picture, and is switched off again. 7 s */
static void b_signal(int t, uint8_t *out)
{
	enum { ROLL = 1300, LOCK = 3000, OFF = 6000 };
	uint8_t pic[FX_W * FX_H];
	memset(pic, 0, sizeof(pic));
	stars(12, 500, t, pic);
	massif(352, 17, 176, 6, 16, 8, pic);
	uint32_t s = hash32(burst_seed + t / 70);
	int noise = t < ROLL ? 16 : go(t, ROLL, LOCK, 13, 0), roll = t < LOCK ? (LOCK - t) * (LOCK - t) / 60000 : 0;
	int tear = t < LOCK ? go(t, ROLL, LOCK, 14, 2) : t > 4300 && t < 4560 ? 9 : 0;
	int half = t < OFF ? 99 : go(t, OFF, OFF + 220, 88, 5), wide = go(t, OFF + 260, OFF + 520, 352, 8);
	if (t > OFF + 760)
		return;
	for (int y = 0; y < FX_H; y++) {
		uint32_t r = hash32(s + y * 13);
		int shift = tear && (r & 3) == 0 ? (int)((r >> 4) % (2 * tear + 1)) - tear : 0;
		int from = (y + roll) % (FX_H + 2);
		if (t >= OFF) {
			int v = (y * 16 + 8 - 88) * 88 / half;
			if (v <= -88 || v >= 88)
				continue;
			from = (v + 88) >> 4;
		}
		for (int x = 0; x < FX_W; x++) {
			uint32_t q = hash32(s + y * 64 + x);
			int l = from < FX_H && (unsigned)(x + shift) < FX_W ? pic[from * FX_W + x + shift] : 0;
			if ((int)(q & 15) < noise)
				l = (q >> 4 & 15) * (q >> 8 & 15) / 15;
			if (t < LOCK && (y + t / 60) % 14 < 3)
				l >>= 2;                              // the dark bar that wanders
			if (t >= LOCK && t < OFF && y == (t / 45) % 40)
				l = l + 5 > 15 ? 15 : l + 5;
			if (t >= OFF) {
				int away = x * 16 + 8 - 352;
				away = away < 0 ? -away : away;
				l = away > wide ? 0 : t > OFF + 120 ? 15 : l + 6 > 15 ? 15 : l + 6;
			}
			out[y * FX_W + x] = l;
		}
	}
}

/* The line of the logo at one point: (dx, dy) in 1/16 LED from the middle of
 * its foot. Counted out, so it can sit between two LEDs. 0 to 16 */
static int logo_stroke(int dx, int dy)
{
	int u = dx * 32 + 24 * 256;                            // 20 LEDs wide, 10 1/2 high
	if (u <= 3 * 256 || u >= 45 * 256)
		return 0;
	int off = (-dy * 40 - logo_high(u)) / 40;              // straight up to the line, 1/16 LED
	off = off < 0 ? -off : off;
	off = off * (u < 24 * 256 ? 157 : u < 30 * 256 ? 108 : 143) >> 8;  // and at right angles to it
	return off <= 6 ? 16 : off >= 22 ? 0 : 22 - off;
}

/* The line of the logo in a bad signal: snow, a torn picture with its ghost,
 * and then it stands. It is lost again at the end. 7.5 s */
static void b_signal2(int t, uint8_t *out)
{
	enum { SEEN = 500, LOCK = 2700, HIT = 4700, LOST = 6300, END = 7300 };
	int bad = t < LOCK ? go(t, SEEN, LOCK, 256, 40) : t > LOST ? go(t, LOST, END - 300, 60, 256) : 0;
	if ((t > HIT && t < HIT + 130) || (t > HIT + 260 && t < HIT + 460))
		bad = 110;                                     // two short hits while it stands
	uint32_t s = hash32(burst_seed + t / 60);
	int snowy = t < SEEN ? 200 : bad > 120 ? (bad - 120) / 2 : 0, seen = t < SEEN ? 0 : t > END - 300 ? go(t, END - 300, END, 15, 0) : 15;
	int jump = t < LOCK - 500 && t > SEEN ? (LOCK - 500 - t) / 9 % 208 : 0;      // the picture rolls, 13 lines
	int run = t > LOCK + 500 && t < HIT - 400 ? (t - LOCK - 500) * 50 / 1000 : 99;   // a light goes along the line, once
	int band = hash32(s + 1) % 9;                          // three lines that are torn off together
	for (int y = 0; y < FX_H; y++) {
		uint32_t r = hash32(s + y * 13);
		int wave = fx_sin(y * 90 + t) * bad >> 17, shift = wave, crack = 0;
		if (bad && y >= band && y < band + 3)
			shift += ((int)(s >> 5 & 255) - 128) * bad >> 8;
		if (bad && (r & 7) == 0)
			shift += ((int)(r >> 4 & 511) - 256) * bad >> 8, crack = bad > 90;
		int py = y * 16 + 8 + jump;
		py = (py >= 208 ? py - 208 : py) - 176;
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - 352 - shift, u = (dx >> 3) + 24, l = 0;
			if (py < 0 && dx > -176 && dx < 176) {
				int near = u - run, main = run < 50 ? (near > -5 && near < 3 ? 15 : 7) : 15;
				l = logo_stroke(dx, py) * main >> 4;
				if (!l && u > 4 && u < 44 && -py * 40 < logo_high(dx * 32 + 24 * 256))
					l = u < 17 || (u >= 24 && u < 30) ? 3 : 1;      // its lit and its dark sides
			}
			if (bad && py < 0) {                           // the ghost beside it
				int g = logo_stroke(dx - 90 - (bad >> 2), py) * 5 >> 4;
				l = l > g ? l : g;
			}
			l = l * seen / 15;
			uint32_t q = hash32(s + y * 64 + x);
			if ((int)(q & 255) < (t < SEEN ? snowy : snowy * seen / 15) || (crack && (q & 3) == 0))
				l = (q >> 8 & 15) * (q >> 12 & 15) / 15;
			out[y * FX_W + x] = l;
		}
	}
}

/* Hills from near to far, one column at a time, each hiding what is behind. */
FX_RAM
static void valley_points(int z, uint32_t seed, int turn, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		int low = FX_H * 16, was = 0;
		for (int i = 0, d = 150; i < 24; i++, d += d >> 3) {
			int gx = (2 * x + 1 - FX_W) * (d + 40) / 26 + (d * d >> 13) * turn / 16, gz = z + d;
			int cx = gx >> 8, cz = gz >> 8, fx = gx & 255, fz = gz & 255, h[2];
			for (int k = 0; k < 2; k++) {
				int e[2];
				for (int j = 0; j < 2; j++) {
					uint32_t v = seed + (uint32_t)(cx + j) * 7919u + (uint32_t)(cz + k) * 104729u;
					v ^= v >> 16; v *= 0x7feb352dU;
					v ^= v >> 15; v *= 0x846ca68bU;
					int side = cx + j < 0 ? -(cx + j) : cx + j;
					side = side > 3 ? 3 : side;
					e[j] = ((int)(v >> 24) + 30) * side >> 1;
				}
				h[k] = e[0] + ((e[1] - e[0]) * fx >> 8);
			}
			int high = h[0] + ((h[1] - h[0]) * fz >> 8);
			int y = 70 + (190 - high) * 110 / d * 3 / 2;
			if (y < low) {
				int l = 3 + (high - was) * 11 / ((d >> 3) + 1);  // what rises away from us is lit
				l = l < 1 ? 1 : l > 10 ? 10 : l;
				if (high > 190 && l > 3)
					l += 5;                       // snow
				l = l * (1900 - d) / 1700;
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

/* A flight through the valley, towards the mountain. 9 s */
static void b_valley(int t, uint8_t *out)
{
	int sway = fx_sin(t / 6) * 12 >> 14, near = go(t, 0, 8600, 0, 256);
	near = near * near >> 8;
	stars(12, 640, t, out);
	massif(352 - sway * 6, 8 + near * 12 / 256, 84 + near * 80 / 256, 3 + near * 3 / 256, 16, 10, out);
	valley_points(t * 7 / 10, 4242, sway, out);
	fade_all(t, 8600, 9000, out);
}

/* The high peak wakes up. 8.5 s */
static void b_volcano(int t, uint8_t *out)
{
	enum { BLOW = 2200, PX = 454, PY = 54 };
	int angry = t < BLOW ? t * 7 / BLOW : 9, shake = (t > 900 && t < BLOW + 900) ? (t / 45) & 1 : 0;
	int heat = angry + (hash32(t / 70) & 1) + (t > BLOW && t < BLOW + 400 ? 6 : 0);
	for (int y = 0; y < 9; y++)                            // the sky glows
		for (int x = 0; x < FX_W; x++) {
			int dx = x * 16 + 8 - PX, dy = y * 16 + 8 - PY;
			dx = dx < 0 ? -dx : dx, dy = dy < 0 ? -dy : dy;
			int l = heat - (dx > dy ? dx * 2 + dy : dy * 2 + dx) / 34;
			if (l > 0)
				out[y * FX_W + x] = l * 2 / 3;
		}
	massif(352 + shake * 10, 17, 176, 5, 12, 0, out);
	box(27, 3, 3, 1, heat > 6 ? 15 : 3 + heat, out);
	if (t < BLOW) {
		for (int k = 0; k < 4; k++)
			sparks(28, 3, t / 700, (t + k * 100) % 400, t / 400 + k * 9, out);
		return;
	}
	int u = t - BLOW;
	for (int s = 0; s < 3; s++) {                          // lava finds its way down
		int far = (u - s * 500) / 260, x = 27 + s;
		for (int k = 0; k < 9 && k < far; k++) {
			x += s == 0 ? -(int)(hash32(k + 3) % 3) : s == 1 ? (int)(hash32(k + 5) % 3) - 1 : (int)(hash32(k + 9) % 3);
			int l = 9 + (fx_sin(t - k * 150 + s * 300) * 5 >> 14) + (k == far - 1 ? 3 : 0);
			plot(out, x, 3 + k, l > 15 ? 15 : l);
			plot(out, x + 1, 3 + k, l * 2 / 3);
		}
	}
	for (int k = 0; k < 46; k++) {                         // stones, each again and again
		int life = 900 + k * 13 % 500, age = u - k * 17 % 700;
		if (age < 0)
			continue;
		uint32_t q = hash32(burst_seed + k + age / life * 64);
		age %= life;
		int vx = (int)(q % 260) - 130, vy = 120 + (q >> 9) % 130;
		int x = PX + vx * age / 900 * 2, y = PY - 8 - vy * age / 700 + age * age / 5200;
		if (y < 175)
			dot(out, x, y, 15 - age * 9 / life);
	}
	if (u < 60)
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = out[i] + 7 > 15 ? 15 : out[i] + 7;
	fade_all(t, 8100, 8500, out);
}

/* Northern lights over the mountain. 9 s */
static void b_lights(int t, uint8_t *out)
{
	int in = t < 1200 ? t * 256 / 1200 : 256;
	stars(14, 300, t, out);
	curtains(t, in, -8, out);
	massif(352, 17, 176, 4, 9 + (fx_sin(t / 5) * 2 >> 14), 9, out);
	fade_all(t, 8500, 9000, out);
}

/* ... and once more, in a lake. 9 s */
static void b_aurora(int t, uint8_t *out)
{
	enum { LAKE = 6 };
	stars(12, 910, t, out);
	curtains(t + 5000, t < 1200 ? t * 180 / 1200 : 180, -52, out);
	massif(22 * 16, 15, LAKE * 16, 3, 16, 12, out);
	for (int y = LAKE; y < FX_H; y++) {
		int from = 2 * LAKE - y, off = (fx_sin(t / 2 + y * 330) * (y - LAKE + 1) * 6 >> 14) + 8;
		for (int x = 0; x < FX_W; x++) {
			int c = x + (off >> 4);
			int l = (unsigned)c < FX_W ? out[from * FX_W + c] * 6 / 16 : 0;
			uint32_t q = hash32(y * 64 + x + t / 190 * 4096);
			if (y == LAKE)
				l = 0;                                // the shore
			else if (l > 1 && q % 19 == 0)
				l += 7;                               // a glint
			out[y * FX_W + x] = l;
		}
	}
	int fish = t - 5200;                                   // something jumps
	if (fish > 0 && fish < 700)
		dot(out, 9 * 16 + fish / 6, 9 * 16 - fish * (700 - fish) / 1900, 15), dot(out, 9 * 16 + fish / 6 - 14, 9 * 16 - fish * (700 - fish) / 1900 + 5, 9);
	for (int k = 0; k < 2; k++) {
		int r = (fish - 700 - k * 300) / 7;
		if (fish > 700 && r > 0 && r < 150)
			for (int a = 0; a < 1024; a += 24)
				dot(out, 16 * 16 + (r * fx_cos(a) >> 14), 9 * 16 + (r * fx_sin(a) >> 16), 13 - r / 13);
	}
	fade_all(t, 8500, 9000, out);
}

/* A gate with the logo on it opens, and there is light. 8.5 s */
static void b_door(int t, uint8_t *out)
{
	enum { OPEN = 1700, SHUT = 6600, SLAM = 7000, WIDE = 352, FAR = 520 };
	int a = t < SHUT ? 225 * ease(t, OPEN, 4300) >> 8 : 225 - go(t, SHUT, SLAM, 0, 15) * go(t, SHUT, SLAM, 0, 15);
	int c = fx_cos(a), s = fx_sin(a), leak = t > 800 && t < OPEN + 300 ? go(t, 800, OPEN, 0, 13) : 0;
	int shake = (t > 1100 && t < OPEN + 200) || (t >= SLAM && t < SLAM + 160) ? (t / 40) & 1 : 0;
	if (a > 0) {                                           // what is behind it
		if (!polar_ok)
			polar_init();
		bg_rays(t * 2, 5, out);
		for (int i = 0; i < FX_W * FX_H; i++) {
			int core = 11 - polar_r[i] / 14;
			out[i] = core > out[i] ? core : out[i];
		}
		int grow = ease(t, OPEN + 400, 4600);
		massif(352, 4 + grow * 9 / 256, 120 + grow * 50 / 256, 1 + grow * 5 / 256, 1, 0, out);
		ridge_line(352, 4 + grow * 9 / 256, 120 + grow * 50 / 256, 1 + grow * 5 / 256, 15, out);
	}
	for (int x = 0; x < FX_W; x++) {
		int left = x < FX_W / 2, away = (left ? x : FX_W - 1 - x) * 16 + 8;
		int den = (FAR * c - away * s) >> 14;
		if (den <= 0)
			continue;
		int p = away * FAR / den;                              // along the leaf, from its hinge
		if (p >= WIDE)
			continue;
		int near = 256 * FAR / (FAR + (p * s >> 14)), u = left ? p : 2 * WIDE - p;
		int ridge = 82 - (logo_high((u - WIDE) * 256 / 14 + 24 * 256) * 6 >> 8);
		for (int y = 0; y < FX_H; y++) {
			int v = (y * 16 + 8 - 88 + shake * 10) * 256 / near, av = v < 0 ? -v : v, l;
			if (av > 90) {
				out[y * FX_W + x] = 0;
				continue;
			}
			l = (p >> 4) % 5 == 4 ? 1 : 3 + ((p >> 4) / 5 & 1);
			if (av > 70)
				l = ((p >> 4) % 5 == 2) ? 11 : 6;       // iron, with rivets
			int off = v - ridge;
			if (off > -9 && off < 13 && u > WIDE - 285 && u < WIDE + 285) {
				int gleam = (t / 3 - u) & 1023;
				l = gleam < 90 ? 15 : 11;
			}
			l = l * (90 + (c * 166 >> 14)) >> 8;
			if (leak && p > WIDE - 16)
				l = leak + (hash32(t / 50) & 1);
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
	for (int k = 0; k < 6; k++)
		sparks(22, k * 2, 5, t - SLAM, burst_seed + k, out);
	fade_all(t, 8100, 8500, out);
}

/* From the flag on the summit back and back, until the mountain is the logo. 8 s */
static void b_zoom(int t, uint8_t *out)
{
	int e = 256 - ease(t, 900, 4600), k = e * e >> 8, logo = go(t, 4700, 5700, 0, 256);
	int sx = 17 + 110 * k / 256 - 4 * logo / 256, sy = 6 + 44 * k / 256;
	int px = 454 - 102 * e / 256 - 24 * logo / 256, py = 18 + 62 * e / 256;
	int cx = px - 6 * sx, base = py + 26 * sy;
	stars(12, 1700, t, out);
	if (logo < 256)
		massif(cx, sx, base, sy, 16 - logo / 16, 9, out);
	if (k > 6) {                                           // the flag
		int tall = 16 + 60 * k / 256, wide = 100 * k / 256;
		line(out, px, py, px, py - tall, 12);
		for (int q = 0; q < 3; q++)
			for (int x = 0; x < wide; x += 8)
				dot(out, px + 6 + x, py - tall + q * 12 * k / 256 + 4 + (fx_sin(x * 5 - t) * (x / 10) >> 14), q == 1 ? 9 : 15);
	}
	if (t > 900 && t < 4300)                               // through the clouds
		for (int q = 0; q < 5; q++) {
			int u = (t - 900 + q * 170) % 850, r = 14 + u / 14, side = q & 1 ? 1 : -1;
			disc(352 + side * (40 + u * u / 900), 60 + q * 22 + u / 10, r, 1 + (850 - u) / 200, out);
		}
	if (logo) {
		ridge_line(cx, sx, base, sy, 15 * logo >> 8, out);
		box(8, 10, 28, 1, 5 * logo >> 8, out);
		for (int q = 0; q < 3; q++) {                  // it shines
			int r = (t - 5700 - q * 260) / 3;
			if (r > 0 && r < 420)
				for (int a = 0; a < 1024; a += 14)
					dot(out, px + (r * fx_cos(a) >> 14), py + (r * fx_sin(a) >> 14), 10 - r / 46);
		}
	}
	fade_all(t, 7600, 8000, out);
}

/* Every LED knows how far it is from the logo; the echoes have its shape. */
FX_RAM
static void echo_points(int t, int gain, uint8_t *out)
{
	static const int16_t p[5][2] = { { 232, 168 }, { 310, 42 }, { 352, 108 }, { 388, 12 }, { 472, 168 } };
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int best = 9999;
			for (int k = 0; k < 4; k++) {
				int ax = x * 16 + 8 - p[k][0], ay = y * 16 + 8 - p[k][1], bx = p[k + 1][0] - p[k][0], by = p[k + 1][1] - p[k][1];
				int f = (ax * bx + ay * by) * 16 / ((bx * bx + by * by) >> 4);
				f = f < 0 ? 0 : f > 256 ? 256 : f;
				ax -= bx * f >> 8, ay -= by * f >> 8;
				ax = ax < 0 ? -ax : ax, ay = ay < 0 ? -ay : ay;
				int d = ax > ay ? (ax * 123 + ay * 51) >> 7 : (ay * 123 + ax * 51) >> 7;
				best = d < best ? d : best;
			}
			int l = 0;
			if (best < 13)
				l = 15;
			else if (best > 24) {
				int ph = (best * 5 / 4 - t) & 127;         // a sharp front, a soft back
				l = ph > 74 ? 0 : (74 - ph) * 12 / 74;
				l = l * (330 - best) * gain >> 16;
				l = l < 0 ? 0 : l;
			}
			out[y * FX_W + x] = l;
		}
}

static void b_rings(int t, uint8_t *out)
{
	int beat = t % 1000;
	echo_points(t / 5 + (beat < 250 ? beat / 5 : 50) + t / 1000 * 50, 190 + (beat < 400 ? (400 - beat) / 5 : 0), out);
}

/* It snows on the mountain. Someone skis down, and there is a light on. 9 s */
static void b_snow(int t, uint8_t *out)
{
	enum { GO = 1200, DOWN = 5200 };
	snow(0, 16, 4, t, out);
	massif(352, 17, 176, 6, 13, 26, out);
	box(35, 7, 7, 4, 0, out);                              // the cabin
	box(36, 8, 5, 3, 2, out);
	box(35, 7, 7, 1, 11, out), box(36, 6, 5, 1, 13, out), box(37, 5, 3, 1, 13, out);
	box(37, 9, 2, 1, (hash32(t / 160) & 7) ? 15 : 11, out);
	for (int k = 0; k < 4; k++) {                          // its smoke
		int age = (t + k * 450) % 1800;
		dot(out, 40 * 16 + 8 + age / 30 + (fx_sin(age + k * 200) * 8 >> 14), 5 * 16 - age / 18, 6 - age / 350);
	}
	int x = 0, y = 0;
	for (int k = 24; k >= 0; k--) {                        // the track, and at its end who made it
		int u = t - GO - k * 60, m;
		if (u < 0)
			continue;
		if (u > DOWN - GO + 1300)
			break;
		m = u < DOWN - GO ? u : DOWN - GO;
		x = 28 * 16 + 8 - m * 230 / 4000 + (fx_sin(m * 1024 / 1300) * 50 >> 14) - (u - m) / 4;
		y = 20 + m * 138 / 4000;
		if (u > m && u - m > 300 && u - m < 800)           // a jump at the end
			y -= (u - m - 300) * (800 - u + m) / 900;
		if (k)
			box(x >> 4, y >> 4, 1, 1, 0, out);
	}
	if (t > GO && t < DOWN + 1300) {
		box((x >> 4) - 1, (y >> 4) - 1, 3, 3, 0, out);
		box(x >> 4, (y >> 4) - 1, 1, 2, 15, out);
		for (int k = 0; k < 3; k++)
			sparks(x >> 4, y >> 4, 3, (t + k * 90) % 270, t / 270 + k * 5, out);
	}
	snow(1, 12, 4, t, out);
	snow(2, 6, 4, t, out);
	fade_all(t, 8600, 9000, out);
}

/* Two halves of a mountain meet head on, and hold together for a while. 8 s */
static void b_cross(int t, uint8_t *out)
{
	enum { MEET = 1500, CRACK = 4700, BREAK = 5500 };
	static const int8_t part[6][7] = {                    // corners in the logo's units (height from the foot), light
		{ 4, 0, 17, 21, 17, 0, 9 }, { 17, 21, 24, 10, 24, 0, 3 }, { 17, 21, 24, 0, 17, 0, 3 },
		{ 24, 10, 30, 26, 30, 0, 12 }, { 24, 10, 30, 0, 24, 0, 12 }, { 30, 26, 44, 0, 30, 0, 4 } };
	enum { SX = 13, SY = 6 };
	int in = t < MEET ? MEET - t : 0, u = t - MEET, v = t - BREAK;
	int hop = u > 0 && u < 500 ? 40 * u / 125 * (500 - u) / 500 / 4 : 0, shake = t > CRACK && v < 0 ? ((t / 35) & 1) * 10 : 0;
	if (v > 1900)
		return;
	for (int k = 0; k < 6; k++) {
		int right = k > 2, qx[3], qy[3], mx = 0, my = 0;
		for (int i = 0; i < 3; i++) {
			qx[i] = (part[k][i * 2] - 24) * SX, qy[i] = -part[k][i * 2 + 1] * SY;
			mx += qx[i], my += qy[i];
		}
		mx /= 3, my /= 3;
		int ox = 352 + shake, oy = 172 - hop, turn = 0, size = 256, px = mx, py = my;
		if (in) {                                      // each half turns about its own middle
			px = right ? 90 : -90, py = -60;
			ox += (right ? 1 : -1) * in * 2 / 7 * (in + 600) / 1000, turn = (right ? -1 : 1) * in * 2 / 3;
		}
		if (v > 0) {
			uint32_t q = hash32(k + 21);
			ox += mx * v / 260 + ((int)(q & 63) - 32) * v / 300, oy += (my + 60) * v / 330 - v / 14 + v * v / 11000;
			turn = ((int)(q >> 8 & 511) - 255) * v / 500, size = 256 + v / 4;
		}
		int s = fx_sin(turn), c = fx_cos(turn);
		for (int i = 0; i < 3; i++) {
			int x = (qx[i] - px) * size >> 8, y = (qy[i] - py) * size >> 8;
			qx[i] = ox + px + ((x * c - y * s) >> 14), qy[i] = oy + py + ((y * c + x * s) >> 14);
		}
		int area = (qx[1] - qx[0]) * (qy[2] - qy[0]) - (qy[1] - qy[0]) * (qx[2] - qx[0]), l = part[k][6];
		if (u > 900 && v < 0) {                        // a light runs over it
			int away = (u - 900) / 3 % 700 - 40 - mx - 260;
			l += away > -40 && away < 40 ? 4 : 0;
		}
		if (u >= 0 && u < 160)
			l = 15;
		if (v > 0)
			l = l * (1900 - v) / 1900;
		tri(qx[0], qy[0], qx[1], qy[1], qx[2], qy[2], area < 0 ? -1 : 1, l > 15 ? 15 : l, out);
	}
	if (t > CRACK && v < 0)                                // cracks
		for (int k = 0; k < 5; k++) {
			int a = hash32(k + 2) & 1023, r = (t - CRACK) / 6;
			line(out, 370, 110, 370 + (r * fx_cos(a) >> 14), 110 + (r * fx_sin(a) >> 15), 15);
		}
	for (int q = 0; q < 2; q++) {
		int age = q ? v : u, r = age * 2 / 3;
		if (age > 0 && r < 420)
			for (int a = 0; a < 1024; a += 12)
				dot(out, 352 + (r * fx_cos(a) >> 14), 100 + (r * fx_sin(a) >> 15), 14 - r / 34);
		for (int k = 0; k < 8; k++)
			sparks(18 + k, 2 + k, 7, age, burst_seed + k + q * 8, out);
	}
}

/* The name on a ring that turns; its far side is seen from behind, dim. 9 s */
static void b_wave(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { R = 180 };                                      // 1/8 LED
	int in = ease(t, 0, 1200);
	for (int x = 0; x < FX_W; x++) {
		int dx = x * 8 + 4 - FX_W * 4, deep = root(R * R - dx * dx);
		for (int near = 0; near < 2; near++) {
			int a = turn_of(near ? deep : -deep, dx), u = ((a + t * 3 / 20) & 1023) * w * 16 >> 10;
			int z = near ? deep : -deep, size = (200 + z * 90 / R) * in >> 8, off = fx_sin(a * 2 + t / 3) * 20 >> 14;
			int l = near ? 5 + deep * 11 / R : 2;
			if (size < 20)
				continue;
			for (int y = 0; y < FX_H; y++) {
				int v = (y * 16 + 8 - 88 - off + (near ? 0 : 14)) * 256 / size + h * 8;
				if (v < 0 || v >= h * 16)
					continue;
				if (pix(d, w, u >> 4, v >> 4))
					out[y * FX_W + x] = l > 15 ? 15 : l;
				else if (near && (pix(d, w, ((u >> 4) + 1) % w, v >> 4) || pix(d, w, ((u >> 4) + w - 1) % w, v >> 4)))
					out[y * FX_W + x] = 0;                 // a dark rim before what is behind
			}
		}
	}
	fade_all(t, 8600, 9000, out);
}

/* The name is welded together; then the rest of it lands. 8 s */
static void b_spark(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { FROM = 300, DONE = 3700, NET = 5300, LAND = 5550 };
	int fw = w / 2, pen = go(t, FROM, DONE, 2, 42), flash = t - DONE;
	if (t < NET) {
		for (int x = 0; x < fw; x++) {
			int age = t - FROM - (x - 2) * (DONE - FROM) / 40;     // since the pen was here
			int l = age < 0 ? 0 : age < 900 ? 15 - age * 10 / 900 : 5;
			if (flash >= 0) {
				int wave = (flash / 14) - x;
				l = flash < 90 ? 15 : wave > 0 ? 13 : 5;
				if (flash > 900 && ((flash - 900) / 9 - x) > -3 && ((flash - 900) / 9 - x) < 3)
					l = 15;
			}
			for (int y = 0; y < h; y++)
				if (l && pix(d, w, x, y))
					out[y * FX_W + x] = l;
		}
		if (t >= FROM && t < DONE)
			for (int k = 0; k < 9; k++) {
				int age = k * 45 + t % 45, x = pen - k / 3, y = 4 + hash32((t - k * 45) / 60) % 7;
				sparks(x, y, 6, age, t / 45 - k, out);
				if (!k) {
					disc(x * 16 + 8, y * 16 + 8, 26, 15, out);
					box(x, 0, 1, FX_H, 9, out);
					plot(out, x, y, 15);
				}
			}
		return;
	}
	int u = t - LAND;
	enlarge(d, w, h, fw, 1, fw * 8, h * 8, FX_W * 8, 88, u < 0 ? 256 + (LAND - t) * 5 : 256 + (u < 200 ? (200 - u) / 4 : 0), 16, out);
	for (int k = 0; k < 2; k++) {
		int r = (u - k * 200) / 2;
		if (r > 0 && r < 420)
			for (int a = 0; a < 1024; a += 12)
				plot(out, 22 + (r * fx_cos(a) >> 18), 5 + (r * fx_sin(a) >> 19), 9 - r / 60);
	}
	for (int k = 0; k < 8; k++)
		sparks(8 + k * 4, 9, 6, u, burst_seed + k, out);
	fade_all(t, 7600, 8000, out);
}

#include "fx_40c3.h"
#include "fx_logo3d.h"
#include "fx_link.h"

enum { SCENES = 80 };

/* scene n; t runs from 0 to dur; add: degrees to correct the sensor by */
static void show(int n, int add, const uint8_t *d, int w, int h, int t, int dur, uint8_t *out)
{
	static const uint16_t takes[SCENES] = { 8000, 7000, 7500, 7000, 8000, 6600, 8000, 9000, 9000, 8000,
		[20] = 10000, [21] = 7900, [22] = 8600, [23] = 9000, [24] = 9000, [25] = 10000, [28] = 9000, [29] = 8000,
		[31] = 7000, 9000, 8500, 9000, 9000, 8500, 8000, 0, 9000, 8000, 9000, 8000 };
	if (takes[n])
		t = t * takes[n] / dur;                       // a story: slower or faster
	switch (n) {
	case 0: s_wolf(t, out); break;
	case 1: s_hammer(t, out); break;
	case 2: s_pong(t, out); break;
	case 3: s_snake(t, out); break;
	case 4: s_alien(t, out); break;
	case 5: s_bomb(t, out); break;
	case 6: s_shark(t, out); break;
	case 7: s_paw(t, out); break;
	case 8: s_aurora(t, out); break;
	case 9: s_eclipse(t, out); break;
	case 10: d_twister(t, out); break;
	case 11: d_boing(t % 7200, out); break;
	case 12: donut_points(t * 2 / 7 + 150, (fx_sin(t / 7) * 90 >> 14), out); break;
	case 13: d_helix(t, out); break;
	case 14: d_equalizer(t % 8000, out); break;
	case 15: d_kefrens(t, out); break;
	case 16: d_shadebobs(t, out); break;
	case 17: d_hyperspace(t * 8000 / dur, out); break;
	case 18: galaxy_points(t / 2, 40 + (fx_sin(t / 9) * 60 >> 14), 150 + go(t, 0, 2500, 500, 60), out); break;
	case 19: d_ripples(t, out); break;
	case 20: s_temp(t, fx_temp + add, out); break;
	case 21: s_tetris(t, out); break;
	case 22: s_pacman(t, out); break;
	case 23: julia_points(-3080 + (fx_sin(t / 7) * 230 >> 14), 760 - (fx_cos(t / 5) * 260 >> 14),
			6400 - (fx_sin(t * 512 / 9000) * 2400 >> 14), out); break;
	case 24: s_blackhole(t, out); break;
	case 25: s_maze(t, out); break;
	case 26: s_saturn(t, out); break;
	case 27: d_life(t, out); break;
	case 28: s_trench(t, out); break;
	case 29: s_d20(t, out); break;
	case 30: d_fourier(t, out); break;
	case 31: b_signal(t, out); break;
	case 32: b_valley(t, out); break;
	case 33: b_volcano(t, out); break;
	case 34: b_lights(t, out); break;
	case 35: b_aurora(t, out); break;
	case 36: b_door(t, out); break;
	case 37: b_zoom(t, out); break;
	case 38: b_rings(t, out); break;
	case 39: b_snow(t, out); break;
	case 40: b_cross(t, out); break;
	case 41: b_wave(d, w, h, t, out); break;
	case 42: b_spark(d, w, h, t, out); break;
	case 73: b_signal2(t, out); break;
	case 74: l_turn(t, 1, out); break;
	case 78: l_turn(t, 0, out); break;
	case 75: l_build(t, out); break;
	case 76: l_storm(t, out); break;
	case 77: l_orbit(t, out); break;
	case 79: link_show(t * 14200 / dur, out); break;
	default: show_40c3(n, t, out);
	}
}

