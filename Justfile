# TrackPoint (Sprintek SK6707 over PS/2) ported into Miryoku
# for a Holykeebs crkbd/rev1.
#
# Layout:
#   qmk_firmware/       Holykeebs QMK fork (the actual build tree)
#   miryoku_qmk/         upstream Miryoku snapshot (users/manna-harbour_miryoku
#                        source of truth -- edit the trackpoint port here)
#   miryoku-userspace/   QMK External Userspace overlay used to build it:
#                        mirrors users/manna-harbour_miryoku from miryoku_qmk,
#                        plus the crkbd/rev1 keymap glue (LAYOUT_miryoku) and
#                        qmk.json needed to register as a valid overlay.
#
# No global `qmk config` changes are made or required -- QMK_USERSPACE is
# passed per-invocation so this doesn't clobber the holykeebs-userspace
# overlay used for your other holykeebs builds.

qmk_dir := justfile_directory() / "qmk_firmware"
userspace := justfile_directory() / "miryoku-userspace"
target := "crkbd/rev1:manna-harbour_miryoku"
uf2 := "crkbd_rev1_manna-harbour_miryoku.uf2"

keymap_bin := justfile_directory() / ".venv-keymap-drawer/bin/keymap"
keymap_yaml := justfile_directory() / "miryoku-keymap.yaml"
keymap_svg := justfile_directory() / "miryoku-keymap.svg"
keymap_png := justfile_directory() / "miryoku-keymap.png"

default: build

# One-time (idempotent): symlink users/manna-harbour_miryoku into
# qmk_firmware/users/. GNU Make's `include` doesn't follow VPATH for
# Miryoku's own nested `include users/manna-harbour_miryoku/custom_rules.mk`
# line, so the directory needs to physically exist under qmk_firmware/users/
# too, not just in the overlay.
setup:
    mkdir -p {{ qmk_dir }}/users
    [ -L {{ qmk_dir }}/users/manna-harbour_miryoku ] || ln -s {{ userspace }}/users/manna-harbour_miryoku {{ qmk_dir }}/users/manna-harbour_miryoku

# Compile the firmware. Produces {{uf2}} in both qmk_firmware/ and
# miryoku-userspace/.
build: setup
    cd {{ qmk_dir }} && QMK_USERSPACE={{ userspace }} command make {{ target }}

# Build, then flash. Put ONE half into bootloader mode (reset button, or
# double-tap for boards wired that way) before running this -- it waits for
# the RPI-RP2 drive to appear, copies the firmware, then waits again so you
# can do the second half.
flash: setup
    cd {{ qmk_dir }} && QMK_USERSPACE={{ userspace }} command make {{ target }}:flash

clean:
    cd {{ qmk_dir }} && QMK_USERSPACE={{ userspace }} command make clean
    rm -f {{ qmk_dir }}/{{ uf2 }} {{ userspace }}/{{ uf2 }}

# Remove the setup symlink (leaves miryoku-userspace/qmk_firmware untouched).
teardown:
    rm -f {{ qmk_dir }}/users/manna-harbour_miryoku

# Render the layout diagram from miryoku-keymap.yaml into .svg and .png
# using keymap-drawer (installed in .venv-keymap-drawer/). The PNG step
# needs rsvg-convert (librsvg) on PATH.
docs:
    {{ keymap_bin }} draw {{ keymap_yaml }} > {{ keymap_svg }}
    rsvg-convert -z 2 {{ keymap_svg }} -o {{ keymap_png }}
