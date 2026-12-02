#include "audio.h"
#include "dungeon.h"
#include "dungeon_audio.h"
#include "run_dungeon_1.h"
#include "dg_random.h"
#include "fixed_room_data.h"
#include "overlay_29_022E9FC0.h"


extern u16 MUSIC_ID_TABLE[170];
extern enum music_id RANDOM_MUSIC_ID_TABLE[30][4];
extern struct dungeon *volatile DUNGEON_PTR[];
extern struct fixed_room_properties_entry FIXED_ROOM_PROPERTIES_TABLE[];
// Must be an array of music table indices with values
// 0, 124, 125, 168, 169 -> some music overrides for special music events
// The corresponding music ids are 999, 13, 11, 70, 19
// which are MUSIC_NONE_0x3E7, MUSIC_OUTLAW, MUSIC_MONSTER_HOUSE, MUSIC_GOODNIGHT, MUSIC_MISSION_FAILURE
extern u32 DUNGEON_MUSIC_OVERRIDE_TABLE_INDICES[5];


void PlayLevelUpSound(void)
{
    PlayMeByIdVeneer(ME_LEVEL_UP);
}

void PlayDungeonTipSound__022EB63C(void)
{
    PlayMeByIdVeneer(ME_DUNGEON_TIP);
}

void PlayDungeonOpenSound(void)
{
    PlayMeByIdVeneer(ME_DUNGEON_OPEN);
}

void PlayPartySound(void)
{
    PlayMeByIdVeneer(ME_PARTY);
}

void PlayDungeonTipSound__022EB66C(void)
{
    PlayMeByIdVeneer(ME_DUNGEON_TIP);
}

void PlaySeByIdIfNotSilence(u16 id)
{
    if (id == SE_NONE) {
        return;
    }

    PlaySeByIdVolumeVeneer(id, 0x100);
}

void PlayMeByIdIfNotNone(u16 id)
{
    if (id == ME_NONE) {
        return;
    }

    PlayMeByIdVeneer(id);
}

enum music_id MusicTableIdxToMusicId(s32 music_table_idx)
{
    s32 music = MUSIC_ID_TABLE[music_table_idx % 170];

    if (music & 0x8000) {
        s16 rand = DungeonRandInt(4);
        return RANDOM_MUSIC_ID_TABLE[(u16)(music & 0x7FFF)][rand];
    }
    return (enum music_id)(music & 0x7FFF);
}

void InitFloorMusic(void)
{
    if (IsCurrentFixedRoomBossFight())
    {
        for (s32 loop_idx = 0; loop_idx < 500; ++loop_idx)
        {
            if (!IsSeActiveWrapper(SE_BOSS_WIPE))
                break;

            AdvanceFrame(0x66);
        }
    }

    struct dungeon *dungeon = DUNGEON_PTR[0];
    u32 room_idx = dungeon->gen_info.fixed_room_id;
    u32 music_table_idx = FIXED_ROOM_PROPERTIES_TABLE[room_idx].music;
    
    if (music_table_idx == 0)
    {
        music_table_idx = dungeon->gen_info.music_table_idx;
    }
    else
    {
        dungeon->gen_info.music_table_idx = (s16) music_table_idx;
    }
    
    enum music_id music_id = MusicTableIdxToMusicId((s16) music_table_idx);
    
    if (!IsBgmPlaying(music_id))
    {
        ChangeDungeonMusic(music_id);
        return;
    }
    else
    {
        SetDungeonMusicAlreadyPlaying(music_id);
        return;
    }
}

void ChangeDungeonMusic(enum music_id music)
{
    DUNGEON_PTR[0]->music_state.default_dungeon_music_id = music;
    DUNGEON_PTR[0]->music_state.fade_in_frames = 0;
}

void SetDungeonMusicAlreadyPlaying(enum music_id music_id)
{
    DUNGEON_PTR[0]->music_state.pending_music_id = MUSIC_NONE_0x3E7;
    DUNGEON_PTR[0]->music_state.default_dungeon_music_id = music_id;
    DUNGEON_PTR[0]->music_state.active_music_id = music_id;
    DUNGEON_PTR[0]->music_state.state = 4;
    DUNGEON_PTR[0]->music_state.fade_in_frames = 0;
    DUNGEON_PTR[0]->music_override_id = MUSIC_NONE_0x3E7;
}

void FadeOutDungeonAudio(u16 fade_out_frames)
{
    FadeOutAllAudio(fade_out_frames);
    DUNGEON_PTR[0]->music_state.pending_music_id = MUSIC_NONE_0x3E7;
    DUNGEON_PTR[0]->music_state.active_music_id = MUSIC_NONE_0x3E7;
    DUNGEON_PTR[0]->music_state.default_dungeon_music_id = MUSIC_NONE_0x3E7;
}

enum music_id GetMusicPlaying(void)
{
    return (enum music_id) GetPlayingBgmId();
}

bool8 IsDungeonMusicOverrideEventInactive(void)
{
    return DUNGEON_PTR[0]->music_override_event == 0;
}

u8 GetDungeonMusicOverrideEvent(void)
{
    return DUNGEON_PTR[0]->music_override_event;
}

void SetDungeonMusicOverrideEvent(u8 value)
{
    DUNGEON_PTR[0]->music_override_event = value;
}

void InitDungeonMusicState(enum music_id music_id, bool8 param_2)
{
    struct dungeon_music_state *music_state;
    struct dungeon *dungeon = DUNGEON_PTR[0];

    music_state = &dungeon->music_state;
    music_state->state = 0;
    music_state->fade_out_frames_left = 0;
    DUNGEON_PTR[0]->music_override_id = MUSIC_NONE_0x3E7;

    if (param_2 || music_id == MUSIC_NONE_0x3E7)
    {
        music_id = MUSIC_NONE_0x3E7;
        music_state->pending_music_id = music_id;
        music_state->active_music_id = music_id;
        music_state->default_dungeon_music_id = music_id;
    }
    else
    {
        SetDungeonMusicAlreadyPlaying(music_id);
    }
}

void UpdateDungeonMusic(void)
{
    struct dungeon* dungeon = DUNGEON_PTR[0];
    
    if (dungeon == NULL)
    {
        return;
    }

    // Decide the next music that should be playing with priority:
    // generic override > override events > default dungeon music
    enum music_id next_music_id = dungeon->music_override_id;
    struct dungeon_music_state* music_state = &dungeon->music_state;
    
    if (next_music_id == MUSIC_NONE_0x3E7)
    {
        if (dungeon->music_override_event != 0)
        {
            next_music_id = MusicTableIdxToMusicId(
                (s16) DUNGEON_MUSIC_OVERRIDE_TABLE_INDICES[dungeon->music_override_event]
            );
        }
        else if (dungeon->thief_alert_event)
        {
            next_music_id = MUSIC_OUTLAW;
        }
        else if (dungeon->monster_house_triggered_event)
        {
            next_music_id = MUSIC_MONSTER_HOUSE;
        }
        else if (dungeon->standing_in_kecleon_shop)
        {
            next_music_id = MUSIC_KECLEONS_SHOP;
        }
        else
        {
            next_music_id = music_state->default_dungeon_music_id;
        }
    }

    // If music is playing normally (state 4) and next music != current music
    // => start the transition of music by setting to fade out state (2) and pending next music
    if (music_state->state == 4)
    {
        if (next_music_id != music_state->active_music_id)
        {
            music_state->state = 2;
            music_state->pending_music_id = next_music_id;
        }
    }
    // Initial playback when no track is running, directly to state 1 to start playing next music
    else if ((next_music_id != MUSIC_NONE_0x3E7) && (music_state->pending_music_id == MUSIC_NONE_0x3E7))
    {
        music_state->state = 1;
        music_state->pending_music_id = next_music_id;
    }

    // State machine with 0: uninitialized, 1: music start playing, 2: music start fade out,
    // 3: music wait for fade out, 4: music playing
    switch (music_state->state)
    {
        default:
            break;
        
        case 1:
            if (music_state->pending_music_id == MUSIC_NONE_0x3E7)
            {
                music_state->state = 0;
            }
            else
            {
                if (music_state->pending_music_id & 0x8000)
                {
                    PlayBgmByIdVeneer((u16) (music_state->pending_music_id & 0x7FFF));
                }
                else
                {
                    PlayBgmByIdVolumeVeneer(
                        (u16) (music_state->pending_music_id & 0x7FFF),
                        music_state->fade_in_frames,
                        0x100
                    );
                }
                music_state->active_music_id = music_state->pending_music_id;
                music_state->state = 4;
            }
            music_state->pending_music_id = MUSIC_NONE_0x3E7;
            break;
        
        case 2:
            FadeOutBgmVeneer(30);
            music_state->fade_out_frames_left = 30;
            music_state->state = 3;
            break;
        
        case 3:
            if (music_state->fade_out_frames_left != 0)
            {
                music_state->fade_out_frames_left -= 1;
            }
            
            if (music_state->fade_out_frames_left != 0)
            {
                break;
            }
            
            if (music_state->pending_music_id != MUSIC_NONE_0x3E7)
            {
                music_state->state = 1;
                break;
            }
            
            StopBgmCommandVeneer();
            music_state->state = 0;
            break;
        
        case 0:
        case 4:
            break;
        }
}
