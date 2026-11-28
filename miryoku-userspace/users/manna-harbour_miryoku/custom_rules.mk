# Copyright 2019 Manna Harbour
# https://github.com/manna-harbour/miryoku

# holykeebs/corne (RP2040) has no soft-serial pin wired for split
# transport -- it's built to always take SERIAL_DRIVER=vendor, normally set by
# users/holykeebs/rules.mk. Set it here too since we're not using USER_NAME=holykeebs.
SERIAL_DRIVER = vendor

# Default alphas to QWERTY instead of upstream's COLEMAKDH default.
# ?= so `make ... MIRYOKU_ALPHAS=...` on the command line still overrides.
MIRYOKU_ALPHAS ?= QWERTY

# Holykeebs TrackPoint module (Sprintek SK6707 over PS/2), right half.
# Feeds the U_MOUSE layer's buttons/scroll (see thumbcombos_mouse and
# MIRYOKU_LAYER_MOUSE) with real cursor motion.
POINTING_DEVICE_ENABLE = yes
POINTING_DEVICE_DRIVER = ps2
PS2_ENABLE = yes
PS2_DRIVER = vendor
SRC += users/manna-harbour_miryoku/pointing.c

# The holykeebs fork compiles the stock Corne OLED code out when a pointing
# device is enabled (its own userspace normally takes over) -- provide our
# own layer-status renderer for the left half's OLED.
SRC += users/manna-harbour_miryoku/oled.c users/manna-harbour_miryoku/face.c

# Update the left half over the TRRS cable from the USB half's own image.
SRC += users/manna-harbour_miryoku/fw_sync.c

# Typing speed for the OLED's WPM readout and the face's mood.
WPM_ENABLE = yes

