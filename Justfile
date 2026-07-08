# TrackPoint (Sprintek SK6707 over PS/2) ported into Miryoku
# for a Holykeebs crkbd/rev1.
#
# Layout:
#   qmk_firmware/       Holykeebs QMK fork (the actual build tree). NOT tracked
#                        by this repo -- cloned on demand by `just deps` and
#                        pinned to the exact commit below, so a fresh checkout
#                        builds reproducibly.
#   miryoku-userspace/   QMK External Userspace overlay -- the source of truth,
#                        tracked in this repo. Holds the trackpoint port
#                        (pointing.c/oled.c/custom_*), the crkbd/rev1 keymap
#                        glue (LAYOUT_miryoku), and the qmk.json that registers
#                        it as a valid overlay. Edit the trackpoint port here.
#
# No global `qmk config` changes are made or required -- QMK_USERSPACE is
# passed per-invocation so this doesn't clobber the holykeebs-userspace
# overlay used for your other holykeebs builds.

# Pinned qmk_firmware source. Bump qmk_rev deliberately (and re-test) when you
# want a newer Holykeebs QMK; a fresh clone always checks out exactly this.
#
# Override qmk_rev to build against something else, e.g. the branch tip:
#   just qmk_rev=latest build      # track the current tip of qmk_branch
#   just latest                    # shorthand for the above
#   just qmk_rev=<sha> build        # some other specific commit
# The special value "latest" means origin/{{qmk_branch}} (re-fetched each run).
qmk_repo := "https://github.com/holykeebs/qmk_firmware"
qmk_rev := "ac473b73b07cb154a4c4c195ddbff42147f4f54d"
qmk_branch := "hk-master"

qmk_dir := justfile_directory() / "qmk_firmware"
userspace := justfile_directory() / "miryoku-userspace"
target := "crkbd/rev1:manna-harbour_miryoku"
uf2 := "crkbd_rev1_manna-harbour_miryoku.uf2"

keymap_bin := justfile_directory() / ".venv-keymap-drawer/bin/keymap"
keymap_yaml := justfile_directory() / "miryoku-keymap.yaml"
keymap_svg := justfile_directory() / "miryoku-keymap.svg"
keymap_png := justfile_directory() / "miryoku-keymap.png"

default: build

# One-time (idempotent): clone the pinned Holykeebs QMK tree into
# qmk_firmware/ if it isn't already there, check out the pinned commit, and
# init its nested submodules (ChibiOS, etc.). This is what makes a fresh
# checkout of this repo build without any manual clone step.
deps:
    #!/usr/bin/env bash
    set -euo pipefail
    if [ ! -e "{{ qmk_dir }}/.git" ]; then
        echo "==> cloning {{ qmk_repo }} into qmk_firmware/"
        git clone "{{ qmk_repo }}" "{{ qmk_dir }}"
    fi
    cd "{{ qmk_dir }}"
    if [ "{{ qmk_rev }}" = "latest" ]; then
        echo "==> updating qmk_firmware to latest origin/{{ qmk_branch }}"
        git fetch origin "{{ qmk_branch }}"
        git checkout --detach FETCH_HEAD
    elif [ "$(git rev-parse HEAD)" != "{{ qmk_rev }}" ]; then
        echo "==> checking out pinned qmk_firmware commit {{ qmk_rev }}"
        git fetch --all --tags
        git checkout --detach "{{ qmk_rev }}"
    fi
    echo "==> syncing qmk_firmware submodules"
    git submodule update --init --recursive

# One-time (idempotent): symlink users/manna-harbour_miryoku into
# qmk_firmware/users/. GNU Make's `include` doesn't follow VPATH for
# Miryoku's own nested `include users/manna-harbour_miryoku/custom_rules.mk`
# line, so the directory needs to physically exist under qmk_firmware/users/
# too, not just in the overlay.
setup: deps
    mkdir -p {{ qmk_dir }}/users
    ln -sfn {{ userspace }}/users/manna-harbour_miryoku {{ qmk_dir }}/users/manna-harbour_miryoku

# Compile the firmware. Produces {{uf2}} in both qmk_firmware/ and
# miryoku-userspace/.
build: setup
    cd {{ qmk_dir }} && QMK_USERSPACE={{ userspace }} command make {{ target }}

# Build against the current tip of {{qmk_branch}} instead of the pinned
# commit (updates qmk_firmware to origin/{{qmk_branch}} first). One-off: does
# not edit the pin in this file. Same for flash: `just latest flash`.
latest recipe="build":
    just qmk_rev=latest {{ recipe }}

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
