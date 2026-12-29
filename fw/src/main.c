#include "CH58x_common.h"
#include "CH58x_sys.h"
#include "sched.h"

#include "leddrv.h"
#include "button.h"
#include "bmlist.h"
#include "resource.h"
#include "animation.h"
#include "font.h"
#include "font3x5.h"
#if HW_KEY_COUNT == 4
#include "auxbtn.h"
#endif

#include "power.h"
#include "data.h"
#include "config.h"
#include "debug.h"

#include "usb/usb.h"
#include "legacyctrl.h"
#include "fx.h"
#include "charge.h"
#include "greycal.h"

#define NEXT_STATE(v, min, max) \
				(v)++; \
				if ((v) >= (max)) \
					(v) = (min)

enum MODES {
	MENU = 0,
    NORMAL,
    DOWNLOAD,
    CLOCK,
	GAME,
	POWER_OFF,
    MODES_COUNT,
};

#define ANI_BASE_SPEED_T      (200000) // uS
#define ANI_MARQUE_SPEED_T    (100000) // uS
#define ANI_FLASH_SPEED_T     (500000) // uS
#define SCAN_BOOTLD_BTN_SPEED_T         (200000) // uS
#define ANI_SPEED_STRATEGY(speed_level) \
				(ANI_BASE_SPEED_T - ((speed_level) \
				* ANI_BASE_SPEED_T / 8))

#define ANI_NEXT_STEP       (1 << 0)
#define ANI_MARQUE          (1 << 1)
#define ANI_FLASH           (1 << 2)
#define SCAN_BOOTLD_BTN     (1 << 3)
#define BLE_NEXT_STEP       (1 << 4)
#define CLOCK_TICK          (1 << 5)
#define STOPWATCH_TICK  	(1 << 6)
#define BLE_OFF_DONE 		(1 << 7)
#define GREY_NEXT           (1 << 8) // next picture of the stored grey animation
#define CHARGE_TICK         (1 << 9) // look at the charger and the USB plug
#define CHARGE_LOOK         (1 << 10) // second half of that look

/* Stored grey animation, in the data flash between the legacy pictures
 * (offset 0, at most 8192 + 64 bytes) and the settings (near the end):
 *   8 bytes: "xgr1", number of pictures (16 bit, low byte first), 2 x zero
 *   then per picture GREY_PIC_SIZE bytes: time on display in units of 20 ms
 *   (1 .. 255), then 242 bytes of levels packed as in stream_grey(). */
#define GREY_STORE_OFFS     (0x2400)
#define GREY_STORE_END      (0x7000) // the update bookkeeping of the two-slot layout sits at 0x7000
#define GREY_PIC_SIZE       (1 + LED_COLS * LED_ROWS / 2)
#define GREY_PIC_MAX        ((GREY_STORE_END - GREY_STORE_OFFS - 8) / GREY_PIC_SIZE)
/* The big store: the upper half of the code flash, which the firmware
 * (about 190 KiB, from address 0) does not reach. tools/build-fw.sh refuses
 * an image that grows into it. Same layout as in the data flash. */
#define GREY_ROM_BLOCK      (4096)
/* A new firmware image waits here, behind the scene, until it has been
 * checked; then fw_apply() copies it over the running one. (Until
 * 2026-12-29 this was a store for 943 grey pictures.) */
#define UPD_OFFS            (0x38000)
#define UPD_END             (0x70000)
/* Below it, the scene for the effects engine (fx.c): "xfx1", length (16 bit),
 * two zero bytes, then the scene. tools/build-fw.sh keeps the firmware below. */
#define FX_OFFS             (0x34000)
#define FX_END              (0x38000)
#define FX_FRAME_TICKS      (40) // 25 ms: 40 pictures a second



static tmosTaskID common_taskid = INVALID_TASK_ID ;

volatile uint16_t fb[LED_COLS] = {0};

/* Grey picture, three buffers: levels 0 .. 63 row by row. The display shows
 * grey_fb[grey_front] while grey_on is set; the other one is filled by
 * stream_grey() and swapped in on commit, so a half-received picture never
 * shows. While grey_on is 0 the display works exactly as before, from fb[]. */
/* The third buffer is for the effects engine only: one on show, one waiting
 * for the display's next sweep, one the engine draws the next picture into, directly. */
volatile uint8_t grey_fb[3][LED_ROWS * LED_COLS];
static uint32_t grey_pin[GREY_PINS][2], grey_mask[2]; // LED pins, for the display interrupt
volatile uint8_t grey_front, grey_on;
static uint8_t grey_playing; // the stored animation is running
static uint16_t grey_n, grey_i;
static uint8_t grey_fx;  // what is playing is drawn by the effects engine
static uint8_t fx_ticks;  // time per picture of the scene playing, in system ticks
/* The engine's finished picture waits here (buffer number + 1) until the
 * display starts its next sweep, so no sweep shows half of two pictures. */
volatile uint8_t grey_swap;
/* How fast the engine draws, shown on the display while fx_stats is set
 * (KEY1 switches it): pictures in the last full second, and the longest
 * drawing time of that second in ms. */
static uint8_t fx_stats, fx_fps, fx_ms_max;
volatile int mode, is_play_sequentially = 1;

/* The charging screen (charge.h) is on while the badge is plugged in, unless
 * it was put aside: with KEY2, or by something new that came over USB. */
static uint8_t plugged, charge_full;
static volatile uint8_t charge_aside;
static uint8_t charge_view;    // it is what is on the display now
static int charge_mean;        // battery reading, smoothed, times 16
static int charge_percent;

__HIGH_CODE

static void mode_setup_normal();

#define LED_TICK ((FREQ_SYS / 2000) / 2) // 4 kHz
// same three writes as TMR0_TimerInit(): new period, counting from 0
#define TMR0_RESTART(end) do { \
		R32_TMR0_CNT_END = (end); \
		R8_TMR0_CTRL_MOD = RB_TMR_ALL_CLEAR; \
		R8_TMR0_CTRL_MOD = RB_TMR_COUNT_EN; \
	} while (0)
static void grey_play_step();
static int grey_play_start();
static void back_to_normal();
static void charge_tick();
static void charge_look();

__HIGH_CODE
static void bm_transition()
{
	if (is_play_sequentially) {
		is_play_sequentially = 0;
		bmlist_gohead();
		return;
	}

	bmlist_current()->anim_step = 0;
	bmlist_gonext();
	if (bmlist_current() == bmlist_head()) {
		is_play_sequentially = 1;
		return;
	}
}

void load_bmlist()
{
	data_legacy_t header;
	data_get_header(&header);
	if (memcmp(header.header, "wang", 5))
		return; // There is no bitmap stored in flash

	bm_t *curr_bm = bmlist_current();

	for (int i=0; i<8; i++) {
		bm_t *bm = flash2newbm(i);
		if (bm == NULL)
			continue;
		bmlist_append(bm);
	}
	bmlist_gonext();

	bmlist_drop(curr_bm);
}

static uint16_t common_tasks(tmosTaskID task_id, uint16_t events)
{
	static int marque_step, flash_step;

	if (events & GREY_NEXT) {
		if (grey_playing)
			grey_play_step();
		return events ^ GREY_NEXT;
	}

	if (events & CHARGE_TICK) {
		charge_tick();
		return events ^ CHARGE_TICK;
	}

	if (events & CHARGE_LOOK) {
		charge_look();
		return events ^ CHARGE_LOOK;
	}

	if(events & ANI_NEXT_STEP) {

		static int (*animations[])(bm_t *bm, uint16_t *fb) = {
			ani_scroll_left,
			ani_scroll_right,
			ani_scroll_up,
			ani_scroll_down,
			ani_fixed,
			ani_animation,
			ani_snowflake,
			ani_picture,
			ani_laser
		};

		bm_t *bm = bmlist_current();
		if (animations[LEGACY_GET_ANIMATION(bm->modes)])
			if (animations[LEGACY_GET_ANIMATION(bm->modes)](bm, fb) == 0
				&& is_play_sequentially) {
				bm->anim_step = 0;
				bmlist_gonext();
			}
		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		uint32_t t = ANI_SPEED_STRATEGY(LEGACY_GET_SPEED(bm->modes));
		tmos_start_task(common_taskid, ANI_NEXT_STEP, t / 625);

		return events ^ ANI_NEXT_STEP;
	}

	if (events & ANI_MARQUE) {
		bm_t *bm = bmlist_current();
		marque_step++;
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_MARQUE;
	}

	if (events & SCAN_BOOTLD_BTN) {
		static uint32_t hold;
		hold = isPressed(KEY2) ? hold + 1 : 0;
		/* upstream jumped to address 0 here ("bootloader button"). On this
		 * board that hangs the badge with a dark display until a reset
		 * (seen 2026-12-28), so holding KEY2 no longer does it. */
		(void)hold;

		return events ^ SCAN_BOOTLD_BTN;
	}

	if (events & ANI_FLASH) {
		bm_t *bm = bmlist_current();
		flash_step++;

		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_FLASH;
	}

	if (events & BLE_OFF_DONE) {
		back_to_normal();
		return events ^ BLE_OFF_DONE;
	}

	return 0;
}

static void spawn_tasks()
{
	common_taskid = TMOS_ProcessEventRegister(common_tasks);

	tmos_start_reload_task(common_taskid, ANI_MARQUE, ANI_MARQUE_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, ANI_FLASH, ANI_FLASH_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, SCAN_BOOTLD_BTN,
				SCAN_BOOTLD_BTN_SPEED_T / 625);
	tmos_start_task(common_taskid, ANI_NEXT_STEP, 500000 / 625);
}

static void start_normal_animation()
{
	tmos_start_reload_task(common_taskid, ANI_MARQUE, ANI_MARQUE_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, ANI_FLASH, ANI_FLASH_SPEED_T / 625);
	tmos_start_task(common_taskid, ANI_NEXT_STEP, 500000 / 625);
}

static void resume_from_streaming()
{
	start_normal_animation();
}

static void stop_all_animation()
{
	tmos_stop_task(common_taskid, ANI_NEXT_STEP);
	tmos_stop_task(common_taskid, ANI_MARQUE);
	tmos_stop_task(common_taskid, ANI_FLASH);
	tmos_stop_task(common_taskid, GREY_NEXT);
	grey_playing = 0;
	charge_view = 0;
	grey_fx = 0;
	grey_swap = 0;
	grey_on = 0;
	memset(fb, 0, sizeof(fb));
}

int streaming_enabled;

uint8_t streaming_setting(uint8_t *params, uint16_t len)
{
	if (params[0] == 0x00) { // enter streaming mode
		stop_all_animation();
		streaming_enabled = 1;
	} else if (params[0] == 0x01) { // return to normal mode
		resume_from_streaming();
		streaming_enabled = 0;
	}
	return 0;
}

/* KEY1 pressed: while the effects engine draws, it switches the speed
 * readout on and off and the press is used up (1). */
int grey_key1()
{
	if (!grey_playing || !grey_fx)
		return 0;
	if (!charge_view)
		fx_stats = !fx_stats;
	return 1;
}

/* KEY2 pressed while a grey animation plays: go on to the next thing there
 * is to show, in a circle: scene, stored pictures, messages. Returns 0 only
 * when messages are next; the caller then leaves the grey display. */


/* Leave the grey display (streamed or stored) and show what the current
 * mode normally shows. Called on any button press and on "leave". */
void grey_off()
{
	if (!grey_on && !grey_playing)
		return;
	tmos_stop_task(common_taskid, GREY_NEXT);
	grey_playing = 0;
	grey_on = 0;
	streaming_enabled = 0;
	if (mode == NORMAL)
		start_normal_animation();
}

/* levels packed 4 bits each (high half of a byte first), column by column,
 * top to bottom -> grey_fb[buf] */
static void grey_unpack(int buf, int col, int pairs, const uint8_t *d)
{
	for (int n = 0; n < pairs * 2 * LED_ROWS; n++) {
		int lvl = (n & 1) ? (d[n >> 1] & 0x0f) : (d[n >> 1] >> 4);
		grey_fb[buf][n % LED_ROWS * LED_COLS + col + n / LED_ROWS] = lvl * 21 / 5;
	}
}

/* number of pictures of a complete stored animation, or 0 */


/* KEY2 pressed: while a grey animation plays there is nothing to go on to,
 * and the press is used up (1) so that it does not end the animation. */
int grey_key2()
{
	/* plugged in, it goes from the charging screen to the scene and back */
	if (plugged && grey_playing && mode == NORMAL) {
		charge_aside = !charge_aside;
		tmos_set_event(common_taskid, BLE_OFF_DONE);
		return 1;
	}
	return grey_playing && mode == NORMAL;
}

static int grey_store_count()
{
	uint8_t h[8];

	EEPROM_READ(GREY_STORE_OFFS, h, sizeof(h));
	if (memcmp(h, "xgr1", 4))
		return 0;
	int n = h[4] | (h[5] << 8);
	return (n > 0 && n <= GREY_PIC_MAX) ? n : 0;
}

/* start the stored animation; 0 if there is none */
static int grey_play_start()
{
	const uint8_t *h = (const uint8_t *)FX_OFFS;
	int n = 1;

	int charge = plugged && !charge_aside;
	int fx = charge || (!memcmp(h, "xfx1", 4)
			&& !fx_init(h + 8, MIN(h[4] | (h[5] << 8), FX_END - FX_OFFS - 8)));
	if (!fx)
		n = grey_store_count();
	if (!n)
		return 0;
	stop_all_animation();
	grey_fx = fx; // after stop_all_animation(), which clears it
	charge_view = charge;
	// 16 ticks = 10 ms is the shortest a scene may ask for
	fx_ticks = (fx && !charge && h[10] >= 16) ? h[10] : FX_FRAME_TICKS;
	grey_n = n;
	grey_i = 0;
	grey_playing = 1;
	tmos_set_event(common_taskid, GREY_NEXT);
	return 1;
}

static void grey_play_step()
{
	int back = !grey_front;

	if (grey_fx) {
		static uint32_t sec_start, frames, worst;
		uint32_t now = TMOS_GetSystemClock(); // ticks of 625 us

		/* draw into the buffer that is neither on show nor waiting. The
		 * waiting one is read first: if the display takes it over in
		 * between, both readings name the same buffer and all is well. */
		uint8_t waiting = grey_swap, shown = grey_front;
		back = 0;
		while (back == shown || back + 1 == waiting)
			back++;
		uint8_t *lv = (uint8_t *)grey_fb[back]; // not on show: nobody else reads it
		uint32_t c0 = R32_RTC_CNT_32K;        // 1/32768 s

		static uint32_t temp_at;
		static int temp_mean;                 // of late readings, 1/16 degrees
		if (!charge_view && (!temp_at || now - temp_at >= 800)) { // twice a second
			int c = chip_temp() * 16;
			temp_mean = temp_at ? temp_mean + (c - temp_mean) / 4 : c;
			temp_at = now | 1;
			c = temp_mean - fx_temp * 16;
			if (c > 10 || c < -10)        // so it does not flicker between two
				fx_temp = (temp_mean + (temp_mean < 0 ? -8 : 8)) / 16;
		}

		if (charge_view)
			charge_frame(charge_percent, charge_full, now / 8 * 5, lv);
		else
			fx_frame(now / 8 * 5, lv);

		frames++;
		if (now - sec_start >= 1600) {
			fx_fps = frames > 99 ? 99 : frames;
			fx_ms_max = worst > 3200 ? 99 : (worst * 1000 + 16384) / 32768;
			frames = worst = 0;
			sec_start = now;
		}
		if (fx_stats && !charge_view) { // "FF MM" in the small font, on a dark strip
			char txt[5] = { '0' + fx_fps / 10, '0' + fx_fps % 10, ' ',
					'0' + fx_ms_max / 10, '0' + fx_ms_max % 10 };
			for (int row = 0; row < 7; row++)
				memset(lv + row * FX_W, 0, 21);
			for (int k = 0; k < 5; k++)
				for (int i = 0; i < 4; i++)
					for (int row = 0; row < 5; row++)
						if ((font3x5[txt[k] - ' '][i] >> row) & 1)
							lv[(row + 1) * FX_W + 1 + k * 4 + i] = 63;
		}
		// what one picture costs
		uint32_t took = (R32_RTC_CNT_32K - c0) & 0xffff;
		if (took > worst)
			worst = took;
		if (grey_on) {
			grey_swap = back + 1; // taken over by the display interrupt
		} else {
			grey_swap = 0;
			grey_front = back;
			grey_on = 1;
		}
		/* the next picture is due fx_ticks after this one began, not
		 * after it was finished (measured 2026-12-29: 11 ms of drawing on
		 * top of the 25 ms gave 23 pictures a second) */
		uint32_t used = TMOS_GetSystemClock() - now;
		tmos_start_task(common_taskid, GREY_NEXT,
				used + 2 >= fx_ticks ? 2 : fx_ticks - used);
		return;
	}
	uint8_t pic[GREY_PIC_SIZE];
	EEPROM_READ(GREY_STORE_OFFS + 8 + grey_i * GREY_PIC_SIZE, pic, GREY_PIC_SIZE);
	grey_unpack(back, 0, LED_COLS / 2, pic + 1);
	grey_front = back;
	grey_on = 1;
	if (++grey_i >= grey_n)
		grey_i = 0;
	// 20 ms = 32 system ticks of 625 us
	tmos_start_task(common_taskid, GREY_NEXT, (pic[0] ? pic[0] : 1) * 32);
}

#define GREY_S_BEGIN (0)
#define GREY_S_DATA  (1)
#define GREY_S_END   (2)
#define GREY_S_ERASE (3)
#define GREY_R_BEGIN (4)
#define GREY_R_DATA  (5)
#define GREY_R_END   (6)
#define GREY_R_ERASE (7)
#define FX_R_BEGIN   (8)  // the same four for the effects engine's scene;
#define FX_R_DATA    (9)  // its "end" carries the scene's length
#define FX_R_END     (10)
#define FX_R_ERASE   (11)

/* Copy a checked image from the waiting area over the running firmware and
 * restart. Runs from RAM with every interrupt off, and calls nothing that
 * lives in the flash. If the power fails in here the badge has no firmware
 * and needs the bootloader (KEY2 + short on C3) once more. */
__HIGH_CODE
__attribute__((noinline, noreturn, optimize("no-tree-loop-distribute-patterns",
		"no-delete-null-pointer-checks", "no-isolate-erroneous-paths-dereference")))
static void fw_apply(const volatile uint32_t *src, uint32_t len)
{
	static uint32_t page[64];

	for (uint32_t a = 0; a < len; a += GREY_ROM_BLOCK) {
		uint32_t n = len - a < GREY_ROM_BLOCK ? len - a : GREY_ROM_BLOCK;
		for (int try = 0; try < 4; try++) {
			FLASH_ROM_ERASE(a, GREY_ROM_BLOCK);
			for (uint32_t o = 0; o < n; o += sizeof(page)) {
				for (uint32_t i = 0; i < 64; i++)
					page[i] = src[(a + o) / 4 + i];
				FLASH_ROM_WRITE(a + o, page, sizeof(page));
			}
			uint32_t bad = 0;
			for (uint32_t i = 0; i < n / 4; i++)
				bad |= ((const volatile uint32_t *)a)[i] ^ src[a / 4 + i];
			if (!bad)
				break;
		}
	}
	SYS_ResetExecute();
	while (1)
		;
}

static uint32_t crc32_rom(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0xffffffff;
	while (n--) {
		c ^= *p++;
		for (int k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320 & -(c & 1));
	}
	return ~c;
}

/* Two areas of the code flash are written over USB or Bluetooth piece by
 * piece: the effects scene (store_grey ops 8..11) and, over USB only, a new
 * firmware image (magic "xupd", ops 0..3). op here: 0 begin, 1 data, 2 end,
 * 3 erase.
 *   begin
 *   data:  offset (24 bit), n, n bytes; offset and n are multiples of 4
 *   end:   scene: length (16 bit). Firmware: length (32 bit, a multiple of
 *          256), CRC-32 (32 bit); if both fit what was received, the image
 *          replaces the running firmware and the badge restarts.
 *   erase
 * Every address is checked against the area before the flash is touched.
 * Status: 0 done, 1 refused, 2 erase failed, 3 write failed, 4 read back
 * differs, 5 length or CRC of the image wrong, 6 not an image. */
static uint8_t rom_area_op(int upd, int op, uint8_t *params, uint16_t len)
{
	static uint32_t erased_upto; // 0: no upload in progress
	static uint32_t base, end;   // the area of that upload
	static uint32_t buf[14]; // the flash functions want an aligned source
	uint32_t my_base = upd ? UPD_OFFS : FX_OFFS;

	switch (op) {
	case 0:
	case 3:
		if (!upd && grey_playing)
			grey_off();
		base = my_base;
		end = upd ? UPD_END : FX_END;
		erased_upto = 0;
		if (FLASH_ROM_ERASE(base, GREY_ROM_BLOCK))
			return 2;
		if (op == 0)
			erased_upto = base + GREY_ROM_BLOCK;
		else if (!upd && mode == NORMAL) // show what is left
			grey_play_start();
		return 0;
	case 1: {
		if (len < 5 || !erased_upto || base != my_base)
			return 1;
		uint32_t addr = base + 8
				+ (params[1] | (params[2] << 8) | ((uint32_t)params[3] << 16));
		uint32_t n = params[4];
		if (5 + n > len || !n || n > sizeof(buf) || (n & 3) || (addr & 3)
				|| addr < base + 8 || addr + n > end
				|| addr + GREY_ROM_BLOCK < erased_upto)
			return 1;
		while (erased_upto < addr + n) {
			if (erased_upto + GREY_ROM_BLOCK > end
					|| FLASH_ROM_ERASE(erased_upto, GREY_ROM_BLOCK))
				return 2;
			erased_upto += GREY_ROM_BLOCK;
		}
		memcpy(buf, params + 5, n);
		if (FLASH_ROM_WRITE(addr, buf, n))
			return 3;
		return memcmp((const void *)addr, buf, n) ? 4 : 0;
	}
	case 2: {
		if (len < (upd ? 9 : 3) || !erased_upto || base != my_base)
			return 1;
		if (upd) {
			uint32_t n, crc;
			memcpy(&n, params + 1, 4);
			memcpy(&crc, params + 5, 4);
			if (n < 0x1000 || n > FX_OFFS || (n & 255)
					|| base + 8 + n > erased_upto
					|| crc32_rom((const uint8_t *)base + 8, n) != crc)
				return 5;
			// every image begins with a jump (jal) to its start code
			if ((*(const uint32_t *)(base + 8) & 0x7f) != 0x6f)
				return 6;
			erased_upto = 0;
			stop_all_animation();
			PFIC->IRER[0] = 0xffffffff;
			PFIC->IRER[1] = 0xffffffff;
			leds_releaseall();
			fw_apply((const volatile uint32_t *)(base + 8), n);
		}
		uint32_t n = params[1] | (params[2] << 8);
		if (!n || base + 8 + n > erased_upto)
			return 1;
		memcpy(buf, "xfx1", 4);
		buf[1] = n;
		erased_upto = 0;
		if (FLASH_ROM_WRITE(base, buf, 8))
			return 3;
		charge_aside = 1; // whoever sends a scene wants to see it
		if (mode == NORMAL)
			grey_play_start();
		return 0;
	}
	}
	return 1;
}

/* A new firmware over USB (magic "xupd"; not reachable over Bluetooth,
 * where anybody in range could send it). The first byte is the op; with
 * bit 7 set the badge answers with a report "xupd", op, status. */
static uint8_t boot_reset; // R8_RESET_STATUS as main() found it
uint8_t fw_update_cmd(uint8_t *params, uint16_t len)
{
	static uint8_t r[64];

	if (len < 1)
		return 1;
	uint8_t st = (params[0] & 0x7f) <= 3 ?
			rom_area_op(1, params[0] & 0x7f, params, len) : 1;
	if (params[0] & 0x80) {
		memset(r, 0, sizeof(r));
		memcpy(r, "xupd", 4);
		r[4] = params[0] & 0x7f;
		r[5] = st;
		if (r[4] == 8) { /* probe: why the chip last started, and the pins.
			 * and what the scan of KEY1's pin has found. */
			uint32_t v;
			r[5] = 0;
			r[6] = boot_reset;
			v = R32_PA_PIN;  memcpy(r + 8, &v, 4);
			v = R32_PB_PIN;  memcpy(r + 12, &v, 4);
			v = R32_PA_DIR;  memcpy(r + 16, &v, 4);
			v = R32_PB_DIR;  memcpy(r + 20, &v, 4);
			r[7] = key1_line;  // 0 loose, 1 held low, 2 held high
			r[24] = key1_idle;
			r[25] = key1_kind;
			r[26] = key1_now;
			v = 0xffffffff;
			EEPROM_READ(KEY1_KIND_ADDR, &v, 1);
			r[27] = (uint8_t)v;
		}
		hiddev_fill_IN(r, sizeof(r));
	}
	return st;
}

/* Store a grey animation (next-gen BLE command 0x0a, USB magic "xgrs"):
 *   0                          begin: the old animation becomes invalid
 *   1, offset (16 bit), n, n bytes   data for the picture area, in rising order
 *   2, pictures (16 bit)       end: writes the header, the animation is valid
 *   3                          erase
 * Flash pages are erased as the data reaches them, so nothing blocks long. */
uint8_t store_grey(uint8_t *params, uint16_t len)
{
	static uint32_t erased_upto; // 0: no upload in progress

	if (len < 1)
		return -1;
	if (params[0] >= FX_R_BEGIN && params[0] <= FX_R_ERASE)
		return rom_area_op(0, params[0] - FX_R_BEGIN, params, len);
	if (params[0] >= GREY_R_BEGIN)
		return 1; // the big picture store is gone
	switch (params[0]) {
	case GREY_S_BEGIN:
	case GREY_S_ERASE:
		if (grey_playing)
			grey_off();
		if (EEPROM_ERASE(GREY_STORE_OFFS, EEPROM_PAGE_SIZE))
			return -2;
		erased_upto = params[0] == GREY_S_BEGIN ?
				GREY_STORE_OFFS + EEPROM_PAGE_SIZE : 0;
		return 0;
	case GREY_S_DATA: {
		if (len < 4 || !erased_upto)
			return -1;
		uint32_t addr = GREY_STORE_OFFS + 8 + (params[1] | (params[2] << 8));
		uint32_t n = params[3];
		if (4 + n > len || addr + n > GREY_STORE_END
				|| addr + EEPROM_PAGE_SIZE < erased_upto)
			return -1;
		while (erased_upto < addr + n) {
			if (EEPROM_ERASE(erased_upto, EEPROM_PAGE_SIZE))
				return -2;
			erased_upto += EEPROM_PAGE_SIZE;
		}
		return EEPROM_WRITE(addr, params + 4, n) ? -2 : 0;
	}
	case GREY_S_END: {
		if (len < 3 || !erased_upto)
			return -1;
		uint32_t n = params[1] | (params[2] << 8);
		if (!n || n > GREY_PIC_MAX
				|| GREY_STORE_OFFS + 8 + n * GREY_PIC_SIZE > erased_upto)
			return -1;
		uint8_t h[8] = { 'x', 'g', 'r', '1', n & 0xff, n >> 8, 0, 0 };
		erased_upto = 0;
		if (EEPROM_WRITE(GREY_STORE_OFFS, h, sizeof(h)))
			return -2;
		charge_aside = 1;
		if (mode == NORMAL)
			grey_play_start();
		return 0;
	}
	}
	return -1;
}

#define GREY_F_COMMIT (0x01) // show the picture after this piece
#define GREY_F_LEAVE  (0x02) // back to normal operation
#define GREY_F_TEST   (0x04) // built-in gradient, dark (left) to full (right)
#define GREY_F_CLEAR  (0x08) // empty the picture before this piece

/* Grey picture, in pieces (same bytes over the next-gen BLE characteristic
 * and, behind the magic "xgry", over USB):
 *   params[0] flags, params[1] first column (even), params[2] number of
 *   column pairs, then 11 bytes per pair: 22 levels of 4 bits, high half of
 *   each byte first; column c top to bottom, then column c + 1.
 * Returns 0, or 0xff for a piece that does not fit. */
uint8_t stream_grey(uint8_t *params, uint16_t len)
{
	if (len < 1)
		return -1;
	uint8_t flags = params[0];

	if (flags & GREY_F_LEAVE) {
		grey_off();
		return 0;
	}

	int back = !grey_front;

	if (flags & GREY_F_CLEAR)
		memset((void *)grey_fb[back], 0, sizeof(grey_fb[back]));

	if (flags & GREY_F_TEST) {
		for (int c = 0; c < LED_COLS; c++) {
			int lvl = c * (GREY_LEVELS - 1) / (LED_COLS - 1);
			for (int row = 0; row < LED_ROWS; row++)
				grey_fb[back][row * LED_COLS + c] = lvl;
		}
	} else if (len >= 3) {
		int col = params[1], pairs = params[2];
		if ((col & 1) || col + pairs * 2 > LED_COLS || 3 + pairs * 11 > len)
			return -1;
		grey_unpack(back, col, pairs, params + 3);
	}

	if (flags & GREY_F_COMMIT) {
		if (!grey_on || grey_playing) {
			stop_all_animation();
			streaming_enabled = 1;
		}
		grey_front = back;
		grey_on = 1;
		/* the new back buffer starts as a copy, so a sender may update
		 * only part of the picture */
		memcpy((void *)grey_fb[!back], (void *)grey_fb[back], sizeof(grey_fb[back]));
	}
	return 0;
}

uint8_t stream_bitmap(uint8_t *params, uint16_t len)
{
	if (! streaming_enabled) {
		return -1;
	}

	tmos_memcpy(fb, params, min(LED_COLS * 2, len));
	return 0;
}

static void debug_init()
{
	GPIOA_SetBits(GPIO_Pin_9);
	GPIOA_ModeCfg(GPIO_Pin_8, GPIO_ModeIN_PU);
	GPIOA_ModeCfg(GPIO_Pin_9, GPIO_ModeOut_PP_5mA);
	UART1_DefInit();
	UART1_BaudRateCfg(921600);
}

static void fb_putchar(char c, int col, int row)
{
	for (int i=0; i < 6; i++) {
		if (col + i >= LED_COLS) break;
		fb[col + i] = (fb[col + i] & ~(0x7f << row))
				| (font5x7[c - ' '][i] << row);
	}
}

static void fb_puts(char *s, int len, int col, int row)
{
	while (*s && len--) {
		fb_putchar(*s, col, row);
		col += 6;
		s++;
	}
}

static void fb_putchar_small(char c, int col, int row)
{
    for (int i = 0; i < 4; i++) {
        if (col + i >= LED_COLS) break;
        fb[col + i] = (fb[col + i] & ~(0x1f << row)) | (font3x5[c - ' '][i] << row);
    }
}

static void fb_puts_small(char *s, int len, int col, int row)
{
    while (*s && len--) {
        fb_putchar_small(*s, col, row);
        col += 4;
        s++;
    }
}

static void disp_auth_code(uint16_t code)
{
	memset(fb, 0, sizeof(fb));
	char buf[5];
	buf[0] = '0' + (code / 1000) % 10;
	buf[1] = '0' + (code / 100)  % 10;
	buf[2] = '0' + (code / 10)   % 10;
	buf[3] = '0' + (code)        % 10;
	buf[4] = '\0';
	fb_puts(buf, 4, 8, 2);   // centered on 44-col display, row 2
}


// Clock submenu: 0 = Time, 1 = Stopwatch





// Games submenu: 0 = Snake, 1 = Flappy, 2 = Pong


/* Is something plugged in? The charger has one line, which is low while it
 * charges; a full battery and no cable look the same there. The USB lines
 * tell them apart: a computer sends something every millisecond, and a wall
 * plug joins D+ and D-, so our pull-up on D+ shows on D-. An open D- would
 * float, so it is pulled down for the few ms that a look takes; charge_tick()
 * does that, and charge_look() sees what came of it. */
#define CHARGE_TICKS   (800) // half a second

static void charge_plug(int in)
{
	static uint8_t differs;

	if (in == plugged) {
		differs = 0;
		return;
	}
	if (++differs < 2)
		return; // a loose contact, or the plug going in
	differs = 0;
	plugged = in;
	charge_aside = 0;
	charge_mean = 0;
	charge_full = 0;
	if (!in)
		streaming_enabled = 0;
	/* pictures that a computer is streaming stay */
	if (mode == NORMAL && !(streaming_enabled && in))
		back_to_normal();
}

static void charge_read(int charging)
{
	static uint8_t idle;
	int raw = batt_raw() * 16;

	charge_mean = charge_mean ? charge_mean + (raw - charge_mean) / 8 : raw;
	int p = batt_raw2percent(charge_mean / 16);
	p = p < 0 ? 0 : p > 100 ? 100 : p;
	if (p > charge_percent || p < charge_percent - 2) // no flicker between two
		charge_percent = p;
	/* full when the charger has been done for 2 s; some start again for a
	 * moment now and then, which is still full */
	idle = charging ? 0 : idle < 4 ? idle + 1 : 4;
	if (idle >= 4)
		charge_full = 1;
	else if (charging && p < 90)
		charge_full = 0;
}

static void charge_tick()
{
	int charging = charging_status();

	if (charging) {
		charge_plug(1);
	} else if (plugged || R8_USB_DEV_AD) {
		R8_UDEV_CTRL &= ~RB_UD_PD_DIS;
		tmos_start_task(common_taskid, CHARGE_LOOK, 10); // 6 ms: silence on the bus shows after 3
	}
	if (plugged)
		charge_read(charging);
}

static void charge_look()
{
	int in = !(R8_USB_MIS_ST & RB_UMS_SUSPEND) || (R8_UDEV_CTRL & RB_UD_DM_PIN);

	R8_UDEV_CTRL |= RB_UD_PD_DIS;
	charge_plug(in || charging_status());
}

void clean_bmlist()
{
	bm_t *curr_bm = bmlist_current();
	while (curr_bm->next != curr_bm)
		bmlist_drop(curr_bm->next);
}

void reload_bmlist()
{
	clean_bmlist();
	load_bmlist();
}


/* There is no menu any more (2026-12-29). The keys:
 *   KEY1 short  speed readout while a scene plays
 *   KEY1 long   nothing (Bluetooth was taken out 2026-12-29)
 *   KEY2 short  next message, when 1-bit messages play
 *   KEY2 long   off; KEY1 wakes the badge */
static void power_off()
{
	stop_all_animation();
	mode = POWER_OFF;
	poweroff();
}

static void mode_setup_normal()
{
	btn_onOnePress(KEY1, NULL);
	btn_onOnePress(KEY2, bm_transition);
	btn_onLongPress(KEY1, NULL);
	btn_onLongPress(KEY2, power_off);
	reload_bmlist();
	if (!grey_play_start()) // a scene or stored pictures come first
		start_normal_animation();
}

static void back_to_normal()
{
	stop_all_animation();
	mode = NORMAL;
	mode_setup_normal();
}

void handle_after_rx()
{
    if (badge_cfg.reset_rx) {
        SYS_ResetExecute();
    } else {
        charge_aside = 1;
        stop_all_animation();
        tmos_start_task(common_taskid, BLE_OFF_DONE, 100000 / 625); // then show what came
    }
}

int main()
{
	boot_reset = R8_RESET_STATUS;
	SetSysClock(CLK_SOURCE_PLL_60MHz);
	
	debug_init();
	PRINT("\nDebug console is on UART%d\n", DEBUG);

	/* which build this is, readable on USB as the device's release number */
	static const char build_mark[] = "XBLD:" __DATE__ " " __TIME__;
	extern USB_DEV_DESCR dev_desc;
	dev_desc.bcdDevice = crc32_rom((const uint8_t *)build_mark,
			sizeof(build_mark) - 1) & 0xffff;

	cdc_onWrite(legacy_usb_rx);
	hiddev_onWrite(legacy_usb_rx);
	usb_start();

	led_init();
	led_pin_masks(grey_pin);
	for (int k = 0; k < GREY_PINS; k++) {
		grey_mask[0] |= grey_pin[k][0];
		grey_mask[1] |= grey_pin[k][1];
	}
	TMR0_TimerInit(LED_TICK);
	TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR0_IRQn);

	bmlist_init(LED_COLS * 4);

	btn_init();

	power_init();
	plugged = charging_status(); // from the first picture on
	if (plugged)
		charge_read(1);
	cfg_init();
	/* No splash picture. It used to hide the press that woke the badge; now
	 * wait (not for ever) until that key is let go, and forget the press. */
	for (int i = 0; i < 150 && (isPressed(KEY1) || isPressed(KEY2)); i++)
		DelayMs(10);
	DelayMs(240); // until the key scan has seen it too
	btn_forget();
	memset(fb, 0, LED_COLS * sizeof(fb[0]));

	load_bmlist();

	sched_init();

	spawn_tasks();
	btn_init_task();
#if HW_KEY_COUNT == 4
	auxbtn_init_task();
#endif
	stop_all_animation();

	mode = NORMAL;
	mode_setup_normal();
	tmos_start_reload_task(common_taskid, CHARGE_TICK, CHARGE_TICKS);
	while (1) {
		TMOS_SystemProcess();
	}
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static int i;
	static uint8_t grey_timer, gcol, gstep;
	static uint8_t lag = 60;       // counts from an interrupt to its port writes
	static grey_plan_t plan;
	int state;

	if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
		if (grey_on) {
			/* A column pair is lit in steps, more LEDs with each, and
			 * then dark for the rest of its time; greycal.h has worked out
			 * the pins and times. In the dark part the next pair is worked
			 * out. The timer goes on counting from 0 when it interrupts, so
			 * its count tells how late the writes come; the least seen is
			 * what they always take, and is taken off every step. A step
			 * too short for an interrupt of its own is waited out here. */
			uint32_t late;

			TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
			if (!grey_timer) {     // the first time: start with a dark pair
				grey_timer = 1;
				gcol = LED_COLS / 2 - 1;
				gstep = plan.n = 0;
				plan.rest = GREY_REST;
			}
			if (gstep < plan.n) {
				uint32_t other_a = R32_PA_DIR & ~grey_mask[0], other_b = R32_PB_DIR & ~grey_mask[1];
				uint32_t drv_a = R32_PA_PD_DRV & ~grey_mask[0], drv_b = R32_PB_PD_DRV & ~grey_mask[1];
				uint32_t wait = 0;             // counts the step before has to last
				do {
					const grey_step_t *s = &plan.s[gstep++];
					uint32_t a = s->a, b = s->b, time = s->time;
					uint32_t sa = drv_a | (s->strong ? a : 0), sb = drv_b | (s->strong ? b : 0);
					a |= other_a;
					b |= other_b;
					late = R32_TMR0_COUNT;
					while (wait && R32_TMR0_COUNT < wait)
						;
					R32_PA_PD_DRV = sa;
					R32_PB_PD_DRV = sb;
					R32_PA_DIR = a;
					R32_PB_DIR = b;
					if (time >= GREY_SHORT) {
						TMR0_RESTART(time - lag);
						if (!wait && late < lag)
							lag = late;
						return;
					}
					TMR0_RESTART(0x3ffffff);
					wait = time;
				} while (gstep < plan.n);
				while (R32_TMR0_COUNT < wait)
					;
			}
			R32_PA_DIR &= ~grey_mask[0];   // all LEDs off
			R32_PB_DIR &= ~grey_mask[1];
			TMR0_RESTART(plan.rest);
			gstep = 0;
			if (++gcol >= LED_COLS / 2) {
				gcol = 0;
				if (grey_swap) { // a new picture for the next sweep
					grey_front = grey_swap - 1;
					grey_swap = 0;
				}
			}
			R32_PA_OUT = (R32_PA_OUT & ~grey_mask[0]) | grey_pin[gcol][0];
			R32_PB_OUT = (R32_PB_OUT & ~grey_mask[1]) | grey_pin[gcol][1];
			grey_plan(grey_fb[grey_front], LED_COLS, gcol, grey_pin, &plan);
			return;
		}
		if (grey_timer) { // back from grey: the fixed 4 kHz tick again
			grey_timer = 0;
			i = 0;
			TMR0_RESTART(LED_TICK);
		}

		i++;
		state = i&3;

		if (state == 0) {
			if ((i >> 1) >= LED_COLS)
				i = 0;
			led_write2dcol(i >> 2, fb[i >> 1], fb[(i >> 1) + 1]);
		}
		else if (state > (badge_cfg.led_brightness&3))
			leds_releaseall();

		TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
	}
}
