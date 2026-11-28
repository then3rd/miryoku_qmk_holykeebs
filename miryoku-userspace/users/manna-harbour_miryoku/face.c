// The reactive smiley on the OLED: a 32x32 face drawn (rotated by
// FACE_ROTATION) into an off-screen buffer, then copied into the top-left
// corner of the OLED buffer. oled_write_raw_byte() only marks a block dirty
// when a byte actually changes, so redrawing every frame costs nothing on the
// I2C bus.
//
// Which expression to show is decided by the caller (oled.c); this file only
// draws. To preview faces off-device, compile this file on the host with
// small stubs for timer_read32() and oled_write_raw_byte().

#include QMK_KEYBOARD_H
#include <stdlib.h>
#include <string.h>
#include "face.h"

#ifdef OLED_ENABLE

#define FACE_SIZE 32
static uint8_t face[FACE_SIZE / 8 * FACE_SIZE];

// Clockwise rotation (0/90/180/270) applied to the face as it's drawn, so it
// sits upright for the way the OLED is mounted relative to you. Only the face
// rotates; the text panel is unaffected.
#ifndef FACE_ROTATION
#    define FACE_ROTATION 90
#endif

// Plot one pixel, rotated by FACE_ROTATION, so the buffer is already in
// display orientation and copies straight to the OLED.
static void fpx(int8_t x, int8_t y) {
    if (x < 0 || x >= FACE_SIZE || y < 0 || y >= FACE_SIZE) return;
#if FACE_ROTATION == 90
    int8_t t = x;
    x = FACE_SIZE - 1 - y, y = t;
#elif FACE_ROTATION == 180
    x = FACE_SIZE - 1 - x, y = FACE_SIZE - 1 - y;
#elif FACE_ROTATION == 270
    int8_t t = x;
    x = y, y = FACE_SIZE - 1 - t;
#endif
    face[(y / 8) * FACE_SIZE + x] |= 1 << (y % 8);
}

static void fline(int8_t x0, int8_t y0, int8_t x1, int8_t y1) {
    int8_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int8_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int8_t err = dx + dy;
    for (;;) {
        fpx(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        int8_t e2 = 2 * err;
        if (e2 >= dy) err += dy, x0 += sx;
        if (e2 <= dx) err += dx, y0 += sy;
    }
}

static void fcircle(int8_t cx, int8_t cy, int8_t r, bool fill) {
    int16_t r2 = r * r;
    for (int8_t y = -r; y <= r; y++) {
        for (int8_t x = -r; x <= r; x++) {
            int16_t d = x * x + y * y;
            if (fill ? d <= r2 + r : (d >= r2 - r && d <= r2 + r)) fpx(cx + x, cy + y);
        }
    }
}

// Parabolic mouth: corners at y0, middle bulging by `depth` (+ = smile).
static void fmouth(int8_t half_width, int8_t y0, int8_t depth, bool fill) {
    int8_t prev_y = y0;
    for (int8_t x = -half_width; x <= half_width; x++) {
        int16_t hw2 = half_width * half_width;
        int8_t  y   = y0 + (depth * (hw2 - x * x) + hw2 / 2) / hw2; // rounded
        if (fill) {
            fline(16 + x, y0, 16 + x, y);
        } else {
            fline(16 + x - (x > -half_width), prev_y, 16 + x, y);
        }
        prev_y = y;
    }
}

static void fz(int8_t x, int8_t y, int8_t s) {
    fline(x, y, x + s, y);
    fline(x + s, y, x, y + s);
    fline(x, y + s, x + s, y + s);
}

typedef enum { EYE_DOT, EYE_CLOSED, EYE_HAPPY, EYE_WIDE } eye_t;

static void feye(int8_t x, int8_t y, eye_t e, int8_t dx, int8_t dy) {
    switch (e) {
        case EYE_DOT:
            fcircle(x + dx * 2, y + dy * 2, 2, true);
            break;
        case EYE_CLOSED:
            fline(x - 3, y + 1, x + 3, y + 1);
            break;
        case EYE_HAPPY:
            fline(x - 3, y + 2, x, y - 1);
            fline(x, y - 1, x + 3, y + 2);
            break;
        case EYE_WIDE:
            fcircle(x, y, 3, false);
            fpx(x, y);
            break;
    }
}

void face_render(face_t f, int8_t dx, int8_t dy) {
    memset(face, 0, sizeof(face));
    fcircle(16, 16, 15, false);

    uint32_t now   = timer_read32();
    bool     blink = (now % 4000) < 130;
    eye_t    eyes  = blink ? EYE_CLOSED : EYE_DOT;

    switch (f) {
        case FACE_NEUTRAL:
            feye(11, 13, eyes, 0, 0);
            feye(21, 13, eyes, 0, 0);
            fline(13, 23, 19, 23);
            break;
        case FACE_SMILE:
            feye(11, 13, eyes, 0, 0);
            feye(21, 13, eyes, 0, 0);
            fmouth(6, 20, 4, false);
            break;
        case FACE_GRIN:
            feye(11, 13, EYE_HAPPY, 0, 0);
            feye(21, 13, EYE_HAPPY, 0, 0);
            fmouth(7, 20, 6, true);
            break;
        case FACE_SHOUT:
            feye(11, 12, EYE_WIDE, 0, 0);
            feye(21, 12, EYE_WIDE, 0, 0);
            fcircle(16, 23, 3, false);
            break;
        case FACE_LOOK:
            feye(11, 13, EYE_DOT, dx, dy);
            feye(21, 13, EYE_DOT, dx, dy);
            fcircle(16 + dx, 23, 2, false);
            break;
        case FACE_SLEEP:
            feye(11, 13, EYE_CLOSED, 0, 0);
            feye(21, 13, EYE_CLOSED, 0, 0);
            fline(14, 23, 18, 23);
            // Two z's in the top-right corner (outside the head), alternating.
            if ((now / 700) % 2) {
                fz(27, 0, 4);
            } else {
                fz(23, 0, 2);
            }
            break;
        case FACE_WINK:
            feye(11, 13, eyes, 0, 0);
            feye(21, 13, EYE_HAPPY, 0, 0);
            fmouth(6, 20, 4, false);
            break;
    }

    for (uint8_t page = 0; page < FACE_SIZE / 8; page++) {
        for (uint8_t x = 0; x < FACE_SIZE; x++) {
            oled_write_raw_byte(face[page * FACE_SIZE + x], page * OLED_DISPLAY_WIDTH + x);
        }
    }
}

#endif
