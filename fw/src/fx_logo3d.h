/* The logo of bendiksens.net as a solid thing: an M of four beams, and its floor,
 * which stands free between the feet. Part of fx.c, after fx_40c3.h. */

/* corners of the front, clockwise from the upper left, 1/16 of the logo's own units; the floor is last */
static const int16_t beam[5][4][2] = {
	{ { -347, 207 }, { -112, -163 }, { -112, -52 }, { -293, 241 } },
	{ { -112, -163 }, { -7, -7 }, { 5, 115 }, { -112, -52 } },
	{ { -7, -7 }, { 93, -243 }, { 101, -115 }, { 5, 115 } },
	{ { 93, -243 }, { 348, 209 }, { 292, 239 }, { 101, -115 } },
	{ { -170, 170 }, { 173, 170 }, { 173, 211 }, { -170, 211 } } };
/* which way the wall after each corner looks, 1/256 */
static const int16_t beam_wall[5][4][2] = {
	{ { -216, -137 }, { 256, -2 }, { 218, 135 }, { -135, 218 } },
	{ { 212, -143 }, { 255, -27 }, { -210, 147 }, { -256, 2 } },
	{ { -236, -100 }, { 255, -17 }, { 236, 99 }, { -255, 27 } },
	{ { 223, -126 }, { 121, 225 }, { -225, 121 }, { -255, 17 } },
	{ { 0, -256 }, { 256, 0 }, { 0, 256 }, { -256, 0 } } };

enum { BEAMS = 5, PARTS = 3, DEEP = 46, CAMERA = 1400, LIFE_SIZE = 86 };

struct lamp { int x, y, z, l; };                       // z grows away from us; l: how strong, 256 = full

struct pose {
	int yaw, pitch, roll, cx, cy, size, gain;
	int loose[BEAMS];                              // 0 = in its place, 256 = far off
	uint8_t glow[BEAMS][PARTS];                    // light of its own
	struct lamp lamp[3];
};

static void mat(int yaw, int pitch, int roll, int *m)      // about the upright line, then tipped, then rolled; 1/1024
{
	int s = fx_sin(yaw) >> 4, c = fx_cos(yaw) >> 4, sp = fx_sin(pitch) >> 4, cp = fx_cos(pitch) >> 4, sr = fx_sin(roll) >> 4, cr = fx_cos(roll) >> 4;
	int a[3] = { c, 0, s }, b[3] = { s * sp >> 10, cp, -(c * sp >> 10) };
	for (int k = 0; k < 3; k++)
		m[k] = (a[k] * cr - b[k] * sr) >> 10, m[3 + k] = (b[k] * cr + a[k] * sr) >> 10;
	m[6] = -(s * cp >> 10), m[7] = sp, m[8] = c * cp >> 10;
}

static void turn3(const int *m, const int *v, int *to)
{
	int x = v[0], y = v[1], z = v[2];
	for (int k = 0; k < 3; k++)
		to[k] = (m[k * 3] * x + m[k * 3 + 1] * y + m[k * 3 + 2] * z) >> 10;
}

/* light on a face that looks along n (1/256) and has its middle at c */
static int face_light(const struct pose *p, const int *n, const int *c)
{
	int d = -(n[0] * 24 + n[1] * 90 + n[2] * 238) >> 8, l;      // from above us, a little to the left
	d = d < 0 ? 0 : d;
	l = 10 + (d * d * 15 >> 12);                           // 1/16 levels
	l = l * p->gain >> 8;
	for (int k = 0; k < 3; k++) {
		if (!p->lamp[k].l)
			continue;
		int x = (p->lamp[k].x - c[0]) >> 3, y = (p->lamp[k].y - c[1]) >> 3, z = (p->lamp[k].z - c[2]) >> 3, q = x * x + y * y + z * z + 1;
		int e = (n[0] * x + n[1] * y + n[2] * z) / (int)(root(q > 65535 ? 65535 : q) + 1);
		if (e > 0)
			l += e * p->lamp[k].l / (q / 8 + 200);
	}
	return l;
}

FX_RAM
static void quad(const int16_t (*c)[2], int l, int ox, int oy, uint8_t *im)
{
	for (int k = 1; k < 3; k++) {
		int ax = c[0][0] + ox, ay = c[0][1] + oy, bx = c[k][0] + ox, by = c[k][1] + oy, dx = c[k + 1][0] + ox, dy = c[k + 1][1] + oy;
		int area = (bx - ax) * (dy - ay) - (by - ay) * (dx - ax);
		if (area)
			tri(ax, ay, bx, by, dx, dy, area > 0 ? 1 : -1, l, im);
	}
}

/* adds one look to the sum; how often an LED was hit goes above its level (halved) in out */
FX_RAM
static void gather(const uint8_t *im, uint8_t *sum, uint8_t *out)
{
	for (const uint8_t *end = im + FX_W * FX_H; im < end; im++, sum++, out++)
		if (*im)
			*sum += *im, *out += 32;
}

/* the mean of the four looks, over what was there, which is dark close by */
FX_RAM
static void settle(uint8_t *im, const uint8_t *sum, uint8_t *out)
{
	for (int y = 0, i = 0; y < FX_H; y++)
		for (int x = 0; x < FX_W; x++, i++) {
			int o = out[i], hit = o >> 5, l = (o & 31) * 2, by = o;
			if (o) {
				by |= (x ? out[i - 1] : 0) | (x < FX_W - 1 ? out[i + 1] : 0) | (y ? out[i - FX_W] : 0) | (y < FX_H - 1 ? out[i + FX_W] : 0);
				o = (sum[i] + (by >> 5 ? l >> 2 : l) * (4 - hit) + 2) >> 2;
			}
			im[i] = o;
		}
	for (int i = 0; i < FX_W * FX_H; i++)
		out[i] = im[i];
}

/* Draws it over what is in out (in 64 levels: set fine), with a dark line around it. Each LED looks in four places. */
static void logo_solid(const struct pose *p, uint8_t *out)
{
	struct { int16_t at[4][2], rank; uint8_t l; } face[BEAMS * (4 + PARTS)];
	uint8_t *im = scratch.bytes[0], *sum = scratch.bytes[1], order[BEAMS * (4 + PARTS)];
	int m[9], n = 0;
	scratch_logo = 0;
	for (int i = 0; i < FX_W * FX_H; i++)
		out[i] >>= 1;                                  // makes room for the count of hits
	mat(p->yaw, p->pitch, p->roll, m);
	for (int b = 0; b < BEAMS; b++) {
		int at[8][3], px[8][2], own[9], loose = p->loose[b], away[3] = { 0, 0, 0 }, mid[3] = { 0, 0, 0 }, far = 0;
		uint32_t q = hash32(b * 7 + 3);
		for (int i = 0; i < 4; i++)
			mid[0] += beam[b][i][0] >> 2, mid[1] += beam[b][i][1] >> 2;
		if (loose) {
			mat(loose * (3 + (q & 3)), loose * (2 + (q >> 2 & 3)), loose * 2, own);
			away[0] = ((int)(q >> 8 & 1023) - 512) * loose >> 7, away[1] = ((int)(q >> 18 & 511) - 256) * loose >> 7;
			away[2] = loose * 4;
		}
		for (int i = 0; i < 8; i++) {
			int v[3] = { beam[b][i & 3][0], beam[b][i & 3][1], i < 4 ? -DEEP : DEEP };
			if (loose) {
				v[0] -= mid[0], v[1] -= mid[1];
				turn3(own, v, v);
				v[0] += mid[0] + away[0], v[1] += mid[1] + away[1], v[2] += away[2];
			}
			turn3(m, v, at[i]);
			int k = p->size * CAMERA / (CAMERA + at[i][2]);
			px[i][0] = p->cx + (at[i][0] * k * 5 >> 10), px[i][1] = p->cy + (at[i][1] * k >> 8);
			far += at[i][2];
		}
		for (int f = 0; f < 6; f++) {                          // four walls, front and back
			int v[3] = { 0, 0, 0 }, c[3], i0 = f < 4 ? f : f == 4 ? 0 : 4;
			if (!loose && b < 4 && ((f == 1 && b < 3) || (f == 3 && b > 0)))
				continue;                              // where two beams meet
			if (f < 4)
				v[0] = beam_wall[b][f][0], v[1] = beam_wall[b][f][1];
			else
				v[2] = f == 4 ? -256 : 256;
			if (loose)
				turn3(own, v, v);
			turn3(m, v, v);
			int four[4] = { i0, f < 4 ? (f + 1) & 3 : i0 + 1, f < 4 ? ((f + 1) & 3) + 4 : i0 + 2, f < 4 ? f + 4 : i0 + 3 };
			for (int k = 0; k < 3; k++)
				c[k] = (at[four[0]][k] + at[four[1]][k] + at[four[2]][k] + at[four[3]][k]) >> 2;
			if (v[0] * c[0] + v[1] * c[1] + v[2] * (c[2] + CAMERA) >= 0)
				continue;                              // it looks away
			int l = face_light(p, v, c), even = p->glow[b][0] == p->glow[b][1] && p->glow[b][1] == p->glow[b][2], parts = f < 4 || even ? 1 : PARTS;
			if (f < 4)
				l = l * 7 >> 4;                        // the sides are of a darker stuff: that sets the front off
			for (int k = 0; k < parts; k++, n++) {
				for (int j = 0; j < 2; j++) {
					int a = px[four[0]][j], e = px[four[1]][j], g = px[four[2]][j], h = px[four[3]][j];
					face[n].at[0][j] = a + (e - a) * k / parts, face[n].at[1][j] = a + (e - a) * (k + 1) / parts;
					face[n].at[2][j] = h + (g - h) * (k + 1) / parts, face[n].at[3][j] = h + (g - h) * k / parts;
				}
				int all = l + (f < 4 ? (p->glow[b][0] + p->glow[b][1] + p->glow[b][2]) : p->glow[b][k] * 16);
				if (b == 4 && f > 3)
					all += 24 * p->gain >> 8;      // the floor is white, the M is green
				face[n].l = all > 240 ? 63 : all < 16 ? 4 : all * 67 >> 8;
				// fronts hide all that is in its place; what is loose goes by its distance
				face[n].rank = (far >> 3) - (loose || f < 4 ? 0 : 16000);
			}
		}
	}
	for (int i = 0; i < n; i++) {
		int j = i;
		for (; j > 0 && face[order[j - 1]].rank < face[i].rank; j--)
			order[j] = order[j - 1];
		order[j] = i;
	}
	memset(sum, 0, FX_W * FX_H);
	for (int s = 0; s < 4; s++) {
		static const int8_t off[4][2] = { { -2, -6 }, { 6, -2 }, { 2, 6 }, { -6, 2 } };
		memset(im, 0, FX_W * FX_H);
		for (int i = 0; i < n; i++)
			quad((const int16_t (*)[2])face[order[i]].at, face[order[i]].l, off[s][0], off[s][1], im);
		gather(im, sum, out);
	}
	settle(im, sum, out);
}

/* a light that goes along the M and then the floor; at: 0 to 15 is on the way */
static void gleam(struct pose *p, int at, int l)
{
	for (int k = 0; k < BEAMS * PARTS; k++) {
		int d = k * 16 + 8 - at;
		d = d < 0 ? -d : d;
		int g = l - d * l / 28;
		if (g > p->glow[k / PARTS][k % PARTS])
			p->glow[k / PARTS][k % PARTS] = g;
	}
}

/* It turns, under the northern lights (sky) or in the dark, and comes close. 11 s */
static void l_turn(int t, int sky, uint8_t *out)
{
	struct pose p = { 0 };
	fine = 1;
	int in = ease(t, 0, 2400), near = ease(t, 4600, 5700) - ease(t, 7300, 8300), spin = ease(t, 8300, 10000);
	if (sky)
		stars(12, 811, t, out), curtains(t, t < 1500 ? t * 256 / 1500 : t > 10300 ? (11000 - t) * 256 / 700 : 256, 0, out);
	for (int i = 0; i < FX_W * FX_H; i++)
		out[i] = out[i] >> 1;
	p.yaw = (256 - in) * 6 + (fx_sin((t - 2400) / 5) * 105 >> 14) + spin * 4;
	p.pitch = 12 + (fx_sin(t / 7) * 40 >> 14), p.roll = near * 20 >> 8;
	p.size = 3 + ((LIFE_SIZE - 3) * in >> 8) + (near * 150 >> 8);
	p.cx = 352 + (near * (int)(fx_sin((t - 6500) / 5) * 330 >> 14) >> 8), p.cy = 88 + (near * 20 >> 8);
	p.gain = t > 10400 ? go(t, 10400, 11000, 256, 0) : 256;
	if (t > 2600 && t < 4000)
		gleam(&p, (t - 2600) / 5 - 20, 9);
	if (t > 5600 && t < 7400)
		gleam(&p, (t - 5600) / 6 - 20, 9);
	if (p.gain > 8)
		logo_solid(&p, out);
}

/* Four beams tumble in and become the M; the floor comes last. 10 s */
static void l_build(int t, uint8_t *out)
{
	struct pose p = { 0 };
	fine = 1;
	enum { FLOOR = 3700, OFF = 8900 };
	static const uint8_t foot[5][2] = { { 13, 9 }, { 19, 4 }, { 23, 6 }, { 28, 2 }, { 22, 9 } };
	int quake = 0;
	stars(16, 77, t, out);
	p.yaw = (fx_sin(t / 7) * 105 >> 14) + 4 * ease(t, 6200, 7900), p.pitch = 20 + (fx_sin(t / 5) * 35 >> 14);
	p.size = LIFE_SIZE, p.gain = 256;
	for (int b = 0; b < BEAMS; b++) {
		int at = b < 4 ? 900 + b * 750 : FLOOR + 500, u = t - at;       // when it is home
		p.loose[b] = u >= 0 ? 0 : go(t, at - 1100, at, 256, 0);
		if (t > OFF)
			p.loose[b] = (t - OFF) * (t - OFF) / 4000;
		if (u >= 0 && u < 420) {
			for (int k = 0; k < PARTS; k++)
				p.glow[b][k] = 12 - u * 12 / 420;
			quake = u < 160 ? (160 - u) / 7 : 0;
		}
	}
	p.cx = 352 + (quake * (t / 30 & 1 ? 1 : -1) >> 1), p.cy = 90 + quake;
	int r = (t - FLOOR - 500) * 2 / 3;                       // the floor lands
	for (int k = 0; k < 2; k++, r -= 130)
		if (r > 0 && r < 520)
			for (int a = 0; a < 1024; a += 16)
				dot(out, 352 + (r * fx_cos(a) >> 14), 130 + (r * fx_sin(a) / 3 >> 14), 12 - r / 44);
	if (t > 5000 && t < 6300)
		gleam(&p, (t - 5000) / 5 - 10, 9);
	if (t < OFF + 1000)
		logo_solid(&p, out);
	for (int b = 0; b < BEAMS; b++)
		for (int k = 0; k < 3; k++)
			sparks(foot[b][0] + k, foot[b][1], 6, t - (b < 4 ? 900 + b * 750 : FLOOR + 500), burst_seed + b * 3 + k, out);
	fade_all(t, 9600, 10000, out);
}

/* Lightning strikes the high peak, and the logo glows from there. 10 s */
static void l_storm(int t, uint8_t *out)
{
	static const uint16_t hit[3] = { 1500, 4300, 7000 };
	enum { BIG = 78 };
	struct pose p = { 0 };
	fine = 1;
	int age = 9999, which = 0;
	for (int k = 0; k < 3; k++)
		if (t >= hit[k])
			age = t - hit[k], which = k;
	for (int k = 0; k < 20; k++) {                           // rain, driven by the wind
		uint32_t q = hash32(k + 9);
		int fall = (t * (3 + k % 3) / 9 + (q & 255)) % 256, x = (int)(q >> 8 & 1023) - fall / 2;
		line(out, x, fall - 40, x - 14, fall - 10, 2 + k % 3);
	}
	p.yaw = (fx_sin(t / 9 + 100) * 105 >> 14), p.pitch = 10 + (fx_sin(t / 6) * 35 >> 14);
	p.size = BIG, p.cx = 352, p.cy = 97, p.gain = t < 600 ? t * 120 / 600 : 120;
	int m[9], tip[3] = { 6 * 16, -14 * 16, 0 };
	mat(p.yaw, p.pitch, 0, m), turn3(m, tip, tip);
	int px = 352 + (tip[0] * BIG * 5 >> 10), py = 97 + (tip[1] * BIG >> 8);
	if (age < 2400) {
		p.gain += age < 500 ? 136 - age * 136 / 500 : 0;
		for (int k = 0; k < BEAMS * PARTS; k++) {              // from the peak outwards, the floor last
			int d = k < 12 ? (k < 9 ? 8 - k : k - 9) * 110 : 900 + (k - 12) * 90, u = age - d;
			if (u > 0)
				p.glow[k / PARTS][k % PARTS] = u < 1300 ? 14 - u * 14 / 1300 : 0;
		}
		p.lamp[0] = (struct lamp){ tip[0], tip[1] - 160, tip[2] - 200, age < 260 ? 2600 - age * 10 : 0 };
	}
	logo_solid(&p, out);
	if (age < 260 && (age < 110 || age > 160)) {
		uint32_t s = burst_seed + which * 40 + t / 55;
		int from = which == 1 ? 37 : 19 + which * 2;
		bolt(from, 0, px >> 4, py >> 4, 16, 15, s, out);
		disc(px, py, 20, 15, out);
	}
	for (int k = 0; k < 6; k++)
		sparks(px >> 4, (py >> 4) + 1, 7, age - k * 25, burst_seed + which * 9 + k, out);
	fade_all(t, 9500, 10000, out);
}

/* Three comets round it, behind and in front, and it stands in their light. 11 s */
static void l_orbit(int t, uint8_t *out)
{
	enum { TAIL = 15 };
	struct pose p = { 0 };
	fine = 1;
	stars(14, 402, t, out);
	p.yaw = fx_sin(t / 10) * 100 >> 14, p.pitch = 12 + (fx_sin(t / 8 + 200) * 35 >> 14);
	p.size = LIFE_SIZE, p.cx = 352, p.cy = 90, p.gain = 105 + (ease(t, 8200, 9000) * 151 >> 8);
	int in = t < 1500 ? go(t, 0, 1500, 900, 0) : t > 8200 ? (t - 8200) * (t - 8200) / 700 : 0;     // they come, and go
	for (int pass = 0; pass < 2; pass++) {
		for (int c = 0; c < 3; c++)
			for (int k = TAIL; k >= 0; k--) {
				int u = t - k * 16, a = u * (c == 1 ? -5 : 4 + c / 2) / 14 + c * 341, r = 470 + c * 40 + in;
				int x = r * fx_cos(a) >> 14, z = r * fx_sin(a) >> 14, tilt = fx_sin(c * 330 + u / 20) * 160 >> 14;
				int y = (x * tilt >> 8) + (c == 0 ? 60 : -30), l = 15 - k * 14 / TAIL;
				if (!pass && !k && in < 700)
					p.lamp[c] = (struct lamp){ x, y, z, 260 };
				if ((z < 0) != pass || in > 1500 || z < -900)
					continue;                      // behind first, then in front; and none that comes past us
				int n = LIFE_SIZE * CAMERA / (CAMERA + z), px = 352 + (x * n * 5 >> 10), py = 90 + (y * n >> 8);
				l = z > 0 ? l * 2 / 3 : l;
				if (k)
					dot(out, px, py, l);
				else
					disc(px, py, z < 0 ? 22 : 13, 15, out);
			}
		if (!pass) {
			if (t > 9000 && t < 10300)
				gleam(&p, (t - 9000) / 5 - 10, 9);
			logo_solid(&p, out);
		}
	}
	fade_all(t, 10500, 11000, out);
}
