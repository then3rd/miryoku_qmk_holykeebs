# TrackPoint (Sprintek SK6707 over PS/2) ported into Miryoku
# for a Holykeebs Corne (holykeebs/corne).
#
# Layout:
#   qmk_firmware/       Holykeebs QMK fork (the actual build tree). NOT tracked
#                        by this repo -- cloned on demand by `just deps` and
#                        pinned to the exact commit below, so a fresh checkout
#                        builds reproducibly.
#   miryoku-userspace/   QMK External Userspace overlay -- the source of truth,
#                        tracked in this repo. Holds the trackpoint port
#                        (pointing.c/oled.c/custom_*), the holykeebs/corne keymap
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
qmk_rev := "8c0653a4c1243110712fb6ab5fa8229d912403a1"
qmk_branch := "hk-master"

qmk_dir := justfile_directory() / "qmk_firmware"
userspace := justfile_directory() / "miryoku-userspace"
target := "holykeebs/corne:manna-harbour_miryoku"
uf2 := "holykeebs_corne_manna-harbour_miryoku.uf2"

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

# Build, then flash `halves` halves (default 2; `just flash 1` for one).
# For each half: waits for the RPI-RP2 bootloader drive to appear, mounts it
# via udisksctl if nothing has auto-mounted it, copies the firmware, and
# waits for the drive to vanish (the RP2040 reboots) before the next half.
# Enter the bootloader by double-tapping reset, or holding the outer
# top-row key (Q / P) while plugging in. Do the right (USB) half first.
flash halves="2": build
    #!/usr/bin/env bash
    set -euo pipefail
    uf2="{{ qmk_dir }}/{{ uf2 }}"
    find_dev() { lsblk -nrpo PATH,LABEL | awk '$2 == "RPI-RP2" { print $1; exit }'; }
    mountpoint_of() { lsblk -no MOUNTPOINT "$1" | sed '/^$/d' | head -n1; }
    for i in $(seq 1 {{ halves }}); do
        echo "==> [$i/{{ halves }}] waiting for a half in bootloader mode (RPI-RP2 drive)..."
        dev=""
        until [ -n "$dev" ]; do dev=$(find_dev); [ -n "$dev" ] || sleep 0.3; done
        mnt=$(mountpoint_of "$dev")
        if [ -z "$mnt" ]; then
            echo "==> mounting $dev"
            # Tolerate a race with a desktop automounter grabbing it first.
            udisksctl mount --no-user-interaction -b "$dev" >/dev/null || true
            mnt=$(mountpoint_of "$dev")
        fi
        if [ -z "$mnt" ]; then
            echo "error: could not mount $dev (try: udisksctl mount -b $dev)" >&2
            exit 1
        fi
        echo "==> flashing $uf2 -> $mnt"
        # The RP2040 reboots as soon as the last block lands, so the flush
        # may race the device disappearing -- that's success, not failure.
        cp "$uf2" "$mnt/"
        sync -f "$mnt" 2>/dev/null || true
        while [ -n "$(find_dev)" ]; do sleep 0.3; done
        echo "==> [$i/{{ halves }}] done"
    done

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
