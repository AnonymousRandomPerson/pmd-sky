#ifndef PMDSKY_AUDIO_H
#define PMDSKY_AUDIO_H

#include "util.h"

struct audio_command;
struct audio_resource;

void InitAudioCooldowns(void);

void UpdateAudioCooldowns(void);

void StopAllAudio(void);

void FadeOutAllAudio(u16 fade_out_frames);

u16 GetPlayingBgmIdVeneer(void);

bool8 IsBgmOverVeneer(void);

// MUSIC_NONE_0x3E7 tests whether any BGM is playing.
bool8 IsBgmPlaying(u16 bgm_id);

void PlayBgmByIdVeneer(u16 bgm_id);

void PlayBgmByIdVolumeVeneer(u16 bgm_id, u16 fade_in_frames, u16 volume);

void StopBgmCommandVeneer(void);

void FadeOutBgmVeneer(u16 fade_out_frames);

void ChangeBgmVolumeVeneer(u16 fade_frames, u16 volume);

// MUSIC_NONE_0x3E7 tests whether any BGM is playing.
bool8 IsBgm2Playing(s32 bgm_id);

void PlayBgm2ByIdVeneer(u16 bgm_id);

void PlayBgm2ByIdVolumeVeneer(u16 bgm_id, u16 fade_in_frames, u16 volume);

void StopBgm2CommandVeneer(void);

void FadeOutBgm2Veneer(u16 fade_out_frames);

void ChangeBgm2VolumeVeneer(u16 fade_frames, u16 volume);

// ME_NONE tests whether any ME is playing.
bool8 IsMePlaying(s32 me_id);

void PlayMeByIdVeneer(u16 me_id);

void StopMeCommandVeneer(void);

bool8 IsSeActiveWrapper(u16 se_id);

void PlaySeByIdVolumeVeneer(u16 se_id, u16 volume);

void PlaySeById(u16 se_id);

void PlaySeByIdFullSpecVeneer(u16 se_id, u16 fade_frames, u16 volume, s16 pan);

void ChangeSeVolumeVeneer(u16 se_id, u16 fade_frames, u16 volume);

void ChangeSePanVeneer(u16 se_id, u16 fade_frames, s16 pan);

void StopSeCommandVeneer(u16 se_id);

void FadeOutSeVeneer(u16 se_id, u16 fade_out_frames);

// Plays one of the eight UI sounds in UI_SOUND_IDS at full volume.
// Mainly menu-based sounds like accepting option, cancelling menu, etc.
void PlayUiSound(s32 sound_index);

// Probably plays the 'text-reveal sound' in dialog with a cooldown as rate limit
void PlayTextRevealSound(void);

void InitMusicCommandState(void);

u16 GetPlayingBgmId(void);

u16 GetRequestedBgmId(void);

bool8 IsBgmOver(void);

void PlayBgmById(u16 bgm_id);

void PlayBgmByIdVolume(u16 bgm_id, u16 fade_in_frames, u16 volume);

void StopBgmCommand(void);

void FadeOutBgm(u16 fade_out_frames);

void ChangeBgmVolume(u16 fade_frames, u16 volume);

extern bool8 PollBgmSignalVeneer(void);

u16 GetPlayingBgm2Id(void);

u16 GetRequestedBgm2Id(void);

void PlayBgm2ById(u16 bgm_id);

void PlayBgm2ByIdVolume(u16 bgm_id, u16 fade_in_frames, u16 volume);

void StopBgm2Command(void);

void FadeOutBgm2(u16 fade_out_frames);

void ChangeBgm2Volume(u16 fade_frames, u16 volume);

u16 GetRequestedMeId(void);

void PlayMeById(u16 me_id);

void StopMeCommand(void);

bool8 IsSeActiveVeneer(u16 se_id);

void PlaySeByIdVolume(u16 se_id, u16 volume);

void PlaySeByIdFullSpec(u16 se_id, u16 fade_frames, u16 volume, s16 pan);

void ChangeSeVolume(u16 se_id, u16 fade_frames, u16 volume);

void ChangeSePan(u16 se_id, u16 fade_frames, s16 pan);

void StopSeCommand(u16 se_id);

void FadeOutSe(u16 se_id, u16 fade_out_frames);

void UnloadDynamicSeVeneer(void);

void ShutdownSoundDriverVeneer(void);

void SuspendSoundDriverVeneer(void);

void ResumeSoundDriverVeneer(void);

void InitAudioSystem(void);

void AudioPlaybackMonitorLoop(void);

// First stage of audio command processing, pairs with AudioCommandWorkerLoop.
// Receives commmands from AUDIO_COMMAND_DISPATCHER_QUEUE and either executes them
// immediately or forwards them to AUDIO_COMMAND_WORKER_QUEUE.
void AudioCommandDispatcherLoop(void);

void AudioCommandWorkerLoop(void);

struct audio_command *AllocAudioCommandBlocking(u32 type);

void SendAudioCommand2(struct audio_command *command);

void WaitAndLockAudioCommandMutex(void);

struct audio_command *AllocAudioCommand(u32 type);

void SendAudioCommand(struct audio_command *command);

void UnlockAudioCommandMutexAndSignal(void);

void InitSoundSystem(void);

void ManipBgmPlayback(void);

void UnloadDynamicSe(void);

void SoundDriverReset(void);

void ShutdownSoundDriver(void);

void SuspendSoundDriver(void);

void ResumeSoundDriver(void);

struct mem_arena* GetAudioMemArena(void);

// Ordinary allocation of an audio file
// Uses flag 0x2 for allocation
s32 LoadAudioFile(struct audio_resource* resource, const u8* filepath);

// Object allocation of an audio file
// Uses flag 0x302 for allocation
s32 LoadAudioFileAsObject(struct audio_resource* resource, const u8* filepath);

void UnloadBgmResources(void);

void UnloadBgm2Resources(void);

void UnloadMeResources(void);

bool8 PlaySeLoad(u16 se_id);

void UnloadDynamicSeBanks(void);

u16 GetBgmId(void);

bool8 IsSongOver(void);

void PlayBgm(u16 bgm_id, u16 fade_frames, u16 volume);

void StopBgm(u16 fade_frames);

void ChangeBgm(u16 fade_frames, u16 volume);

// Consumes one pending BGM signal and returns TRUE.
// Also returns TRUE if BGM is inactive; otherwise returns FALSE.
bool8 PollBgmSignal(void);

u16 GetCurrentBgm2Id(void);

void PlayBgm2(u16 bgm_id, u16 fade_frames, u16 volume);

void StopBgm2(u16 fade_frames);

void ChangeBgm2(u16 fade_frames, u16 volume);

u16 GetCurrentMeId(void);

void PlayME(u16 me_id, u16 fade_frames, u16 volume);

void StopME(u16 fade_frames);

bool8 IsSeActive(u16 se_id);

void PlaySe(u16 se_id, u16 volume);

void PlaySeFullSpec(u16 se_id, u16 fade_frames, u16 volume, s16 pan);

void SeChangeVolume(u16 se_id, u16 fade_frames, u16 volume);

void SeChangePan(u16 se_id, u16 fade_frames, s16 pan);

void StopSe(u16 se_id, u16 fade_frames);

s32 IsNonDynamicSeCategory(u16 se_id);

s32 BgmSignalCallback(void);

#endif // PMDSKY_AUDIO_H
