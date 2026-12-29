/* speed matters more than size here: this is drawn up to 60 times a second */
#pragma GCC optimize("O2")
#include <string.h>
#include "fx.h"
#include "fx_tab.h"

/* On the badge the drawing loop runs from RAM: code in the flash executes
 * several times slower (measured 2026-12-29: about 6 us per point). */
#ifdef __riscv
#define FX_RAM __attribute__((section(".highcode"), noinline))
#else
#define FX_RAM
#endif

#define STEP_SIZE (20)
enum { K_DARK, K_VIEW, K_BURST, K_MOIRE, K_PLASMA, K_TUNNEL, K_CUBES, K_WAVE, K_HINGE, K_SINE,
	K_LAND, K_ERUPT, K_SNOW, K_DRAW, K_WALK, K_STAGE, K_STORY, K_SHOW };
#define F_TILE (1) // step flag: the picture repeats in every direction
#define F_TWIN (8) // step flag (view): the picture is drawn a second time, turned the other way, and added
#define F_CROSS (16) // step flag (view): the picture flies through from left to right; with F_TWIN the second one from right to left
#define F_PAN (32) // step flag (view): the view starts off the picture's middle and comes to it as it widens
#define F_SCROLL (4) // step flag: the picture on top runs through from right to left
#define F_THROUGH (2) // step flag: what the step drew shows through the picture on top

static const uint8_t *sc;
static uint8_t nimg, nsteps;
static uint8_t cur;         // step being shown
int fx_temp = 24;
static uint8_t started;
static uint32_t t0;         // when it began, ms
static uint32_t rnd = 0x1234567;
static uint32_t burst_seed;

// glitch: one pattern of disturbed rows, kept for a few pictures
static int8_t g_shift[FX_H];
static uint8_t g_dim[FX_H]; // 0 = untouched, else shift right by this much
static int8_t g_noise, g_roll;
static uint8_t g_active;
static uint32_t g_until, g_burst_left;

static uint32_t rnd_next(void)
{
	rnd ^= rnd << 13;
	rnd ^= rnd >> 17;
	rnd ^= rnd << 5;
	return rnd;
}

static uint32_t hash32(uint32_t x)
{
	x ^= x >> 16; x *= 0x7feb352dU;
	x ^= x >> 15; x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

static int rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }

// sine of a (1/1024 turns), Q14
static int fx_sin(int a)
{
	a &= 1023;
	int i = a >> 2, f = a & 3;
	return fx_sin_tab[i] + (((fx_sin_tab[i + 1] - fx_sin_tab[i]) * f) >> 2);
}
static int fx_cos(int a) { return fx_sin(a + 256); }

// 2^(l/256) in Q16, l from about -12*256 to 12*256
static uint32_t fx_exp2(int l)
{
	int ip = l >> 8, f = l & 255;
	uint32_t m = fx_exp_tab[f >> 2];
	m += ((fx_exp_tab[(f >> 2) + 1] - m) * (f & 3)) >> 2;
	if (ip >= 0)
		return ip > 14 ? 0x7fffffff : m << ip;
	return -ip > 31 ? 0 : m >> -ip;
}

/* The display has 64 levels. A scene that needs them (soft shades) sets "fine"
 * and writes 0 .. 63 into its picture; all others write 0 .. 15, and finish()
 * spreads those over the 64. Lights given to plot(), dot(), line(), disc(),
 * sparks() ... are 0 .. 15 in both cases; those with an f take what the
 * picture holds. */
static uint8_t fine;
#define TOP (fine ? 63 : 15)      // full light in the picture being drawn

static inline __attribute__((always_inline)) int lev(int l)
{
	return fine ? l * 21 / 5 : l;
}

static const uint8_t *img(int i, int *w, int *h)
{
	const uint8_t *e = sc + 4 + i * 4;
	*w = e[0] | ((e[1] >> 6) << 8); // the height's top two bits belong to the width
	*h = e[1] & 63;
	return sc + (e[2] | (e[3] << 8));
}

static inline int pix(const uint8_t *d, int w, int x, int y)
{
	int n = y * w + x;
	return (n & 1) ? (d[n >> 1] & 15) : (d[n >> 1] >> 4);
}

int fx_init(const uint8_t *scene, uint32_t len)
{
	sc = 0;
	if (len < 4 || !scene[1] || scene[0] > 16) // a scene may be without pictures
		return -1;
	uint32_t steps = 4 + scene[0] * 4, end = steps + scene[1] * STEP_SIZE;
	if (end > len)
		return -1;
	for (int i = 0; i < scene[0]; i++) {
		const uint8_t *e = scene + 4 + i * 4;
		uint32_t off = e[2] | (e[3] << 8);
		uint32_t iw = e[0] | ((e[1] >> 6) << 8), ih = e[1] & 63;
		if (!iw || !ih || off < end || off + (iw * ih + 1) / 2 > len)
			return -1;
	}
	for (int i = 0; i < scene[1]; i++) {
		const uint8_t *s = scene + steps + i * STEP_SIZE;
		if (s[0] > K_SHOW || !(s[2] | s[3]) || s[19] > scene[0])
			return -1;
		if ((s[0] == K_VIEW || s[0] == K_BURST || s[0] == K_HINGE || s[0] == K_SINE
				|| s[0] == K_ERUPT || s[0] == K_SNOW || s[0] == K_DRAW
				|| s[0] == K_STAGE || s[0] == K_STORY) && s[1] >= scene[0])
			return -1;
		if ((s[0] == K_STORY && s[12] > 13) || (s[0] == K_SHOW && (s[12] >= 80 || (s[12] >= 41 && s[12] <= 42 && s[1] >= scene[0]))))
			return -1;
		if (s[0] == K_WALK) { // needs its frames for the walk, standing and eyes shut
			const uint8_t *e = scene + 4 + s[1] * 4;
			if (s[1] >= scene[0] || !s[12] || !s[13]
					|| (s[13] + 2) * s[12] > (e[0] | ((e[1] >> 6) << 8)))
				return -1;
		}
		if (s[0] == K_VIEW && (s[15] & F_TILE)) { // repeating needs sides that are powers of two
			const uint8_t *e = scene + 4 + s[1] * 4;
			if ((e[0] & (e[0] - 1)) || (e[1] & (e[1] - 1)) || e[1] > 63)
				return -1;
		}
	}
	sc = scene;
	nimg = scene[0];
	nsteps = scene[1];
	started = 0;
	return 0;
}

/* The picture seen through the display: zoomed by 2^(ls/256), turned
 * clockwise by ang, the display's middle at (px, py) quarter pixels from the
 * picture's middle. Every LED is the average of n x n points. */
static void view_points(const uint8_t *d, int w, int h, int32_t cu, int32_t cv,
		int32_t ic, int32_t is, int n, int gain, int tile, int add, uint8_t *out);

/* add: the result is added to what out already holds (up to full light) */
static void view(const uint8_t *d, int w, int h, int ls, int ang, int px, int py,
		int gain, int tile, int add, uint8_t *out)
{
	if (!add && !tile && !ls && !(ang & 1023) && !px && !py && gain == 16 && w == FX_W && h == FX_H) {
		// the picture as it is: no arithmetic needed
		for (int i = 0; i < FX_W * FX_H; i++)
			out[i] = pix(d, w, i, 0);
		return;
	}
	uint32_t inv = fx_exp2(-ls); // picture pixels per LED, Q16
	int n = inv > 0x14000 ? 4 : 2;
	int c = fx_cos(ang), s = fx_sin(ang);
	// one sub step along the display's x and y, in picture pixels Q16
	int32_t ic = (int32_t)(((int64_t)inv * c) >> 14) / n;
	int32_t is = (int32_t)(((int64_t)inv * s) >> 14) / n;
	int32_t cu = (w << 15) + (px << 14), cv = (h << 15) + (py << 14);
	view_points(d, w, h, cu, cv, ic, is, n, gain, tile, add, out);
}

FX_RAM
static void view_points(const uint8_t *d, int w, int h, int32_t cu, int32_t cv,
		int32_t ic, int32_t is, int n, int gain, int tile, int add, uint8_t *out)
{
	int wm = w - 1, hm = h - 1; // for a repeating picture
	int half = n * n / 2, sh = n == 4 ? 4 : 2; // n * n = 1 << sh
	/* how far one LED reaches in the picture, with a pixel to spare: an LED
	 * whose first point lies further outside than this stays dark unseen */
	int32_t a_ic = ic < 0 ? -ic : ic, a_is = is < 0 ? -is : is;
	int32_t reach = (a_ic + a_is) * n + 0x10000;
	int32_t umax = ((int32_t)w << 16) + reach, vmax = ((int32_t)h << 16) + reach;

	for (int y = 0; y < FX_H; y++) {
		for (int x = 0; x < FX_W; x++) {
			// sub steps from the display's middle to this LED's first point, times 2
			int ax = (2 * x - FX_W) * n + 1, ay = (2 * y - FX_H) * n + 1;
			int sum = 0;
			int32_t u0 = cu + ((ax * ic + ay * is) >> 1);
			int32_t v0 = cv + ((-ax * is + ay * ic) >> 1);
			if (!tile && (u0 < -reach || u0 > umax || v0 < -reach || v0 > vmax)) {
				if (!add)
					out[y * FX_W + x] = 0;
				continue;
			}
			for (int j = 0; j < n; j++) {
				int32_t u = cu + ((ax * ic + (ay + 2 * j) * is) >> 1);
				int32_t v = cv + ((-ax * is + (ay + 2 * j) * ic) >> 1);
				for (int i = 0; i < n; i++) {
					int iu = u >> 16, iv = v >> 16;
					if (tile)
						sum += pix(d, w, iu & wm, iv & hm);
					else if (iu >= 0 && iu < w && iv >= 0 && iv < h)
						sum += pix(d, w, iu, iv);
					u += ic;
					v -= is;
				}
			}
			int l = ((gain == 16 ? sum : sum * gain >> 4) + half) >> sh;
			if (!l && sum && gain > 16)
				l = 1;
			if (add)
				l += out[y * FX_W + x];
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* The picture on a door that hangs on a line down the display's middle,
 * seen in perspective. For each of the 2 * FX_W half LED columns: us =
 * where it looks at the picture (1/16 pixel, below 0: nowhere), ks = how
 * many pixels one LED covers upwards there (Q8); for each LED column sh =
 * its light (16 = full). vs, if given: which row of the picture (Q8) is on
 * the display's middle line there, else the picture's middle. Every LED is
 * the average of 2 x 2 points, each taken between two pixels side by side,
 * so that a picture sliding sideways does not jump. */
FX_RAM
static void hinge_points(const uint8_t *d, int w, int h, const int16_t *us,
		const int16_t *ks, const int16_t *vs, const uint8_t *sh, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		int iu[2], fu[2], kk[2], vm[2];
		for (int i = 0; i < 2; i++) {
			int u = us[2 * x + i];
			iu[i] = u < 0 ? -1 : u >> 4;
			fu[i] = u & 15;
			if (iu[i] >= w)
				iu[i] = -1;
			kk[i] = ks[2 * x + i];
			vm[i] = vs ? vs[2 * x + i] : h * 128;
		}
		for (int y = 0; y < FX_H; y++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int i = k & 1;
				if (iu[i] < 0)
					continue;
				int dy = 4 * y + 2 * (k >> 1) + 1 - 2 * FX_H; // quarter LEDs from the middle line
				int iv = (vm[i] + ((dy * kk[i]) >> 2)) >> 8;
				if (iv >= 0 && iv < h) {
					sum += pix(d, w, iu[i], iv) * (16 - fu[i]);
					if (iu[i] + 1 < w)
						sum += pix(d, w, iu[i] + 1, iv) * fu[i];
				}
			}
			int l = (sum * sh[x] + 512) >> 10;
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* The same door lying down: it hangs on the display's middle line from
 * left to right. For each of the 2 * FX_H half LED rows: vs = which row of
 * the picture it looks at (1/16 pixel, below 0: none), ks = how many pixels
 * one LED covers sideways there (Q8); for each LED row sh = its light.
 * Every LED is the average of 2 x 2 points, each taken between two pixels
 * one above the other. */
FX_RAM
static void hinge_rows(const uint8_t *d, int w, int h, const int16_t *vs,
		const int16_t *ks, const uint8_t *sh, uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int iv[2], fv[2], kk[2];
		for (int j = 0; j < 2; j++) {
			int v = vs[2 * y + j];
			iv[j] = v < 0 ? -1 : v >> 4;
			fv[j] = v & 15;
			if (iv[j] >= h)
				iv[j] = -1;
			kk[j] = ks[2 * y + j];
		}
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int j = k >> 1;
				if (iv[j] < 0)
					continue;
				int dx = 4 * x + 2 * (k & 1) + 1 - 2 * FX_W; // quarter LEDs from the middle
				int iu = (w * 128 + ((dx * kk[j]) >> 2)) >> 8;
				if (iu >= 0 && iu < w) {
					sum += pix(d, w, iu, iv[j]) * (16 - fv[j]);
					if (iv[j] + 1 < h)
						sum += pix(d, w, iu, iv[j] + 1) * fv[j];
				}
			}
			int l = (sum * sh[y] + 512) >> 10;
			out[y * FX_W + x] = l > 15 ? 15 : l;
		}
	}
}

/* Whole root of v. */
static inline __attribute__((always_inline)) uint32_t root(uint32_t v)
{
	uint32_t r = 0, b = 1 << 14;
	while (b) {
		if (v >= r + b) {
			v -= r + b;
			r = (r >> 1) + b;
		} else {
			r >>= 1;
		}
		b >>= 2;
	}
	return r;
}

/* The whole root of v, given the root r of a value close to v: along a row
 * the distance to a point changes little from one LED to the next, so this
 * takes a step or two where root() takes eight rounds. (Measured
 * 2026-12-29: with root() for every point the moire drew only 40 pictures
 * a second.) */
static inline __attribute__((always_inline)) uint32_t root_near(uint32_t r, uint32_t v)
{
	while ((r + 1) * (r + 1) <= v)
		r++;
	while (r * r > v)
		r--;
	return r;
}

/* Two sets of rings around two wandering middles, one laid over the other:
 * where a ring of one meets a gap of the other the LED is lit. Every LED is
 * the average of 2 x 2 points; all lengths are in half LEDs. recip is
 * 256 / ring width. */
FX_RAM
static void moire_points(int c1x, int c1y, int c2x, int c2y, int recip, int level,
		uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		// squared distance and distance of the two points under each
		// other, to middle 0 and middle 1
		uint32_t v00, v01, v10, v11, r00, r01, r10, r11;
		int dy;
		dy = 2 * y - c1y;     v00 = c1x * c1x + dy * dy; r00 = root(v00);
		dy = 2 * y + 1 - c1y; v10 = c1x * c1x + dy * dy; r10 = root(v10);
		dy = 2 * y - c2y;     v01 = c2x * c2x + dy * dy; r01 = root(v01);
		dy = 2 * y + 1 - c2y; v11 = c2x * c2x + dy * dy; r11 = root(v11);
		int n = 0;
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			n += (((r00 * recip) >> 8) ^ ((r01 * recip) >> 8)) & 1;
			n += (((r10 * recip) >> 8) ^ ((r11 * recip) >> 8)) & 1;
			if (sx & 1) {
				out[y * FX_W + (sx >> 1)] = (n * level + 2) >> 2;
				n = 0;
			}
			// one half LED to the right
			int d = 2 * (sx - c1x) + 1;
			v00 += d; r00 = root_near(r00, v00);
			v10 += d; r10 = root_near(r10, v10);
			d = 2 * (sx - c2x) + 1;
			v01 += d; r01 = root_near(r01, v01);
			v11 += d; r11 = root_near(r11, v11);
		}
	}
}

/* A tunnel with chequered walls, seen from inside. Lengths in quarter LEDs.
 * Rings: ring n is a circle around (ox[n], oy[n]) with the squared radius
 * thr[n]; they lie inside each other, the smallest first, and lev[n] is the
 * light of the squares between ring n - 1 and ring n (far away is dark).
 * The small rings sit at the tunnel's far end (fx, fy), the large ones
 * nearer the display's middle: that is the bend of the tunnel.
 * Around: a point's square follows from the side of each of nl lines
 * through the far end it is on.
 * Kept light (the first version drew 57 pictures a second, 12 ms each):
 * along a row the ring a point lies in changes seldom, so the search
 * starts from the last one, and the line tests go on by adding.
 * Every LED is the average of 2 x 2 points. */
#define TUNNEL_RINGS (16)
FX_RAM
static void tunnel_points(int fx, int fy, const int16_t *ox, const int16_t *oy,
		const uint32_t *thr, const uint8_t *lev, int nr, uint32_t par0,
		const int16_t *ls, const int16_t *lc, int nl, uint8_t *out)
{
	for (int sy = 0; sy < 2 * FX_H; sy++) {
		int py = 2 * sy + 1;
		int32_t e[8];
		for (int l = 0; l < nl; l++)
			e[l] = (1 - fx) * ls[l] - (py - fy) * lc[l];
		uint8_t *o = out + (sy >> 1) * FX_W;
		int n = 0, sum = 0;
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			int px = 2 * sx + 1;
			// out of ring n: further out; inside ring n - 1: further in
			while (n < nr) {
				int dx = px - ox[n], dy = py - oy[n];
				if ((uint32_t)(dx * dx + dy * dy) < thr[n])
					break;
				n++;
			}
			while (n > 0) {
				int dx = px - ox[n - 1], dy = py - oy[n - 1];
				if ((uint32_t)(dx * dx + dy * dy) >= thr[n - 1])
					break;
				n--;
			}
			uint32_t par = par0 + n;
			for (int l = 0; l < nl; l++) {
				par ^= (uint32_t)e[l] >> 31;
				e[l] += 2 * ls[l];
			}
			if (par & 1)
				sum += lev[n];
			if (sx & 1) {
				if (sy & 1)
					o[sx >> 1] = (o[sx >> 1] + sum + 2) >> 2;
				else
					o[sx >> 1] = sum; // the upper two points; the lower two follow
				sum = 0;
			}
		}
	}
}

/* A chequered board whose squares are stretched upwards and downwards from
 * the display's middle line by a wave that runs along it: tall squares
 * where the wave is high, flat ones where it is low. Lengths in half LEDs;
 * recip = 256 / side of a square, amp = strength of the wave (256 = the
 * squares' height swings between nothing and double), ph = where the wave
 * is, drift = how far the board has moved sideways. Every LED is the
 * average of 2 x 2 points. */
FX_RAM
static void wave_points(int recip, int amp, int ph, int drift, int level, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		uint32_t pu[2];
		int g[2];
		for (int i = 0; i < 2; i++) {
			int sx = 2 * x + i;
			// squares per half LED upwards, Q8: fewer where the wave is high
			int s = fx_sin_tab[((sx * 12 + ph) >> 2) & 255]; // Q14
			g[i] = (recip * (256 - ((amp * s) >> 14))) >> 8;
			pu[i] = ((uint32_t)((sx + drift) * recip)) >> 8;
		}
		for (int y = 0; y < FX_H; y++) {
			int n = 0;
			for (int k = 0; k < 4; k++) {
				int dy = 4 * y + 2 * (k >> 1) + 1 - 2 * FX_H; // quarter LEDs from the middle line
				// + 64 squares, so that the count below the line is not negative
				uint32_t pv = (uint32_t)(((dy * g[k & 1]) >> 1) + (64 << 8)) >> 8;
				n += (pu[k & 1] ^ pv) & 1;
			}
			out[y * FX_W + x] = (n * level + 2) >> 2;
		}
	}
}

/* Plasma: four slow waves added up, one along x, one along y, one
 * slanted and one in rings around a wandering point. Angles in 1/1024
 * turns; ph holds the four phases, k the size of the waves. */
FX_RAM
static void plasma_points(const int32_t *ph, int k, int cx, int cy, int level,
		uint8_t *out)
{
	for (int y = 0; y < FX_H; y++) {
		int dy = 2 * y - cy;
		uint32_t v = cx * cx + dy * dy, r = root(v); // distance in half LEDs
		for (int x = 0; x < FX_W; x++) {
			if (x) { // one LED to the right
				v += 4 * (2 * (x - 1) - cx) + 4;
				r = root_near(r, v);
			}
			int sum = fx_sin_tab[((x * 5 * k + ph[0]) >> 2) & 255]
				+ fx_sin_tab[((y * 11 * k + ph[1]) >> 2) & 255]
				+ fx_sin_tab[(((x + 2 * y) * 3 * k + ph[2]) >> 2) & 255]
				+ fx_sin_tab[(((int)r * 4 * k + ph[3]) >> 2) & 255];
			/* sum is -65536..65536 but seldom far from 0: stretch it, so
			 * that the dark and the bright ends are both reached */
			sum *= 2;
			if (sum > 65535)
				sum = 65535;
			if (sum < -65536)
				sum = -65536;
			out[y * FX_W + x] = ((sum + 65536) * (level + 1)) >> 17;
		}
	}
}

/* Every lit pixel of the picture flies off on its own straight line and
 * fades; where each one goes follows from its number and the seed alone. */
static void burst(const uint8_t *d, int w, int h, uint32_t t, uint32_t dur, uint8_t *out)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;

	memset(out, 0, FX_W * FX_H);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			int l = pix(d, w, x, y);
			if (!l)
				continue;
			uint32_t hsh = hash32(burst_seed + y * w + x);
			int a = hsh & 1023;
			int speed = 5 + ((hsh >> 10) & 31);              // LEDs a second
			uint32_t life = dur / 2 + ((hsh >> 15) % (dur / 2 + 1));
			if (t >= life)
				continue;
			// a short glow before they leave
			uint32_t fly = t > 120 ? t - 120 : 0;
			int32_t dist = (int32_t)(speed * fly) * 66;      // Q16 LEDs: 65536 / 1000
			// half speed up and down: the display is only 11 LEDs high
			int nx = ox + x + (int)(((((int64_t)dist * fx_cos(a)) >> 14) + 0x8000) >> 16);
			int ny = oy + y + (int)(((((int64_t)dist * fx_sin(a)) >> 15) + 0x8000) >> 16);
			if (nx < 0 || nx >= FX_W || ny < 0 || ny >= FX_H)
				continue;
			int b = l - (int)(l * t / life);
			if (b < 1)
				b = 1;
			if (out[ny * FX_W + nx] < b)
				out[ny * FX_W + nx] = b;
		}
	}
}

static void plotf(uint8_t *out, int x, int y, int l)
{
	if ((unsigned)x < FX_W && (unsigned)y < FX_H && out[y * FX_W + x] < l)
		out[y * FX_W + x] = l;
}

static void plot(uint8_t *out, int x, int y, int l)
{
	plotf(out, x, y, lev(l));
}

/* A line between two points given in 1/16 LED, with the light l. Where it
 * runs between two LEDs both get their share, so it has no steps. */
static void linef(uint8_t *out, int x0, int y0, int x1, int y1, int l)
{
	x0 -= 8, y0 -= 8, x1 -= 8, y1 -= 8; // the LEDs' middles at whole numbers
	int dx = x1 - x0, dy = y1 - y0, t;
	int steep = (dy < 0 ? -dy : dy) > (dx < 0 ? -dx : dx);
	if (steep) {
		t = x0, x0 = y0, y0 = t;
		t = x1, x1 = y1, y1 = t;
	}
	if (x0 > x1) {
		t = x0, x0 = x1, x1 = t;
		t = y0, y0 = y1, y1 = t;
	}
	dx = x1 - x0;
	int grad = dx ? ((y1 - y0) << 12) / dx : 0;
	for (int x = (x0 + 8) >> 4; x <= (x1 + 8) >> 4; x++) {
		int y = y0 + (((x * 16 - x0) * grad) >> 12);
		int yi = y >> 4, f = y & 15;
		int a = (l * (16 - f) + 8) >> 4, b = (l * f + 8) >> 4;
		if (steep) {
			plotf(out, yi, x, a);
			plotf(out, yi + 1, x, b);
		} else {
			plotf(out, x, yi, a);
			plotf(out, x, yi + 1, b);
		}
	}
}

static void line(uint8_t *out, int x0, int y0, int x1, int y1, int l)
{
	linef(out, x0, y0, x1, y1, lev(l));
}

/* A cube of wire, half an edge h (1/16 LED) long, turned by ax, ay, az
 * about the three axes, its middle cx to the right of the display's.
 * Seen from 6 h away, so the near side is larger than the far side; near
 * edges are brighter than far ones. */
static void cube(uint8_t *out, int cx, int ax, int ay, int az, int h, int level)
{
	int px[8], py[8], pz[8];
	int sa = fx_sin(ax), ca = fx_cos(ax), sb = fx_sin(ay), cb = fx_cos(ay);
	int sg = fx_sin(az), cg = fx_cos(az);

	for (int v = 0; v < 8; v++) {
		int x = (v & 1) ? h : -h, y = (v & 2) ? h : -h, z = (v & 4) ? h : -h, t;
		t = (y * ca - z * sa) >> 14; z = (y * sa + z * ca) >> 14; y = t; // about x
		t = (x * cb + z * sb) >> 14; z = (z * cb - x * sb) >> 14; x = t; // about y
		t = (x * cg - y * sg) >> 14; y = (x * sg + y * cg) >> 14; x = t; // about z
		int k = (6 * h << 10) / (6 * h + z); // nearer is larger
		px[v] = FX_W * 8 + cx + ((x * k) >> 10);
		py[v] = FX_H * 8 + ((y * k) >> 10);
		pz[v] = z;
	}
	for (int a = 0; a < 8; a++) {
		for (int bit = 1; bit < 8; bit <<= 1) {
			int b = a ^ bit;
			if (a > b)
				continue;
			// the edge's middle is between -1.5 h (near) and 1.5 h (far)
			int zm = (pz[a] + pz[b]) / 2 + 3 * h / 2;
			int l = level - (level * 5 * zm) / (24 * h); // far: 3/8 of the light
			line(out, px[a], py[a], px[b], py[b], l < 2 ? 2 : l > level ? level : l);
		}
	}
}

/* A point of light l at (x, y) in 1/16 LED, shared between the four LEDs
 * around it, so that slow points glide instead of jumping. */
static void dotf(uint8_t *out, int x, int y, int l)
{
	x -= 8, y -= 8; // the LEDs' middles at whole numbers
	int xi = x >> 4, yi = y >> 4, fx = x & 15, fy = y & 15;
	plotf(out, xi, yi, (l * (16 - fx) * (16 - fy) + 128) >> 8);
	plotf(out, xi + 1, yi, (l * fx * (16 - fy) + 128) >> 8);
	plotf(out, xi, yi + 1, (l * (16 - fx) * fy + 128) >> 8);
	plotf(out, xi + 1, yi + 1, (l * fx * fy + 128) >> 8);
}

static void dot(uint8_t *out, int x, int y, int l)
{
	dotf(out, x, y, lev(l));
}

/* The picture in the middle of the display, over what is there already;
 * only its columns left of "upto". */
FX_RAM
static void put(const uint8_t *d, int w, int h, int upto, uint8_t *out)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w && x < upto; x++) {
			int l = pix(d, w, x, y);
			if (l && (unsigned)(x + ox) < FX_W && (unsigned)(y + oy) < FX_H)
				out[(y + oy) * FX_W + x + ox] = lev(l);
		}
	}
}

/* Flight through a valley: the land is a set of lines across the way, one
 * behind the other, that come nearer. Each hides what lies behind it. z is
 * how far the flight has come (256 = one line). Drawn from the nearest line
 * to the furthest; top[] is how far up each column is covered. */
#define LAND_LINES (5)
FX_RAM
static void land_points(uint32_t z, uint32_t seed, int hill, int level, uint8_t *out)
{
	int16_t top[FX_W];
	for (int x = 0; x < FX_W; x++)
		top[x] = FX_H * 16;
	for (int i = 1; i <= LAND_LINES; i++) {
		int dist = i * 256 - (int)(z & 255) + 128;       // 128 .. LAND_LINES * 256 + 128
		uint32_t row = (z >> 8) + i;
		// bright when near, dark far away: with the square, so that the depth shows
		int near = (LAND_LINES + 1) * 256 - 128 - dist;  // 0 .. LAND_LINES * 256
		int l = ((near * near >> 8) * level) / (LAND_LINES * LAND_LINES * 256 * 5 / 8);
		l = l < 1 ? 1 : l > level ? level : l;
		if (dist < 320) // the nearest one fades away instead of vanishing
			l = (l * (dist - 128)) / 192;
		int persp = (110 << 12) / dist;                  // 1/16 LED for a height of 1 (256), Q12
		int gx = -(FX_W - 1) * (dist + 256) / 28, dgx = 2 * (dist + 256) / 28; // sideways, Q8 = half a hill
		int32_t cell = -0x7fffffff;
		int a = 0, b = 0, prev = 0;
		for (int x = 0; x < FX_W; x++, gx += dgx) {
			int32_t c = gx >> 8;
			if (c != cell) { // heights at the two corners this point lies between
				cell = c;
				for (int k = 0; k < 2; k++) {
					uint32_t v = seed + (uint32_t)(c + k) * 7919u + row * 104729u;
					v ^= v >> 16; v *= 0x7feb352dU;
					v ^= v >> 15; v *= 0x846ca68bU;
					v ^= v >> 16;
					int side = c + k < 0 ? -(c + k) : c + k; // low in the middle, high at the sides
					side = side > 4 ? 4 : side;
					int hh = ((int)(v & 255) + 60) * side * hill >> 7;
					if (k) b = hh; else a = hh;
				}
			}
			int hgt = a + (((b - a) * (gx & 255)) >> 8);
			int y = 72 + (((230 - hgt) * persp) >> 12);  // 1/16 LED from the top; 72 = the horizon
			if (y < -64) y = -64;
			if (y > 400) y = 400;
			// a steep line is drawn as far as half way to its neighbour
			int y0 = y, y1 = y + 16;
			if (x) {
				int m = (y + prev) >> 1;
				if (m < y0) y0 = m;
				if (m + 16 > y1) y1 = m + 16;
			}
			prev = y;
			int lim = top[x];
			if (y1 > lim)
				y1 = lim;
			if (y0 < y1) {
				for (int py = y0 < 0 ? 0 : y0 >> 4; py < FX_H && py * 16 < y1; py++) {
					int p0 = py * 16 > y0 ? py * 16 : y0, p1 = py * 16 + 16 < y1 ? py * 16 + 16 : y1;
					int v = (l * (p1 - p0) + 8) >> 4;
					if (out[py * FX_W + x] < v)
						out[py * FX_W + x] = v;
				}
			}
			if (y - 10 < lim) // a dark gap above each line keeps them apart
				top[x] = y - 10;
		}
	}
}

/* Glowing stones thrown out of a crater at (cx, cy) LEDs: up, over and down
 * again. Each has its own rhythm; where a throw goes follows from the
 * stone's number and how often it has been thrown. */
static void erupt(int cx, int cy, int n, uint32_t t, uint32_t dur, uint8_t *out)
{
	for (int i = 0; i < n; i++) {
		uint32_t own = hash32(burst_seed + i);
		uint32_t period = 700 + (own & 511), tt = t + (own >> 12) % period;
		uint32_t age = tt % period, hsh = hash32(own + tt / period);
		uint32_t born = t - age; // before the step began: not thrown
		if (age > t || born + 500 > dur)
			continue;
		int power = born < 700 ? 40 + (int)(born * 60 / 700) : 100; // it starts gently
		int vx = (int)(hsh & 63) - 32, vy = 5 + ((hsh >> 6) & 3);  // half LEDs and LEDs a second
		int a = age;
		int x = cx * 16 + 8 + vx * a * 8 / 1000 * power / 100;
		int y = cy * 16 + 8 - vy * a * 16 / 1000 * power / 100 + (a * a / 1000) * 15 * 8 / 1000;
		int l = 15 - (int)(age * 12 / period);
		dot(out, x, y, l);
	}
	// the crater glows, unsteadily
	uint32_t f = hash32(burst_seed + t / 60);
	plot(out, cx, cy, 15);
	plot(out, cx - 1, cy, 9 + (f & 6));
	plot(out, cx + 1, cy, 9 + ((f >> 3) & 6));
	plot(out, cx, cy - 1, 5 + ((f >> 6) & 7));
}

/* Snow of one depth, 0 far (small, slow, dim) .. 2 near. */
static void snow(int depth, int n, int wind, uint32_t t, uint8_t *out)
{
	static const uint8_t fall[3] = { 40, 68, 112 }, light[3] = { 4, 8, 15 }; // 1/16 LEDs a second
	const int hh = (FX_H + 3) * 16, ww = (FX_W + 4) * 16;
	for (int i = 0; i < n; i++) {
		uint32_t own = hash32(burst_seed + i * 3 + depth);
		uint32_t way = (own & 0xffff) + t * (fall[depth] + ((own >> 16) & 15)) / 1000;
		uint32_t hsh = hash32(own + way / hh);
		int x = (int)(hsh % ww) + (int)(t * fall[depth] / 1000) * wind / 8;
		x += fx_sin((int)(t / 3 + (hsh >> 12))) * (4 + 3 * depth) >> 14; // it sways
		x %= ww;
		if (x < 0)
			x += ww;
		dot(out, x - 32, (int)(way % hh) - 24, light[depth]);
	}
}

/* The picture is drawn from left to right by a spark, during the first
 * "part" / 256 of the step; its lit places throw off smaller ones. */
static void draw_on(const uint8_t *d, int w, int h, int part, uint32_t t, uint32_t dur, uint8_t *out)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;
	uint32_t full = (dur * part) >> 8;
	int head = full ? (int)((uint64_t)t * w / full) : w;
	put(d, w, h, head, out);
	for (int x = head > w ? w - 1 : head; x >= 0 && x > head - 16; x--) {
		int age = (int)t - (int)(x * full / w); // since the spark was here
		if (x >= w || age < 0 || age > 450)
			continue;
		for (int k = 0; k < 3; k++) {
			uint32_t hsh = hash32(burst_seed + x * 4 + k);
			// a lit place of this column, the search begins at a random one
			int y = hsh % h, tries = h;
			while (tries && pix(d, w, x, y) < 6) {
				y = y + 1 < h ? y + 1 : 0;
				tries--;
			}
			if (!tries)
				break;
			int vx = (int)((hsh >> 8) & 31) - 20, vy = (int)((hsh >> 13) & 15) - 11; // LEDs a second
			int px = (x + ox) * 16 + 8 + vx * age * 16 / 1000;
			int py = (y + oy) * 16 + 8 + vy * age * 16 / 1000 + age * age * 30 * 8 / 1000000;
			dot(out, px, py, 15 - age * 13 / 450);
			if (age < 60) // the spark itself
				for (int q = -1; q <= 1; q++) {
					plot(out, x + ox + q, y + oy, 15);
					plot(out, x + ox, y + oy + q, 15);
				}
		}
	}
}

/* A figure walks through from right to left. The picture is a strip of
 * frames, each fw wide: n of the walk, one standing, one standing with its
 * eyes shut. The frame follows from the way gone, one per LED, so that feet
 * on the ground stay where they are. Half way it stands still for "stop" ms
 * and blinks twice. */
static void walk(const uint8_t *d, int w, int h, int fw, int n, uint32_t stop,
		uint32_t t, uint32_t dur, uint8_t *out)
{
	int way = FX_W + fw, oy = FX_H - h, f = -1;
	uint32_t half = stop < dur ? (dur - stop) / 2 : dur / 2;
	if (stop >= dur)
		stop = 0;
	if (t >= half && t < half + stop) {
		uint32_t s = (t - half) * 100 / stop;
		f = n + ((s >= 40 && s < 48) || (s >= 58 && s < 66));
		t = half;
	} else if (t >= half + stop) {
		t -= stop;
	}
	int gone = (int)(t * way / (dur - stop));
	if (f < 0)
		f = gone % n;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < fw; x++) {
			int l = pix(d, w, f * fw + x, y), px = FX_W - gone + x, py = y + oy;
			if (l && (unsigned)px < FX_W && (unsigned)py < FX_H)
				out[py * FX_W + px] = l;
		}
	}
}

/* ---- stage: a moving background, and in front of it a picture that stands
 * still, rides a wave, comes together out of flying points, or acts ---- */
enum { BG_WARP, BG_VORTEX, BG_STORM, BG_FIRE, BG_BLOBS, BG_RAYS, BG_RAIN, BG_SHOCK };
enum { FRONT_STILL, FRONT_WAVE, FRONT_GATHER, FRONT_POP,
	FRONT_SLAM, FRONT_NEON, FRONT_SLICE };

// for every LED: direction (1/256 turns) and distance (1/4 LEDs) from the middle
/* Room for whatever is on. Another scene may have written over it since: only
 * the logo in whole() keeps something here, and scratch_logo says if it still stands. */
static union {
	uint8_t bytes[2][FX_W * FX_H];
	int16_t deep[FX_W * FX_H];
} scratch;
static uint8_t scratch_logo;

static uint8_t polar_a[FX_W * FX_H], polar_r[FX_W * FX_H], polar_ok;

static void polar_init(void)
{
	for (int y = 0; y < FX_H; y++) {
		for (int x = 0; x < FX_W; x++) {
			int dx = 2 * x + 1 - FX_W, dy = 2 * y + 1 - FX_H; // half LEDs
			int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			int hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
			int q = hi ? lo * 256 / hi : 0;
			int a = (q * 32 + ((q * (256 - q)) >> 8) * 11) >> 8; // arc tangent, 0..32
			if (ay > ax) a = 64 - a;
			if (dx < 0) a = 128 - a;
			if (dy < 0) a = -a;
			polar_a[y * FX_W + x] = a;
			polar_r[y * FX_W + x] = root(4 * (dx * dx + dy * dy));
		}
	}
	polar_ok = 1;
}

/* Arms of a whirl, turning inwards. */
FX_RAM
static void bg_vortex(uint32_t t, int level, uint8_t *out)
{
	int turn = (int)(t / 3), pull = fx_sin_tab[(t / 24) & 255] >> 11; // the arms wind up and let go
	for (int i = 0; i < FX_W * FX_H; i++) {
		int s = fx_sin_tab[(polar_a[i] * 3 + ((polar_r[i] * (14 + pull)) >> 2) + turn) & 255] + 5000;
		int l = s <= 0 ? 0 : (s * level) >> 14;
		if (polar_r[i] < 24) // a dark eye
			l = (l * polar_r[i]) / 24;
		out[i] = l > level ? level : l;
	}
}

/* Rays that turn one way, cut by rings that run outwards and swap light and dark. */
FX_RAM
static void bg_rays(uint32_t t, int level, uint8_t *out)
{
	int turn = (int)(t / 12), ring = (int)(t / 14);
	for (int i = 0; i < FX_W * FX_H; i++) {
		int a = (polar_a[i] + turn + (fx_sin_tab[(t / 16 + polar_r[i]) & 255] >> 10)) & 31;
		int e = a < 16 ? a : 31 - a;             // 0..15 across a ray
		int l = e < 6 ? 0 : e > 9 ? 4 : e - 5;   // soft edges
		if (((polar_r[i] - ring) >> 5) & 1)
			l = 4 - l;
		out[i] = (l * level) >> 2;
	}
}

/* Shock waves with jagged fronts, one after the other out of the middle. */
FX_RAM
static void bg_shock(uint32_t t, int level, uint8_t *out)
{
	int run = (int)(t / 7), turn = (int)(t / 20);
	for (int i = 0; i < FX_W * FX_H; i++) {
		int a = (polar_a[i] + turn) & 31;
		int jag = a < 16 ? a : 31 - a;                     // 0..15: the teeth
		int behind = (run - polar_r[i] - jag) & 63;        // how long ago the front came by
		int l = behind < 6 ? level : level - (behind - 6) * level / 26;
		out[i] = l < 0 ? 0 : l;
	}
}

/* Four drops that melt into each other, with glowing skins. */
FX_RAM
static void bg_blobs(uint32_t t, int level, uint8_t *out)
{
	int bx[4], by[4];
	for (int b = 0; b < 4; b++) {
		bx[b] = FX_W + ((40 * fx_sin_tab[((t * (5 + b * 2) >> 7) + b * 70) & 255]) >> 14); // half LEDs
		by[b] = FX_H + ((10 * fx_sin_tab[((t * (9 - b) >> 7) + b * 45) & 255]) >> 14);
	}
	for (int y = 0; y < FX_H; y++) {
		for (int x = 0; x < FX_W; x++) {
			int f = 0;
			for (int b = 0; b < 4; b++) {
				int dx = 2 * x + 1 - bx[b], dy = 2 * y + 1 - by[b];
				f += 9000 / (dx * dx + dy * dy + 12);
			}
			int l = 0;
			if (f > 60) {
				l = f < 110 ? (f - 60) * level / 50 : level - (f - 110) * level / 160;
				if (l < level / 4)
					l = level / 4;
			}
			out[y * FX_W + x] = l;
		}
	}
}

/* Flames: two layers of smooth noise that rise, cooler the higher up. */
FX_RAM
static void bg_fire(uint32_t t, int level, uint8_t *out)
{
	uint8_t n[2][FX_W];
	for (int y = 0; y < FX_H; y++) {
		for (int o = 0; o < 2; o++) {
			int cw = o ? 3 : 6;                          // cells this wide, 4 high
			uint32_t v = y * 64 + (o ? t * 3 / 4 : t / 2);   // 1/64 LEDs, 256 = a cell
			uint32_t row = v >> 8, fy = v & 255;
			int a = 0, b = 0;
			for (int x = 0, c = -1; x < FX_W; x++) {
				if (x / cw != c) {
					c = x / cw;
					for (int k = 0; k < 2; k++) {
						int q[2];
						for (int j = 0; j < 2; j++) {
							uint32_t s = (row + j) * 7919u + (uint32_t)(c + k) * 104729u + o * 977u;
							s ^= s >> 16; s *= 0x7feb352dU;
							s ^= s >> 15; s *= 0x846ca68bU;
							q[j] = (s >> 20) & 255;
						}
						int m = q[0] + (((q[1] - q[0]) * (int)fy) >> 8);
						if (k) b = m; else a = m;
					}
				}
				n[o][x] = a + (b - a) * (x - c * cw) / cw;
			}
		}
		for (int x = 0; x < FX_W; x++) {
			int heat = (n[0][x] * 5 + n[1][x] * 3) / 8 + y * 21 - 165;
			int l = heat <= 0 ? 0 : heat * level / 150;
			out[y * FX_W + x] = l > level ? level : l;
		}
	}
}

/* Flight through stars, faster and faster out of the middle, each with a tail. */
static void bg_warp(uint32_t t, int level, uint8_t *out)
{
	for (int i = 0; i < 38; i++) {
		uint32_t own = hash32(77 + i), way = t / 2 + (own & 1023);
		uint32_t hsh = hash32(own + (way >> 10));
		int z = 1056 - (way & 1023);  // 1056 far .. 33 near
		int a = hsh & 1023, r = 24 + ((hsh >> 10) & 63);
		int dx = (fx_cos(a) * r) >> 10, dy = (fx_sin(a) * r) >> 11;
		int z1 = z + 26 + z / 16;
		int l = level * (1100 - z) / 900;
		int x = FX_W * 8 + dx * 64 / z, y = FX_H * 8 + dy * 64 / z;
		if (x < -300 || x > FX_W * 16 + 300 || y < -300 || y > FX_H * 16 + 300)
			continue;
		linef(out, FX_W * 8 + dx * 64 / z1, FX_H * 8 + dy * 64 / z1, x, y, l > level ? level : l < 1 ? 1 : l);
	}
}

/* Lightning: jagged bolts from side to side that jump and fork. */
static void bg_storm(uint32_t t, int level, uint8_t *out)
{
	for (int b = 0; b < 3; b++) {
		uint32_t len = 420 + b * 170, tt = t + b * 230, age = tt % len;
		if (age > 300)
			continue;
		uint32_t strike = hash32(tt / len * 31 + b), jump = hash32(strike + age / 70);
		int l = level - (int)(age * level / 340);
		int x = -16, y = (int)(strike % (FX_H * 16));
		while (x < FX_W * 16) {
			jump = hash32(jump);
			int nx = x + 40 + (jump & 63), ny = y + (int)((jump >> 6) & 127) - 63;
			ny = ny < 0 ? -ny : ny > FX_H * 16 ? 2 * FX_H * 16 - ny : ny;
			linef(out, x, y, nx, ny, l);
			if (((jump >> 14) & 3) == 0) // a fork that dies out
				linef(out, nx, ny, nx + 50, ny + (int)((jump >> 16) & 127) - 63, l / 2);
			x = nx, y = ny;
		}
	}
}

/* Rain of code: a bright head in each column, a tail that flickers. */
static void bg_rain(uint32_t t, int level, uint8_t *out)
{
	for (int x = 0; x < FX_W; x++) {
		uint32_t own = hash32(500 + x);
		uint32_t way = (own & 0xfff) + t * (9 + ((own >> 12) & 15)) / 1000; // LEDs
		int span = 16 + ((own >> 16) & 7), tail = 5 + ((own >> 20) & 3), head = way % span;
		for (int k = 0; k <= tail; k++) {
			int l = k ? level * (tail - k + 1) * 5 / ((tail + 1) * 8) : level;
			if (k && (hash32(x * 64 + head - k + t / 110 * 4096) & 3) == 0)
				l /= 3;
			plotf(out, x, head - k, l);
		}
	}
}

/* A head pops up from the bottom edge, looks about, blinks, shoots beams out
 * of its eyes and ducks away. The picture is a strip of four: looking ahead,
 * eyes shut, looking left, looking right. eyes: x, y of the middle of the
 * left eye and of the right one. The beams go to "beams", to be laid over all. */
static void pop(const uint8_t *d, int w, int h, const uint8_t *eyes, int laser, uint32_t t, uint32_t dur,
		uint8_t *front, uint8_t *beams)
{
	int fw = w / 4, p = (int)(t * 100 / dur), f = 0, down = 0;
	int ox = (FX_W - fw) / 2, oy = FX_H - h;
	int fire = laser && p >= 46 && p < 82;

	if (t < 450) { // up, a little too far, and back
		int s = fx_sin((int)(t * 340 / 450));         // over the top at three quarters
		down = h + 1 - ((h + 2) * s >> 14);
	} else if (dur - t < 350) {
		down = (int)((350 - (dur - t)) * (h + 1) / 350);
	}
	if (p >= 18 && p < 27)
		f = 2;
	else if (p >= 27 && p < 37)
		f = 3;
	else if ((p >= 40 && p < 43) || (p >= 86 && p < 89))
		f = 1;
	if (fire) // the kick of the beams
		ox += (int)(hash32(t / 50) % 3) - 1;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < fw; x++) {
			int l = pix(d, w, f * fw + x, y), px = ox + x, py = oy + y + down;
			if (l && (unsigned)px < FX_W && (unsigned)py < FX_H)
				front[py * FX_W + px] = lev(fire ? (l + 2) / 3 : l); // darker, so that the eyes blaze
		}
	}
	if (!fire)
		return;
	int since = (int)(t - dur * 46 / 100);
	int swing = (90 * fx_sin(since * 3 / 4)) >> 14;       // up and down, 1/1024 turns
	int reach = since < 200 ? since * 3 : 600;            // the beams shoot out, 1/16 LEDs
	for (int e = 0; e < 2; e++) {
		int ex = (ox + eyes[2 * e]) * 16, ey = (oy + eyes[2 * e + 1]) * 16 + 8;
		int a = e ? swing : 512 - swing;
		int tx = ex + ((reach * fx_cos(a)) >> 14), ty = ey + ((reach * fx_sin(a)) >> 14);
		line(beams, ex, ey - 14, tx, ty - 14, 5);
		line(beams, ex, ey + 14, tx, ty + 14, 5);
		line(beams, ex, ey, tx, ty, 15);
		for (int y = -1; y <= 1; y++) // the eyes glow
			for (int x = -2; x < 2; x++)
				plot(beams, (ex >> 4) + x, (ey >> 4) + y, 15);
		// sparks where the beam leaves the display
		int sx = e ? FX_W * 16 - 8 : 8, cs = fx_cos(a) >> 6;
		int sy = cs ? ey + (sx - ex) * (fx_sin(a) >> 6) / cs : ey;
		for (int k = 0; since > 200 && k < 7; k++) {
			uint32_t hsh = hash32(t / 160 * 16 + k + e * 8);
			int age = t % 160, way = age * (8 + (int)(hsh & 15)) / 40;
			dot(beams, sx + (e ? -way : way), sy + way * ((int)((hsh >> 4) & 31) - 16) / 12, 14 - age / 16);
		}
	}
}

/* Each column of the picture moves up and down on a wave; a point between
 * two rows of LEDs is the mix of the two picture rows there. */
FX_RAM
static void wave_front(const uint8_t *d, int w, int h, uint32_t t, uint8_t *front)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2, a0 = (int)(t * 3 / 4);
	for (int x = 0; x < w; x++) {
		if ((unsigned)(x + ox) >= FX_W)
			continue;
		int off = (17 * fx_sin_tab[((a0 - x * 24) >> 2) & 255]) >> 14; // 1/16 LEDs
		int v = -oy - (off >> 4), fr = off & 15;
		int b = v >= 1 && v <= h ? pix(d, w, x, v - 1) : 0;
		for (int y = 0; y < FX_H; y++, v++) {
			int a = v >= 0 && v < h ? pix(d, w, x, v) : 0;
			front[y * FX_W + x + ox] = (lev(a * (16 - fr) + b * fr) + 8) >> 4;
			b = a;
		}
	}
}

/* ---- a word whose letters act one by one; between two letters the picture
 * has an empty column ---- */
#define LETTERS (10)

/* first and last + 1 column of each letter; returns their number */
FX_RAM
static int letters(const uint8_t *d, int w, int h, uint8_t *from, uint8_t *to)
{
	int n = 0, in = 0;
	for (int x = 0; x <= w; x++) {
		int lit = 0;
		for (int y = 0; x < w && y < h && !lit; y++)
			lit = pix(d, w, x, y);
		if (lit && !in) {
			if (n == LETTERS)
				break;
			from[n] = x;
			in = 1;
		} else if (!lit && in) {
			to[n++] = x;
			in = 0;
		}
	}
	return n;
}

/* Columns x0 .. x1 - 1 and rows y0 .. y1 - 1 of the picture, moved dx LEDs
 * to the right and off 1/16 LEDs down, with gain / 16 of their light. */
FX_RAM
static void piece(const uint8_t *d, int w, int h, int x0, int x1, int y0, int y1,
		int dx, int off, int gain, uint8_t *front)
{
	int ox = (FX_W - w) / 2 + dx, oy = (FX_H - h) / 2, fr = off & 15;
	for (int x = x0; x < x1; x++) {
		if ((unsigned)(x + ox) >= FX_W)
			continue;
		int v = -oy - (off >> 4), b = v > y0 && v <= y1 ? pix(d, w, x, v - 1) : 0;
		for (int y = 0; y < FX_H; y++, v++) {
			int a = v >= y0 && v < y1 ? pix(d, w, x, v) : 0;
			int l = (lev((a * (16 - fr) + b * fr) * gain) + 128) >> 8;
			b = a;
			if (l > front[y * FX_W + x + ox])
				front[y * FX_W + x + ox] = l > TOP ? TOP : l;
		}
	}
}

/* n sparks thrown up from (x, y) in LEDs, age ms ago; they last 400 ms. */
static void sparks(int x, int y, int n, int age, uint32_t seed, uint8_t *out)
{
	if (age < 0 || age >= 400)
		return;
	for (int k = 0; k < n; k++) {
		uint32_t hsh = hash32(seed * 32 + k);
		int vx = (int)(hsh & 31) - 16, vy = 4 + (int)((hsh >> 5) & 15); // LEDs a second
		dot(out, x * 16 + 8 + vx * age * 16 / 1000,
				y * 16 + 8 - vy * age * 16 / 1000 + age * age / 40 * 16 * 40 / 25000,
				15 - age * 12 / 400);
	}
}

/* The letters crash down one after the other, bounce and throw sparks; light
 * runs across them, they hop in turn, and in the end they drop out. */
static void slam(const uint8_t *d, int w, int h, uint32_t now, uint32_t dur, uint8_t *front, uint8_t *beams)
{
	uint8_t a[LETTERS], b[LETTERS];
	int n = letters(d, w, h, a, b), t = (int)now, ox = (FX_W - w) / 2;
	int off[LETTERS], gain[LETTERS], shake = 0, done = 100 + n * 260 + 700;

	for (int i = 0; i < n; i++) {
		int u = t - 100 - i * 260, hit = u - 220, hop = (t - done - 500 - i * 120) % 2400;
		int out = t - (int)dur + 700 - i * 60;
		off[i] = -400;
		gain[i] = 9;
		if (u < 0)
			continue;
		off[i] = 0;
		if (hit < 0)
			off[i] = -208 + 208 * u / 220 * u / 220;
		else if (hit < 220)
			off[i] = -(44 * 4 * hit / 220 * (220 - hit) / 220);
		else if (hit < 340)
			off[i] = -(14 * 4 * (hit - 220) / 120 * (340 - hit) / 120);
		if (hit >= 0 && hit < 90)
			shake = (hit / 30) & 1 ? -8 : 14;
		if (hit >= 0 && hit < 500)
			gain[i] = 16 - hit * 7 / 500;
		sparks(ox + a[i], FX_H - 1, 5, hit, burst_seed + i * 2, beams);
		sparks(ox + b[i] - 1, FX_H - 1, 5, hit, burst_seed + i * 2 + 1, beams);
		if (t > done + 500 && hop >= 0 && hop < 300) {
			off[i] = -(46 * 4 * hop / 300 * (300 - hop) / 300);
			gain[i] = 16;
		} else if (t > done + 500 && hop >= 300 && hop < 600) {
			gain[i] = 16 - (hop - 300) * 7 / 300;
		}
		if (out > 0)
			off[i] = out * out / 700;
	}
	for (int i = 0; i < n; i++)
		if (off[i] > -300)
			piece(d, w, h, a[i], b[i], 0, h, 0, off[i] + (off[i] || t > done ? 0 : shake), gain[i], front);
	if (t > done - 300) { // the glint, slanted
		int g = (t - done + 300) % 1500 * 70 / 1000 - 8;
		for (int y = 0; y < FX_H; y++)
			for (int k = -3; k <= 3; k++) {
				int x = g + k - y / 2 + 5;
				uint8_t *q = front + y * FX_W + x;
				if ((unsigned)x < FX_W && *q > lev(6))
					*q = lev(k == -3 || k == 3 ? 12 : 15);
			}
	}
}

/* A tired neon sign: the letters flicker on one by one, the last one never
 * quite settles; the power fails, and comes back with a surge. */
static void neon(const uint8_t *d, int w, int h, uint32_t now, uint32_t dur, uint8_t *front, uint8_t *beams)
{
	uint8_t a[LETTERS], b[LETTERS];
	int n = letters(d, w, h, a, b), t = (int)now, ox = (FX_W - w) / 2;
	int cut = (int)(dur * 62 / 100), back = cut + 550;

	for (int i = 0; i < n; i++) {
		int at = 250 + (i * 5 % n) * 330, u = t - at; // not in the order they are read
		uint32_t dice = hash32(burst_seed + i * 64 + t / 45);
		int g = 1;                                    // the cold glass
		if (u >= 0 && u < 420)
			g = (int)(dice & 1023) < u * 2 + 100 ? 15 : 2;
		else if (u >= 0)
			g = 12 + (dice & 1);
		if (i == n - 1 && u >= 420 && t < cut && (hash32(t / 280 + 9) & 3) == 0)
			g = (dice & 3) ? 3 : 14;              // the last one buzzes
		if (t >= cut && t < back)
			g = t < cut + 160 ? ((dice & 1) ? 6 : 1) : 1;
		if (t >= back)
			g = t < back + 700 ? 16 - (t - back) * 3 / 700 : 12 + (dice & 1);
		piece(d, w, h, a[i], b[i], 0, h, 0, 0, g, front);
		if (u >= 0) // each switches on with a spark
			sparks(ox + (a[i] + b[i]) / 2, 2, 5, u, burst_seed + i, beams);
		if (t >= back)
			sparks(ox + (a[i] + b[i]) / 2, 5, 8, t - back, burst_seed + 40 + i, beams);
	}
	if (n && t < cut) // drops of fire from the one that buzzes
		sparks(ox + b[n - 1] - 2, 8, 4, t % 560, burst_seed + 80 + t / 560, beams);
	if (t >= back && t < back + 70)
		memset(beams, lev(9), FX_W * FX_H);
}

/* A beam cuts the word in two from left to right; the halves slide apart,
 * crash together again, and in the end everything goes to pieces. */
static void slice(const uint8_t *d, int w, int h, uint32_t now, uint32_t dur, uint8_t *front, uint8_t *beams)
{
	int t = (int)now, ox = (FX_W - w) / 2, oy = (FX_H - h) / 2, mid = h / 2, end = (int)dur - 1100;
	int g = t < 300 ? t * 13 / 300 : 13, s = 0, shake = 0;

	if (t >= end) {
		int u = t - end;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				int l = pix(d, w, x, y);
				if (!l)
					continue;
				uint32_t hsh = hash32(burst_seed + y * w + x);
				int vx = (int)(hsh & 31) - 16 + (x + ox - FX_W / 2) / 2, vy = (int)((hsh >> 5) & 15) - 13;
				dot(beams, (x + ox) * 16 + 8 + vx * u * 16 / 1000,
						(y + oy) * 16 + 8 + vy * u * 16 / 1000 + u * u / 100 * 16 * 14 / 10000,
						15 - u * 12 / 1100);
			}
		}
		return;
	}
	if (t >= 800 && t < 1700) // darker, so that the beam stands out
		g = t < 900 ? 13 - (t - 800) * 9 / 100 : t < 1600 ? 4 : 4 + (t - 1600) * 9 / 100;
	if (t >= 1700 && t < 2500)
		s = 5 * fx_sin((t - 1700) * 256 / 800) >> 14;
	else if (t >= 2500 && t < 2900)
		s = 5 - (int)((hash32(t / 60) & 7) == 0);
	else if (t >= 2900 && t < 3020)
		s = 5 * (3020 - t) / 120;
	else if (t >= 3020 && t < 3140)
		shake = ((t - 3020) / 30) & 1 ? -10 : 14;
	if (t >= 3020 && t < 3600)
		g = 16 - (t - 3020) * 3 / 580;
	piece(d, w, h, 0, w, 0, mid, s, shake, g, front);
	piece(d, w, h, 0, w, mid, h, -s, shake, g, front);
	if (t >= 900 && t < 1700) { // the beam
		int head = (t - 900) * (FX_W + 6) / 650, y = (oy + mid) * 16;
		if (t < 1600) {
			line(beams, -16, y, head * 16, y, 15);
			if (head < FX_W)
				for (int k = 0; k < 4; k++)
					sparks(head - k, oy + mid, 4, k * 50 + t % 50, t / 50 - k, beams);
		}
	}
	if (t >= 3020)
		for (int k = 0; k < 5; k++)
			sparks(4 + k * 9, oy + mid, 7, t - 3020, burst_seed + k, beams);
}

/* All three in 64 levels, only "level" is 0 .. 15. The front over the background. The eye sees half the light as much more
 * than half as bright, so the background is squared on its way down to
 * "level": its dark parts get really dark. Right beside a lit LED of the
 * front it goes out, so that the front stays readable. beams, if given, lie
 * over everything, and the front is solid. */
FX_RAM
static void compose(const uint8_t *front, const uint8_t *beams, int level, uint8_t *out)
{
	uint8_t near[FX_W * FX_H];
	int part = level * 273;                                // of 1 << 12: 15 = all of it
	for (int y = 0; y < FX_H; y++) { // is this LED or the one left or right of it lit?
		const uint8_t *f = front + y * FX_W;
		int a = 0, b = f[0] > 4;
		for (int x = 0; x < FX_W; x++) {
			int c = x + 1 < FX_W ? f[x + 1] > 4 : 0;
			near[y * FX_W + x] = a | b | c;
			a = b, b = c;
		}
	}
	for (int i = 0; i < FX_W * FX_H; i++) {
		int n = near[i] | (i >= FX_W ? near[i - FX_W] : 0) | (i < FX_W * (FX_H - 1) ? near[i + FX_W] : 0);
		int l = front[i], b = n ? 0 : (out[i] * part + 2048) >> 12;
		if (b > l)
			l = b;
		if (beams && beams[i] > l)
			l = beams[i];
		out[i] = l;
	}
}

/* Raises the middle levels by up to n, and leaves black and full light as they
 * are: for scenes drawn before the levels were spaced for the eye (greycal.h).
 * Every picture ends here, in 64 levels. */
FX_RAM
static void finish(int n, uint8_t *out)
{
	uint8_t lut[64];
	int coarse = !fine;
	for (int v = 0; v < 64; v++) {
		int f = coarse ? (v > 15 ? 63 : v * 21 / 5) : v;
		lut[v] = f + (n * f * (63 - f) + 118) / 236;
	}
	for (uint8_t *end = out + FX_W * FX_H; out < end; out++)
		*out = lut[*out & 63];
}

static void stage(const uint8_t *st, const uint8_t *d, int w, int h, uint32_t t, uint32_t dur, uint8_t *out)
{
	uint8_t *front = scratch.bytes[0], *beams = scratch.bytes[1];
	const int level = 63; // drawn at full light; compose() brings it down
	fine = 1;
	uint32_t bt = t * (st[14] ? st[14] : 8) >> 3;

	if (!polar_ok)
		polar_init();
	switch (st[12]) {
	case BG_WARP: bg_warp(bt, level, out); break;
	case BG_VORTEX: bg_vortex(bt, level, out); break;
	case BG_STORM: bg_storm(bt, level, out); break;
	case BG_FIRE: bg_fire(bt, level, out); break;
	case BG_BLOBS: bg_blobs(bt, level, out); break;
	case BG_RAYS: bg_rays(bt, level, out); break;
	case BG_SHOCK: bg_shock(bt, level, out); break;
	default: bg_rain(bt, level, out);
	}

	memset(&scratch, 0, sizeof(scratch));
	scratch_logo = 0;
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2;
	if (st[18] == FRONT_GATHER && t < 1000) {
		// every point flies in on a bent path and is in its place after 1 s at most
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				int l = pix(d, w, x, y);
				if (!l)
					continue;
				uint32_t hsh = hash32(burst_seed + y * w + x);
				int left = 600 + (int)(hsh & 255) + x * 3 - (int)t; // ms to go
				left = left < 0 ? 0 : left;
				int r = left * left / 700, a = ((hsh >> 8) & 1023) + left;
				dot(front, (x + ox) * 16 + 8 + ((r * fx_cos(a)) >> 14),
						(y + oy) * 16 + 8 + ((r * fx_sin(a)) >> 15), left ? l * 2 / 3 : l);
			}
		}
	} else if (st[18] == FRONT_SLAM) {
		slam(d, w, h, t, dur, front, beams);
	} else if (st[18] == FRONT_NEON) {
		neon(d, w, h, t, dur, front, beams);
	} else if (st[18] == FRONT_SLICE) {
		slice(d, w, h, t, dur, front, beams);
	} else if (st[18] == FRONT_POP) {
		pop(d, w, h, st + 4, st[16], t, dur, front, beams);
	} else if (st[18] == FRONT_WAVE) {
		wave_front(d, w, h, t, front);
	} else {
		put(d, w, h, w, front);
	}
	compose(front, st[18] >= FRONT_POP ? beams : 0, st[13] > 15 ? 15 : st[13], out);
}

/* ---- little stories; t runs on a clock of its own, stretched to the step ---- */

/* Frame f (fw wide) of a strip, its upper left corner at (x0, y0), only the
 * display's rows from "top" on. */
FX_RAM
static void stamp(const uint8_t *d, int w, int h, int fw, int f, int x0, int y0, int top, uint8_t *out)
{
	for (int y = 0; y < h; y++) {
		int py = y + y0;
		if (py < top || py >= FX_H)
			continue;
		for (int x = 0; x < fw; x++) {
			int l = pix(d, w, f * fw + x, y);
			if (l && (unsigned)(x + x0) < FX_W)
				out[py * FX_W + x + x0] = lev(l);
		}
	}
}

/* way from a to b while t goes from t0 to t1 */
static int go(int t, int t0, int t1, int a, int b)
{
	return t <= t0 ? a : t >= t1 ? b : a + (b - a) * (t - t0) / (t1 - t0);
}

/* A cat and the dot of a laser pointer. The picture is a strip of two: the
 * head with empty eyes, and with the eyes shut. */
static void laser_dot(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	static const uint8_t way[][2] = { { 3, 3 }, { 40, 2 }, { 37, 8 }, { 6, 8 }, { 22, 1 }, { 41, 6 }, { 3, 1 }, { 4, 8 } };
	int fw = w / 2, hx = (FX_W - fw) / 2, down, shut, on = t >= 700, x = 4, y = 8;
	fine = 1;

	if (t < 3900) { // it jumps about, the eyes follow
		int k = t < 700 ? 0 : (t - 700) / 400, u = t < 700 ? 0 : (t - 700) % 400;
		int q = k ? k - 1 : 0;
		x = go(u, 0, 110, way[q][0], way[k][0]);
		y = go(u, 0, 110, way[q][1], way[k][1]);
	} else if (t >= 5150 && t < 6000) { // away at the last moment
		x = go(t, 5150, 5230, 4, 39);
	} else if (t >= 6000 && t < 6500) {
		on = 0;
	}
	down = go(t, 100, 500, h + 1, 3);
	if (t >= 3900)
		down = go(t, 3900, 4300, 3, 6);
	if (t >= 4300 && t < 4900) // the wiggle before the leap
		hx += ((t / 70) & 1) ? 1 : -1;
	if (t >= 4900) {
		int u = go(t, 4900, 5250, 0, 100);
		hx = go(u, 0, 100, hx, -1);
		down = 6 - 5 * u / 100 - 6 * 4 * u * (100 - u) / 10000;
	}
	if (t >= 5250 && t < 5400)
		down += (t / 40) & 1;
	if (t >= 6500 && t < 8300) { // it sits on the forehead
		x = hx + fw / 2 - 1;
		y = down + 4;
	}
	if (t >= 8300) {
		down = go(t, 8300, 8800, 1, h + 1);
		on = 0;
	}
	shut = (t >= 5250 && t < 5420) || (t >= 7000 && t < 7120) || (t >= 7250 && t < 7370) || t >= 7900;
	stamp(d, w, h, fw, shut, hx, down, 0, out);
	for (int e = 0; !shut && e < 2; e++) { // the glint looks at the dot
		int ex = hx + 3 + e * 8, ey = down + 5;
		int gx = (x - ex + 6) / 4, gy = (y - ey + 3) / 3;
		gx = gx < 0 ? 0 : gx > 3 ? 3 : gx;
		gy = gy < 0 ? 0 : gy > 2 ? 2 : gy;
		plot(out, ex + gx, ey + gy, 15);
	}
	for (int k = 0; k < 4; k++)
		sparks(2 + k * 4, FX_H - 1, 4, t - 5250, burst_seed + k, out);
	if (on && t >= 6500) { // light on lit fur cannot be seen: there the dot is black
		for (int k = -1; k <= 1; k++) {
			if ((unsigned)(y + k) < FX_H)
				out[(y + k) * FX_W + x] = 0;
			out[y * FX_W + x + k] = 0;
		}
	} else if (on) {
		for (int k = -1; k <= 1; k += 2) {
			plot(out, x + k, y, 6);
			plot(out, x, y + k, 6);
		}
		plot(out, x, y, 15);
	}
}

/* Frame f of a strip, enlarged scale / 256 times, so that its point (ax, ay)
 * lies at (cx, cy) on the display; all four in 1/16. gain / 16 of its light. */
FX_RAM
static void enlarge(const uint8_t *d, int w, int h, int fw, int f, int ax, int ay,
		int cx, int cy, int scale, int gain, uint8_t *out)
{
	int inv = 65536 / (scale < 16 ? 16 : scale);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int u = (((x * 16 + 4 + (k & 1) * 8 - cx) * inv) >> 8) + ax;
				int v = (((y * 16 + 4 + (k >> 1) * 8 - cy) * inv) >> 8) + ay;
				if (u >= 0 && v >= 0 && u < fw * 16 && v < h * 16)
					sum += pix(d, w, f * fw + (u >> 4), v >> 4);
			}
			int l = (lev(sum * gain) + 32) >> 6;
			l = l > TOP ? TOP : l;
			if (l > out[y * FX_W + x])
				out[y * FX_W + x] = l;
		}
}

/* A pen of light draws the picture. The strip has two frames: what is drawn
 * from left to right, and what is drawn on the way back. Then it lives: light
 * runs along the line, and it jumps to a beat. */
static void drawn(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	int fw = w / 2, ox = (FX_W - fw) / 2, oy = (FX_H - h) / 2;
	int there = go(t, 300, 2300, 0, fw * 16), back = go(t, 2400, 3000, fw * 16, 0);
	int done = t - 3100, hop = 0, beat = done >= 700 ? (done - 700) % 800 : 800;

	if (done >= 3300)
		return;                                     // out, for a moment
	if (beat < 260)
		hop = -(3 * 4 * beat * (260 - beat) / (260 * 260));
	for (int x = 0; x < fw; x++) {
		int l = 0, m = 0;
		if (x * 16 < there) { // white hot at the pen, then it cools
			int behind = there / 16 - x;
			l = t < 2300 ? (behind < 10 ? 15 - behind : 5) : 5;
		}
		if (x * 16 >= back)
			m = 2;
		if (done >= 0 && done < 400)
			l = 15, m = 10 - done * 8 / 400;
		else if (done >= 400) {               // two lights chase each other over the peaks
			int away = ((done - 400) / 22 - x) % 24;
			l = away >= 0 && away < 5 ? 15 : away >= 0 && away < 9 ? 8 : 3;
			if (beat < 140)
				l = 15;
		}
		for (int y = 0; y < h; y++) {
			if (l && pix(d, w, x, y))
				plot(out, ox + x, oy + y + hop, (pix(d, w, x, y) * l + 7) / 15);
			if (m && pix(d, w, fw + x, y))
				plot(out, ox + x, oy + y, m);
		}
	}
	if (t >= 300 && t < 3000 && (t < 2300 || t >= 2400)) { // the pen, and what flies off it
		int f = t < 2300 ? 0 : fw, px = (t < 2300 ? there : back) / 16;
		for (int k = 0; k < 5; k++) {
			int age = k * 70 + t % 70, x = t < 2300 ? px - k * 70 * fw / 2000 : px + k * 70 * fw / 600, y = 0;
			if (x < 0 || x >= fw)
				continue;
			while (y < h - 1 && !pix(d, w, f + x, y))
				y++;
			sparks(ox + x, oy + y, 3, age, t / 70 - k, out);
			if (!k)
				for (int q = -1; q <= 1; q++) {
					plot(out, ox + x + q, oy + y, 15);
					plot(out, ox + x, oy + y + q, 15);
				}
		}
	}
	if (done >= 0 && done < 450) // finished: a wave of light runs out to both sides
		for (int q = 0; q < 2; q++)
			for (int y = 0; y < FX_H; y++) {
				int r = 13 + done * 14 / 450 - (y - 5) * (y - 5) / 8;
				plot(out, q ? 21 - r : 22 + r, y, 12 - done * 10 / 450);
			}
	if (beat < 400 && done >= 700)
		for (int q = 0; q < 2; q++)
			sparks(q ? ox + fw : ox - 1, FX_H - 1, 6, beat, burst_seed + done / 800 * 2 + q, out);
}

/* Two eyes open in the dark; the skull around them lights up, laughs, and
 * comes at the viewer. A strip of two: jaw shut, jaw open. */
static void skull(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	int fw = w / 2, x0 = (FX_W - fw) / 2, open = 0, gain = 0, dx = 0;

	if (t >= 5600)
		return;
	if (t >= 4500) { // into its right eye
		int u = t - 4500;
		int scale = 256 + (int)((int64_t)u * u * u * 5000 / (1100 * 1100 * 1100LL));
		int k = u > 500 ? 256 : u * 256 / 500;      // that eye moves to the middle
		int ax = fw * 8 + ((9 * 16 + 8 - fw * 8) * k >> 8), ay = 88 + ((4 * 16 + 8 - 88) * k >> 8);
		enlarge(d, w, h, fw, 1, ax, ay, FX_W * 8, FX_H * 8, scale, 16, out);
		return;
	}
	if (t >= 1500)
		gain = t < 2000 ? ((hash32(t / 50) & 3) ? (t - 1500) * 16 / 500 : 1) : 16;
	if (t >= 2100 && t < 3900 && (t - 2100) % 900 < 680)
		open = ((t - 2100) % 900 / 85) & 1;
	if (t >= 4100) {
		dx = (int)(hash32(t / 40) % 3) - 1;
		open = 1;
	}
	stamp(d, w, h, fw, open, x0 + dx, 0, 0, out);
	for (int i = 0; i < FX_W * FX_H; i++)
		out[i] = (out[i] * gain + 8) >> 4;
	if (t < 300 || (t >= 1150 && t < 1270))
		return;                                     // eyes shut
	int look = t < 550 ? 0 : t < 850 ? -1 : t < 1150 ? 0 : (t / 450) & 1 ? -1 : 0;
	for (int e = 0; e < 2; e++)
		for (int q = 0; q < 4; q++)
			if (t >= 380 || q < 2)              // they open
				plot(out, x0 + dx + 3 + e * 6 + look + (q & 1), 4 + (q >> 1), 15);
}

/* the line of a heart monitor, in rows from its middle; p: 256 = one beat */
static int monitor(int p)
{
	static const int16_t way[][2] = { { 0, 0 }, { 40, 0 }, { 60, -16 }, { 78, 0 }, { 92, 16 }, { 112, -96 },
		{ 134, 64 }, { 150, 0 }, { 178, -28 }, { 205, 0 }, { 256, 0 } };
	int i = 0;
	while (p >= way[i + 1][0])
		i++;
	return go(p, way[i][0], way[i + 1][0], way[i][1], way[i + 1][1]);
}

/* A heart and its monitor; it stops, and gets a shock that brings it back. */
static void pulse(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { STOP = 3200, SHOCK = 4700, FROM = 16, WIDE = FX_W - FROM };
	int head = t < SHOCK ? t * WIDE / 800 : SHOCK * WIDE / 800 + (t - SHOCK) * WIDE / 450;
	int flat0 = STOP * WIDE / 800, flat1 = SHOCK * WIDE / 800;
	int still = t >= STOP && t < SHOCK, per = t < SHOCK ? 800 : 450;
	int since = still ? t - STOP : ((head + WIDE - 12) % WIDE) * per / WIDE; // ms since the last thump
	int scale = 205, gain = 7;
	fine = 1;

	if (still)
		gain = go(since, 0, 700, 7, 2), scale = go(since, 0, 700, 205, 180);
	else if (since < 260)
		scale += (260 - since) * 75 / 260, gain = 20 - since * 13 / 260;
	if (t >= 6000) // it grows over everything
		scale += (t - 6000) * (t - 6000) / 60, gain = 16;
	int cx = go(t, 6000, 6300, 7 * 16 + 8, FX_W * 8);

	if (t < 6250) {
		for (int k = 0; k < WIDE - 2; k++) {
			int n = head - k, x = FROM + (n % WIDE);
			if (n < 1)
				break;
			int a = 0, b = 0;
			if (n < flat0 || n >= flat1) {
				a = monitor((n % WIDE) * 256 / WIDE);
				b = n % WIDE ? monitor((n % WIDE - 1) * 256 / WIDE) : 0;
			}
			int ya = (6 * 16 + 8 + a) >> 4, yb = (6 * 16 + 8 + b) >> 4, left = WIDE - 2 - k;
			int l = k < 2 ? 63 : left * left * 59 / ((WIDE - 2) * (WIDE - 2));
			if (yb > ya + 1) yb--;                // no corner twice
			else if (yb < ya - 1) yb++;
			for (int y = ya < yb ? ya : yb; y <= (ya < yb ? yb : ya); y++)
				plotf(out, x, y, l);
			if (!k) {
				plot(out, x, ya - 1, 9);
				plot(out, x, ya + 1, 9);
			}
		}
	}
	enlarge(d, w, h, w, 0, w * 8, h * 8, cx, FX_H * 8, scale, gain, out);
	if (t >= SHOCK && t < SHOCK + 70)
		memset(out, lev(11), FX_W * FX_H);
	for (int k = 0; k < 4; k++)
		sparks(3 + k * 3, 5, 6, t - SHOCK, burst_seed + k, out);
}

/* The picture as a cloth in the wind, seen from above at an angle. The camera
 * is "far" away from the place (mu, mv) it looks at, "pitch" above the level
 * and turned by "yaw"; lengths are in 1/256 of a picture point, angles in
 * 1/1024 turns. Only what is left of "until" is there. */
FX_RAM
static void cloth_points(const uint8_t *d, int w, int h, int mu, int mv, int far, int pitch, int yaw,
		int ph, int until, int gain, uint8_t *out)
{
	enum { LENS2 = 88 };                                  // half LEDs: smaller = wider
	int sp = fx_sin(pitch), cp = fx_cos(pitch), sy = fx_sin(yaw), cy = fx_cos(yaw);
	int up = (far * sp) >> 14, off = (far * cp) >> 14;
	uint8_t near[256];                                    // reading the flash is slow
	int bytes = (w * h + 1) / 2;
	if (bytes <= (int)sizeof(near)) {
		for (int i = 0; i < bytes; i++)
			near[i] = d[i];
		d = near;
	}
	for (int y = 0; y < FX_H; y++) {
		int sum[FX_W];
		for (int x = 0; x < FX_W; x++)
			sum[x] = 0;
		for (int j = 0; j < 2; j++) {
			int py = 4 * y + 2 * j + 1 - 2 * FX_H;        // quarter LEDs, down
			int den = (LENS2 * sp + py * cp / 2) >> 8;    // Q6
			int ahead = (LENS2 * cp - py * sp / 2) >> 10; // Q4
			if (den < 64)
				continue;
			int inv = (1 << 26) / den;
			for (int x = 0; x < FX_W; x++) {
				int px = 4 * x + 2 - 2 * FX_W, z = 0, u = 0, v = 0, a = 0, b = 0, sc = 0;
				for (int k = 0; k < 2; k++) {         // the level first, then the wave there
					sc = ((up - z) * (inv >> 4)) >> 6;
					int r = (px * sc) >> 11, f = ((ahead * sc) >> 14) - off;
					u = mu + ((r * cy + f * sy) >> 14);
					v = mv - ((f * cy - r * sy) >> 14);
					a = (u * 3 >> 4) + (v >> 4) - ph;
					b = (u >> 4) - (v >> 3) - ph / 2;
					z = (fx_sin_tab[(a >> 2) & 255] * 280 + fx_sin_tab[(b >> 2) & 255] * 120) >> 14;
				}
				// light falls on the side of a wave that is turned to it
				int slope = fx_sin_tab[((a >> 2) + 64) & 255] * 5 + fx_sin_tab[((b >> 2) + 64) & 255] * 2;
				// two points, a quarter of an LED to the left and to the right
				int du = ((sc >> 11) * cy) >> 14, dv = ((sc >> 11) * sy) >> 14, l = 0;
				for (int k = -1; k <= 1; k += 2) {
					int uk = u + k * du, vk = v + k * dv;
					if (uk >= 0 && vk >= 0 && uk < until && (uk >> 8) < w && (vk >> 8) < h)
						l += pix(d, w, uk >> 8, vk >> 8);
				}
				sum[x] += l * (256 + (slope >> 10));
			}
		}
		for (int x = 0; x < FX_W; x++) {
			int l = (lev((sum[x] >> 6) * gain) + 128) >> 8;
			out[y * FX_W + x] = l > TOP ? TOP : l;
		}
	}
}

/* It unrolls close to the camera, which then draws back and drifts round it. */
static void cloth(const uint8_t *d, int w, int h, uint32_t now, uint32_t dur, uint8_t *out)
{
	int t = (int)now, q = (int)(((uint64_t)now << 10) / dur); // q: 1024 = the whole step
	fine = 1;
	int far = 3900 + ((fx_sin(q - 256) + 16384) * 1700 >> 15);
	int mu = w * 256 * 36 / 100 + (fx_sin(q) * w * 20 >> 14);
	int until = go(t, 0, 900, 0, w * 256), left = (int)dur - t;
	cloth_points(d, w, h, mu, h * 128, far, 140 + (fx_sin(q * 2) * 14 >> 14), 45 + (fx_sin(q + 200) * 50 >> 14),
			t * 6 / 10, until, left < 300 ? left * 16 / 300 : 16, out);
}

/* An eye over the whole display; lengths in 1/16 LEDs. open: 256 = wide open;
 * the iris has radius r, its middle look to the right; the pupil is pw wide
 * and ph high (both from its middle). */
FX_RAM
static void eye_points(int open, int look, int r, int pw, int ph, int glow, uint8_t *out)
{
	int iw = 65536 / pw, ih = 65536 / ph, rim = (r - 14) * (r - 14), r2 = r * r, fall = (7 << 16) / r2;
	for (int x = 0; x < FX_W; x++) {
		int mid = x * 16 + 8 - FX_W * 8;
		int lid = (int)((94 * 256 - mid * mid / 5) * open) >> 16; // how far the lids are apart here
		if (lid <= 0)
			continue;
		for (int y = 0; y < FX_H; y++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int dy = y * 16 + 4 + (k >> 1) * 8 - FX_H * 8, dx = mid - 4 + (k & 1) * 8 - look;
				int ay = dy < 0 ? -dy : dy, q = dx * dx + dy * dy;
				if (ay > lid)
					continue;
				if (ay > lid - 13) {
					sum += 13;            // the edge of the lid
				} else if (q < r2) {
					int a = (dx * iw) >> 6, b = (dy * ih) >> 6;
					int gx = dx + r / 3, gy = dy + r * 2 / 5;
					if (pw < 60 && gx * gx + gy * gy < r2 / 28)
						sum += 15;    // the glint
					else if (a * a + b * b >= 1 << 20)
						sum += q > rim ? glow : 3 + ((q * fall) >> 16);
				}
			}
			out[y * FX_W + x] = (sum + 2) >> 2;
		}
	}
}

/* A cat's eye opens in the dark and looks about; it sees something (the
 * picture), and its pupil grows until it swallows everything. */
static void eye(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	int open = t < 900 ? go(t, 300, 900, 0, 90) : t < 1200 ? go(t, 1050, 1200, 90, 0) : go(t, 1350, 1600, 0, 256);
	int look = t < 2400 ? go(t, 1900, 2000, 0, -150) : t < 3200 ? go(t, 2700, 2820, -150, 150) : go(t, 3300, 3420, 150, 0);
	int pw = 26, r = 84, ph = 74, glow = 13;

	if (t >= 3600)
		pw = t < 4700 ? go(t, 3600, 3700, 26, 15) : go(t, 4700, 5100, 15, 134); // a slit, then wide
	if (t >= 4700)                                  // and it comes closer
		r = go(t, 4700, 5100, 84, 154), ph = go(t, 4700, 5100, 74, 134), open = go(t, 4700, 5100, 256, 420);
	if (t >= 4100 && t < 4500) // it blinks twice
		open = (t - 4100) % 200 < 100 ? go((t - 4100) % 200, 0, 90, 256, 0) : go((t - 4100) % 200, 100, 190, 0, 256);
	if (t >= 6200) {
		int u = t - 6200;
		r += u * u / 700;
		pw += u * u / 700;
		ph += u * u / 700;
		open += u * 2;
	}
	if (t < 300 || t >= 6900)
		return;
	eye_points(open, look, r, pw, ph, glow, out);
	if (t >= 5100 && t < 6400)                      // what it sees
		enlarge(d, w, h, w, 0, w * 8, h * 8, FX_W * 8, FX_H * 8 + go(t, 5100, 5300, 60, 0), 256,
				t < 6200 ? 16 : (6400 - t) * 16 / 200, out);
}

/* A blade of light from (x0, y0) to (x1, y1), in 1/16 LEDs, with its glow. */
FX_RAM
static void blade(int x0, int y0, int x1, int y1, int glow, uint8_t *out)
{
	int dx = x1 - x0, dy = y1 - y0, len = dx * dx + dy * dy;
	if (len < 64)
		return;
	int inv = (1 << 30) / len;
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int px = x * 16 + 8 - x0, py = y * 16 + 8 - y0;
			int along = px * dx + py * dy;
			along = along < 0 ? 0 : along > len ? len : along;
			int k = ((along >> 6) * inv) >> 16;            // Q8
			int ex = px - (dx * k >> 8), ey = py - (dy * k >> 8), q = ex * ex + ey * ey;
			int l = q < 13 * 13 ? 15 : q < 20 * 20 ? glow : q < 32 * 32 ? 1 : 0;
			if (l > out[y * FX_W + x])
				out[y * FX_W + x] = l;
		}
}

/* Two sabers of light: they ignite, clash, lock, and one goes out. The
 * picture is the hilt. */
static void sabers(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	// when, height of the hilt (LEDs), angle of the blade (1/1024 turns, up is positive); odd ones clash
	static const int16_t pose[][3] = { { 1500, 10, 150 }, { 2000, 9, 60 }, { 2300, 5, 170 }, { 2650, 1, -60 },
		{ 2900, 3, -130 }, { 3150, 9, 64 }, { 3300, 7, 120 }, { 3480, 1, -56 }, { 3650, 4, -100 }, { 3850, 9, 60 } };
	enum { N = sizeof(pose) / sizeof(pose[0]), LONG = 27 };
	int hy = 10 * 16, ang = 150, hit = -1, hitx = FX_W * 8, i = 0, back = 0;

	while (i < N - 1 && t >= pose[i + 1][0])
		i++;
	if (t >= pose[0][0] && i < N - 1) {
		int u = go(t, pose[i][0], pose[i + 1][0], 0, 256);
		u = u * u >> 8;                               // a blow gets faster
		hy = (pose[i][1] * 256 + (pose[i + 1][1] - pose[i][1]) * u) >> 4;
		ang = pose[i][2] + ((pose[i + 1][2] - pose[i][2]) * u >> 8);
	} else if (i == N - 1) {
		hy = 9 * 16, ang = 60;
	}
	int last = i & 1 ? i : i - 1;
	if (last > 0)
		hit = t - pose[last][0];
	if (t >= 3850 && t < 5200) {                      // locked: they push each other about
		back = (fx_sin((t - 3850) * 1024 / 900) * 4 * 16 >> 14) + (int)(hash32(t / 35) % 9) - 4;
		ang += (int)(hash32(t / 35 + 5) % 5) - 2;
	}
	if (t >= 5200 && t < 5700)
		ang = go(t, 5200, 5450, 60, 190), hy = 9 * 16;
	if (t >= 5700)
		ang = go(t, 5700, 5820, 190, 20), hy = 9 * 16;
	hitx += back;

	int hum = 3 + (hash32(t / 30) & 1);
	for (int s = 0; s < 2; s++) {
		int a = ang + (s ? 6 : 0), on = s ? go(t, 900, 1150, 0, LONG * 16) : go(t, 300, 550, 0, LONG * 16);
		int x0 = (s ? FX_W * 16 - 5 * 16 : 5 * 16) + back, y0 = hy;
		if (t >= 5820 && s) {                 // struck: it flickers and dies
			on = t < 6200 ? ((hash32(t / 40) & 1) ? go(t, 5820, 6200, LONG * 16, 60) : 0) : 0;
			a = 150;
		}
		if (t >= 5820 && !s)
			a = go(t, 6000, 6250, 20, 150), on = go(t, 6600, 6850, LONG * 16, 0);
		int x1 = x0 + ((s ? -on : on) * (fx_cos(a) >> 4) >> 10), y1 = y0 - (on * (fx_sin(a) >> 4) >> 10);
		if (on > 0)
			blade(x0, y0, x1, y1, hum, out);
		if (t < 6850)
			stamp(d, w, h, w, 0, (x0 >> 4) - w / 2, (y0 >> 4) - h / 2, 0, out);
	}
	int hity = i == 3 || i == 4 || i == 7 || i == 8 ? 7 : 3;
	if (t >= 5820)
		hit = t - 5820, hitx = 30 * 16, hity = 6;
	if (hit >= 0 && hit < 60)
		for (int k = 0; k < FX_W * FX_H; k++)
			if (t >= 5820 && out[k] < 12) // only the last blow lights up everything
				out[k] = 12;
	for (int k = 0; k < 3 && hit >= 0; k++)
		sparks((hitx >> 4) + k - 1, hity, 8, hit, burst_seed + last * 4 + k, out);
	if (t >= 3850 && t < 5200)
		for (int k = 0; k < 6; k++)
			sparks(hitx >> 4, 3, 4, k * 60 + t % 60, t / 60 - k, out);
}

/* A dragon looks in from the left, snorts, and breathes fire. The picture is
 * a strip of two: mouth shut, mouth open. */
static void dragon(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	int fw = w / 2, x0 = t < 6400 ? go(t, 200, 1100, -fw, 0) : go(t, 6400, 6900, 0, -fw - 1), y0 = 0;
	int f0 = 2500, f1 = 5600, burn = t >= f0 && t < f1 + 400;

	if (t >= 1900 && t < f0) // it draws breath
		x0 = go(t, 1900, 2400, 0, -4);
	if (t >= f0 && t < f1)
		x0 = (int)(hash32(t / 45) & 1), y0 = 0;
	if (burn) {
		int from = t < f1 ? 0 : (t - f1) / 9, to = (t - f0) / 11;
		for (int x = 0; x < FX_W; x++) {
			int far = x - 7;
			if (far < from || far > to)
				continue;
			int half = 20 + far * 5 + (far > to - 6 ? 0 : 10), mid = 7 * 16 + 12 - far * 2
					+ (fx_sin(far * 50 - t * 2) * far / 2 >> 14);
			half = half > 100 ? 100 : half;
			for (int y = 0; y < FX_H; y++) {
				int dy = y * 16 + 8 - mid;
				dy = dy < 0 ? -dy : dy;
				int n = fx_sin(far * 62 - t * 3 + y * 120) + fx_sin(far * 101 - t * 4 - y * 170);
				int l = 19 - dy * 19 / half - far / 7 + (n * (2 + far / 6) >> 15);
				if (l > 0)
					plot(out, x, y, l > 15 ? 15 : l < 9 ? l * l / 9 : l);
			}
		}
		for (int k = 0; k < 6; k++)
			if (t < f1)
				sparks(20 + (int)(hash32(t / 65 - k) % 22), 5, 2, k * 65 + t % 65, t / 65 - k, out);
	}
	stamp(d, w, h, fw, t >= 2150 && t < f1 + 200, x0, y0, 0, out);
	for (int s = 0; s < 3; s++) { // smoke from the nose, twice before and once after
		int u = t - (s == 0 ? 1200 : s == 1 ? 1550 : 6000);
		if (u >= 0 && u < 600)
			for (int k = 0; k < 5; k++) {
				int r = 1 + u / 220, cx = fw + u / 45 + k, cy = 4 - u / 200 + (int)(hash32(k + s * 9) % 3) - 1;
				for (int q = 0; q < r; q++)
					plot(out, cx, cy - q, 7 - u / 100);
			}
	}
	if (t > 1300 && t < 1400) // it blinks
		plot(out, 6, 4, 4);
}

/* The picture turned by "a" (1/1024 turns) about its middle, which lies at
 * (cx, cy), in 1/16 LEDs. */
FX_RAM
static void turned(const uint8_t *d, int w, int h, int cx, int cy, int a, uint8_t *out)
{
	int sn = fx_sin(a), cs = fx_cos(a);
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int sum = 0;
			for (int k = 0; k < 4; k++) {
				int dx = x * 16 + 4 + (k & 1) * 8 - cx, dy = y * 16 + 4 + (k >> 1) * 8 - cy;
				int u = ((dx * cs + dy * sn) >> 14) + w * 8, v = ((dy * cs - dx * sn) >> 14) + h * 8;
				if (u >= 0 && v >= 0 && u < w * 16 && v < h * 16)
					sum += pix(d, w, u >> 4, v >> 4);
			}
			if (sum)
				out[y * FX_W + x] = (lev(sum) + 2) >> 2;
		}
}

/* A longship in a storm: it comes in from the right, fights the waves in the
 * middle, and sails on to the left. The picture is the ship. */
static void longship(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	static const int16_t strike[][2] = { { 900, 6 }, { 3300, 40 }, { 4900, 3 } };
	int mid = FX_W * 8, side = (FX_W + w) * 8 + 16, cx, rough = go(t, 1200, 2800, 8, 20);
	if (t >= 5200)
		rough = go(t, 5200, 6800, 20, 8);
	if (t < 2400)      // fast at first, then slower
		cx = mid + (int)((int64_t)side * (2400 - t) * (2400 - t) / (2400 * 2400));
	else if (t < 5600)
		cx = mid;
	else
		cx = mid - (int)((int64_t)side * (t - 5600) * (t - 5600) / (2400 * 2400));

	int bolt = -1, bx = 0;
	for (int k = 0; k < 3; k++)
		if (t >= strike[k][0] && t < strike[k][0] + 380)
			bolt = t - strike[k][0], bx = strike[k][1];
	int lit = bolt >= 0 && bolt < 80;
	fine = 1;
	if (bolt >= 0)
		for (int y = 0, x = bx, l = lit ? 15 : 12 - bolt / 32; y < 9 && l > 0; y++) {
			x += (int)(hash32(burst_seed + bx * 16 + y) % 3) - 1;
			plot(out, x, y, l);
			plot(out, x + 1, y, l);
		}
	int wave = t * 2 / 5; // it heaves, and its bow goes up before the rest does
	turned(d, w, h, cx, 5 * 16 + 2 + (fx_sin(wave) * rough >> 14), fx_cos(wave) * rough * 11 / 10 >> 14, out);
	for (int x = 0; x < FX_W; x++) { // the sea, dim, in front of the hull
		int top = 9 * 16 + 8 + (fx_sin(x * 24 + wave) * rough * 3 / 4 >> 14), row = top >> 4;
		for (int y = row < 0 ? 0 : row; y < FX_H; y++)
			out[y * FX_W + x] = lev(y == row ? (lit ? 10 : 4) : lit ? 3 : 0);
	}
	if (t > 1500 && t < 6500 && (wave & 1023) > 300 && (wave & 1023) < 700) // spray when the bow comes down
		for (int k = 0; k < 4; k++)
			sparks((cx >> 4) - w / 2 + 2, 8, 4, k * 95 + t % 95, t / 95 - k, out);
}

/* ---- a round logo of two gears, one lit with a plus, one dark with a minus.
 * The last 44 columns of the picture's first 44 rows are the whole logo. ---- */
#define LOGO (44)

/* That logo as a flat plate, seen from "pitch" above its level, turned by
 * "yaw" and "far" away (1/256 of a picture point; angles: 1/1024 turns). */
FX_RAM
static void plate_points(const uint8_t *d, int far, int pitch, int yaw, int gain, uint8_t *out)
{
	enum { LENS2 = 88 };                                  // half LEDs: smaller = wider
	int sp = fx_sin(pitch), cp = fx_cos(pitch), sy = fx_sin(yaw), cy = fx_cos(yaw);
	int up = (far * sp) >> 14, off = (far * cp) >> 14;
	for (int y = 0; y < FX_H; y++) {
		int sum[FX_W];
		for (int x = 0; x < FX_W; x++)
			sum[x] = 0;
		for (int j = 0; j < 4; j++) {
			int py = 8 * y + 2 * j + 1 - 4 * FX_H;        // 1/8 LEDs, down
			int den = (LENS2 * sp + py * cp / 4) >> 8, ahead = (LENS2 * cp - py * sp / 4) >> 10;
			if (den < 64)
				continue;
			int sc = (up * ((1 << 26) / den >> 4)) >> 6;
			int f = ((ahead * sc) >> 14) - off, r0 = ((1 - 2 * FX_W) * sc) >> 11, step = sc >> 10;
			int u = (LOGO * 128 << 4) + ((r0 * cy + f * sy) >> 10), du = (step * cy) >> 10;
			int v = (LOGO * 128 << 4) - ((f * cy - r0 * sy) >> 10), dv = (step * sy) >> 10;
			for (int x = 0; x < 2 * FX_W; x++, u += du, v += dv)
				if ((unsigned)u < LOGO << 12 && (unsigned)v < LOGO << 12) {
					int at = (v >> 12) * LOGO + (u >> 12);
					sum[x >> 1] += (at & 1) ? d[at >> 1] >> 4 : d[at >> 1] & 15;
				}
		}
		for (int x = 0; x < FX_W; x++) {
			int l = (lev(sum[x] * gain) + 64) >> 7;
			out[y * FX_W + x] = l > TOP ? TOP : l;
		}
	}
}

/* The whole logo appears with a flash, close; it moves away, tips over, and
 * swings to and fro. t: since it appeared; it goes out before "until". */
static void whole(const uint8_t *d, int w, int h, int t, int until, uint8_t *out)
{
	uint8_t *near = scratch.bytes[0];                      // reading the flash is slow
	_Static_assert(LOGO * LOGO / 2 <= sizeof(scratch), "the logo does not fit");
	if (t < 0 || t >= until || w < LOGO || h < LOGO)
		return;
	static const uint8_t *have;
	static int last;
	int again = !scratch_logo || have != d || t < last;                    // once each time it appears
	have = d, last = t, scratch_logo = 1;
	for (int y = 0; again && y < LOGO; y++)
		for (int x = 0; x < LOGO; x += 2)
			near[(y * LOGO + x) >> 1] = pix(d, w, w - LOGO + x, y) | pix(d, w, w - LOGO + x + 1, y) << 4;
	int e = t < 1300 ? (16384 + fx_cos(t * 512 / 1300)) >> 7 : 0; // 256 .. 0, gently
	int beat = t % 850, gain = 16 + (beat < 250 ? 5 - beat * 5 / 250 : 0);
	if (t > until - 300)
		gain = (until - t) * 16 / 300;
	plate_points(near, 13700 - e * 26, 56 + e * 80 / 256, fx_sin(t / 3) * 45 >> 14, gain, out);
	if (t < 70)
		for (int i = 0; i < FX_W * FX_H; i++)
			if (out[i] < lev(11))
				out[i] = lev(11);
	for (int k = 0; k < 4; k++)
		sparks(16 + k * 4, 5, 7, t, burst_seed + 90 + k, out);
}

/* direction of (x, y) in 1/1024 turns, good to about 1 */
FX_RAM
static int turn_of(int x, int y)
{
	int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, big = ax > ay ? ax : ay;
	if (!big)
		return 0;
	int q = ((ax > ay ? ay : ax) << 8) / big;          // 0..256 = 0..1/8 turn
	int a = (q * (163 * 256 + 45 * (256 - q))) >> 16 >> 1; // 128 at 256, a little bent
	a = a > 128 ? 128 : a;
	if (ay > ax) a = 256 - a;
	if (x < 0) a = 512 - a;
	return (y < 0 ? 1024 - a : a) & 1023;
}

/* Two gears with their middles at cx and at its mirror image, in 1/16 LEDs. */
FX_RAM
static void gear_points(int cx, int rot, int light, uint8_t *out)
{
	enum { ROOT = 151, TIP = 181, TEETH = 10 };
	for (int y = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++) {
			int sum = 0, mid = x * 16 + 8, right = mid > FX_W * 8;
			for (int k = 0; k < 4; k++) {
				int dx = mid - 4 + (k & 1) * 8 - (right ? FX_W * 16 - cx : cx);
				int dy = y * 16 + 4 + (k >> 1) * 8 - FX_H * 8, q = dx * dx + dy * dy;
				int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
				if (q >= TIP * TIP)
					continue;
				if (q >= ROOT * ROOT) {
					int a = turn_of(dx, dy) * TEETH + 230 + (right ? 512 + rot : -rot);
					if ((a & 1023) >= 460)
						continue;
				}
				if (!right) // lit, with a dark plus
					sum += (ax < 24 && ay < 56) || (ay < 24 && ax < 56) ? 0 : light;
				else        // dark, with a lit edge and a lit minus
					sum += ay < 24 && ax < 56 ? 15 : q > (ROOT - 18) * (ROOT - 18) ? 4 : 0;
			}
			out[y * FX_W + x] = (sum + 2) >> 2;
		}
}

/* The gears come in from the sides, mesh, run faster and faster, and melt
 * into the logo. */
static void gears(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { END = 4700 };
	if (t < END) {
		int cx = t < 900 ? go(t, 100, 900, -190, 184) : 184, u = t - 900;
		if (t >= 900 && t < 1020)
			cx += (t / 30) & 1 ? 8 : 0;           // they hit each other
		if (t >= END - 250)
			cx = go(t, END - 250, END, 184, 330);
		int rot = u < 200 ? 0 : (int)((int64_t)(u - 200) * (u - 200) * 5 / 7000) + (u - 200) / 3;
		gear_points(cx, rot, t < END - 900 ? 7 : go(t, END - 900, END, 7, 15), out);
		for (int q = 0; q < 2; q++)
			sparks(21 + q, 5, 8, t - 900, burst_seed + q, out);
		if (t > 2300) // they grind
			for (int k = 0; k < 6; k++)
				sparks(21 + (k & 1), 2 + (int)(hash32(t / 60 - k) % 7), 3, k * 60 + t % 60, t / 60 - k, out);
		return;
	}
	whole(d, w, h, t - END, 9000 - END, out);
}

/* A plus and a minus, and what jumps between them; then they fly together. */
static void poles(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { END = 4700 };
	int lx = 6, rx = FX_W - 7, lp, lm;
	fine = 1;
	if (t >= END) {
		whole(d, w, h, t - END, 9000 - END, out);
		return;
	}
	lp = t < 200 ? 0 : t < 700 ? ((hash32(t / 45) & 3) ? 12 : 2) : 8;
	lm = t < 900 ? 0 : t < 1400 ? ((hash32(t / 45 + 9) & 3) ? 12 : 2) : 8;
	if (t >= END - 300)
		lx = go(t, END - 300, END, 6, 18), rx = FX_W - 1 - lx;
	int arc = (t >= 1900 && t < 2150) || (t >= 2500 && t < 2900) || t >= 3150, gap = rx - lx - 10;
	if (arc) {
		uint32_t s = burst_seed + t / 40;
		lp = lm = 15 - (s & 1);
		for (int q = 0; q < (t >= 3600 ? 3 : t >= 3150 ? 2 : 1) && gap > 2; q++) {
			int x = lx + 5, y = 5 * 16 + 8, n = gap / 3 > 0 ? gap / 3 : 1;
			for (int k = 1; k <= n; k++) {
				int x1 = lx + 5 + gap * k / n, wide = q ? 150 : 90;
				int y1 = k == n ? 5 * 16 + 8 : 5 * 16 + 8 + (int)(hash32(s * 64 + q * 16 + k) % wide) - wide / 2;
				line(out, x * 16 + 8, y, x1 * 16 + 8, y1, q ? 5 : 15);
				x = x1, y = y1;
			}
		}
	} else if (t >= 1400) { // it crackles at the ends
		for (int k = 0; k < 4; k++) {
			sparks(lx + 5, 5, 2, k * 90 + t % 90, t / 90 - k, out);
			sparks(rx - 5, 5, 2, k * 90 + t % 90, t / 90 - k + 500, out);
		}
	}
	for (int a = -4; a <= 4; a++)
		for (int b = -1; b <= 1; b++) {
			plot(out, lx + a, 5 + b, lp);
			plot(out, lx + b, 5 + a, lp);
			plot(out, rx + a, 5 + b, lm);
		}
}

/* Close over the logo from the plus to the minus, then away from it. */
static void closeup(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	enum { END = 5700, FULL = 256 * 26 / 63 };
	int fw = w - LOGO;
	if (t >= END) {
		whole(d, w, h, t - END, 10000 - END, out);
		return;
	}
	// smooth ways: 0..256 with a gentle start and end
	int a = go(t, 1500, 3100, 0, 512), b = go(t, 3900, END, 0, 512);
	a = (16384 - fx_cos(a)) >> 7;
	b = (16384 - fx_cos(b)) >> 7;
	int ax = 262 + ((746 - 262) * a >> 8), ay = 498 + (fx_sin(t / 3) * 14 >> 14);
	int scale = t < 700 ? go(t, 0, 700, 1500, 330) : 330;
	ax += (fw * 8 - ax) * b >> 8;
	ay += (h * 8 - ay) * b >> 8;
	scale = scale * (256 - b) / 256 + FULL * b / 256;
	enlarge(d, w, h, fw, 0, ax, ay, FX_W * 8 - (b >> 5), FX_H * 8, scale, t < 400 ? t * 16 / 400 : 16, out);
}

/* A picture made for the LEDs, one point to each: nothing ever lies between
 * two of them. It is stacked up from falling blocks, then light steps through
 * it, and in the end its rows slide out to both sides. */
static void blocks(const uint8_t *d, int w, int h, int t, uint8_t *out)
{
	int ox = (FX_W - w) / 2, oy = (FX_H - h) / 2, there = 2700, leave = 7100;
	for (int y = 0; y < h; y++) {
		int slide = t < leave ? 0 : (t - leave - (y % 3) * 60) / 12;
		slide = slide < 0 ? 0 : (y & 1) ? slide : -slide;
		for (int x = 0; x < w; x++) {
			int l = pix(d, w, x, y);
			if (!l)
				continue;
			int py = y;
			if (t < there) { // the lowest row first, the columns in no order
				int u = t - 150 - (h - 1 - y) * 150 - (int)(hash32(x * 7 + 3) % 500);
				if (u < 0)
					continue;
				py = u / 28 - 2;          // one LED every 28 ms
				if (py >= y)
					py = y;
				else
					l = 15;           // bright while it falls
				if (py < 0)
					continue;
			} else if (t < there + 60) {
				l = 15;
			} else if (t < leave) {
				int u = (t - there - 300) % 1100, at = u / 22;
				// a bar of light, 3 wide, steps from the plus to the minus
				if (t > there + 300 && l < 15 && x >= at - 3 && x < at)
					l = 15;
			}
			plot(out, ox + x + slide, oy + py, l);
		}
	}
}

#include "fx_scenes.h"

/* A cat walks by in the snow. A flake lands on its nose, and it has to sneeze.
 * The picture: 12 frames, 8 of the walk, looking, eyes shut, looking up, sneezing. 12 s */
static void stroll(const uint8_t *d, int w, int h, uint32_t t, uint8_t *out)
{
	enum { STOP = 4000, FALL = 4900, NOSE = 6500, SNEEZE = 7500, ON = 8600, END = 12000 };
	static const int8_t firs[][2] = { { 3, 3 }, { 10, 5 }, { 29, 4 }, { 37, 2 }, { 42, 5 } }; // column, top row
	int fw = w / 12, stand = FX_W - 6, ms = t, f, x0;
	int gone = ms < STOP ? ms * stand / STOP : ms < ON ? stand : stand + (ms - ON) * (FX_W + 2 - stand + fw) / (END - 700 - ON);

	x0 = FX_W - gone;
	f = gone & 7;
	if (ms >= STOP && ms < ON) {
		f = 8;
		if ((ms > 4500 && ms < 4640) || (ms > 8150 && ms < 8290))
			f = 9;
		else if (ms > FALL + 200 && ms < NOSE)
			f = 10;
		else if (ms >= NOSE && ms < SNEEZE)
			f = ms < NOSE + 450 ? 8 : (ms / 110) & 1 ? 9 : 10;  // it tickles
		else if (ms >= SNEEZE && ms < SNEEZE + 380)
			f = 11;
	}
	for (int k = 0; k < 5; k++)                           // firs, far away
		for (int y = firs[k][1]; y < FX_H; y++) {
			int wide = (y - firs[k][1]) * 2 / 3 - ((y - firs[k][1]) % 3 == 2);
			for (int x = firs[k][0] - wide; x <= firs[k][0] + wide; x++)
				plot(out, x, y, 1);
		}
	snow(0, 9, 2, t, out);
	for (int x = 0; x < FX_W; x++) {                      // the ground, and the prints of its paws
		int print = x > x0 + 25 && (x & 3) == 1;
		out[(FX_H - 1) * FX_W + x] = print ? 0 : 4;
	}
	for (int pass = 0; pass < 2; pass++)                  // a dark rim keeps the cat apart from what is behind
		for (int y = 0; y < h; y++)
			for (int x = 0; x < fw; x++) {
				int l = pix(d, w, f * fw + x, y);
				if (!l)
					continue;
				if (pass)
					box(x0 + x, y, 1, 1, l, out);
				else
					box(x0 + x - 1, y - 1, 3, y < FX_H - 1 ? 3 : 1, 0, out);
			}
	if (ms > FALL && ms < SNEEZE) {                       // the flake that finds the nose
		int u = ms < NOSE ? ms - FALL : NOSE - FALL;
		int x = (x0 + 5) * 16 + 16 + (fx_sin(u * 2 / 3) * (NOSE - FALL - u) / 25 >> 14), y = -16 + u * 112 / (NOSE - FALL);
		dot(out, x - 16, y, 9), dot(out, x + 16, y, 9), dot(out, x, y - 16, 9), dot(out, x, y + 16, 9);
		dot(out, x, y, 15);
	}
	for (int k = 0; k < 4; k++)
		sparks(x0 + 4 + k, 7, 7, ms - SNEEZE, burst_seed + k, out);
	snow(1, 7, 2, t, out);
	snow(2, 3, 2, t, out);
}

/* Like a bad signal on a picture tube: for a moment some rows jump
 * sideways, a pair tears, one goes weak or turns to noise, the picture
 * slips a line. Short bursts, clean picture in between. */
static void glitch(int strength, uint32_t now, uint8_t *out)
{
	if (now >= g_until) {
		if (g_burst_left) {
			g_burst_left--;
			g_active = 1;
			g_until = now + 50 + rnd_next() % 50;
			memset(g_shift, 0, sizeof(g_shift));
			memset(g_dim, 0, sizeof(g_dim));
			int k = 1 + rnd_next() % strength;
			for (int b = 0; b < k; b++) {
				int top = rnd_next() % FX_H;
				int dx = 2 + rnd_next() % (2 + 2 * k);
				if (rnd_next() & 1)
					dx = -dx;
				g_shift[top] = dx;
				if (top + 1 < FX_H && (rnd_next() & 1))
					g_shift[top + 1] = dx;
			}
			for (int y = 0; y < FX_H; y++) {
				if ((int)(rnd_next() % 100) < 4 * k)
					g_shift[y] += (int)(rnd_next() & 2) - 1;
				if ((int)(rnd_next() % 100) < 5 * k)
					g_dim[y] = 1 + (rnd_next() & 1);
			}
			g_noise = k >= 2 ? (int)(rnd_next() % FX_H) : -1;
			g_roll = (k == 3 && (rnd_next() & 1)) ? (int)(rnd_next() & 2) - 1 : 0;
		} else if (g_active) { // clean again for a while
			g_active = 0;
			g_until = now + 120 + rnd_next() % 280;
		} else {
			g_burst_left = 2 + rnd_next() % 3;
		}
	}
	if (!g_active)
		return;

	/* in place, to save RAM: rows are done in the order in which each one's
	 * source row is still untouched; the row that wraps around is kept */
	static uint8_t row[FX_W], wrap[FX_W];
	int up = g_roll >= 0; // source is the same row or the one below: go downwards
	memcpy(wrap, out + (up ? 0 : FX_H - 1) * FX_W, FX_W);
	for (int k = 0; k < FX_H; k++) {
		int y = up ? k : FX_H - 1 - k;
		int sy = y + g_roll;
		const uint8_t *s = (sy < 0 || sy >= FX_H) ? wrap : out + sy * FX_W;
		for (int x = 0; x < FX_W; x++) {
			int sx = x - g_shift[y];
			int v = (sx >= 0 && sx < FX_W) ? s[sx] : 0;
			if (y == g_noise) {
				uint32_t r = rnd_next() % 5;
				v = lev(r < 2 ? 0 : r == 2 ? 3 : r == 3 ? 8 : 15);
			}
			row[x] = v >> g_dim[y];
		}
		memcpy(out + y * FX_W, row, FX_W);
	}
}

/* K_HINGE and K_SINE: apart from fx_frame(), as they need much of the stack */
static __attribute__((noinline)) void swing_step(const uint8_t *st, const uint8_t *d, int w, int h, uint32_t t, uint32_t dur, uint8_t *out)
{
	if (st[0] == K_HINGE) {
		/* the picture swings like a door about the upright line through
		 * its middle: first its left side comes towards the viewer,
		 * then its right side, st[14] times; what is nearer is larger
		 * and brighter */
		int16_t us[2 * FX_W], ks[2 * FX_W];
		uint8_t sh[FX_W];
		int amax = st[12] ? st[12] : 142, dq = (st[13] ? st[13] : 60) * 4; // viewer's distance, quarter LEDs
		int zq = st[16] ? st[16] : 48, gain = st[18] ? st[18] : 16;
		int th = (amax * fx_sin((int)((t * 1024 * (st[14] ? st[14] : 2)) / dur))) >> 14;
		int sn = fx_sin(th), cs = fx_cos(th);
		if (st[17]) { // lying down: first the top comes towards the viewer, then the bottom
			for (int sy = 0; sy < 2 * FX_H; sy++) {
				int ys = 2 * sy + 1 - 2 * FX_H;
				int den = (dq * cs - ys * sn) >> 6;
				us[sy] = -1;
				ks[sy] = 0;
				int k = 256;
				if (den > 0) {
					int v = (ys * dq * 256) / den;
					k = ((dq + ((v * sn) >> 14)) * 256) / dq;
					int pv = h * 8 + (v * 256) / zq;
					if (v > -2000 && v < 2000 && pv >= 0 && pv < 32000 && k > 0 && k < 2048) {
						us[sy] = pv;
						ks[sy] = (k * 64) / zq;
					}
				}
				if (sy & 1) {
					int l = 13 - (((k - 256) * 24) >> 8);
					l = l < 3 ? 3 : l > 16 ? 16 : l;
					sh[sy >> 1] = (l * gain) >> 4;
				}
			}
			hinge_rows(d, w, h, us, ks, sh, out);
		} else {
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			int xs = 2 * sx + 1 - 2 * FX_W; // quarter LEDs from the middle
			int den = (dq * cs - xs * sn) >> 6; // Q8
			us[sx] = -1;
			ks[sx] = 0;
			int k = 256;
			if (den > 0) {
				int u = (xs * dq * 256) / den; // on the door, quarter LEDs
				k = ((dq + ((u * sn) >> 14)) * 256) / dq; // 256 at the hinge, less when nearer
				int pu = w * 8 + (u * 256) / zq;
				if (u > -2000 && u < 2000 && pu >= 0 && pu < 32000 && k > 0) {
					us[sx] = pu;
					ks[sx] = (k * 64) / zq;
				}
			}
			if (sx & 1) {
				int l = 13 - (((k - 256) * 24) >> 8);
				l = l < 3 ? 3 : l > 16 ? 16 : l;
				sh[sx >> 1] = (l * gain) >> 4;
			}
		}
		hinge_points(d, w, h, us, ks, 0, sh, out);
		}
	}
	if (st[0] == K_SINE) {
		/* the picture (a line of text) runs through from right to left
		 * during the step, riding on a wave that runs along the display */
		int16_t us[2 * FX_W], ks[2 * FX_W], vs[2 * FX_W];
		uint8_t sh[FX_W];
		int zq = st[16] ? st[16] : 45, gain = st[18] ? st[18] : 16;
		int amp = st[12], wl = st[13] ? st[13] : 22, sp = st[14] ? st[14] : 8;
		// way to go, 1/16 LED: the display's width and the picture's
		int32_t p = (int32_t)(((uint64_t)t * (FX_W * 16 + (w * 16 * zq >> 6) + 16)) / dur);
		int astep = (1024 << 8) / (wl * 4), a0 = (int)(t * sp >> 3);
		for (int sx = 0; sx < 2 * FX_W; sx++) {
			// 1/16 LED from the picture's left edge, then 1/16 pixel
			int32_t u = ((2 * sx + 1) * 4 - (FX_W * 16 - p)) * 64 / zq;
			us[sx] = u < 0 || u > 32000 ? -1 : u;
			ks[sx] = 16384 / zq;
			int off = (amp * fx_sin(a0 + (((2 * sx + 1) * astep) >> 8))) >> 14; // 1/16 LED upwards
			vs[sx] = h * 128 + off * 1024 / zq;
			sh[sx >> 1] = gain;
		}
		hinge_points(d, w, h, us, ks, vs, sh, out);
	}
}

void fx_frame(uint32_t now, uint8_t *out)
{
	memset(out, 0, FX_W * FX_H);
	if (!sc)
		return;
	if (!started) {
		started = 1;
		cur = 0;
		t0 = now;
		burst_seed = rnd_next();
		g_until = 0;
		g_active = 0;
		g_burst_left = 0;
	}
	const uint8_t *st;
	uint32_t dur;
	for (;;) { // the step that "now" falls in
		st = sc + 4 + nimg * 4 + cur * STEP_SIZE;
		dur = st[2] | (st[3] << 8);
		if (now - t0 < dur)
			break;
		t0 += dur;
		if (++cur >= nsteps)
			cur = 0;
		burst_seed = rnd_next();
		g_until = 0;
		g_active = 0;
		g_burst_left = 0;
	}
	uint32_t t = now - t0;
	int w, h;
	const uint8_t *d = img(st[1], &w, &h);

	fine = 0;
	if (st[0] == K_BURST) {
		burst(d, w, h, t, dur, out);
	} else if (st[0] == K_VIEW) {
		int u = (int)((t << 12) / dur); // 0..4095
		int ls = rd16(st + 4) + (((rd16(st + 6) - rd16(st + 4)) * u) >> 12);
		int ang = rd16(st + 8) + (((rd16(st + 10) - rd16(st + 8)) * u) >> 12);
		int px = 0, py = 0;
		if (st[14]) {
			int lap = (u * st[14]) >> 2; // 1/1024 turns along the figure 8
			px = -((st[12] * fx_cos(lap)) >> 14);
			py = (st[13] * fx_sin(2 * lap)) >> 14;
			ang += (st[16] * 4 * fx_cos(2 * lap)) >> 14;
		}
		if (st[15] & F_PAN) {
			/* from (st[12], st[13]) half pixels off the picture's middle
			 * (signed) to the middle, in step with the width of what is
			 * seen, so the starting point stays in sight while zooming out */
			int32_t e0 = fx_exp2(-rd16(st + 4)) >> 4, e1 = fx_exp2(-rd16(st + 6)) >> 4;
			int32_t num = e1 - (int32_t)(fx_exp2(-ls) >> 4), den = e1 - e0;
			while (den >= (1 << 18) || den <= -(1 << 18))
				den >>= 1, num >>= 1;
			int f = den ? (num << 12) / den : 0; // 4096 at the start, 0 at the end
			f = f < 0 ? 0 : f > 4096 ? 4096 : f;
			px = ((int8_t)st[12] * 2 * f) >> 12;
			py = ((int8_t)st[13] * 2 * f) >> 12;
		}
		if (st[15] & F_CROSS) // from st[12] quarter pixels left of the middle to as far right
			px = (st[12] * (2048 - u)) >> 11;
		view(d, w, h, ls, ang, px, py, st[18] ? st[18] : 16, st[15] & F_TILE, 0, out);
		if (st[15] & F_TWIN) // once more, turned (and flying) the other way, on top
			view(d, w, h, ls, -ang, (st[15] & F_CROSS) ? -px : px, py, st[18] ? st[18] : 16, st[15] & F_TILE, 1, out);
		if (st[17])
			glitch(st[17] > 3 ? 3 : st[17], now, out);
	}
	if (st[0] == K_LAND)
		land_points(t * (st[14] ? st[14] : 8) / 16, burst_seed, st[12] ? st[12] : 64,
				st[13] > 15 ? 15 : st[13], out);
	if (st[0] == K_ERUPT) {
		put(d, w, h, w, out);
		erupt(st[12], st[13], st[14] > 60 ? 60 : st[14], t, dur, out);
	}
	if (st[0] == K_SNOW) { // the far flakes fall behind the picture, the near ones in front of it
		int n = st[12] > 40 ? 40 : st[12], wind = (int8_t)st[13];
		snow(0, n, wind, t, out);
		snow(1, n * 2 / 3, wind, t, out);
		put(d, w, h, w, out);
		snow(2, n / 3, wind, t, out);
	}
	if (st[0] == K_SHOW)
		show(st[12], (int8_t)st[13], d, w, h, t, dur, out);
	if (st[0] == K_STORY) {
		if (st[12] == 13)
			stroll(d, w, h, t * 12000 / dur, out);
		else if (st[12] == 0)
			drawn(d, w, h, t * 7000 / dur, out);
		else if (st[12] == 1)
			laser_dot(d, w, h, t * 9000 / dur, out);
		else if (st[12] == 2)
			skull(d, w, h, t * 6000 / dur, out);
		else if (st[12] == 3)
			pulse(d, w, h, t * 6500 / dur, out);
		else if (st[12] == 4)
			cloth(d, w, h, t, dur, out);
		else if (st[12] == 5)
			eye(d, w, h, t * 7000 / dur, out);
		else if (st[12] == 6)
			sabers(d, w, h, t * 7000 / dur, out);
		else if (st[12] == 7)
			dragon(d, w, h, t * 7000 / dur, out);
		else if (st[12] == 8)
			longship(d, w, h, t * 8000 / dur, out);
		else if (st[12] == 9)
			gears(d, w, h, t * 9000 / dur, out);
		else if (st[12] == 10)
			poles(d, w, h, t * 9000 / dur, out);
		else if (st[12] == 11)
			closeup(d, w, h, t * 10000 / dur, out);
		else
			blocks(d, w, h, t * 8000 / dur, out);
	}
	if (st[0] == K_STAGE) {
		stage(st, d, w, h, t, dur, out);
		if (st[17])
			glitch(st[17] > 3 ? 3 : st[17], now, out);
	}
	if (st[0] == K_WALK) {
		if (st[14]) { // snow, far away
			snow(0, st[14] > 40 ? 40 : st[14], (int8_t)st[16], t, out);
			snow(1, (st[14] > 40 ? 40 : st[14]) / 3, (int8_t)st[16], t, out);
		}
		walk(d, w, h, st[12], st[13], st[4] | (st[5] << 8), t, dur, out);
	}
	if (st[0] == K_DRAW) {
		draw_on(d, w, h, st[12] ? st[12] : 128, t, dur, out);
		if (st[17] && t > (dur * st[12]) >> 8)
			glitch(st[17] > 3 ? 3 : st[17], now, out);
	}
	if (st[0] == K_MOIRE) {
		// the two middles run on different loops, st[14] times in this step
		int a = (int)(((uint64_t)t << 10) / dur) * (st[14] ? st[14] : 1);
		int c1x = FX_W + ((30 * fx_cos(a)) >> 14);
		int c1y = FX_H + ((14 * fx_sin(2 * a)) >> 14);
		int c2x = FX_W + ((34 * fx_cos(a + 400)) >> 14);
		int c2y = FX_H + ((12 * fx_sin(3 * a + 150)) >> 14);
		int wd = st[12] ? st[12] : 6;
		moire_points(c1x, c1y, c2x, c2y, 256 / wd, st[13] > 15 ? 15 : st[13], out);
	}
	if (st[0] == K_HINGE || st[0] == K_SINE)
		swing_step(st, d, w, h, t, dur, out);
	if (st[0] == K_WAVE) {
		int cell = st[12] ? st[12] : 8, sp = st[14] ? st[14] : 8;
		wave_points(256 / cell, st[16], (int)(t * sp >> 3), (int)(t * sp >> 9),
				st[13] > 15 ? 15 : st[13], out);
	}
	if (st[0] == K_CUBES) {
		/* two cubes fly at each other, meet in the middle and bounce
		 * back, st[14] times; each turns its own way */
		int h = st[12] ? st[12] : 38, level = st[13] > 15 ? 15 : st[13];
		int n = st[14] ? st[14] : 4, sp = st[16] ? st[16] : 8;
		int c = fx_cos((int)(((uint64_t)t * 512 * n) / dur)); // one half turn per bounce
		if (c < 0)
			c = -c;
		// at the meeting their corners just pass into each other
		int three = st[17] == 3; // a third cube stands in the middle and is hit from both sides
		int near = three ? 2 * h : h, far = FX_W * 8 - 2 * h;
		int cx = near + (((far - near) * c) >> 14);
		int a = (int)(t * sp >> 5); // 1/1024 turns: a quarter turn a second at sp = 8
		if (st[17] == 4) {
			/* four in a row, passing the push on like the balls of a
			 * cradle: the inner two meet in the middle, fly back and
			 * hit the outer two, which fly out (half out of the
			 * display), come back and hit the inner two again. All at
			 * one speed; st[14] rounds. */
			int rin = 3 * h, din = 2 * h, rout = 5 * h, dout = FX_W * 8 - rout;
			if (dout < h)
				dout = h;
			int total = 2 * (din + dout);
			int u = (int)(((uint32_t)t * n * total / dur) % total); // below 2^31: t < 65536, n <= 40, total < 704
			int ci = rin, co = rout;
			if (u < din)
				ci = rin - u;
			else if (u < 2 * din)
				ci = h + u - din;
			else if (u < 2 * din + dout)
				co = rout + u - 2 * din;
			else
				co = rout + total - u;
			cube(out, -co, 500 + a * 5 / 4, 200 - a * 2, a, h, level);
			cube(out, co, 700 - a * 3 / 2, a * 5 / 4, 350 - a, h, level);
			cx = ci;
		}
		cube(out, -cx, a * 3 / 2, a * 2, a / 2, h, level);
		cube(out, cx, 300 - a * 2, 100 - a * 3 / 2, a * 2 / 3, h, level);
		if (three) {
			// it swells for a moment when it is hit
			int hit = c < 4096 ? 4096 - c : 0; // 0..4096
			cube(out, 0, 150 + a, 400 - a * 5 / 4, -a, h + ((h * hit) >> 14), level);
		}
	}
	if (st[0] == K_TUNNEL) {
		int16_t ls[8], lc[8];
		uint32_t thr[TUNNEL_RINGS];
		uint8_t lev[TUNNEL_RINGS + 1];
		int16_t ox[TUNNEL_RINGS], oy[TUNNEL_RINGS];
		int nl = st[12] ? (st[12] > 8 ? 8 : st[12]) : 6;
		int level = st[13] > 15 ? 15 : st[13];
		int sp = st[14] ? st[14] : 8, tw = (int8_t)st[16];
		int rot = (int)((int32_t)t * tw >> 7); // the walls turn
		for (int l = 0; l < nl; l++) {
			ls[l] = fx_sin(rot + l * 512 / nl);
			lc[l] = fx_cos(rot + l * 512 / nl);
		}
		// the far end wanders in a lying figure 8, st[17] times
		int a = (int)(((uint64_t)t << 10) / dur) * (st[17] ? st[17] : 1);
		int fx = 2 * FX_W + ((56 * fx_cos(a)) >> 14), fy = 2 * FX_H + ((12 * fx_sin(2 * a)) >> 14);
		/* each ring is wider than the one inside it by the same factor,
		 * chosen so that the squares are as deep as they are wide:
		 * log2(factor) * 256 = 1160 / nl. They move outwards: flying in. */
		int step = 1160 / nl;
		int full = (st[18] ? st[18] : 16) * 2; // quarter LEDs
		uint32_t ph = t * sp >> 4; // 256 = one ring
		int nr = 0;
		for (; nr < TUNNEL_RINGS; nr++) {
			int lg = (int)(((nr * 256 + (ph & 255)) * step) >> 8); // log2(radius) * 256
			if (lg >= 7 * 256 + 200) // beyond the display from anywhere on it
				break;
			uint32_t r = fx_exp2(lg) >> 16; // quarter LEDs
			thr[nr] = fx_exp2(2 * lg) >> 16;
			// darker the further in: full light only st[18] half LEDs out
			// st[1] = 2: with the square of the distance, so the middle is
			// darker and the light rises faster towards the outside
			// st[1] = 3: with its cube, steeper still
			lev[nr] = (int)r >= full ? level :
					st[1] == 3 ? (int)(r * r * r * level) / (full * full * full) :
					st[1] == 2 ? (int)(r * r * level) / (full * full) : (int)(r * level) / full;
			/* a ring's middle: at the far end while it is small, at the
			 * display's middle once it is 24 LEDs across (lg = 6.5 * 256);
			 * in between along a curve that leaves the far end gently */
			int k = lg >= 1664 ? 256 : (lg * lg) / 10816; // 0..256
			ox[nr] = fx + (((2 * FX_W - fx) * k) >> 8);
			oy[nr] = fy + (((2 * FX_H - fy) * k) >> 8);
		}
		lev[nr] = level;
		tunnel_points(fx, fy, ox, oy, thr, lev, nr, ph >> 8, ls, lc, nl, out);
	}
	if (st[0] == K_PLASMA) {
		int sp = st[14] ? st[14] : 8; // speed, 8 = normal
		int32_t ph[4] = { (int32_t)(t * sp >> 5), -(int32_t)(t * sp * 3 >> 7),
				(int32_t)(t * sp * 5 >> 8), -(int32_t)(t * sp * 7 >> 8) };
		int a = (int)(t * sp >> 6);
		plasma_points(ph, st[12] ? st[12] : 8, FX_W + ((36 * fx_cos(a)) >> 14),
				FX_H + ((16 * fx_sin(a + a / 2)) >> 14), st[13] > 15 ? 15 : st[13], out);
	}
	if (st[19] && (st[15] & F_SCROLL) && (st[0] == K_PLASMA || st[0] == K_MOIRE || st[0] == K_TUNNEL || st[0] == K_WAVE)) {
		/* the top picture runs through from right to left, in steps of
		 * 1/16 LED: after "wait" ms its first column enters on the right,
		 * "tail" ms before the end its last one has left on the left */
		int ow, oh;
		const uint8_t *o = img(st[19] - 1, &ow, &oh);
		uint32_t wait = st[4] | (st[5] << 8), tail = st[6] | (st[7] << 8);
		if (wait + tail < dur && t >= wait && t < dur - tail) {
			// 16ths of an LED between the picture's left edge and the display's
			int32_t pos = (int32_t)(((uint64_t)(t - wait) * (ow + FX_W) * 16) / (dur - wait - tail))
					- FX_W * 16;
			int f = pos & 15, first = pos >> 4; // picture column under display column 0
			int oy = (FX_H - oh) / 2;
			for (int y = 0; y < oh; y++) {
				if (y + oy < 0 || y + oy >= FX_H)
					continue;
				uint8_t *q = out + (y + oy) * FX_W;
				for (int x = 0; x < FX_W; x++) {
					int c = first + x;
					int p0 = (c >= 0 && c < ow) ? pix(o, ow, c, y) : 0;
					int p1 = (c + 1 >= 0 && c + 1 < ow) ? pix(o, ow, c + 1, y) : 0;
					if (!p0 && !p1)
						continue; // nothing of the picture here
					// where the picture is empty the background counts
					q[x] = ((p0 ? p0 : q[x]) * (16 - f) + (p1 ? p1 : q[x]) * f + 8) >> 4;
				}
			}
		}
	} else
	if (st[19] && st[0] != K_DARK) {
		/* a second picture on top, still and in the middle: its lit
		 * pixels replace what is underneath */
		int ow, oh;
		const uint8_t *o = img(st[19] - 1, &ow, &oh);
		int ox = (FX_W - ow) / 2, oy = (FX_H - oh) / 2;
		for (int y = 0; y < oh; y++) {
			if (y + oy < 0 || y + oy >= FX_H)
				continue;
			for (int x = 0; x < ow; x++) {
				int l = pix(o, ow, x, y);
				if (!l || x + ox < 0 || x + ox >= FX_W)
					continue;
				uint8_t *q = out + (y + oy) * FX_W + x + ox;
				/* "through": a lit pixel of the top picture loses part of
				 * its light where the step left the LED dark, so the
				 * pattern underneath runs on across the picture */
				if ((st[15] & F_THROUGH) && l > 1 && !*q)
					l = l > 8 ? l - 6 : 2;
				*q = lev(l);
			}
		}
	}
	int up = st[0] >= K_STAGE && st[0] <= K_SHOW ? st[8] : 0;
	finish(up > 3 ? 3 : up, out);
}
