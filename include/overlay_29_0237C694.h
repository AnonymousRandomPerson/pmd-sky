#ifndef PMDSKY_OVERLAY_29_0237C694_H
#define PMDSKY_OVERLAY_29_0237C694_H

#include "dungeon_mode.h"

struct dungeon_button_input {
    u16 cur_held_buttons;    // 0x0
    u16 cur_pressed_buttons; // 0x2
    u16 field_0x4;
    // 0x6: This and the next bitfield are duplicates of each other, and store whether
    // a certain key has been released this frame after being held for 2-11 frames.
    // Only implemented for B and R.
    u16 cur_released_buttons;
    u16 cur_released_buttons_2; // 0x8
    s16 b_frames_counter; // 0x10: How many frames B has been held for (caps at 100)
    s16 r_frames_counter; // 0x12: How many frames R has been held for (caps at 100)
};

#endif