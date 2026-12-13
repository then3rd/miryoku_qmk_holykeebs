Holykeebs Corne Choc (`holykeebs/corne`) split keyboard running Miryoku, with the
Holykeebs TrackPoint module (Sprintek SK6707, PS/2, mounted on the right half)
ported in so it drives real cursor motion through Miryoku's existing
`U_MOUSE` layer.

## Layout

- **`qmk_firmware/`** — Holykeebs' QMK fork; the actual build tree. **Not
  tracked in this repo** — `just deps` clones it and checks out the exact
  commit pinned in the `Justfile` (`qmk_rev`), so a fresh checkout builds
  reproducibly with no manual clone step. Delete the directory and the next
  build re-fetches it.
- **`miryoku-userspace/`** — a [QMK External Userspace](https://docs.qmk.fm/newbs_external_userspace)
  overlay, tracked in this repo, that is built against `qmk_firmware`. This is
  the **source of truth** for the userspace, including the trackpoint port
  (`pointing.c`) and OLED code (`oled.c`) — edit it here. It also carries the
  bits an external overlay needs that don't belong in the userspace itself:
  - `qmk.json` — registers this directory as a valid overlay
    (`userspace_version` + an empty `build_targets`). QMK's schema rejects
    hyphens in keymap names there, and if `qmk.json` fails validation QMK
    silently ignores the whole overlay (the build then can't find the
    keymap). So `manna-harbour_miryoku` isn't listed; the `Justfile` passes
    the target itself.
  - `keyboards/holykeebs/corne/keymaps/manna-harbour_miryoku/` — `config.h`
    defining `LAYOUT_miryoku(...)` in terms of the board's native
    `LAYOUT_split_3x5_3` (Miryoku expects every keyboard to provide this
    macro), a copyright-header-only `keymap.c` stub (Miryoku generates the
    real keymap via its `INTROSPECTION_KEYMAP_C` mechanism), and a `rules.mk`
    that sets `USER_NAME = manna-harbour_miryoku`. The board's own `rules.mk`
    forces `USER_NAME = holykeebs`, which would otherwise pull in the
    Holykeebs userspace instead of Miryoku.

## Building / flashing

Requires [`just`](https://just.systems/) and `git`.

```
just build          # compile only
just flash          # compile, then wait for the RP2040 bootloader and flash
                    # the right half (the left updates itself over TRRS)
just clean
```

The very first `just build` on a fresh checkout runs `just deps`
automatically: it clones the pinned Holykeebs `qmk_firmware` into
`qmk_firmware/` and initializes its submodules (ChibiOS, etc.). That first
run needs network access and takes a while; subsequent builds are offline and
fast. Nothing else needs to be cloned by hand.

By default the build uses the exact `qmk_firmware` commit pinned in the
`Justfile` (`qmk_rev`) — reproducible and offline. To build against the
current tip of `hk-master` instead (fetches the latest each time):

```
just latest              # = just qmk_rev=latest build
just latest flash        # same, then flash
just qmk_rev=<sha> build  # or any other specific commit
```

`just latest` is a one-off override — it moves `qmk_firmware/` to the branch
tip but doesn't change the pin in the `Justfile`. To make a newer commit the
default, bump `qmk_rev` there deliberately (and re-test).

**USB goes into the right half.** The firmware pins the master to the right
(trackpoint) half via `MASTER_RIGHT`, matching Holykeebs' own convention —
plugged into the left half, the keymap mirrors and the trackpoint won't run.

**Only the left half has an OLED** — the trackpoint occupies the right
half's OLED spot (its PS/2 lines use the same GP2/GP3 pins as the OLED I2C
bus). The left OLED is a status display rendered by the userspace's own
`oled.c` (the holykeebs QMK fork compiles the stock Corne OLED code out
whenever a pointing device is enabled, so without this file the display
initializes but stays blank):

- a reactive face: it smiles while you type, grins when you type fast,
  shouts during Caps Word / Caps Lock, follows the trackpoint with its eyes,
  winks on the Fun layer, blinks now and then, and dozes off after 20 s idle
- active layer, with held/one-shot mods (`S C A G`) shown inverted
- WPM with a bar graph
- uptime (the keyboard has no clock, so it can't show the time of day)
- a line that rotates every 3 s between keypresses since power-on, build
  date/time, QMK commit, and userspace commit (`*` = built from uncommitted
  changes)

The left half is the split peripheral, so the master (right) half sends its
state over the TRRS link (a user split RPC, `HUD_SYNC`).

No global `qmk config` changes are made — `QMK_USERSPACE` is passed
per-invocation, so this won't interfere with the `holykeebs-userspace`
overlay used for other Holykeebs boards.

### Flashing a split board

`just flash` builds, then waits for a half in bootloader mode (the `RPI-RP2`
mass storage drive), mounts it with `udisksctl` if nothing else has
auto-mounted it, copies the firmware, and waits for the half to reboot.

**Only the right (USB) half needs flashing.** On boot it compares firmware
with the left half over the TRRS cable and, if they differ, sends its own
across (`fw_sync.c`). The left OLED shows `updating fw nn%`, then the left
half reboots on the new firmware. Unplugging mid-transfer is harmless.

`just flash 2` flashes both halves over USB. Use it:

- once, to get `fw_sync.c` onto the left half,
- after changing split features (`SPLIT_*_ENABLE`, RPC buffer sizes),
- to recover a left half that won't boot.

To enter the bootloader on a half, double-tap its reset button quickly, or
hold the outer top-row key (Q on the left, P on the right) while plugging
USB into that half. On the right (USB) half you can also hold Nav and
double-tap Boot. For `just flash 2`, flash the right half first, then move
the cable to the left half, and move it back to the right half when you're
done.

### First-time setup

`just build`/`just flash` both depend on **`deps`**, which clones the pinned
`qmk_firmware` (see above) if it's missing, checks out the pinned commit, and
runs `git submodule update --init --recursive`. Idempotent — safe to re-run.
Nothing is added to `qmk_firmware/`: the overlay is passed in via
`QMK_USERSPACE` on each invocation.

## Keymap diagram / printout

```
just docs         # miryoku-keymap.svg + .png (screen diagram)
just print        # miryoku-keymap-print.pdf: all 8 layers on one page
just print 4      # miryoku-keymap-print-4up.pdf: 4 layers/page, 2 pages
just print 2      # miryoku-keymap-print-2up.pdf: 2 layers/page, 4 pages
just print 1      # miryoku-keymap-print-1up.pdf: 1 layer/page, 8 pages (near keycap size)
just print a4 2   # add `a4` for A4 paper (default US letter); options go in any order
just print-all    # all four variants (`just print-all a4` for A4)
just print i3     # i3-keymap-print.pdf: i3/rofi/polybar cheat sheet (takes the same options)
```

All of these are drawn from the hand-written `miryoku-keymap.yaml` with
[keymap-drawer](https://github.com/caksoylar/keymap-drawer) (in
`.venv-keymap-drawer/`) and need `rsvg-convert` (librsvg). The printouts show
the layers in black and white, with the thumb key you hold for each layer
shaded. The `i3` sheet comes from `i3-keymap.yaml` instead: one diagram per
chord (Super, Super+Nav, workspaces, resize, mouse/polybar, media, Ctrl+Alt,
rofi), with the keys to hold shaded and each key labelled with what it does. Each variant picks portrait or landscape, whichever prints it
largest.

The generated PNG/PDF files are stored with [Git LFS](https://git-lfs.com/)
(see `.gitattributes`). Run `git lfs install` once before cloning or pulling.

## What was ported

- **`pointing.c`** (new) — the trackpoint port: drift-correction logic
  adapted from Holykeebs' own `users/holykeebs/trackpoint.c`, feeding real
  cursor motion through `pointing_device_task_user()` into Miryoku's
  existing `U_MOUSE` layer (buttons/scroll already worked there). Holding
  Nav (Space) turns stick motion into scrolling
  (`TRACKPOINT_SCROLL_DIVISOR` sets the speed).
- **`custom_config.h`** — PS/2 pin config (GP2/GP3, shared with the OLED's
  I2C on this board), remote-mode/init-delay tuning,
  `PS2_MOUSE_INVERT_X`/`PS2_MOUSE_INVERT_Y`, `SPLIT_POINTING_ENABLE` /
  `POINTING_DEVICE_RIGHT`, and a keycode-compatibility shim (`KC_BTN1` →
  `MS_BTN1`, `KC_WH_U` → `MS_WHLU`, `RGB_TOG` → `UG_TOGG`, etc.) bridging
  Miryoku's old keycode names to this QMK fork's renamed ones.
- **`custom_rules.mk`** — enables `POINTING_DEVICE_ENABLE` / `PS2_ENABLE` /
  `PS2_DRIVER=vendor`, adds `pointing.c` to `SRC`, and sets
  `SERIAL_DRIVER = vendor` (`holykeebs/corne` has no soft-serial pin wired — it's
  built to always take the vendor PIO driver, normally set by
  `users/holykeebs/rules.mk`, which isn't in play when building Miryoku).

The following were necessary compatibility fixes, unrelated to the
trackpoint feature itself — the Miryoku userspace is a years-old snapshot
being built against a current QMK tree:

- **`manna-harbour_miryoku.c`** — `key_overrides` changed from a pointer
  cast to a real array (`ARRAY_SIZE` in modern QMK's introspection code
  requires an actual array type).
- **`config.h`** — removed `#define IGNORE_MOD_TAP_INTERRUPT`, which no
  longer exists upstream and now hard-errors if defined.
- **`rules.mk`** — the `include users/manna-harbour_miryoku/…` lines use
  `$(USER_PATH)/…` instead, so the overlay builds without a symlink in
  `qmk_firmware/users/`.

## To verify on hardware

`PS2_MOUSE_INVERT_X` / `PS2_MOUSE_INVERT_Y` in `custom_config.h` were set
based on the module's mounted orientation carried over from Holykeebs' own
config, but cursor direction hasn't been checked against the physical
device yet — flip either if the cursor moves backwards on that axis.
