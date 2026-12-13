// Trackpoint (Sprintek SK6707, PS/2) support for a Holykeebs corne choc.
//
// Ported from the Holykeebs QMK userspace's drift-correction logic:
// https://github.com/holykeebs/qmk-userspace users/holykeebs/trackpoint.c
//
// The SK6707 reports a slow steady drift while idle rather than sitting at
// (0,0). This mirrors holykeebs' history-based heuristic: a real human input
// interval is short (<75ms between reports) and gets passed through as-is;
// long gaps get zeroed outright; and reports that idle at a near-zero offset
// for the full history window are drift and get zeroed too.

#include QMK_KEYBOARD_H
#include "manna-harbour_miryoku.h"

#ifdef POINTING_DEVICE_ENABLE

#    define TRACKPOINT_DRIFT_HIST_LENGTH 10
#    define TRACKPOINT_DRIFT_OFFSET_THRESHOLD 1

static int16_t  history_x[TRACKPOINT_DRIFT_HIST_LENGTH]     = {0};
static int16_t  history_y[TRACKPOINT_DRIFT_HIST_LENGTH]     = {0};
static uint32_t interval_hist[TRACKPOINT_DRIFT_HIST_LENGTH] = {0};

static void trackpoint_drift_detection(report_mouse_t *mouse_report) {
    for (int i = TRACKPOINT_DRIFT_HIST_LENGTH - 1; i > 0; i--) {
        history_x[i]     = history_x[i - 1];
        history_y[i]     = history_y[i - 1];
        interval_hist[i] = interval_hist[i - 1];
    }
    history_x[0]     = mouse_report->x;
    history_y[0]     = mouse_report->y;
    interval_hist[0] = timer_read32();

    uint32_t latest_interval = interval_hist[0] - interval_hist[1];
    if (latest_interval < 75) {
        return;
    }
    if (latest_interval < 90 && interval_hist[1] - interval_hist[2] < 50) {
        return;
    }
    if (latest_interval > 150) {
        mouse_report->x = 0;
        mouse_report->y = 0;
        return;
    }

    int sum_hist_x = 0;
    for (int i = 0; i < TRACKPOINT_DRIFT_HIST_LENGTH; i++) {
        if (abs(history_x[i]) <= TRACKPOINT_DRIFT_OFFSET_THRESHOLD) {
            sum_hist_x += history_x[i];
        } else {
            sum_hist_x = 100;
        }
    }
    int sum_hist_y = 0;
    for (int i = 0; i < TRACKPOINT_DRIFT_HIST_LENGTH; i++) {
        if (abs(history_y[i]) <= TRACKPOINT_DRIFT_OFFSET_THRESHOLD) {
            sum_hist_y += history_y[i];
        } else {
            sum_hist_y = 100;
        }
    }

    if (abs(sum_hist_x) <= TRACKPOINT_DRIFT_HIST_LENGTH * TRACKPOINT_DRIFT_OFFSET_THRESHOLD && sum_hist_x != 0) {
        mouse_report->x = 0;
    }
    if (abs(sum_hist_y) <= TRACKPOINT_DRIFT_HIST_LENGTH * TRACKPOINT_DRIFT_OFFSET_THRESHOLD && sum_hist_y != 0) {
        mouse_report->y = 0;
    }
}

// Flat multiplier on top of the SK6707's raw PS/2 deltas. Tune to taste in
// custom_config.h; 1.0 (the default) passes reports through unscaled.
#    ifndef TRACKPOINT_SENSITIVITY
#        define TRACKPOINT_SENSITIVITY 1.0
#    endif

// While the Nav layer is held, stick motion scrolls instead: this many
// counts of motion per wheel step. Lower = faster scrolling.
#    ifndef TRACKPOINT_SCROLL_DIVISOR
#        define TRACKPOINT_SCROLL_DIVISOR 8
#    endif

#    ifdef OLED_ENABLE
// oled.c: lets the OLED face follow the trackpoint with its eyes.
void miryoku_hud_pointer(int16_t x, int16_t y);
#    endif

report_mouse_t pointing_device_task_user(report_mouse_t mouse_report) {
    trackpoint_drift_detection(&mouse_report);

    // Remainders carry over between reports so slow pushes still scroll.
    static int16_t scroll_acc_x, scroll_acc_y;
    if (layer_state_is(U_NAV)) {
        scroll_acc_x += mouse_report.x;
        scroll_acc_y += mouse_report.y;
        mouse_report.h = scroll_acc_x / TRACKPOINT_SCROLL_DIVISOR;
        mouse_report.v = -scroll_acc_y / TRACKPOINT_SCROLL_DIVISOR;
        scroll_acc_x -= mouse_report.h * TRACKPOINT_SCROLL_DIVISOR;
        scroll_acc_y += mouse_report.v * TRACKPOINT_SCROLL_DIVISOR;
        mouse_report.x = mouse_report.y = 0;
        return mouse_report;
    }
    scroll_acc_x = scroll_acc_y = 0;

    if (TRACKPOINT_SENSITIVITY != 1) {
        mouse_report.x = (mouse_xy_report_t)CONSTRAIN_HID_XY((int32_t)(mouse_report.x * TRACKPOINT_SENSITIVITY));
        mouse_report.y = (mouse_xy_report_t)CONSTRAIN_HID_XY((int32_t)(mouse_report.y * TRACKPOINT_SENSITIVITY));
    }

#    ifdef OLED_ENABLE
    miryoku_hud_pointer(mouse_report.x, mouse_report.y);
#    endif

    return mouse_report;
}

#endif
