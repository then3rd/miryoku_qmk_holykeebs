// OLED status display for the Miryoku trackpoint build.
//
// The holykeebs QMK fork compiles the stock Corne OLED code out whenever
// POINTING_DEVICE_ENABLE is defined (keyboards/holykeebs/corne/corne.c),
// expecting its own userspace oled.c to take over — which this build doesn't
// use. Without a replacement the driver initializes but nothing is ever
// drawn, so the display stays blank.
//
// Only the left half has an OLED (the trackpoint occupies the right half's
// spot), and the left half is the split *peripheral*. Most of what's shown
// (keystrokes, WPM, mods, caps word, trackpoint motion) only exists on the
// master, so the master pushes a small hud_state_t across the split link via
// a user RPC (HUD_SYNC, custom_config.h). Layer state and input activity
// come over the built-in SPLIT_LAYER_STATE/SPLIT_ACTIVITY syncs.
//
// Layout (128x32, 21x4 text cells):
//
//   +--------+---------------------+
//   |  .--.  | Nav       S C A G   |  layer, active mods inverted
//   | ( oo ) | wpm  42  [#####   ] |  typing speed + bar
//   | (  u ) | up 1:23:45          |  uptime (no RTC: there's no wall clock)
//   |  '--'  | bld 11-27 19:14     |  rotates: keys / build / qmk / userspace
//   +--------+---------------------+
//
// The face itself is drawn by face.c; this file picks the expression. It
// reacts: dozes off when idle, smiles while typing, grins when
// typing fast, shouts during caps word / caps lock, follows the trackpoint
// with its eyes, winks on the Fun layer, and blinks now and then.

#include QMK_KEYBOARD_H
#include <stdio.h>
#include <string.h>
#include "transactions.h"
#include "version.h"
#include "manna-harbour_miryoku.h"
#include "face.h"
#include "fw_sync.h"

#ifdef OLED_ENABLE

// ---------------------------------------------------------------------------
// Master -> peripheral state sync
// ---------------------------------------------------------------------------

#    define HUD_CAPS_WORD 0x01
#    define HUD_CAPS_LOCK 0x02
#    define HUD_POINTER 0x04

typedef struct __attribute__((packed)) {
    uint32_t keys;  // keypresses since power-on
    uint8_t  wpm;
    uint8_t  mods;  // real + one-shot
    uint8_t  flags; // HUD_*
    int8_t   dx;    // trackpoint direction, -1/0/1 per axis
    int8_t   dy;
} hud_state_t;

_Static_assert(sizeof(hud_state_t) <= RPC_M2S_BUFFER_SIZE, "hud_state_t too big for the split RPC buffer");

static hud_state_t hud;

// Trackpoint motion, fed from pointing.c (master only).
static uint32_t pointer_time;
static int8_t   pointer_dx, pointer_dy;

void miryoku_hud_pointer(int16_t x, int16_t y) {
    if (x == 0 && y == 0) return;
    pointer_dx   = (x > 1) - (x < -1);
    pointer_dy   = (y > 1) - (y < -1);
    pointer_time = timer_read32() | 1; // never 0, so 0 means "never moved"
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) hud.keys++;
    return true;
}

static void hud_sync_handler(uint8_t in_len, const void *in_data, uint8_t out_len, void *out_data) {
    if (in_len == sizeof(hud)) memcpy(&hud, in_data, sizeof(hud));
}

void keyboard_post_init_user(void) {
    transaction_register_rpc(HUD_SYNC, hud_sync_handler);
    fw_sync_init();
}

void housekeeping_task_user(void) {
    fw_sync_task();
    if (!is_keyboard_master()) return;

    hud.wpm   = get_current_wpm();
    hud.mods  = get_mods() | get_oneshot_mods();
    hud.flags = (is_caps_word_on() ? HUD_CAPS_WORD : 0) | (host_keyboard_led_state().caps_lock ? HUD_CAPS_LOCK : 0);
    if (pointer_time && timer_elapsed32(pointer_time) < 400) {
        hud.flags |= HUD_POINTER;
        hud.dx = pointer_dx;
        hud.dy = pointer_dy;
    } else {
        hud.dx = hud.dy = 0;
    }

    // Send on change (rate-limited, trackpoint motion changes constantly)
    // plus a 1s heartbeat so a reconnected peripheral catches up.
    static hud_state_t last;
    static uint32_t    last_sync;
    uint32_t           since = timer_elapsed32(last_sync);
    if ((since > 30 && memcmp(&hud, &last, sizeof(hud)) != 0) || since > 1000) {
        last_sync = timer_read32();
        if (transaction_rpc_send(HUD_SYNC, sizeof(hud), &hud)) last = hud;
    }
}


// ---------------------------------------------------------------------------
// Text panel: columns 6..20 (to the right of the face).
// ---------------------------------------------------------------------------

#    define TEXT_COL 6
#    define TEXT_WIDTH (OLED_DISPLAY_WIDTH / OLED_FONT_WIDTH - TEXT_COL)

static const char *layer_names[] = {
#    define MIRYOKU_X(LAYER, STRING) STRING,
    MIRYOKU_LAYER_LIST
#    undef MIRYOKU_X
};

// Writes exactly `width` cells (truncated / space-padded) so nothing wraps
// onto the next line or leaves stale characters behind.
static void put(uint8_t col, uint8_t line, const char *s, uint8_t width, bool invert) {
    oled_set_cursor(col, line);
    for (uint8_t i = 0; i < width; i++) {
        oled_write_char(*s ? *s++ : ' ', invert);
    }
}

static void render_layer_and_mods(uint8_t layer) {
    put(TEXT_COL, 0, layer < ARRAY_SIZE(layer_names) ? layer_names[layer] : "?", 7, false);
    static const struct {
        char    c;
        uint8_t mask;
    } mods[] = {{'S', MOD_MASK_SHIFT}, {'C', MOD_MASK_CTRL}, {'A', MOD_MASK_ALT}, {'G', MOD_MASK_GUI}};
    for (uint8_t i = 0; i < ARRAY_SIZE(mods); i++) {
        char s[2] = {mods[i].c, 0};
        put(TEXT_COL + 7 + i * 2, 0, " ", 1, false);
        put(TEXT_COL + 8 + i * 2, 0, s, 1, hud.mods & mods[i].mask);
    }
}

static void render_wpm(void) {
    char buf[16];
    snprintf(buf, sizeof(buf), "wpm %3u", hud.wpm);
    put(TEXT_COL, 1, buf, 8, false);

    // Bar in the remaining 7 cells (42px), drawn as raw columns on page 1.
    const uint8_t x0 = (TEXT_COL + 8) * OLED_FONT_WIDTH, w = 7 * OLED_FONT_WIDTH;
    uint8_t       fill = (uint16_t)MIN(hud.wpm, 120) * (w - 2) / 120;
    for (uint8_t i = 0; i < w; i++) {
        bool    edge = i == 0 || i == w - 1;
        uint8_t col  = edge || i <= fill ? 0x7E : 0x42;
        oled_write_raw_byte(col, OLED_DISPLAY_WIDTH + x0 + i);
    }
}

static void render_uptime(void) {
    char          buf[24];
    unsigned long s = timer_read32() / 1000;
    snprintf(buf, sizeof(buf), "up %lu:%02lu:%02lu", s / 3600, s / 60 % 60, s % 60);
    put(TEXT_COL, 2, buf, TEXT_WIDTH, false);
}

static void render_info(void) {
    if (hud.flags & HUD_CAPS_LOCK) {
        put(TEXT_COL, 3, "   CAPS LOCK", TEXT_WIDTH, true);
        return;
    }
    if (hud.flags & HUD_CAPS_WORD) {
        put(TEXT_COL, 3, "   CAPS WORD", TEXT_WIDTH, true);
        return;
    }

    char buf[32];
    switch ((timer_read32() / 3000) % 4) {
        case 0:
            snprintf(buf, sizeof(buf), "keys %lu", (unsigned long)hud.keys);
            break;
        case 1: // QMK_BUILDDATE is "YYYY-MM-DD-HH:MM:SS"
            snprintf(buf, sizeof(buf), "bld %.5s %.5s", QMK_BUILDDATE + 5, QMK_BUILDDATE + 11);
            break;
        case 2:
            snprintf(buf, sizeof(buf), "qmk %s", QMK_GIT_HASH);
            break;
        default:
#    ifdef QMK_USERSPACE_VERSION
            snprintf(buf, sizeof(buf), "usr %s", QMK_USERSPACE_VERSION);
            char *dirty = strstr(buf, "-dirty");
            if (dirty) strcpy(dirty, "*");
#    else
            snprintf(buf, sizeof(buf), "miryoku");
#    endif
            break;
    }
    put(TEXT_COL, 3, buf, TEXT_WIDTH, false);
}

static face_t pick_face(uint8_t layer) {
    uint32_t idle = last_input_activity_elapsed();
    if (hud.flags & (HUD_CAPS_WORD | HUD_CAPS_LOCK)) return FACE_SHOUT;
    if (hud.flags & HUD_POINTER) return FACE_LOOK;
    if (idle > 20000) return FACE_SLEEP;
    if (layer == U_FUN) return FACE_WINK;
    if (hud.wpm >= 60) return FACE_GRIN;
    if (hud.wpm >= 15 || idle < 2000) return FACE_SMILE;
    return FACE_NEUTRAL;
}

bool oled_task_user(void) {
    static bool updating;
    int8_t      fw = fw_sync_progress();
    if (updating != (fw >= 0)) oled_clear(); // once on entering/leaving, not every frame
    updating = fw >= 0;
    if (updating) {
        char buf[22];
        snprintf(buf, sizeof(buf), "  updating fw %3d%%", fw);
        put(0, 1, buf, OLED_DISPLAY_WIDTH / OLED_FONT_WIDTH, false);
        return false;
    }
    // Any dirty render calls oled_on(), which re-arms QMK's timeout, and the
    // uptime/blink redraw every second, so the timeout would never fire.
    if (last_input_activity_elapsed() > OLED_TIMEOUT) {
        oled_off();
        return false;
    }
    uint8_t layer = get_highest_layer(layer_state | default_layer_state);
    face_render(pick_face(layer), hud.dx, hud.dy);
    render_layer_and_mods(layer);
    render_wpm();
    render_uptime();
    render_info();
    return false;
}

#endif
