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

# Run via the venv's python rather than its `keymap` script: the venv was
# created elsewhere and moved, so the script's shebang points at a dead path.
keymap_bin := justfile_directory() / ".venv-keymap-drawer/bin/python" + " -W ignore::DeprecationWarning -m keymap_drawer"
keymap_yaml := justfile_directory() / "miryoku-keymap.yaml"
keymap_svg := justfile_directory() / "miryoku-keymap.svg"
keymap_png := justfile_directory() / "miryoku-keymap.png"
keymap_print_cfg := justfile_directory() / "miryoku-keymap-print.yaml"
i3_yaml := justfile_directory() / "i3-keymap.yaml"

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

# Compile the firmware. Produces {{uf2}} in both qmk_firmware/ and
# miryoku-userspace/.
build: deps
    cd {{ qmk_dir }} && QMK_USERSPACE={{ userspace }} command make {{ target }}

# Build against the current tip of {{qmk_branch}} instead of the pinned
# commit (updates qmk_firmware to origin/{{qmk_branch}} first). One-off: does
# not edit the pin in this file. Same for flash: `just latest flash`.
latest recipe="build":
    just qmk_rev=latest {{ recipe }}

# Build, then flash `halves` halves over USB (default 1: the right/USB half --
# it then updates the left half over TRRS by itself, see fw_sync.c). Use
# `just flash 2` for the one-time bootstrap of the left half or to recover it.
# For each half: waits for the RPI-RP2 bootloader drive to appear, mounts it
# via udisksctl if nothing has auto-mounted it, copies the firmware, and
# waits for the drive to vanish (the RP2040 reboots) before the next half.
# Enter the bootloader by double-tapping reset, or holding the outer
# top-row key (Q / P) while plugging in. Do the right (USB) half first.
flash halves="1": build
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

# Render the layout diagram from miryoku-keymap.yaml into .svg and .png
# using keymap-drawer (installed in .venv-keymap-drawer/). The PNG step
# needs rsvg-convert (librsvg) on PATH.
docs:
    {{ keymap_bin }} draw {{ keymap_yaml }} > {{ keymap_svg }}
    rsvg-convert -z 2 {{ keymap_svg }} -o {{ keymap_png }}

# Render a printer-friendly keymap PDF from miryoku-keymap.yaml (8 layers,
# Tap left out). Options, in any order:
#   letter | a4      paper size (default letter)
#   i3               the i3/rofi/polybar cheat sheet (i3-keymap.yaml) instead,
#                    as i3-keymap-print*.pdf
#   8 | 4 | 2 | 1    layers per page (default 8):
#     8 -> 1 page,  2 columns     miryoku-keymap-print.pdf (+ .svg)
#     4 -> 2 pages, 1 column      miryoku-keymap-print-4up.pdf
#     2 -> 4 pages, 1 column      miryoku-keymap-print-2up.pdf
#     1 -> 8 pages, near keycap size  miryoku-keymap-print-1up.pdf
# Each page uses whichever orientation (portrait/landscape) fits it largest.
# e.g. `just print`, `just print a4`, `just print 1`, `just print a4 2`.
# Needs rsvg-convert (librsvg).
print *opts:
    #!/usr/bin/env bash
    set -euo pipefail
    paper=letter; per_page=8; set=miryoku
    for o in {{ opts }}; do
        case "$o" in
            letter|a4) paper=$o ;;
            1|2|4|8) per_page=$o ;;
            i3) set=i3 ;;
            *) echo "unknown option '$o' (paper: letter|a4, layers per page: 1|2|4|8, i3)" >&2; exit 1 ;;
        esac
    done
    case "$paper" in
        letter) short=612; long=792 ;;   # 8.5 x 11 in, in pt
        a4)     short=595; long=842 ;;   # 210 x 297 mm, in pt
    esac
    margin=29  # ~0.4 in
    if [ "$set" = i3 ]; then
        yaml={{ i3_yaml }}; title="i3 · rofi · polybar on Miryoku"
        note="shaded = hold · Super = A or ' (on the other hand from the key you tap)"
        mapfile -t layers < <({{ justfile_directory() }}/.venv-keymap-drawer/bin/python -c 'import sys, yaml; print(*yaml.safe_load(open(sys.argv[1]))["layers"], sep="\n")' "$yaml")
    else
        yaml={{ keymap_yaml }}; title="Miryoku QWERTY"
        note="holykeebs/corne · trackpoint + buttons on Mouse layer (hold Tab)"
        layers=(Base Nav Mouse Media Num Sym Fun Button)
    fi
    stem="{{ justfile_directory() }}/$set-keymap-print"
    pages=$(( ${#layers[@]} / per_page ))
    cols=$(( per_page == 8 ? 2 : 1 ))
    if [ "$per_page" = 8 ]; then out="$stem.pdf"; else out="$stem-${per_page}up.pdf"; fi

    tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
    svgs=()
    for ((p = 0; p < pages; p++)); do
        page_layers=("${layers[@]:p*per_page:per_page}")
        # A single-column page is only one layer wide; keep its footer short
        # enough to fit inside it.
        if [ "$cols" = 2 ]; then
            footer="$title · $note · $(date +%Y-%m-%d)"
        else
            footer="$title · holykeebs/corne · $(date +%Y-%m-%d)"
        fi
        [ "$pages" -gt 1 ] && footer="$footer · page $((p + 1))/$pages"
        # Per-page copy of the config, so the checked-in one stays static.
        cfg="$tmp/cfg-$p.yaml"
        cat {{ keymap_print_cfg }} > "$cfg"
        printf '  n_columns: %s\n  footer_text: "%s"\n' "$cols" "$footer" >> "$cfg"
        svg="$tmp/page-$p.svg"
        {{ keymap_bin }} -c "$cfg" draw "$yaml" -s "${page_layers[@]}" > "$svg"
        svgs+=("$svg")
    done
    [ "$per_page" = 8 ] && cp "${svgs[0]}" "$stem.svg"

    # Every page has the same layer grid, so size from the first one: pick the
    # orientation that lets it print biggest, fit it inside the margins
    # (keeping aspect ratio), and centre it.
    read -r svg_w svg_h < <(sed -n 's/.*<svg[^>]* width="\([0-9.]*\)" height="\([0-9.]*\)".*/\1 \2/p' "${svgs[0]}" | head -n1)
    read -r page_w page_h img_w img_h left top orient < <(awk -v a="$short" -v b="$long" -v m="$margin" -v sw="$svg_w" -v sh="$svg_h" '
        function fit(pw, ph) { s = (pw - 2*m) / sw; t = (ph - 2*m) / sh; return s < t ? s : t }
        BEGIN {
            if (fit(b, a) >= fit(a, b)) { pw = b; ph = a; o = "landscape" } else { pw = a; ph = b; o = "portrait" }
            s = fit(pw, ph); w = sw * s; h = sh * s
            printf "%d %d %.1f %.1f %.1f %.1f %s\n", pw, ph, w, h, (pw - w) / 2, (ph - h) / 2, o }')
    rsvg-convert -f pdf --page-width "${page_w}pt" --page-height "${page_h}pt" \
        -w "${img_w}pt" -h "${img_h}pt" --left "${left}pt" --top "${top}pt" \
        "${svgs[@]}" -o "$out"
    echo "==> $out ($paper, $orient, $pages page(s), $per_page layer(s) per page)"

# Render every print variant (1, 2, 4 and 8 layers per page) for one paper size.
print-all *opts:
    just print {{ opts }} 8
    just print {{ opts }} 4
    just print {{ opts }} 2
    just print {{ opts }} 1
