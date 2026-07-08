# my_keyboard

Trackpoint (Sprintek SK6707, PS/2) ported into Miryoku for a Holykeebs
crkbd/rev1. See [README.md](README.md) for layout, build, and flash
instructions (`just build` / `just flash`).

## Status

Build succeeds end-to-end for `crkbd/rev1:manna-harbour_miryoku` — verified
via both a direct `make` invocation and `just build`.

First on-hardware test (2026-07-07) failed three ways — left-half keys dead,
trackpoint dead, OLEDs dead — all traced to missing split-transport/
handedness defines (the PS/2 defines had been copied from the holykeebs
userspace but not the split ones):

- Split serial fell back to the `GENERIC_PROMICRO_RP2040` default **GP0**
  (this board's WS2812 pin) instead of the TRRS line **GP1** → the left
  (peripheral) half never talked to the master. Fixed with
  `SERIAL_USART_TX_PIN GP1`.
- No `MASTER_*` define → QMK defaulted to `MASTER_LEFT`, so the USB-plugged
  right half mapped itself as the *left* half (mirrored keymap) and never
  initialized the local trackpoint. Fixed with `MASTER_RIGHT` (+
  `USB_VBUS_PIN GP19`, `SPLIT_WATCHDOG_ENABLE`); `SPLIT_POINTING_ENABLE`/
  `POINTING_DEVICE_RIGHT` were dropped — the trackpoint now runs on the
  master, matching holykeebs' own single-trackpoint builds. USB must plug
  into the right half.
- The right OLED can never work with the trackpoint: PS/2 and OLED I2C share
  GP2/GP3 (hardware constraint, same in stock holykeebs firmware).
  `OLED_ENABLE` comes from the keyboard-level `"oled": true` in
  `keyboards/crkbd/info.json`.
- The left OLED additionally needed the pin hand-back ported from
  `users/holykeebs/holykeebs.c`: PS/2 init runs on both halves and, on the
  half without a trackpoint, fails and leaves GP2/GP3 muxed away from I2C.
  `keyboard_post_init_user()` in `pointing.c` now restores the I2C PAL modes
  when no local pointing device is present, bringing that half's OLED back.

## Files changed (in `miryoku_qmk/users/manna-harbour_miryoku/`, mirrored into `miryoku-userspace/`)

- **`pointing.c`** (new) — the trackpoint port: drift-correction logic
  adapted from Holykeebs' own `trackpoint.c`, feeding real cursor motion
  through `pointing_device_task_user()` into Miryoku's existing `U_MOUSE`
  layer.
- **`custom_config.h`** — PS/2 pin config (GP2/GP3, shared with the OLED's
  I2C on this board), remote-mode/init-delay tuning,
  `PS2_MOUSE_INVERT_X`/`PS2_MOUSE_INVERT_Y`, `SPLIT_POINTING_ENABLE`/
  `POINTING_DEVICE_RIGHT`, plus a keycode-compat shim (`KC_BTN1`→`MS_BTN1`,
  `KC_WH_U`→`MS_WHLU`, `RGB_TOG`→`UG_TOGG`, etc.) bridging Miryoku's old
  keycode names to this fork's renamed ones.
- **`custom_rules.mk`** — enables `POINTING_DEVICE_ENABLE`/`PS2_ENABLE`/
  `PS2_DRIVER=vendor`, adds `pointing.c` to `SRC`, and sets
  `SERIAL_DRIVER = vendor` (required for this board's split transport —
  normally set by `users/holykeebs/rules.mk`, which isn't in play here).
- **`manna-harbour_miryoku.c`** (core file, necessary edit) — fixed
  `key_overrides` from a pointer cast to a real array, required by modern
  QMK's `ARRAY_SIZE`-based introspection.
- **`config.h`** (core file, necessary edit) — removed
  `#define IGNORE_MOD_TAP_INTERRUPT`, which is gone upstream and now
  hard-errors if defined.

All of these compatibility fixes were needed only because `miryoku_qmk` is a
years-old snapshot being built against a very recent QMK tree — unrelated to
the trackpoint feature itself, but required to reach a real build. These
edits live in `miryoku_qmk/`'s own git checkout (a fork of
`manna-harbour/miryoku_qmk`) and should be committed there separately; this
outer repo only tracks the `miryoku-userspace/` overlay, the Justfile, and
docs (see `.gitignore`).

## Resolved

- **Global qmk config**: not needed. `QMK_USERSPACE` is passed
  per-invocation by the Justfile, so no global `qmk config` state is set —
  confirmed this doesn't clobber the separate holykeebs-userspace workflow.
- **Symlink**: `qmk_firmware/users/manna-harbour_miryoku` →
  `miryoku-userspace/users/manna-harbour_miryoku` is now created/removed by
  `just setup` / `just teardown` (documented in the README), rather than
  being an ad hoc untracked addition.

## Still to verify on hardware

`PS2_MOUSE_INVERT_X`/`PS2_MOUSE_INVERT_Y` in `custom_config.h` were set
based on the module's mounted orientation carried over from Holykeebs' own
config, but cursor direction hasn't been checked against the physical
device yet — flip either if the cursor moves backwards on that axis.
