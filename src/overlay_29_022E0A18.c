#include "overlay_29_022E0A18.h"

#include "overlay_29_0233A218.h"
#include "overlay_29_022E9FC0.h"
#include "overlay_29_0234B104.h"
#include "overlay_29_0237C694.h"

#include "dungeon.h"
#include "options.h"



extern struct dungeon *DUNGEON_PTR;

struct dungeon_button_input DUNGEON_BUTTON_INPUT = {0};

extern void AnimationDelayOrSomething(bool8 param_1);
extern void ov29_022E8BFC(bool8 value);
extern void FadeToBlack(void);
extern void GetHeldButtons(s32 index, u16 *out);
extern void GetPressedButtons(u32 index, u16 *out);
extern void sub_020063F4(s32 index, u16 *out);

/*
    unk_fade_to_black_tracker is set to 1 and documented to be only used when failing a dungeon, perhaps this is related to dying?
*/
void ov29_022E0A18() {
    AnimationDelayOrSomething(FALSE);
    ov29_0234B1A4(0);
    ov29_022E8BFC(0);
    SetMinimapDataE447(0);
    DUNGEON_PTR->display_data.unk_fade_to_black_tracker = 1;
    FadeToBlack();
    ov29_022E9FD0(0);
}

void GetAndStoreButtonInput(void) {
    GetHeldButtons(0, &DUNGEON_BUTTON_INPUT.cur_held_buttons);
    GetPressedButtons(0, &DUNGEON_BUTTON_INPUT.cur_pressed_buttons);
    sub_020063F4(0, &DUNGEON_BUTTON_INPUT.field_0x4);

    DUNGEON_BUTTON_INPUT.cur_released_buttons_2 = 0;

    if (DUNGEON_BUTTON_INPUT.cur_held_buttons & 2) {
        if (DUNGEON_BUTTON_INPUT.b_frames_counter < 0x64) {
            DUNGEON_BUTTON_INPUT.b_frames_counter++;
        }
    } else {
        if (DUNGEON_BUTTON_INPUT.b_frames_counter >= 2 && DUNGEON_BUTTON_INPUT.b_frames_counter < 0xC) {
            DUNGEON_BUTTON_INPUT.cur_released_buttons_2 |= 2;
        }
        DUNGEON_BUTTON_INPUT.b_frames_counter = 0;
    }
    if (DUNGEON_BUTTON_INPUT.cur_held_buttons & 0x100) {
        if (DUNGEON_BUTTON_INPUT.r_frames_counter < 0x64) {
            DUNGEON_BUTTON_INPUT.r_frames_counter++;
        }
    } else {
        if (DUNGEON_BUTTON_INPUT.r_frames_counter >= 2 && DUNGEON_BUTTON_INPUT.r_frames_counter < 0xC) {
            DUNGEON_BUTTON_INPUT.cur_released_buttons_2 |= 0x100;
        }
        DUNGEON_BUTTON_INPUT.r_frames_counter = 0;
    }
    DUNGEON_BUTTON_INPUT.cur_released_buttons = DUNGEON_BUTTON_INPUT.cur_released_buttons_2;
}

void ov29_022E0B44() {
    DUNGEON_BUTTON_INPUT.b_frames_counter = 0x3E7;
    DUNGEON_BUTTON_INPUT.r_frames_counter = 0x3E7;
}