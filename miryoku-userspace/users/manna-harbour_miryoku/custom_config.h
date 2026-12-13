// Copyright 2019 Manna Harbour
// https://github.com/manna-harbour/miryoku

// This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 2 of the License, or (at your option) any later version. This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with this program. If not, see <http://www.gnu.org/licenses/>.

#pragma once

// Holykeebs TrackPoint module (Sprintek SK6707 over PS/2), right half of a
// corne choc (holykeebs/corne, RP2040). Pin/mode choices carried over from
// https://github.com/holykeebs/qmk-userspace users/holykeebs/config.h,
// which documents this exact module.

// The PS/2 CLOCK and DATA lines double as the OLED's I2C1 SCL/SDA on the Pro
// Micro RP2040 footprint (GP2 = data/SDA, GP3 = clock/SCL). The RP2040 PIO
// PS/2 driver additionally requires clock == data + 1.
#define PS2_DATA_PIN GP2
#define PS2_CLOCK_PIN GP3

// The default streaming mode is flaky on the SK6707; remote mode polls
// instead and is reliable.
#define PS2_MOUSE_USE_REMOTE_MODE

// Split transport can also use a PIO block (SERIAL_DRIVER = vendor uses
// PIO0); keep PS/2 off that one so they don't collide.
#define PS2_PIO_USE_PIO1

// Start polling sooner after a reset.
#define PS2_MOUSE_INIT_DELAY 500

// Matches the module's mounted orientation; flip either if the cursor moves
// backwards on that axis.
#define PS2_MOUSE_INVERT_X
#define PS2_MOUSE_INVERT_Y

// pointing.c: multiplier on the raw trackpoint deltas (default 1.0).
#define TRACKPOINT_SENSITIVITY 2.0

// pointing.c: hold Nav to scroll with the stick; counts per wheel step.
#define TRACKPOINT_SCROLL_DIVISOR 8

// Split transport: on the Sea-Picro/holykeebs Corne the TRRS data line is
// GP1. Without this the promicro-RP2040 default (GP0) is used, which is this
// board's WS2812 RGB pin — the halves never talk.
#define SERIAL_USART_TX_PIN GP1

// The trackpoint is on the right half, and USB must plug into it (holykeebs
// convention: master = trackpoint half). The master runs the pointing device
// directly, so no SPLIT_POINTING_ENABLE/POINTING_DEVICE_RIGHT — this matches
// holykeebs' own single-trackpoint builds.
#define MASTER_RIGHT

// Reliable master detection on the Sea-Picro.
#define USB_VBUS_PIN GP19

// Recover the peripheral if the link hiccups.
#define SPLIT_WATCHDOG_ENABLE
#define SPLIT_WATCHDOG_TIMEOUT 3000

// The only OLED is on the left (peripheral) half — the trackpoint occupies
// the right half's OLED spot. Sync layer state over the split so oled.c can
// show the active layer there.
#define SPLIT_LAYER_STATE_ENABLE

// oled.c's status display: sync input activity so the left OLED knows when
// you're idle (the face dozes off, and the screen times out correctly even
// when only the right half is being used), and a user RPC through which the
// master pushes keystrokes / WPM / mods / caps word / trackpoint motion.
#define SPLIT_ACTIVITY_ENABLE
#define SPLIT_TRANSACTION_IDS_USER FW_SYNC, HUD_SYNC

// fw_sync.c: the master streams its own image to the left half over TRRS.
// FW_SYNC is listed first so adding user RPCs doesn't shift its ID (changing
// SPLIT_*_ENABLE features still does — then flash both halves over USB).
// Room for a 64-byte chunk plus header.
#define RPC_M2S_BUFFER_SIZE 80

// Parity with holykeebs: don't clamp high trackpoint deltas.
#define MOUSE_EXTENDED_REPORT
#define WHEEL_EXTENDED_REPORT

// manna-harbour_miryoku.c and miryoku_babel/ were written against an older
// QMK snapshot; this holykeebs fork has since renamed these keycodes
// upstream. Shim the old names back in rather than patching Miryoku's core
// files.
#define KC_BTN1 MS_BTN1
#define KC_BTN2 MS_BTN2
#define KC_BTN3 MS_BTN3
#define KC_MS_U MS_UP
#define KC_MS_D MS_DOWN
#define KC_MS_L MS_LEFT
#define KC_MS_R MS_RGHT
#define KC_WH_U MS_WHLU
#define KC_WH_D MS_WHLD
#define KC_WH_L MS_WHLL
#define KC_WH_R MS_WHLR
#define RGB_TOG UG_TOGG
#define RGB_MOD UG_NEXT
#define RGB_HUI UG_HUEU
#define RGB_SAI UG_SATU
#define RGB_VAI UG_VALU

