// The reactive smiley on the OLED (face.c).
#pragma once

#include <stdint.h>

typedef enum { FACE_NEUTRAL, FACE_SMILE, FACE_GRIN, FACE_SHOUT, FACE_LOOK, FACE_SLEEP, FACE_WINK } face_t;

// Draw the face in the top-left 32x32 of the OLED. dx/dy (-1/0/1) aim the
// eyes for FACE_LOOK and are ignored otherwise.
void face_render(face_t f, int8_t dx, int8_t dy);
