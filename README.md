Holykeebs Corne Choc (crkbd/rev1) split keyboard running Miryoku, with the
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
    (`userspace_version` + a `build_targets` entry; QMK's schema requires
    hyphen-free keymap names in `build_targets`, so it points at the
    pre-existing `via` keymap rather than `manna-harbour_miryoku` — this
    doesn't affect what actually gets built).
  - `keyboards/crkbd/keymaps/manna-harbour_miryoku/` — `config.h` defining
    `LAYOUT_miryoku(...)` in terms of crkbd's native `LAYOUT_split_3x5_3`
    (Miryoku expects every keyboard to provide this macro), plus a
    copyright-header-only `keymap.c` stub (Miryoku generates the real keymap
    via its `INTROSPECTION_KEYMAP_C` mechanism).

## Building / flashing

Requires [`just`](https://just.systems/) and `git`.

```
just build          # compile only
just flash          # compile, then wait for the RP2040 bootloader and flash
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
bus). The left OLED shows the active Miryoku layer, rendered by the
userspace's own `oled.c`: the holykeebs QMK fork compiles the stock crkbd
OLED code out whenever a pointing device is enabled, so without this file
the display initializes but stays blank.

No global `qmk config` changes are made — `QMK_USERSPACE` is passed
per-invocation, so this won't interfere with the `holykeebs-userspace`
overlay used for other Holykeebs boards.

### Flashing a split board

`just flash` waits for a device in bootloader mode (the `RPI-RP2` mass
storage drive), copies the firmware, then waits again. Put one half into
bootloader mode (reset button / boot-select per that half's reset method),
let it flash, then repeat for the other half — no need to re-run the
command, it keeps waiting between halves.

### First-time setup

`just build`/`just flash` both depend on `setup`, which itself depends on
`deps`:

- **`deps`** clones the pinned `qmk_firmware` (see above) if it's missing,
  checks out the pinned commit, and runs `git submodule update --init
  --recursive`. Idempotent — safe to re-run.
- **`setup`** symlinks `qmk_firmware/users/manna-harbour_miryoku` → the
  overlay's copy. This is needed because GNU Make's `include` directive
  doesn't consult `VPATH` for missing files, and Miryoku's own `rules.mk`
  does `include users/manna-harbour_miryoku/custom_rules.mk` as a path
  relative to the QMK root rather than to itself — so that directory has to
  physically exist under `qmk_firmware/users/` even when building from an
  external overlay. The link is (re)pointed on every `setup` with `ln -sfn`,
  so it self-heals if the repo is moved or renamed. `just teardown` removes
  it.

## What was ported

- **`pointing.c`** (new) — the trackpoint port: drift-correction logic
  adapted from Holykeebs' own `users/holykeebs/trackpoint.c`, feeding real
  cursor motion through `pointing_device_task_user()` into Miryoku's
  existing `U_MOUSE` layer (buttons/scroll already worked there).
- **`custom_config.h`** — PS/2 pin config (GP2/GP3, shared with the OLED's
  I2C on this board), remote-mode/init-delay tuning,
  `PS2_MOUSE_INVERT_X`/`PS2_MOUSE_INVERT_Y`, `SPLIT_POINTING_ENABLE` /
  `POINTING_DEVICE_RIGHT`, and a keycode-compatibility shim (`KC_BTN1` →
  `MS_BTN1`, `KC_WH_U` → `MS_WHLU`, `RGB_TOG` → `UG_TOGG`, etc.) bridging
  Miryoku's old keycode names to this QMK fork's renamed ones.
- **`custom_rules.mk`** — enables `POINTING_DEVICE_ENABLE` / `PS2_ENABLE` /
  `PS2_DRIVER=vendor`, adds `pointing.c` to `SRC`, and sets
  `SERIAL_DRIVER = vendor` (`crkbd/rev1` has no soft-serial pin wired — it's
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

## To verify on hardware

`PS2_MOUSE_INVERT_X` / `PS2_MOUSE_INVERT_Y` in `custom_config.h` were set
based on the module's mounted orientation carried over from Holykeebs' own
config, but cursor direction hasn't been checked against the physical
device yet — flip either if the cursor moves backwards on that axis.
