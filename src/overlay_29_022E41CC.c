#include "overlay_29_022E41CC.h"

extern void ChangeMonsterAnimation(struct entity *entity, s32 animation_id, s32 direction);

extern void PlaySeByIdIfShouldDisplayEntity(struct entity *entity, u16 se_id);

void PlayJumpSeIfEnabled(struct entity *entity, s32 a)
{
    if (a == 0) {
        return;
    }

    PlaySeByIdIfShouldDisplayEntity(entity, SE_JUMP);
}

void PlayConfusionSe(struct entity *entity)
{
    PlaySeByIdIfShouldDisplayEntity(entity, SE_CONFUSION);
}

void ov29_022E41DC(struct entity *entity)
{
    ChangeMonsterAnimation(entity, 0xA, 8);
}
