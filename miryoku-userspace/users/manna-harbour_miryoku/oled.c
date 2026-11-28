// OLED status display for the Miryoku trackpoint build.
//
// The holykeebs QMK fork compiles the stock Corne OLED code out whenever
// POINTING_DEVICE_ENABLE is defined (keyboards/holykeebs/corne/corne.c), expecting its
// own userspace oled.c to take over — which this build doesn't use. Without
// a replacement the driver initializes but nothing is ever drawn, so the
// display stays blank. Only the left half has an OLED (the trackpoint
// occupies the right half's spot); it's the peripheral, so the current layer
// reaches it via SPLIT_LAYER_STATE_ENABLE (custom_config.h).

#include QMK_KEYBOARD_H
#include "manna-harbour_miryoku.h"

#ifdef OLED_ENABLE

static const char *layer_names[] = {
#define MIRYOKU_X(LAYER, STRING) STRING,
MIRYOKU_LAYER_LIST
#undef MIRYOKU_X
};

bool oled_task_user(void) {
    uint8_t layer = get_highest_layer(layer_state | default_layer_state);
    oled_write_P(PSTR("Layer: "), false);
    if (layer < ARRAY_SIZE(layer_names)) {
        oled_write_ln(layer_names[layer], false);
    } else {
        oled_write_ln("?", false);
    }
    return false;
}

#endif
