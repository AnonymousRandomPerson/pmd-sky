#ifndef PMDSKY_OVERLAY_29_022EAC7C_H
#define PMDSKY_OVERLAY_29_022EAC7C_H

#include "dungeon.h"

void PlayLevelUpSound(void);
void PlayDungeonTipSound__022EB63C(void);
void ov29_022EAC9C(void);
void ov29_022EACAC(void);
void PlayDungeonTipSound__022EB66C(void);
void PlaySeByIdIfNotSilence(u16 id);
void PlayMeByIdIfNot998(u16 id);
enum music_id MusicTableIdxToMusicId(s32 music_table_idx);

#endif
