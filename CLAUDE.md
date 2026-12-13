Trackpoint (Sprintek SK6707, PS/2) ported into Miryoku for a Holykeebs
Corne (`holykeebs/corne`). See [README.md](README.md) for layout, build, and flash
instructions (`just build` / `just flash`).

## Rules

- **Keep changes minimal; measure invasiveness by diff size.** Make the
  smallest change that does what was asked: no new directories, wrapper
  files, or extra include layers unless the user asks for them.
- **Customizations go in Miryoku's own hooks.** `custom_config.h` and
  `custom_rules.mk` are Miryoku's designated customization files (upstream
  ships them empty), so put settings there directly. New source files sit
  beside `oled.c`/`pointing.c` and are added to `SRC` in `custom_rules.mk`.
- **A direct one-line edit to a Miryoku file beats a workaround.** The four
  existing edits (see "Files changed") are the right fix. Don't replace them
  with symbol-renaming wrappers, copied layer macros, or `post_config.h`
  `#undef` chains to keep Miryoku files "pristine". That was tried on
  2026-11-27 and reverted: 18 files changed to remove 3 lines.

## Status

Build succeeds end-to-end for `holykeebs/corne:manna-harbour_miryoku` —
verified via `just build` against the pinned `qmk_rev` (hk-master
`8c0653a4c1`, bumped 2026-11-27).

That bump crossed the fork's "move the holykeebs Corne to
keyboards/holykeebs/corne" refactor: `keyboards/crkbd` went back to stock
upstream (whose `crkbd/rev1` is not this RP2040 board), so the target moved
from `crkbd/rev1` to `holykeebs/corne` (same matrix, USB VID/PID and
layout). Two consequences for the overlay:

- The keymap glue lives at
  `miryoku-userspace/keyboards/holykeebs/corne/keymaps/manna-harbour_miryoku/`
  and gained a `rules.mk` with `USER_NAME = manna-harbour_miryoku` — the new
  board `rules.mk` forces `USER_NAME = holykeebs`; the keymap's `rules.mk`
  is read later and wins.
- `qmk.json` must pass QMK's schema or the whole overlay is silently
  ignored (symptom: make treats the keymap name as a target and builds every
  in-tree keymap). Keymap names with `-` are invalid in `build_targets`, so
  it's left empty.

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
- OLED (only the left half has one; the trackpoint occupies the right
  half's spot): `OLED_ENABLE` comes from the keyboard-level `"oled": true`
  in the board's `keyboard.json`, but the holykeebs fork compiles the stock
  Corne OLED rendering out whenever `POINTING_DEVICE_ENABLE` is defined
  (now `keyboards/holykeebs/corne/corne.c`), expecting its own userspace `oled.c` — which
  this build doesn't use. So the driver initialized but nothing was ever
  drawn. Fixed with our own `oled.c` (layer-name display, added to `SRC` in
  `custom_rules.mk`) plus `SPLIT_LAYER_STATE_ENABLE` so the peripheral left
  half knows the active layer. `oled.c` has since grown into a status HUD
  (reactive face, mods, WPM, uptime, keypress count, build info); it picks
  the face's expression, and `face.c`/`face.h` draw it (`face_render()`,
  rotated by `FACE_ROTATION`, default 90° CW). Master-only
  state (keypresses, WPM, mods, caps word, trackpoint direction) reaches the
  peripheral through a user RPC (`SPLIT_TRANSACTION_IDS_USER HUD_SYNC`, sent
  on change + 1 s heartbeat from `housekeeping_task_user`);
  `SPLIT_ACTIVITY_ENABLE` drives the idle/sleep face and the OLED timeout.
  `oled.c` owns `process_record_user`/`keyboard_post_init_user`/
  `housekeeping_task_user` — extend those there rather than redefining them.
  `pointing.c` calls `miryoku_hud_pointer()` for the eye-tracking. Note the fork's `ps2_mouse.c` skips PS/2 init
  on the non-master half (`side_has_trackpoint()`), so GP2/GP3 are never
  seized on the left — no pin hand-back needed (an earlier attempt at one
  was a no-op and has been removed).

## Files changed (in `miryoku-userspace/users/manna-harbour_miryoku/` — the tracked source of truth)

- **`pointing.c`** (new) — the trackpoint port: drift-correction logic
  adapted from Holykeebs' own `trackpoint.c`, feeding real cursor motion
  through `pointing_device_task_user()` into Miryoku's existing `U_MOUSE`
  layer. While `U_NAV` is held, stick motion becomes wheel scroll instead
  (`TRACKPOINT_SCROLL_DIVISOR` counts per step, remainder carried over).
- **`fw_sync.c`/`fw_sync.h`** (new) — updates the left half over TRRS: the
  master streams its own flash image over the `FW_SYNC` user RPC when the
  halves' CRCs differ (protocol in the file's header comment). Hooked in
  from `oled.c`'s `keyboard_post_init_user`/`housekeeping_task_user`, so it
  needs `OLED_ENABLE` (`#error` otherwise). `commit_image()` must stay free
  of flash-resident calls (check with `objdump`). The master also re-pings
  the split watchdog every second: QMK pings only once, so a left half that
  reboots quickly would otherwise reset every 3 s (flickering OLED, flashing
  LEDs). Verified on hardware 2026-11-28. Bootstrap once with
  `just flash 2`; after that `just flash` (default: 1 half) is enough.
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
- **`rules.mk`** (core file, necessary edit) — the two `include
  users/manna-harbour_miryoku/…` lines now use `$(USER_PATH)/…`. Make's
  `include` ignores `VPATH`, so the QMK-root-relative path only worked via a
  symlink inside `qmk_firmware/users/`; `USER_PATH` already points at the
  overlay, so `qmk_firmware/` stays untouched.
- **`miryoku_babel/miryoku_layer_alternatives.h`** (core file, deliberate
  layout tweak — *not* a compat fix) — swapped the first two right-thumb
  keys of the active `MOUSE` layer from `KC_BTN2, KC_BTN1` to
  `KC_BTN1, KC_BTN2`, so the inner thumb is left-click. Only the default
  `MIRYOKU_ALTERNATIVES_MOUSE` variant was changed; the unused `_VI` /
  `_INVERTEDT` (and all `_FLIP`) variants are untouched.

All of these compatibility fixes were needed only because the Miryoku
userspace is a years-old snapshot being built against a very recent QMK tree
— unrelated to the trackpoint feature itself, but required to reach a real
build.

These edits live in the tracked `miryoku-userspace/` overlay, which is now
the single source of truth for the userspace (edit it directly). The
`qmk_firmware/` build tree is not tracked — `just deps` clones it and pins it
to the exact `qmk_rev` commit in the `Justfile`; a fresh checkout of this
repo builds with no manual clone step. This outer repo tracks the
`miryoku-userspace/` overlay, the Justfile, and docs (see `.gitignore`).


## Layout diagram

`just docs` renders the layout diagram from `miryoku-keymap.yaml` into
`miryoku-keymap.svg` and `miryoku-keymap.png` using
[keymap-drawer](https://github.com/caksoylar/keymap-drawer) (installed in
the `.venv-keymap-drawer/` virtualenv). The PNG step needs `rsvg-convert`
(librsvg) on `PATH`. The venv was created at another path and moved, so its
`bin/keymap` shebang is dead; the Justfile runs `python -m keymap_drawer`
from the venv instead.

`just print [letter|a4] [8|4|2|1]` (options in any order; `just print-all
[paper]` does every layers-per-page variant) renders printouts:
`miryoku-keymap-print.pdf`/`.svg` for the default 8-per-page sheet,
`miryoku-keymap-print-{4,2,1}up.pdf` for the multi-page ones. keymap-drawer
runs once per page (`-s` with that page's layers, `n_columns` and a
`page i/N` footer appended to a temp copy of the config), and
`rsvg-convert` merges the page SVGs into one PDF, picking whichever
orientation prints biggest. Single-column pages get a short footer, since the
long one is wider than one layer and gets clipped. Each page is the same yaml drawn with the
`miryoku-keymap-print.yaml` draw config (2 columns, flat outlined keys, dark
legends for B&W printers, dated footer), with 8 layers (`Tap` is left out —
it's Base without holds). The yaml's own `draw_config` overrides `-c`
settings, which is why the print config flattens key sides with CSS rather
than `draw_key_sides: false`. Each layer's activating thumb key is marked
`type: held` in the yaml, so it's shaded in both outputs.

`miryoku-keymap.yaml` is hand-authored (keymap-drawer can't parse Miryoku's
`INTROSPECTION_KEYMAP_C`-generated keymap), so it is **not** derived from the
firmware — keep it in sync by hand when the layers change. It uses a
`3x5_3` `ortho_layout` (not the exact Corne physical layout) and mirrors the
standard Miryoku QWERTY layers plus this build's mouse-button swap (see
above).

`just print i3 [...]` draws `i3-keymap.yaml` instead (same options, outputs
`i3-keymap-print*.pdf`, every layer in the file): a cheat sheet of the i3/
rofi/polybar bindings from `~/repos/arch-install` (`home/dot_config/i3/config`,
rofi defaults, `polybar/config.ini`), one "layer" per chord. Also
hand-authored — update it when those configs or the Miryoku layers change.

## Git LFS

`*.png` and `*.pdf` are tracked with Git LFS (`.gitattributes`). History was
rewritten on 2026-11-27 with `git lfs migrate import --include="*.png,*.pdf"`
to convert the old PNG commits; the pre-migration history is kept on the
local `backup/pre-lfs` branch.

## Resolved

- **Global qmk config**: not needed. `QMK_USERSPACE` is passed
  per-invocation by the Justfile, so no global `qmk config` state is set —
  confirmed this doesn't clobber the separate holykeebs-userspace workflow.
- **Symlink**: no longer needed. The old `just setup` symlink into
  `qmk_firmware/users/` was replaced by the `$(USER_PATH)` edit in
  `rules.mk` (see "Files changed"); `setup`/`teardown` are gone.

## Still to verify on hardware

`PS2_MOUSE_INVERT_X`/`PS2_MOUSE_INVERT_Y` in `custom_config.h` were set
based on the module's mounted orientation carried over from Holykeebs' own
config, but cursor direction hasn't been checked against the physical
device yet — flip either if the cursor moves backwards on that axis.
