# keyboards/holykeebs/corne/rules.mk forces USER_NAME = holykeebs (the
# holykeebs userspace). This build uses the Miryoku userspace instead; the
# keymap rules.mk is read after the board's, so reassert it here.
USER_NAME = manna-harbour_miryoku
