#ifndef __FX_H__
#define __FX_H__

#include <stdint.h>

#define FX_W (44)
#define FX_H (11)

/* Effects engine: draws a "scene" (pictures + a list of steps, made by
 * tools/fxscene.py) as it goes, one display picture per call. No hardware
 * in here, so the same file runs on a PC (tools/fxsim.c).
 *
 * Scene, little endian:
 *   0 number of pictures, 1 number of steps,
 *   2 time per display picture in units of 0.625 ms (0 = 40 = 25 ms; used by main.c), 3 zero
 *   4 per picture: width, height, offset of its pixels in the scene (16 bit)
 *     pixels: 4 bits each, row by row, high half of a byte first
 *   then per step 20 bytes:
 *     0  kind: 0 dark, 1 view, 2 burst, 3 moire (two sets of rings laid over
 *        each other; uses 12 = ring width in half LEDs, 13 = brightness
 *        0..15, 14 = laps of the rings' middles, and 19),
 *        4 plasma (12 = size of the waves, 8 = normal; 13 = brightness
 *        0..15; 14 = speed, 8 = normal; and 19),
 *        5 tunnel with chequered walls (12 = half the number of squares
 *        around, 13 = brightness, 14 = speed of the flight, 8 = normal,
 *        16 = turning of the walls, signed, 17 = laps of the far end,
 *        18 = how far out (half LEDs) the walls reach full light,
 *        1 = 2: the light grows with the square of the distance, 3: with
 *        its cube;
 *        and 19),
 *        6 two cubes of wire that meet and bounce back (12 = half an
 *        edge in 1/16 LED, 13 = brightness, 14 = number of meetings,
 *        16 = speed of turning, 8 = normal, 17 = 3: a third cube stands
 *        in the middle and is hit from both sides, 17 = 4: four in a
 *        row that pass the push on, the outer two half out of the
 *        display; and 19),
 *        7 chequered board stretched up and down by a wave running along
 *        it (12 = side of a square in half LEDs, 13 = brightness,
 *        14 = speed, 8 = normal, 16 = strength of the wave, 256 = full;
 *        and 19),
 *        8 the picture (1) swings like a door about the upright line
 *        through its middle, in perspective (12 = furthest angle in
 *        1/1024 turns, 13 = the viewer's distance in LEDs, 14 = number of
 *        swings to and fro, 16 = size, 64 = life size, 17 = 1: the door
 *        lies down, hung on the middle line from left to right; 18 and
 *        19),
 *        9 the picture (1), a line of text, runs through from right to
 *        left riding on a wave (12 = height of the wave in 1/16 LED,
 *        13 = its length in LEDs, 14 = its speed, 8 = normal, 16 = size,
 *        64 = life size, 18 and 19),
 *        10 flight through a valley of lines (12 = height of the hills,
 *        64 = normal, 13 = brightness, 14 = speed, 8 = normal; and 19),
 *        11 the picture (1) with glowing stones thrown out of a crater
 *        (12, 13 = the crater's column and row, 14 = number of stones),
 *        12 snow behind and in front of the picture (1) (12 = number of
 *        flakes, 13 = wind, signed, 8 = as fast sideways as down),
 *        13 a spark draws the picture (1) from left to right (12 = part of
 *        the step this takes, 256 = all of it; 17 = glitch afterwards),
 *        14 a figure walks through from right to left (1 = a strip of
 *        frames, 12 = width of one, 13 = number of them in the walk; two
 *        more follow, standing and eyes shut; 4-5 = ms it stands still half
 *        way; 14 = flakes of snow behind it, 16 = wind),
 *        15 the picture (1) in front of a moving background (12 = which: 0
 *        warp, 1 vortex, 2 storm, 3 fire, 4 blobs, 5 rays, 6 rain, 7 shock waves; 13 =
 *        its greatest brightness, 14 = its speed, 8 = normal, 18 = the picture: 0
 *        stands still, 1 rides a wave, 2 comes together out of flying points,
 *        3 a head (a strip of four: looking ahead, eyes shut, looking left,
 *        looking right) that pops up from the bottom, with 16 = 1 shoots
 *        beams out of its eyes (their middles: 4, 5 and 6, 7) and ducks
 *        away; 4 to 6 a word whose letters act: 4 crash down, 5 a failing
 *        neon sign, 6 cut in two by a beam; 17 = glitch),
 *        16 a little story (12 = which: 0 a pen of light draws the picture,
 *        1 a cat and the dot of a laser pointer, 2 a skull, 3 a heart and its
 *        monitor, 4 the picture as a cloth in the wind,
 *        5 an eye that sees the picture, 6 two sabers of light with the picture
 *        as hilts, 7 a dragon, 8 a longship in a storm, a round logo of two gears:
 *        9 the gears run, 10 sparks from plus to minus, 11 seen from close by;
 *        12 a picture stacked up from blocks, one to each LED, 13 a cat walks
 *        by in the snow; 1 = its picture),
 *        17 one of the scenes that need no picture (12 = which, in the
 *        order of show() in fx_scenes.h; 13, signed, for the one that shows
 *        the temperature: degrees to add to it; 1 = the picture of 41 and 42)
 *     1  picture
 *     2  duration in ms (16 bit)
 *     4  zoom at the start, 6 at the end: log2(zoom) * 256, signed 16 bit
 *        (zoom 1 = one picture pixel per LED)
 *     8  angle at the start, 10 at the end: 1/1024 turns, signed, clockwise
 *        (kinds 15 to 17: 8 = raise the middle levels by up to this much, 0..3)
 *     12 pan width, 13 pan height in quarter pixels, 14 laps: the view
 *        moves over the picture in a lying figure 8, laps times
 *     15 flags: 1 = the picture repeats in every direction (its sides
 *        must be powers of two); 2 = the picture on top (19) is dimmer
 *        where the step left an LED dark, so the pattern shows through it;
 *        8 (view) = the picture is drawn a second time, turned the other
 *        way, and the two are added;
 *        16 (view) = the picture flies through from left to right, from
 *        (12) quarter pixels off the middle to as far on the other side;
 *        with 8 the second one flies from right to left;
 *        32 (view) = the view starts (12), (13) half pixels (signed) off
 *        the picture's middle and comes to the middle as it widens;
 *        4 (moire and plasma only) = the picture on top runs through from
 *        right to left in 1/16 LED steps: it enters after the ms in bytes
 *        4-5 and has left the ms in bytes 6-7 before the step ends
 *     16 rock: the angle swings by this much (1/256 turns) twice per lap
 *     17 glitch strength 0..3
 *     18 gain in 1/16 (0 = 16 = none): thin lines lose light when turned or shrunk
 *     19 a second picture (its number + 1) on top, still and in the
 *        middle: its lit pixels replace what the step drew
 */
extern int fx_temp; // degrees Celsius, for the scene that shows them; the caller keeps it up to date
int fx_init(const uint8_t *scene, uint32_t len); // 0 = scene accepted
void fx_frame(uint32_t now_ms, uint8_t *out);   // FX_W * FX_H levels 0..63, row by row

#endif
