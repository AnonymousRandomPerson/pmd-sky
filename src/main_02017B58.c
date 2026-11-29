#include "main_02017B58.h"

extern void PlayMeById(s32 a);

extern void PlaySeByIdVolume(s32 se_id, s32 volume);

extern void IsSeActiveVeneer(s32 a);

extern void StopMeCommand(s32 a);

extern void StopBgmCommand(void);

extern s32 GetRequestedMeId(void);

extern void ChangeBgm2Volume(void);

extern void FadeOutBgm2(void);

extern void StopBgm2Command(void);

extern void PlayBgm2ByIdVolume(void);

extern void PlayBgm2ById(void);

extern s32 GetPlayingBgm2Id(void);

extern void ChangeBgmVolume(void);

extern void FadeOutBgm(void);

void PlayBgmById(s32 bgm_id);
void PlayBgmByIdVolume(s32 bgm_id, s32 volume);

void PlayBgmByIdVeneer(s32 bgm_id)
{
    PlayBgmById(bgm_id);
}

void PlayBgmByIdVolumeVeneer(s32 bgm_id, s32 volume)
{
    PlayBgmByIdVolume(bgm_id, volume);
}

void sub_02017B70(void)
{
    StopBgmCommand();
}

void sub_02017B7C(void)
{
    FadeOutBgm();
}

void sub_02017B88(void)
{
    ChangeBgmVolume();
}

bool8 sub_02017B94(s32 id)
{
    s32 cur = GetPlayingBgm2Id();

    if (id == 0x3E7) {
        return cur != 0x3E7;
    }

    return cur == id;
}

void sub_02017BD4(void)
{
    PlayBgm2ById();
}

void sub_02017BE0(void)
{
    PlayBgm2ByIdVolume();
}

void sub_02017BEC(void)
{
    StopBgm2Command();
}

void sub_02017BF8(void)
{
    FadeOutBgm2();
}

void sub_02017C04(void)
{
    ChangeBgm2Volume();
}

bool8 IsMePlaying(s32 id)
{
    s32 cur = GetRequestedMeId();

    if (id == 0x3E6) {
        return cur != 0x3E6;
    }

    return cur == id;
}

void sub_02017C50(s32 a)
{
    PlayMeById(a);
}

void sub_02017C5C(s32 a)
{
    StopMeCommand(a);
}

void sub_02017C68(s32 a)
{
    IsSeActiveVeneer(a);
}

void sub_02017C74(s32 se_id, s32 volume)
{
    PlaySeByIdVolume(se_id, volume);
}
