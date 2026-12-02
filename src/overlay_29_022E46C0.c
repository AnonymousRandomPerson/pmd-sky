#include "overlay_29_022E46C0.h"
#include "dungeon_util_static.h"

extern bool8 ShouldDisplayEntityAdvanced(struct entity *entity);

extern void DisplayAnimatedNumbers(s32 amount, struct entity *entity, bool8 display_sign,
                                   s32 color);

extern void PlaySeByIdIfShouldDisplayEntity(struct entity *entity, u16 se_id);

void PlayCurseSe(struct entity *entity)
{
    PlaySeByIdIfShouldDisplayEntity(entity, SE_CURSE);
}

void ov29_022E46D0(struct entity *entity)
{
}

void DisplayStockpileNumbers(struct entity *entity)
{
    if (!ShouldDisplayEntityAdvanced(entity))
        return;
    DisplayAnimatedNumbers(GetEntInfo(entity)->stockpile_stage, entity, TRUE,
                           0xB);
}
