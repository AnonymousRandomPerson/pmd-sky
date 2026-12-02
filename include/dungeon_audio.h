#ifndef PMDSKY_DUNGEON_AUDIO_H
#define PMDSKY_DUNGEON_AUDIO_H

#include "enums.h"


// Struct defining the music state in the dungeon, located at dungeon offset 0x2CAF8
// in the US version or 0x2CA54 JP version of the dungeon struct
struct dungeon_music_state {
    // 0x0: Transition state (0-4), 0: idle, 1: music start playing, 2: music start fade out,
    // 3: music wait fade out, 4: music playing
    u32 state;
    // 0x4: Counter initialized at 30 counting down to 0
    u32 fade_out_frames_left;
    // 0x8: Some timing argument
    u16 fade_in_frames;
    // 0xA: Next track queued to be played, or MUSIC_NONE_0x3E7
    enum music_id pending_music_id;
    // 0xC: Last started track
    enum music_id active_music_id;
    // 0xE: Normal dungeon music for the given dungeon, playing when there is no override active
    enum music_id default_dungeon_music_id;
};


void PlayLevelUpSound(void);

void PlayDungeonTipSound__022EB63C(void);

void PlayDungeonOpenSound(void);

void PlayPartySound(void);

void PlayDungeonTipSound__022EB66C(void);

void PlaySeByIdIfNotSilence(u16 id);

void PlayMeByIdIfNotNone(u16 id);

enum music_id MusicTableIdxToMusicId(s32 music_table_idx);

void InitFloorMusic(void);

void ChangeDungeonMusic(enum music_id music);

void SetDungeonMusicAlreadyPlaying(enum music_id music_id);

void FadeOutDungeonAudio(u16 fade_out_frames);

enum music_id GetMusicPlaying(void);

bool8 IsDungeonMusicOverrideEventInactive(void);

u8 GetDungeonMusicOverrideEvent(void);

void SetDungeonMusicOverrideEvent(u8 value);

void InitDungeonMusicState(enum music_id music_id, bool8 param_2);

// Handles the dungeon music state machine.
// Updates the music based on a state machine, depending on the override events set.
// State machine is based on music_state.state which has the following possible states:
// 0: idle, 1: music start playing, 2: music start fade out,
// 3: music wait fade out, 4: music playing
// The following state transitions are possible:
// Initial playback: 0 -> 1 -> 4
// Change track (due to override or changed default dungeon music): 4 -> 2 -> 3 -> 1 -> 4
// Stop playback (next music = 999): 4 -> 2 -> 3 -> 0
void UpdateDungeonMusic(void);

#endif // PMDSKY_DUNGEON_AUDIO_H
