#include "audio.h"
#include "debug.h"
#include "file.h"
#include "file_rom.h"
#include "main_02001188.h"
#include "main_020027E8.h"
#include "main_0200330C.h"
#include "main_02008254.h"


struct audio_cooldowns {
    s16 text_sound_cooldown; // 0x0: cooldown for SE 0x3F05 (text sound), in update calls
    s16 field_0x2;   // 0x2: purpose not yet identified
}; // Size: 0x4

// Loaded resource descriptor, identical to struct iovec
// Needed as separate struct to match some functions for some reason
struct audio_resource {
    void *data; // 0x0
    u32 size;   // 0x4: Size in bytes
}; // Size: 0x8

struct audio_memory {
    void* driver_heap;             // 0x0: DSE's internal heap
    struct mem_arena* asset_arena; // 0x4: arena for loaded audio assets
}; // Size: 0x8

// Audio parameter struct used for bot music and sound effect playback.
// Each attribute consists of a 2 byte target and 2 byte duration
struct dse_sequence_params {
    u32 control;               // 0x0
    u32 tempo;                 // 0x4
    u32 bend;                  // 0x8
    u32 volume;                // 0xC
    u32 pan;                   // 0x10
}; // Size: 0x14

enum dse_sequence_param_flags {
    DSE_PARAM_TEMPO  = 0x1,
    DSE_PARAM_BEND   = 0x2,
    DSE_PARAM_VOLUME = 0x4,
    DSE_PARAM_PAN    = 0x8,
};

struct audio_state {
    /* 0x00 */ u32 bgm_handle;
    /* 0x04 */ u32 bgm_bank_handle;
    /* 0x08 */ u32 bgm2_handle;
    /* 0x0C */ u32 bgm2_bank_handle;
    /* 0x10 */ u32 me_handle;
    /* 0x14 */ u32 me_bank_handle;

    // Coordinates ME playback and BGM suspension/resumption.
    /* 0x18 */ s32 me_mode;

    /* 0x1C */ s32 bgm_state;    // 0 = inactive, 1 = setup, 2 = active
    /* 0x20 */ u16 bgm_id;       // 999 = none
    /* 0x22 */ u16 bgm_volume;   // 0x100 = full volume

    /* 0x24 */ struct iovec bgm_bank_file;
    /* 0x2C */ struct iovec bgm_wave_file;
    /* 0x34 */ struct iovec bgm_sequence_file;

    // Incremented by BgmSignalCallback, consumed by PollBgmSignal.
    /* 0x3C */ s32 pending_bgm_signals;

    // Previous loop count read using DseSequence_GetParameter(..., 0xA, ...).
    /* 0x40 */ s32 previous_loop_count;

    /* 0x44 */ s32 bgm2_state;
    /* 0x48 */ u16 bgm2_id;      // 999 = none
    /* 0x4A */ u16 bgm2_volume;  // 0x100 = full volume

    /* 0x4C */ struct iovec bgm2_bank_file;
    /* 0x54 */ struct iovec bgm2_wave_file;
    /* 0x5C */ struct iovec bgm2_sequence_file;

    /* 0x64 */ s32 me_state;
    /* 0x68 */ u16 me_id;        // 998 = none
    /* 0x6A */ u16 field_0x6A;

    /* 0x6C */ struct iovec me_bank_file;
    /* 0x74 */ struct iovec me_sequence_file;

    // Resident resources selected by the high byte of the SE ID.
    /* 0x7C */ u32 system_se_handle; // SE group 0x3F
    /* 0x80 */ u32 system_se_bank_handle;
    /* 0x84 */ u32 system_se_last_id; // Combined DSE ID, not the game's u16 ID

    /* 0x88 */ u32 motion_se_handle; // SE group 0x01
    /* 0x8C */ u32 motion_se_bank_handle;
    /* 0x90 */ u32 motion_se_last_id; // Combined DSE ID

    // SE resources loaded dynamically for other SE categories.
    /* 0x94 */ s32 dynamic_se_state;
    /* 0x98 */ u16 dynamic_se_id;        // 0x3F00 = none
    /* 0x9A */ u16 dynamic_se_loaded_id; // 0x3F00 = none

    /* 0x9C */ struct iovec dynamic_se_file;
    /* 0xA4 */ struct iovec dynamic_se_bank_files[4];

    /* 0xC4 */ s32 dynamic_se_bank_count;
    /* 0xC8 */ u32 dynamic_se_handle;
    /* 0xCC */ u32 dynamic_se_bank_handles[4];
    /* 0xDC */ u32 dynamic_se_dse_id; // Combined DSE ID
}; // Size: 0xE0

enum audio_command_type {
    AUDIO_COMMAND_FREE                  = 0,
    AUDIO_COMMAND_UNKNOWN_1             = 1,
    AUDIO_COMMAND_RESET_SOUND_DRIVER    = 2,
    AUDIO_COMMAND_PLAY_BGM              = 3,
    AUDIO_COMMAND_PLAY_BGM_WHEN_IDLE    = 4,
    AUDIO_COMMAND_STOP_BGM              = 5,
    AUDIO_COMMAND_CHANGE_BGM_VOLUME     = 6,
    AUDIO_COMMAND_PLAY_BGM2             = 7,
    AUDIO_COMMAND_PLAY_BGM2_WHEN_IDLE   = 8,
    AUDIO_COMMAND_STOP_BGM2             = 9,
    AUDIO_COMMAND_CHANGE_BGM2_VOLUME    = 10,
    AUDIO_COMMAND_PLAY_ME               = 11,
    AUDIO_COMMAND_STOP_ME               = 12,
    AUDIO_COMMAND_PLAY_SE               = 13,
    AUDIO_COMMAND_PLAY_SE_FULL_SPEC     = 14,
    AUDIO_COMMAND_STOP_SE               = 15,
    AUDIO_COMMAND_CHANGE_SE_VOLUME      = 16,
    AUDIO_COMMAND_CHANGE_SE_PAN         = 17,
};

// 32 byte commands consisting of either bgm/me or se data
struct audio_command {
    // 0x0: Type of command; enum audio_command_type can be used for assignment,
    // but type u32 kept for matching
    u32 type;
    union {
        struct {
            // 0x4: BGM or ME ID
            u16 id;
            // 0x6: 0x100 = full scale
            u16 volume;
            // 0x8: duration of fading in/out
            u16 fade_frames;
            // 0xA: Payload bytes with no observed accesses for BGM/ME
            u8 field_0xA[0x16];
        } music;
        struct {
            // 0x4: SE ID
            u16 id;
            // 0x6: duration of fading in/out
            u16 fade_frames;
            // 0x8: 0x100 = full scale
            u16 volume;
            // 0xA: 0 = center?
            s16 pan;
            // 0xC: Payload bytes with no observed accesses for SE
            u8 field_0xC[0x14];
        } se;
        u8 raw[0x1c];
    };
}; // Size: 0x20

struct music_command_state {
    /* 0x00 */ u16 bgm_playing_id;        // Retained during fade-out
    /* 0x02 */ u16 bgm_requested_id;      // Cleared when a stop is requested
    /* 0x04 */ u16 bgm_requested_volume;
    /* 0x06 */ u16 bgm2_playing_id;       // Retained during fade-out
    /* 0x08 */ u16 bgm2_requested_id;     // Cleared when a stop is requested
    /* 0x0A */ u16 bgm2_requested_volume;
    /* 0x0C */ u16 me_requested_id;
    /* 0x0E */ u16 field_0xE;
    /* 0x10 */ u16 field_0x10;            // Initialized to 0x3F00
    /* 0x12 */ u16 field_0x12;
}; // Size: 0x14

struct audio_thread_config {
    /* 0x00 */ bool8 commands_pending;
    /* 0x01 */ volatile bool8 initialized;
    /* 0x02 */ u8 padding[2];

    /* 0x04 */ struct thread_descriptor dispatcher;
    /* 0x18 */ struct thread_descriptor worker;
    /* 0x2C */ struct thread_descriptor playback_monitor;
}; // Size: 0x40

struct dse_driver_settings {
    u32 unk_data[0x10];
};


extern s32 sprintf(u8* str, const u8* format, ...);
extern struct mem_arena* MemArenaAlloc(s32, s32, s32, s32);
extern void FileClose(struct file_stream* file);
extern void *MemLocateSet(struct mem_arena *arena, u32 len, u32 flags);
extern void MemLocateUnset(struct mem_arena *arena, void *data);
extern void Snd_LockChannel(s32, s32);
extern void Snd_UnlockChannel(s32, s32);
extern void DseDriver_ConfigureHeap(void*, void*, s32);
extern void DseDriver_Init(void*);
extern void DseDriver_LoadDefaultSettings(void*);
extern void DseSe_Play(s32, s32, struct dse_sequence_params*);
extern void DseSe_Stop(s32, u32, u16);
extern void DseSe_StopAll(u32);
extern void DseSequence_GetParameter(s32, s32, void*);
extern s32 DseBgm_Load(void*);
extern void DseBgm_Unload(u32);
extern void DseBgm_SetSignalCallback(s32, void*, void*);
extern s32 DseBgm_IsPlaying(s32);
extern s32 ResumeBgm(s32 sequence_id, struct dse_sequence_params *params, s32);
extern void DseBgm_Stop(s32, u16);
extern void DseBgm_SetFades(u32, struct dse_sequence_params*);
extern void DseSwd_Unload(u16 bank_id);
extern s32 DseSwd_LoadBank(void* bank_file, s32 unused, void* wave_buffer);
extern s32 DseSwd_LoadMainBank(void*, s32, s32, s32);
extern bool8 DseSwd_IsBankLoading(void);
extern s32 DseSwd_LoadWaves(u16, void*);
extern s32 DseSe_GetUsedBankIDs(s32 se_id, u16* bank_ids, s32 capacity);
extern s32 DseSe_Load(void*);
extern void DseSe_Unload(u16 bank_id);
extern s32 DseSe_HasPlayingInstances(s32, s32);
extern void sub_02002778(struct game_thread*, struct thread_descriptor*, void*);
extern void sub_02002A9C(struct counting_semaphore*, u32, u32);
extern void sub_02002C40(void*);
extern void sub_02002CAC(void*, s32);
extern void sub_02002CB4(struct priority_mutex*);
extern void sub_02002D14(void*, void*);
extern void sub_02002E98(struct priority_mutex*);
extern void sub_02002ECC(void*, void*);
extern void sub_02002F34(struct allocated_message_queue* queue, u8);
extern void sub_02002F7C(struct allocated_message_queue *queue, struct audio_command *cmd, u8 block);
extern void sub_02002FB4(struct allocated_message_queue *queue, const u8 *name);
extern void sub_02002F98(struct allocated_message_queue *queue, struct audio_command **out_message, u8 block);
extern void sub_02003AB0(void);
extern void sub_0206C36C(void*, s32, s32);
extern void sub_0206C39C(void*, s32, s32);
extern void sub_0206C620(u32);
extern void sub_0206C6BC(s32);
extern void sub_0206C754(s32);
extern void sub_0206F5C8(s32, s32, struct dse_sequence_params*);

extern const u16 _0209915C[8]; // Table of 8 se ids for UI sounds
extern const u8 _0209916C[]; // "se play  num %3d  volume %3d"
extern const u8 _0209918C[]; // "se play full spec  num %3d  time %3d  volume %3d  pan %3d"
extern const u8 _020991C8[]; // "se change volume  num %3d  volume %3d"
extern const u8 _020991F0[]; // "se change pan  num %3d  pan %3d"
extern const u8 _02099210[]; // "se stop  num %3d"
extern const u8 _02099224[]; // "se stop  num %3d  time %3d"
extern const u8 _02099240[]; // "audio command list"
extern const u8 _0209939C[]; // "SOUND/SYSTEM/se_sys.swd"
extern const u8 _020993B4[]; // "entry system se swd %04x\n"
extern const u8 _020993D0[]; // "SOUND/SYSTEM/se_sys.sed"
extern const u8 _020993E8[]; // "entry system se sed %04x\n"
extern const u8 _02099404[]; // "SOUND/SE/motion.swd"
extern const u8 _02099418[]; // "entry motion se swd %04x\n"
extern const u8 _02099434[]; // "SOUND/SE/motion.sed"
extern const u8 _02099448[]; // "entry motion se sed %04x\n"
extern const u8 _02099464[]; // "bgm end %d"
extern const u8 _02099470[]; // "bgm2 end %d"
extern const u8 _0209947C[]; // "resume bgm %d"
extern const u8 _0209948C[]; // "resume bgm2 %d"
extern const u8 _0209949C[]; // "SoundDriver_Reset\n"
extern const u8 _020994B0[]; // "SOUND/SE/%s.sed"
extern const u8 _020994C0[]; // "se play load %04x [%s]"
extern const u8 _020994D8[]; // "se bank list  num %04x[%04x]  sum %3d"
extern const u8 _02099500[]; // "    [%3d] %3d[%04x]"
extern const u8 _02099514[]; // "SOUND/SWD/%03d.swd"
extern const u8 _02099528[]; // "    load %2d [%s]"
extern const u8 _0209953C[]; // "bgm play %3d %3d %3d"
extern const u8 _02099554[]; // "SOUND/BGM/bgm%04d.smd"
extern const u8 _0209956C[]; // "SOUND/BGM/bgm%04d.swd"
extern const u8 _02099584[]; // "bgm stop %3d"
extern const u8 _02099594[]; // "BgmStop  mode %d %d  num %d  time %d\n"
extern const u8 _020995BC[]; // "bgm change %3d %3d"
extern const u8 _020995D0[]; // "bgm2 play %3d %3d %3d"
extern const u8 _020995E8[]; // "bgm2 stop %3d"
extern const u8 _020995F8[]; // "bgm2 change %3d %3d"
extern const u8 _0209960C[]; // "me play %3d %3d %3d"
extern const u8 _02099620[]; // "SOUND/ME/me%04d.smd"
extern const u8 _02099634[]; // "SOUND/ME/me.swd"
extern const u8 _02099644[]; // "me stop %3d"
extern const u8 _02099650[]; // "se play %3d %3d"
extern const u8 _02099660[]; // "se play full spec %3d %3d %3d %3d"
extern const u8 _02099684[]; // "se change volume %3d %3d %3d"
extern const u8 _020996A4[]; // "se change pan %3d %3d %3d"
extern const u8 _020996C0[]; // "se stop %3d %3d"
extern bool8 _020AF77C; // MUSIC_COMMAND_STATE_INITIALIZED
extern struct audio_thread_config _020AF780;
extern struct priority_mutex _020AF7C0; // AUDIO_COMMAND_MUTEX
extern struct thread_descriptor _020AF784; // AUDIO_COMMAND_DISPATCHER_THREAD_DESCRIPTOR
extern struct thread_descriptor _020AF798; // AUDIO_COMMAND_WORKER_THREAD_DESCRIPTOR
extern struct thread_descriptor _020AF7AC; // AUDIO_PLAYBACK_MONITOR_THREAD_DESCRIPTOR
extern struct game_thread _020AF96C; // AUDIO_PLAYBACK_MONITOR_THREAD
extern struct counting_semaphore _020AF7E4; // AUDIO_COMMAND_SEMAPHORE
extern struct game_thread _020AF890; // AUDIO_COMMAND_WORKER_THREAD
extern struct game_thread _020AFA48; // AUDIO_COMMAND_DISPATCHER_THREAD
extern bool8 _020AFB24; // SOUND_DRIVER_SHUTDOWNf
extern struct priority_mutex _020AFB28; // Priority audio mutex
extern const u8 _020AFB4C[]; // "SOUND/BGM/bgm.swd"
extern const u8* _020AFB6C[]; // SE_FILE_STEMS: table of SE filename strings inserted into SOUND/SE/%s.sed
extern struct audio_cooldowns _022A4BE8;
extern struct music_command_state _022A4BEC;
extern struct allocated_message_queue _022A4C00; // AUDIO_COMMAND_DISPATCHER_QUEUE
// Same BSS address, separate symbol for matching literal-pool entries.
extern struct allocated_message_queue _022A4C00_fields;
extern struct allocated_message_queue _022A4C28; // AUDIO_COMMAND_WORKER_QUEUE
extern struct audio_memory _022A4E50[];
extern struct audio_command AUDIO_COMMANDS_BUFFER[16];
extern struct audio_state _022A4E58; // AUDIO_STATE
// The following are all interior labels within _022A4E58 (AUDIO_STATE)
extern struct audio_resource _022A4E7C; // BMG bank file decriptor
extern struct audio_resource _022A4E84; // BGM wave data file descriptor
extern struct audio_resource _022A4E8C; // BGM sequence file descriptor
extern struct audio_resource _022A4EA4; // BGM2 bank file descriptor
extern struct audio_resource _022A4EAC; // BGM2 wave data file descriptor
extern struct audio_resource _022A4EB4; // BGM2 sequence file descriptor
extern struct audio_resource _022A4EC4; // ME bank descriptor
extern struct audio_resource _022A4ECC; // ME sequence file descriptor
extern struct audio_resource _022A4EF4; // Dynamic SED file descriptor
extern struct audio_resource _022A4EFC[4]; // Dynamic SE bank file descriptor


void InitAudioCooldowns(void)
{
    _022A4BE8.field_0x2 = 0;
    _022A4BE8.text_sound_cooldown = 0;
}

void UpdateAudioCooldowns(void)
{
    if (_022A4BE8.field_0x2 > 0)
    {
        _022A4BE8.field_0x2--;
    }

    if (_022A4BE8.text_sound_cooldown > 0)
    {
        _022A4BE8.text_sound_cooldown--;
    }
}

void StopAllAudio(void)
{
    StopBgmCommand();
    StopBgm2Command();
    StopMeCommand();
    StopSeCommand(0x3F00);
}

void FadeOutAllAudio(u16 fade_out_frames)
{
    FadeOutBgm(fade_out_frames);
    FadeOutBgm2(fade_out_frames);
    FadeOutSe(998, fade_out_frames);
    FadeOutSe(0x3F00, fade_out_frames);
}

u16 GetPlayingBgmIdVeneer(void)
{
    return GetPlayingBgmId();
}

bool8 IsBgmOverVeneer(void)
{
    return IsBgmOver();
}

bool8 IsBgmPlaying(u16 bgm_id)
{
    s32 playing_id = GetPlayingBgmId();

    if (bgm_id == 999)
    {
        return playing_id != 999;
    }

    return playing_id == bgm_id;
}

void PlayBgmByIdVeneer(u16 bgm_id)
{
    PlayBgmById(bgm_id);
}

void PlayBgmByIdVolumeVeneer(u16 bgm_id, u16 fade_in_frames, u16 volume)
{
    PlayBgmByIdVolume(bgm_id, fade_in_frames, volume);
}

void StopBgmCommandVeneer(void)
{
    StopBgmCommand();
}

void FadeOutBgmVeneer(u16 fade_out_frames)
{
    FadeOutBgm(fade_out_frames);
}

void ChangeBgmVolumeVeneer(u16 fade_frames, u16 volume)
{
    ChangeBgmVolume(fade_frames, volume);
}

bool8 IsBgm2Playing(s32 bgm_id)
{
    s32 playing_id = GetPlayingBgm2Id();

    if (bgm_id == 999)
    {
        return playing_id != 999;
    }

    return playing_id == bgm_id;
}

void PlayBgm2ByIdVeneer(u16 bgm_id)
{
    PlayBgm2ById(bgm_id);
}

void PlayBgm2ByIdVolumeVeneer(u16 bgm_id, u16 fade_in_frames, u16 volume)
{
    PlayBgm2ByIdVolume(bgm_id, fade_in_frames, volume);
}

void StopBgm2CommandVeneer(void)
{
    StopBgm2Command();
}

void FadeOutBgm2Veneer(u16 fade_out_frames)
{
    FadeOutBgm2(fade_out_frames);
}

void ChangeBgm2VolumeVeneer(u16 fade_frames, u16 volume)
{
    ChangeBgm2Volume(fade_frames, volume);
}

bool8 IsMePlaying(s32 me_id)
{
    s32 playing_id = GetRequestedMeId();

    if (me_id == 998)
    {
        return playing_id != 998;
    }
    return playing_id == me_id;
}

void PlayMeByIdVeneer(u16 me_id)
{
    PlayMeById(me_id);
}

void StopMeCommandVeneer(void)
{
    StopMeCommand();
}

bool8 IsSeActiveWrapper(u16 se_id)
{
    return IsSeActiveVeneer(se_id);
}

void PlaySeByIdVolumeVeneer(u16 se_id, u16 volume)
{
    PlaySeByIdVolume(se_id, volume);
}

void PlaySeById(u16 se_id)
{
    PlaySeByIdVolume(se_id, 0x100);
}

void PlaySeByIdFullSpecVeneer(u16 se_id, u16 fade_frames, u16 volume, s16 pan)
{
    PlaySeByIdFullSpec(se_id, fade_frames, volume, pan);
}

void ChangeSeVolumeVeneer(u16 se_id, u16 fade_frames, u16 volume)
{
    ChangeSeVolume(se_id, fade_frames, volume);
}

void ChangeSePanVeneer(u16 se_id, u16 fade_frames, s16 pan)
{
    ChangeSePan(se_id, fade_frames, pan);
}

void StopSeCommandVeneer(u16 se_id)
{
    StopSeCommand(se_id);
}

void FadeOutSeVeneer(u16 se_id, u16 fade_out_frames)
{
    FadeOutSe(se_id, fade_out_frames);
}

void PlayUiSound(s32 sound_index)
{
    PlaySeByIdVolume(_0209915C[sound_index], 0x100);
}

void PlayTextRevealSound(void)
{
    if (_022A4BE8.text_sound_cooldown > 0)
    {
        return;
    }

    _022A4BE8.text_sound_cooldown = 3;
    PlaySeByIdVolume(0x3F05, 0x100);
}

void InitMusicCommandState(void)
{
    InitAudioSystem();
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm_playing_id = 999;
    _022A4BEC.bgm_requested_id = 999;
    _022A4BEC.bgm_requested_volume = 0;
    _022A4BEC.bgm2_playing_id = 999;
    _022A4BEC.bgm2_requested_id = 999;
    _022A4BEC.bgm2_requested_volume = 0;
    _022A4BEC.me_requested_id = 998;
    _022A4BEC.field_0x10 = 0x3F00;
    UnlockAudioCommandMutexAndSignal();
    
    _020AF77C = TRUE;
}

u16 GetPlayingBgmId(void)
{
    if (GetBgmId() == 999)
    {
        _022A4BEC.bgm_playing_id = 999;
        _022A4BEC.bgm_requested_id = 999;
        return 999;
    }
    
    return _022A4BEC.bgm_playing_id;
}

u16 GetRequestedBgmId(void)
{
    if (GetBgmId() == 999)
    {
        _022A4BEC.bgm_playing_id = 999;
        _022A4BEC.bgm_requested_id = 999;
        return 999;
    }
    
    return _022A4BEC.bgm_requested_id;
}

bool8 IsBgmOver(void)
{
    return IsSongOver();
}

void PlayBgmById(u16 bgm_id)
{
    u16 adjusted_volume;
    
    if ((bgm_id != 999) && (bgm_id != _022A4BEC.bgm_requested_id))
    {
        WaitAndLockAudioCommandMutex();
        _022A4BEC.bgm_playing_id = bgm_id;
        _022A4BEC.bgm_requested_id = bgm_id;
        _022A4BEC.bgm_requested_volume = 0x100;
        
        struct audio_command* command = AllocAudioCommand(AUDIO_COMMAND_PLAY_BGM);
        command->music.id = bgm_id;
        
        if (Debug_GetDebugFlag(DEBUG_FLAG_BGM_OFF))
        {
            adjusted_volume = 0;
        }
        else
        {
            adjusted_volume = 0x100;
        }

        command->music.volume = adjusted_volume;
        command->music.fade_frames = 0;
        SendAudioCommand(command);
    }
}

void PlayBgmByIdVolume(u16 bgm_id, u16 fade_in_frames, u16 volume)
{
    u16 adjusted_volume = volume;

    if ((bgm_id != 999) && (bgm_id != _022A4BEC.bgm_requested_id))
    {
        struct audio_command *command;
        
        WaitAndLockAudioCommandMutex();
        _022A4BEC.bgm_playing_id = bgm_id;
        _022A4BEC.bgm_requested_id = bgm_id;
        _022A4BEC.bgm_requested_volume = volume;
        
        command = AllocAudioCommand(AUDIO_COMMAND_PLAY_BGM);
        command->music.id = bgm_id;
        
        if (Debug_GetDebugFlag(DEBUG_FLAG_BGM_OFF))
        {
            adjusted_volume = 0;
        }
        
        command->music.volume = adjusted_volume;
        command->music.fade_frames = fade_in_frames;
        SendAudioCommand(command);
    }
}

void StopBgmCommand(void)
{
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm_playing_id = 999;
    _022A4BEC.bgm_requested_id = 999;
    _022A4BEC.bgm_requested_volume = 0;
    
    struct audio_command *audio_command = AllocAudioCommand(AUDIO_COMMAND_STOP_BGM);
    audio_command->music.fade_frames = 0;
    SendAudioCommand(audio_command);
}

void FadeOutBgm(u16 fade_out_frames)
{
    struct audio_command *command;
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm_requested_id = 999;
    _022A4BEC.bgm_requested_volume = 0;
    
    command = AllocAudioCommand(AUDIO_COMMAND_STOP_BGM);
    command->music.fade_frames = fade_out_frames;
    SendAudioCommand(command);
}

void ChangeBgmVolume(u16 fade_frames, u16 volume)
{
    struct audio_command* command;

    if (_022A4BEC.bgm_requested_id == 999)
    {
        return;
    }
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm_requested_volume = volume;
    
    command = AllocAudioCommand(AUDIO_COMMAND_CHANGE_BGM_VOLUME);
    command->music.volume = volume;
    command->music.fade_frames = fade_frames;
    SendAudioCommand(command);
}

extern bool8 PollBgmSignalVeneer(void)
{
    return PollBgmSignal();
}

u16 GetPlayingBgm2Id(void)
{
    if (GetCurrentBgm2Id() == 999)
    {
        _022A4BEC.bgm2_playing_id = 999;
        _022A4BEC.bgm2_requested_id = 999;
        return 999;
    }
    return _022A4BEC.bgm2_playing_id;
}

u16 GetRequestedBgm2Id(void)
{
    if (GetCurrentBgm2Id() == 999)
    {
        _022A4BEC.bgm2_playing_id = 999;
        _022A4BEC.bgm2_requested_id = 999;
        return 999;
    }
    return _022A4BEC.bgm2_requested_id;
}

void PlayBgm2ById(u16 bgm_id)
{
    s16 volume;
    struct audio_command* command;

    if ((bgm_id != 999) && (bgm_id != _022A4BEC.bgm2_requested_id))
    {
        WaitAndLockAudioCommandMutex();
        
        _022A4BEC.bgm2_playing_id = bgm_id;
        _022A4BEC.bgm2_requested_id = bgm_id;
        _022A4BEC.bgm2_requested_volume = 0x100;
        
        command = AllocAudioCommand(AUDIO_COMMAND_PLAY_BGM2);
        command->music.id = bgm_id;
        
        if (Debug_GetDebugFlag(DEBUG_FLAG_BGM_OFF) != 0)
        {
            volume = 0;
        }
        else
        {
            volume = 0x100;
        }
        
        command->music.volume = volume;
        command->music.fade_frames = 0;
        SendAudioCommand(command);
    }
}

void PlayBgm2ByIdVolume(u16 bgm_id, u16 fade_in_frames, u16 volume)
{
    u16 adjusted_volume;
    struct audio_command* command;

    adjusted_volume = volume;
    
    if ((bgm_id != 999) && (bgm_id != _022A4BEC.bgm2_requested_id))
    {
        WaitAndLockAudioCommandMutex();
        
        _022A4BEC.bgm2_playing_id = bgm_id;
        _022A4BEC.bgm2_requested_id = bgm_id;
        _022A4BEC.bgm2_requested_volume = adjusted_volume;
        
        command = AllocAudioCommand(AUDIO_COMMAND_PLAY_BGM2);
        command->music.id = bgm_id;
        
        if (Debug_GetDebugFlag(DEBUG_FLAG_BGM_OFF) != 0)
        {
            adjusted_volume = 0;
        }
        
        command->music.volume = adjusted_volume;
        command->music.fade_frames = fade_in_frames;
        SendAudioCommand(command);
    }
}

void StopBgm2Command(void)
{
    WaitAndLockAudioCommandMutex();
    
    _022A4BEC.bgm2_playing_id = 999;
    _022A4BEC.bgm2_requested_id = 999;
    _022A4BEC.bgm2_requested_volume = 0;
    
    struct audio_command *command = AllocAudioCommand(AUDIO_COMMAND_STOP_BGM2);
    command->music.fade_frames = 0;
    
    SendAudioCommand(command);
}

void FadeOutBgm2(u16 fade_out_frames)
{
    struct audio_command *command;
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm2_requested_id = 999;
    _022A4BEC.bgm2_requested_volume = 0;
    
    command = AllocAudioCommand(AUDIO_COMMAND_STOP_BGM2);
    command->music.fade_frames = fade_out_frames;
    SendAudioCommand(command);
}

void ChangeBgm2Volume(u16 fade_frames, u16 volume)
{
    struct audio_command* command;

    if (_022A4BEC.bgm2_requested_id == 999)
    {
        return;
    }
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.bgm2_requested_volume = volume;
    
    command = AllocAudioCommand(AUDIO_COMMAND_CHANGE_BGM2_VOLUME);
    command->music.volume = volume;
    command->music.fade_frames = fade_frames;
    SendAudioCommand(command);
}

u16 GetRequestedMeId(void)
{
    u16 me_id;
    
    if (GetCurrentMeId() == 998)
    {
        _022A4BEC.me_requested_id = 998;
        me_id = _022A4BEC.me_requested_id;
    }
    else
    {
        me_id = _022A4BEC.me_requested_id;
    }
    
    return me_id;
}

void PlayMeById(u16 me_id)
{
    s16 audio_volume;

    if (me_id == 998 || me_id > 13)
        return;

    WaitAndLockAudioCommandMutex();
    _022A4BEC.me_requested_id = me_id;
    struct audio_command* audio_command = AllocAudioCommand(AUDIO_COMMAND_PLAY_ME);
    audio_command->music.id = me_id;
    
    if (Debug_GetDebugFlag(DEBUG_FLAG_BGM_OFF))
    {
        audio_volume = 0;
    }
    else
    {
        audio_volume = 0x100;
    }
    
    audio_command->music.volume = audio_volume;
    audio_command->music.fade_frames = 0;
    SendAudioCommand(audio_command);
}

void StopMeCommand(void)
{
    struct audio_command *command;
    
    WaitAndLockAudioCommandMutex();
    _022A4BEC.me_requested_id = 998; // None
    
    command = AllocAudioCommand(AUDIO_COMMAND_STOP_ME);
    command->music.fade_frames = 0;
    
    SendAudioCommand(command);
}

bool8 IsSeActiveVeneer(u16 se_id)
{
    return IsSeActive(se_id);
}

void PlaySeByIdVolume(u16 se_id, u16 volume)
{
    u16 adjusted_volume;
    struct audio_command* command;

    adjusted_volume = volume;
    // _0209916C is "se play  num %3d  volume %3d"
    Debug_Print(8, _0209916C, se_id, adjusted_volume);
    
    if (se_id == 0x3F00) 
    {
        return;
    }
    
    if (adjusted_volume > 0x100)
    {
        adjusted_volume = 0x100;
    }
    
    command = AllocAudioCommandBlocking(AUDIO_COMMAND_PLAY_SE);
    
    command->se.id = se_id;
    
    if (Debug_GetDebugFlag(DEBUG_FLAG_SE_OFF) != 0)
    {
        adjusted_volume = 0;
    }
    
    command->se.volume = adjusted_volume;
    SendAudioCommand2(command);
}

void PlaySeByIdFullSpec(u16 se_id, u16 fade_frames, u16 volume, s16 pan)
{
    u16 adjusted_volume;
    struct audio_command* command;

    adjusted_volume = volume;

    // _0209918C is "se play full spec  num %3d  time %3d  volume %3d  pan %3d"
    Debug_Print(8, _0209918C, se_id, fade_frames, adjusted_volume, pan);
    
    if (se_id != 0x3F00)
    {
        if (adjusted_volume > 0x100)
        {
            adjusted_volume = 0x100;
        }
        
        command = AllocAudioCommandBlocking(AUDIO_COMMAND_PLAY_SE_FULL_SPEC);
        command->se.id = se_id;
        command->se.fade_frames = fade_frames;
        
        if (Debug_GetDebugFlag(DEBUG_FLAG_SE_OFF) != 0)
        {
            adjusted_volume = 0;
        }
        
        command->se.volume = adjusted_volume;
        command->se.pan = pan;
        SendAudioCommand2(command);
    }
}

void ChangeSeVolume(u16 se_id, u16 fade_frames, u16 volume)
{
    struct audio_command* command;

    // _020991C8 is "se change volume  num %3d  volume %3d"
    Debug_Print(8, _020991C8, se_id, volume);
    
    command = AllocAudioCommandBlocking(AUDIO_COMMAND_CHANGE_SE_VOLUME);
    command->se.id = se_id;
    command->se.fade_frames = fade_frames;
    command->se.volume = volume;
    
    SendAudioCommand2(command);
}

void ChangeSePan(u16 se_id, u16 fade_frames, s16 pan)
{
    struct audio_command* command;

    // _020991F0 is "se change pan  num %3d  pan %3d"
    Debug_Print(8, _020991F0, se_id, pan);
    
    command = AllocAudioCommandBlocking(AUDIO_COMMAND_CHANGE_SE_PAN);
    command->se.id = se_id;
    command->se.fade_frames = fade_frames;
    command->se.pan = pan;
    
    SendAudioCommand2(command);
}

void StopSeCommand(u16 se_id)
{
    struct audio_command* command;

    // _02099210 is "se stop  num %3d"
    Debug_Print(8, _02099210, se_id);
    
    command = AllocAudioCommandBlocking(AUDIO_COMMAND_STOP_SE);
    command->se.id = se_id;
    command->se.fade_frames = 0;
    
    SendAudioCommand2(command);
}

void FadeOutSe(u16 se_id, u16 fade_out_frames)
{
    struct audio_command* command;

    // _02099224 is "se stop  num %3d  time %3d"
    Debug_Print(8, _02099224, se_id, fade_out_frames);
    
    command = AllocAudioCommandBlocking(AUDIO_COMMAND_STOP_SE);
    command->se.id = se_id;
    command->se.fade_frames = fade_out_frames;
    
    SendAudioCommand2(command);
}

void UnloadDynamicSeVeneer(void)
{
    UnloadDynamicSe();
}

void ShutdownSoundDriverVeneer(void)
{
    ShutdownSoundDriver();
}

void SuspendSoundDriverVeneer(void)
{
    SuspendSoundDriver();
}

void ResumeSoundDriverVeneer(void)
{
    ResumeSoundDriver();
}

void InitAudioSystem(void)
{
    struct audio_command *command;
    s32 idx;

    InitSoundSystem();
    sub_02002C40(&_020AF7C0);
    sub_02002F34(&_022A4C00, 17);
    sub_02002F34(&_022A4C28, 17);
    sub_02002A9C(&_020AF7E4, 16, 16);
    
    idx = 0;
    command = AUDIO_COMMANDS_BUFFER;

    for (; idx < 16; ++idx, ++command)
    {
        command->type = AUDIO_COMMAND_FREE;
    }

    // Allocates three audio thread stacks for playback monitor, dispatcher, and worker threads
    _020AF780.playback_monitor.stack_bottom = MemAlloc(_020AF780.playback_monitor.stack_size, 0x701);
    _020AF780.dispatcher.stack_bottom = MemAlloc(_020AF780.dispatcher.stack_size, 0x701);
    _020AF780.worker.stack_bottom = MemAlloc(_020AF780.worker.stack_size, 0x701);
    
    sub_02002778(&_020AF96C, &_020AF7AC, NULL);
    sub_02002778(&_020AFA48, &_020AF784, NULL);
    sub_02002778(&_020AF890, &_020AF798, NULL);
    sub_02002E98(&_020AF7C0);
    sub_020027E8(&_020AF96C);
    sub_02002CB4(&_020AF7C0);
    sub_02002CAC(&_020AF7C0, 8);
    sub_02002E98(&_020AF7C0);
    
    _020AF780.initialized = 1;
}

void AudioPlaybackMonitorLoop(void)
{
    ManipBgmPlayback();
    sub_020027E8(&_020AFA48);
    sub_020027E8(&_020AF890);

    while (TRUE)
    {
        sub_02003AB0();
        ManipBgmPlayback();
    }
}

void AudioCommandDispatcherLoop(void)
{
    struct audio_command *command;

    while (TRUE)
    {
        // Receive command from audio command message queue
        sub_02002F98(&_022A4C00, &command, 1);
        
        if (command->type == AUDIO_COMMAND_UNKNOWN_1)
        {
            // Weird read of the volatile boolean for matching, unused in this branch
            (void)_020AF780.initialized;
            continue;
        }

        if (Debug_GetDebugFlag(DEBUG_FLAG_SOUND_OFF) == 0)
        {            
            switch (command->type)
            {
                default:
                    break;
                
                case AUDIO_COMMAND_RESET_SOUND_DRIVER:
                case AUDIO_COMMAND_PLAY_BGM:
                case AUDIO_COMMAND_PLAY_BGM_WHEN_IDLE:
                case AUDIO_COMMAND_STOP_BGM:
                case AUDIO_COMMAND_CHANGE_BGM_VOLUME:
                case AUDIO_COMMAND_PLAY_BGM2:
                case AUDIO_COMMAND_PLAY_BGM2_WHEN_IDLE:
                case AUDIO_COMMAND_STOP_BGM2:
                case AUDIO_COMMAND_CHANGE_BGM2_VOLUME:
                case AUDIO_COMMAND_PLAY_ME:
                case AUDIO_COMMAND_STOP_ME:
                    sub_02002F7C(&_022A4C28, command, 1);
                    continue;
                
                case AUDIO_COMMAND_PLAY_SE:
                case AUDIO_COMMAND_PLAY_SE_FULL_SPEC:
                case AUDIO_COMMAND_CHANGE_SE_VOLUME:
                case AUDIO_COMMAND_CHANGE_SE_PAN:
                    if (IsNonDynamicSeCategory(command->se.id) == 0)
                    {
                        sub_02002F7C(&_022A4C28, command, 1);
                        continue;
                    }
                                        
                    switch (command->type - 13)
                    {
                        default:
                            break;
                        
                        case 0:
                            PlaySe(command->se.id, command->se.volume);
                            break;
                        
                        case 1:
                            PlaySeFullSpec(command->se.id, command->se.fade_frames,
                                           command->se.volume, command->se.pan);
                            break;
                        
                        case 3:
                            SeChangeVolume(command->se.id, command->se.fade_frames,
                                           command->se.volume);
                            break;
                        
                        case 4:
                            SeChangePan(command->se.id, command->se.fade_frames,
                                        command->se.pan);
                            break;
                    }
                    break;
                
                case 15:
                    if ((command->music.id != 0x3F00) && (IsNonDynamicSeCategory(command->music.id)))
                    {
                        StopSe(command->music.id, command->se.fade_frames);
                    }
                    else
                    {
                        sub_02002F7C(&_022A4C28, command, 1);
                        continue;
                    }
                    
                    break;
            }
        }
        sub_02002CB4(&_020AF7C0);
        command->type = AUDIO_COMMAND_FREE;
        sub_02002ECC(&_020AF7C0, &_020AF7E4);
    }
}

void AudioCommandWorkerLoop(void)
{
    struct audio_command *command;

    while (TRUE)
    {
        sub_02002F98(&_022A4C28, &command, 1);
        
        switch (command->type)
        {
            default:
                break;
            
            case AUDIO_COMMAND_RESET_SOUND_DRIVER:
                SoundDriverReset();
                break;
            
            case AUDIO_COMMAND_PLAY_BGM:
                while (GetCurrentMeId() != 998)
                {
                    sub_02003AB0();
                }
                PlayBgm(command->music.id, command->music.fade_frames, command->music.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_PLAY_BGM_WHEN_IDLE:
                while (GetCurrentMeId() != 998)
                {
                    sub_02003AB0();
                }
                
                while (GetBgmId() != 999)
                {
                    sub_02003AB0();
                }
                
                PlayBgm(command->music.id, command->music.fade_frames, command->music.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_STOP_BGM:
                StopBgm(command->music.fade_frames);
                break;
            
            case AUDIO_COMMAND_CHANGE_BGM_VOLUME:
                ChangeBgm(command->music.fade_frames, command->music.volume);
                break;
            
            case AUDIO_COMMAND_PLAY_BGM2:
                while (GetCurrentMeId() != 998)
                {
                    sub_02003AB0();
                }
                
                PlayBgm2(command->music.id, command->music.fade_frames, command->music.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_PLAY_BGM2_WHEN_IDLE:
                while (GetCurrentMeId() != 998)
                {
                    sub_02003AB0();
                }
                
                while (GetCurrentBgm2Id() != 999)
                {
                    sub_02003AB0();
                }
                
                PlayBgm2(command->music.id, command->music.fade_frames, command->music.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_STOP_BGM2:
                StopBgm2(command->music.fade_frames);
                break;
            
            case AUDIO_COMMAND_CHANGE_BGM2_VOLUME:
                ChangeBgm2(command->music.fade_frames, command->music.volume);
                break;
            
            case AUDIO_COMMAND_PLAY_ME:
                PlayME(command->music.id, command->music.fade_frames, command->music.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_STOP_ME:
                StopME(command->music.fade_frames);
                break;
            
            case AUDIO_COMMAND_PLAY_SE:
                PlaySe(command->se.id, command->se.volume);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_PLAY_SE_FULL_SPEC:
                PlaySeFullSpec(command->se.id, command->se.fade_frames, command->se.volume, command->se.pan);
                sub_02003AB0();
                break;
            
            case AUDIO_COMMAND_STOP_SE:
                StopSe(command->se.id, command->se.fade_frames);
                break;
            
            case AUDIO_COMMAND_CHANGE_SE_VOLUME:
                SeChangeVolume(command->se.id, command->se.fade_frames, command->se.volume);
                break;
            
            case AUDIO_COMMAND_CHANGE_SE_PAN:
                SeChangePan(command->se.id, command->se.fade_frames, command->se.pan);
                break;
        }
        
        sub_02002CB4(&_020AF7C0);
        // Mark the pool entry as free
        command->type = AUDIO_COMMAND_FREE;
        sub_02002ECC(&_020AF7C0, &_020AF7E4);        
    }
}

struct audio_command *AllocAudioCommandBlocking(u32 type)
{
    // Aquire pool mutex
    sub_02002D14(&_020AF7C0, &_020AF7E4);
    struct audio_command *command;

    s32 i = 0;
    command = AUDIO_COMMANDS_BUFFER;

    for (; i < 16; i++, command++)
    {
        if (command->type == AUDIO_COMMAND_FREE)
        {
            command->type = type;
            sub_02002E98(&_020AF7C0);
            return command;
        }
    }

    // Release mutex
    sub_02002E98(&_020AF7C0);
    return NULL;
}

void SendAudioCommand2(struct audio_command *command)
{
    if (_022A4C00_fields.allocated_capacity == _022A4C00_fields.queue.msgCount)
    {
        // _02099240 is "audio command list"
        sub_02002FB4(&_022A4C00, _02099240);
    }
    sub_02002CB4(&_020AF7C0);
    _020AF780.commands_pending = TRUE;
    sub_02002E98(&_020AF7C0);
    sub_02002F7C(&_022A4C00, command, 1);
}

void WaitAndLockAudioCommandMutex(void)
{
    sub_02002D14(&_020AF7C0, &_020AF7E4);
}

struct audio_command *AllocAudioCommand(u32 type)
{
    struct audio_command *command;

    s32 i = 0;
    command = AUDIO_COMMANDS_BUFFER;

    for (; i < 16; i++, command++)
    {
        if (command->type == AUDIO_COMMAND_FREE)
        {
            command->type = type;
            return command;
        }
    }

    return NULL;
}

void SendAudioCommand(struct audio_command *command)
{
    if (_022A4C00_fields.allocated_capacity == _022A4C00_fields.queue.msgCount)
    {
        // _02099240 is "audio command list"
        sub_02002FB4(&_022A4C00, _02099240);
    }
    _020AF780.commands_pending = TRUE;
    sub_02002E98(&_020AF7C0);
    sub_02002F7C(&_022A4C00, command, TRUE);
}

void UnlockAudioCommandMutexAndSignal(void)
{
    sub_02002ECC(&_020AF7C0, &_020AF7E4);
}

void InitSoundSystem(void)
{
    struct dse_driver_settings dse_driver_settings;
    struct audio_resource system_se_resource;
    struct audio_resource motion_se_resource;

    sub_02002C40(&_020AFB28);
    sub_02002CAC(&_020AFB28, 4);
    SND_Init();
    Snd_LockChannel(0xFFFF, 0);
    
    DseDriver_LoadDefaultSettings(&dse_driver_settings);
    _022A4E50[0].driver_heap = MemAlloc(0x10000, 2);
    _022A4E50[0].asset_arena = MemArenaAlloc(0, 0x3C000, 0x14, 2);
    DseDriver_ConfigureHeap(&dse_driver_settings, _022A4E50[0].driver_heap, 0x10000);
    sub_0206C36C(&dse_driver_settings, 0, 4);
    sub_0206C39C(&dse_driver_settings, 0, 0xF);
    DseDriver_Init(&dse_driver_settings);
    
    LoadAudioFile(&system_se_resource, _0209939C);
    s32 system_se_bank_handle = DseSwd_LoadBank(system_se_resource.data, 0, 0);
    _022A4E58.system_se_bank_handle = system_se_bank_handle;
    // Redundant assignments for matching
    _022A4E58.system_se_bank_handle = system_se_bank_handle;
    _022A4E58.system_se_bank_handle = system_se_bank_handle;
    _022A4E58.system_se_bank_handle = system_se_bank_handle;
    // _020993B4 is "entry system se swd %04x\n"
    Debug_Print0(_020993B4, system_se_bank_handle);

    
    LoadAudioFile(&system_se_resource, _020993D0);
    s32 system_se_handle = DseSe_Load(system_se_resource.data);
    _022A4E58.system_se_handle = system_se_handle;
    // Redundant assignment for matching
    _022A4E58.system_se_handle = system_se_handle;
    // _020993E8 is "entry system se sed %04x\n"
    Debug_Print0(_020993E8, system_se_handle);
    
    LoadAudioFile(&motion_se_resource, _02099404);
    s32 motion_se_bank_handle = DseSwd_LoadBank(motion_se_resource.data, 0, 0);
    _022A4E58.motion_se_bank_handle = motion_se_bank_handle;
    // _02099418 is "entry motion se swd %04x\n"
    Debug_Print0(_02099418, motion_se_bank_handle);
    
    LoadAudioFile(&motion_se_resource, _02099434);
    s32 motion_se_handle = DseSe_Load(motion_se_resource.data);
    _022A4E58.motion_se_handle = motion_se_handle;
    // _02099448 is "entry motion se sed %04x\n"
    Debug_Print0(_02099448, motion_se_handle);
    
    _022A4E58.dynamic_se_bank_count = 0;
    _022A4E58.me_mode = 0;
    _022A4E58.bgm_state = 0;
    _022A4E58.bgm2_state = 0;
    _022A4E58.me_state = 0;
    _022A4E58.bgm_id = 999;
    _022A4E58.bgm2_id = 999;
    _022A4E58.me_id = 998;
    _022A4E58.dynamic_se_state = 0;
    _022A4E58.dynamic_se_id = 0x3F00;
    _022A4E58.dynamic_se_loaded_id = 0x3F00;
    
    ZInit8((struct iovec *)&_022A4E7C);
    ZInit8((struct iovec *)&_022A4E84);
    ZInit8((struct iovec *)&_022A4E8C);
    ZInit8((struct iovec *)&_022A4EA4);
    ZInit8((struct iovec *)&_022A4EAC);
    ZInit8((struct iovec *)&_022A4EB4);
    ZInit8((struct iovec *)&_022A4EC4);
    ZInit8((struct iovec *)&_022A4ECC);
    ZInit8((struct iovec *)&_022A4EF4);
    
    for (s32 i = 0; i < 4; ++i)
    {
        ZInit8((struct iovec *)&_022A4EFC[i]);
    }
    
    _022A4E58.bgm_bank_handle = DseSwd_LoadMainBank(_020AFB4C, 0, 0, 0);
    sub_02002E98(&_020AFB28);
}

void ManipBgmPlayback(void)
{
    struct dse_sequence_params dse_params;

    sub_02002CB4(&_020AFB28);

    if (_022A4E58.me_mode == 0)
    {
        if ((_022A4E58.bgm_state == 2) && (DseBgm_IsPlaying(_022A4E58.bgm_handle) == 0))
        {
            // _02099464 is "bgm end %d"
            Debug_Print(7, _02099464, _022A4E58.bgm_id);
            UnloadBgmResources();
            _022A4E58.bgm_state = 0;
            _022A4E58.bgm_id = 999;
        }
        if ((_022A4E58.bgm2_state == 2) && (DseBgm_IsPlaying(_022A4E58.bgm2_handle) == 0))
        {
            // _02099470 is "bgm2 end %d"
            Debug_Print(7, _02099470, _022A4E58.bgm2_id);
            UnloadBgm2Resources();
            _022A4E58.bgm2_state = 0;
            _022A4E58.bgm2_id = 999;
        }
    }
    else if (_022A4E58.me_mode == 1)
    {
        if (_022A4E58.me_state == 2)
        {
            if (DseBgm_IsPlaying(_022A4E58.me_handle) == 0)
            {
                UnloadMeResources();
                _022A4E58.me_state = 0;
                _022A4E58.me_id = 998;
                if (_022A4E58.bgm_state == 2)
                {
                    // _0209947C is "resume bgm %d"
                    Debug_Print(7, _0209947C, _022A4E58.bgm_id);
                    dse_params.control = DSE_PARAM_VOLUME;
                    dse_params.volume =
                        ((s32)(_022A4E58.bgm_volume * 0x7F) >> 8) + 0x03E80000;
                    // Worthless duplicate assignment that is somehow necessary for matching
                    dse_params.control = DSE_PARAM_VOLUME;
                    ResumeBgm(_022A4E58.bgm_handle, &dse_params, 0);
                }
                if (_022A4E58.bgm2_state == 2)
                {
                    // _0209948C is "resume bgm2 %d"
                    Debug_Print(7, _0209948C, _022A4E58.bgm2_id);
                    dse_params.control = DSE_PARAM_VOLUME;
                    dse_params.volume =
                        ((s32)(_022A4E58.bgm2_volume * 0x7F) >> 8) + 0x03E80000;
                    // Same as above
                    dse_params.control = DSE_PARAM_VOLUME;
                    ResumeBgm(_022A4E58.bgm2_handle, &dse_params, 0);
                }
                _022A4E58.me_mode = 0;
            }
        }
    }
        
    sub_02002E98(&_020AFB28);
}

void UnloadDynamicSe(void)
{
    sub_02002CB4(&_020AFB28);
    if ((_022A4E58.dynamic_se_state == 2) && (DseSe_HasPlayingInstances(_022A4E58.dynamic_se_dse_id, 0) == 0))
    {
        UnloadDynamicSeBanks();
        _022A4E58.dynamic_se_id = 0x3F00;
        _022A4E58.dynamic_se_state = 0;
    }
    sub_02002E98(&_020AFB28);
}

void SoundDriverReset(void)
{
    sub_02002CB4(&_020AFB28);
    // _0209949C is "SoundDriver_Reset\n"
    Debug_Print(6, _0209949C);
    
    if (_022A4E58.me_mode == 1)
    {
        while (_022A4E58.me_state == 1)
        {
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
        }
        if ((_022A4E58.me_state == 2) && (DseBgm_IsPlaying(_022A4E58.me_handle) > 0))
        {
            DseBgm_Stop(_022A4E58.me_handle, 0);
            
            while (DseBgm_IsPlaying(_022A4E58.me_handle))
            {
                sub_02002E98(&_020AFB28);
                sub_02003AB0();
                sub_02002CB4(&_020AFB28);
            }
        }
        UnloadMeResources();
        _022A4E58.me_id = 998;
    }
    
    while (TRUE)
    {
        if (_022A4E58.bgm_state == 2)
        {
            DseBgm_Stop(_022A4E58.bgm_handle, 0);
            if (DseBgm_IsPlaying(_022A4E58.bgm_handle) == 0)
            {
                UnloadBgmResources();
                _022A4E58.bgm_state = 0;
                _022A4E58.bgm_id = 999;
            }
        }
        
        if (_022A4E58.bgm2_state == 2)
        {
            DseBgm_Stop(_022A4E58.bgm2_handle, 0);
            if (DseBgm_IsPlaying(_022A4E58.bgm2_handle) == FALSE)
            {
                UnloadBgm2Resources();
                _022A4E58.bgm2_state = 0;
                _022A4E58.bgm2_id = 999;
            }
        }
        
        if ((_022A4E58.bgm_state != 0) && (_022A4E58.bgm2_state != 0))
        {
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
            continue;
        }
        
        break;
    }

    StopSe(0x3F00, 0);
    sub_02002E98(&_020AFB28);
}

void ShutdownSoundDriver(void)
{
    if (_020AFB24)
    {
        return;
    }
    
    sub_02002CB4(&_020AFB28);
    sub_0206C620(1);
    _020AFB24 = TRUE;
}

void SuspendSoundDriver(void)
{
    sub_02002CB4(&_020AFB28);
    sub_0206C6BC(0);
    Snd_UnlockChannel(0xFFFF, 0);
    sub_02002E98(&_020AFB28);
}

void ResumeSoundDriver(void)
{
    sub_02002CB4(&_020AFB28);
    Snd_LockChannel(0xFFFF, 0);
    sub_0206C754(0);
    sub_02002E98(&_020AFB28);
}

struct mem_arena* GetAudioMemArena(void)
{
    return _022A4E50[0].asset_arena;
}

s32 LoadAudioFile(struct audio_resource* resource, const u8* filepath)
{
    struct file_stream dse_file;
    s32 dse_file_bytes_read;

    FileRom_InitDataTransfer();
    FileRom_Veneer_FileInit(&dse_file);
    FileRom_HandleOpen(&dse_file, filepath);
    resource->size = FileGetSize(&dse_file);
    resource->data = MemLocateSet(_022A4E50[0].asset_arena, resource->size, 0x2);
    dse_file_bytes_read = FileRom_HandleRead(&dse_file, resource->data, resource->size);
    FileClose(&dse_file);
    FileRom_StopDataTransfer();
    
    return dse_file_bytes_read;
}

s32 LoadAudioFileAsObject(struct audio_resource* resource, const u8* filepath)
{
    struct file_stream dse_file;
    s32 dse_file_bytes_read;

    FileRom_InitDataTransfer();
    FileRom_Veneer_FileInit(&dse_file);
    FileRom_HandleOpen(&dse_file, filepath);
    resource->size = FileGetSize(&dse_file);
    resource->data = MemLocateSet(_022A4E50[0].asset_arena, resource->size, 0x302);
    dse_file_bytes_read = FileRom_HandleRead(&dse_file, resource->data, resource->size);
    FileClose(&dse_file);
    FileRom_StopDataTransfer();
    
    return dse_file_bytes_read;
}

void UnloadBgmResources(void)
{
    if (PointsToZero((struct iovec*) &_022A4E8C))
    {
        return;
    }
    
    DseBgm_Unload(_022A4E58.bgm_handle);
    DseSwd_Unload((u16) _022A4E58.bgm_bank_handle);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm_sequence_file.iov_base);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm_bank_file.iov_base);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm_wave_file.iov_base);
}

void UnloadBgm2Resources(void)
{
    if (PointsToZero((struct iovec*) &_022A4EB4))
    {
        return;
    }
    
    DseBgm_Unload(_022A4E58.bgm2_handle);
    DseSwd_Unload((u16) _022A4E58.bgm2_bank_handle);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm2_sequence_file.iov_base);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm2_bank_file.iov_base);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.bgm2_wave_file.iov_base);
}

void UnloadMeResources(void)
{
    if (PointsToZero((struct iovec*) &_022A4ECC))
    {
        return;
    }
    
    DseBgm_Unload(_022A4E58.me_handle);
    DseSwd_Unload((u16) _022A4E58.me_bank_handle);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.me_sequence_file.iov_base);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.me_bank_file.iov_base);
}

bool8 PlaySeLoad(u16 se_id)
{
    u8 path[0x100];
    u16 used_bank_ids[4];
    s32 se_category;
    s32 se_index;
    s32 se_file_handle;
    s32 se_dse_id;
    s32 used_bank_count;
    s32 loaded_bank_count;
    s32 bank_idx;
    s32 bank_file_id;

    se_category = (se_id >> 8) & 0xFF;
    se_index = se_id & 0xFF;

    if (IsNonDynamicSeCategory(se_id))
    {
        return FALSE;
    }
    
    if (se_index == 0)
    {
        return FALSE;
    }
    
    if (_022A4E58.dynamic_se_loaded_id == se_id)
    {
        return TRUE;
    }
    
    if (_022A4E58.dynamic_se_loaded_id != 0x3F00)
    {
        UnloadDynamicSeBanks();
    }
    
    _022A4E58.dynamic_se_state = 1;
    _022A4E58.dynamic_se_loaded_id = (u16) se_id;
    _022A4E58.dynamic_se_bank_count = 0;

    sprintf(path, _020994B0, _020AFB6C[se_category]);
    // _020994C0 is "se play load %04x [%s]"
    Debug_Print(8, _020994C0, se_id, path);
    sub_02002E98(&_020AFB28);
    LoadAudioFileAsObject(&_022A4EF4, path);
    sub_02002CB4(&_020AFB28);
    
    se_file_handle = DseSe_Load(_022A4E58.dynamic_se_file.iov_base);
    _022A4E58.dynamic_se_handle = se_file_handle;
    
    se_dse_id = se_file_handle + (se_index << 16);
    _022A4E58.dynamic_se_dse_id = se_dse_id;

    used_bank_count = DseSe_GetUsedBankIDs(se_dse_id, used_bank_ids, 4);

    loaded_bank_count = 0;
    // _020994D8 is "se bank list  num %04x[%04x]  sum %3d"
    Debug_Print(8, _020994D8, se_id, se_index, used_bank_count);
    
    for (bank_idx = 0; bank_idx < used_bank_count; ++bank_idx)
    {
        bank_file_id = used_bank_ids[bank_idx] & 0xFF;
        
        // _02099500 is "    [%3d] %3d[%04x]"
        Debug_Print(
            8, _02099500,
            bank_idx, bank_file_id, used_bank_ids[bank_idx]);
        
        sprintf(path, _02099514, bank_file_id);
        // _02099528 is "    load %2d [%s]"
        Debug_Print(8, _02099528, loaded_bank_count, path);
        
        sub_02002E98(&_020AFB28);
        LoadAudioFileAsObject(&_022A4EFC[loaded_bank_count], path);
        sub_02002CB4(&_020AFB28);
        
        _022A4E58.dynamic_se_bank_handles[loaded_bank_count] =
            DseSwd_LoadBank(
                _022A4E58.dynamic_se_bank_files[loaded_bank_count].iov_base,
                0, 0);

        ++loaded_bank_count;
    }
    
    _022A4E58.dynamic_se_bank_count = loaded_bank_count;
    
    if (loaded_bank_count)
    {
        return TRUE;
    }
    
    _022A4E58.dynamic_se_loaded_id = 0x3F00;
    DseSe_Unload((u16)_022A4E58.dynamic_se_handle);
    MemLocateUnset(_022A4E50[0].asset_arena, _022A4E58.dynamic_se_file.iov_base);
    
    return FALSE;
}

void UnloadDynamicSeBanks(void)
{
    s32 bank_count = _022A4E58.dynamic_se_bank_count;

    if (bank_count <= 0)
    {
        return;
    }

    _022A4E58.dynamic_se_bank_count = 0;

    for (s32 bank_idx = 0; bank_idx < bank_count; ++bank_idx)
    {
        DseSwd_Unload(
            (u16)_022A4E58.dynamic_se_bank_handles[bank_idx]);

        MemLocateUnset(
            _022A4E50[0].asset_arena,
            _022A4E58.dynamic_se_bank_files[bank_idx].iov_base);
    }

    DseSe_Unload((u16)_022A4E58.dynamic_se_handle);

    MemLocateUnset(
        _022A4E50[0].asset_arena,
        _022A4E58.dynamic_se_file.iov_base);

    _022A4E58.dynamic_se_loaded_id = 0x3F00;
}

u16 GetBgmId(void)
{
    sub_02002CB4(&_020AFB28);
    u16 music_id = _022A4E58.bgm_id;
    sub_02002E98(&_020AFB28);
    return music_id;
}

bool8 IsSongOver(void)
{
    s32 loop_count;
    bool8 is_over;

    is_over = FALSE;
    sub_02002CB4(&_020AFB28);
    
    if (_022A4E58.bgm_state == 2)
    {
        DseSequence_GetParameter(_022A4E58.bgm_handle, 0xA, &loop_count);
        if (loop_count > _022A4E58.previous_loop_count)
        {
            _022A4E58.previous_loop_count = loop_count;
            is_over = TRUE;
        }
    }
    
    sub_02002E98(&_020AFB28);
    return is_over;
}

void PlayBgm(u16 bgm_id, u16 fade_frames, u16 volume)
{
    struct dse_sequence_params dse_params;
    u8 path[0x80];
    s32 bank_id;
    s32 wave_buffer_size;
    s32 sequence_id;

    sub_02002CB4(&_020AFB28);
    // _0209953C is "bgm play %3d %3d %3d"
    Debug_Print(7, _0209953C, bgm_id, volume, fade_frames);
    
    if (bgm_id == _022A4E58.bgm2_id)
    {
        sub_02002E98(&_020AFB28);
        StopBgm2(0);
        sub_02002CB4(&_020AFB28);
    }
    
    if (_022A4E58.bgm_id != 999)
    {
        sub_02002E98(&_020AFB28);
        StopBgm(0);
        sub_02002CB4(&_020AFB28);
    }
    
    if ((bgm_id < 1) || (bgm_id > 0xC9))
    {
        _022A4E58.bgm_state = 0;
        _022A4E58.bgm_id = 999;
        sub_02002E98(&_020AFB28);
        return;
    }
    
    _022A4E58.bgm_state = 1;
    _022A4E58.bgm_id = (u16) bgm_id;
    _022A4E58.bgm_volume = volume;

    _022A4E58.pending_bgm_signals = 0;
    _022A4E58.previous_loop_count = 0;
    
    if (_022A4E58.me_mode == 0)
    {
        sub_02002E98(&_020AFB28);
        sprintf(path, _02099554, bgm_id);
        LoadAudioFile(&_022A4E8C, path);
        sprintf(path, _0209956C, bgm_id);
        LoadAudioFile(&_022A4E7C, path);
        sub_02002CB4(&_020AFB28);
        bank_id = DseSwd_LoadBank(_022A4E58.bgm_bank_file.iov_base, 0, 0);
        _022A4E58.bgm_bank_handle = bank_id;
        wave_buffer_size = DseSwd_LoadWaves((u16) bank_id, 0);
        _022A4E58.bgm_wave_file.iov_len = wave_buffer_size;
        _022A4E58.bgm_wave_file.iov_base = MemLocateSet(_022A4E50[0].asset_arena, wave_buffer_size, 2);
        sub_02002E98(&_020AFB28);
        FileRom_InitDataTransfer();
        sub_02003AB0();
        DseSwd_LoadWaves((u16) _022A4E58.bgm_bank_handle, _022A4E58.bgm_wave_file.iov_base);
        
        do
        {
            sub_02003AB0();
        } while (DseSwd_IsBankLoading());
        
        FileRom_StopDataTransfer();
        sub_02002CB4(&_020AFB28);
        sequence_id = DseBgm_Load(_022A4E58.bgm_sequence_file.iov_base);
        _022A4E58.bgm_handle = sequence_id;
        DseBgm_SetSignalCallback(sequence_id, BgmSignalCallback, 0);
        
        dse_params.control = DSE_PARAM_VOLUME;
        
        u16 duration = fade_frames * 1000 / 60;
        s32 scaled_volume = (volume * 127) >> 8;
        
        dse_params.volume = scaled_volume + (duration << 16);
        dse_params.control = DSE_PARAM_VOLUME;
        
        ResumeBgm(_022A4E58.bgm_handle, &dse_params, 1);
    }
    
    _022A4E58.bgm_state = 2;
    sub_02002E98(&_020AFB28);
}

void StopBgm(u16 fade_frames)
{
    sub_02002CB4(&_020AFB28);
    // _020995E8 is "bgm stop %3d"
    Debug_Print(7, _02099584, fade_frames);
    if (_022A4E58.bgm_state != 0)
    {
        while (_022A4E58.bgm_state == 1)
        {
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
        }


        if (_022A4E58.bgm_state == 2)
        {
            u16 fade_ms = fade_frames * 1000 / 60;
        
            DseBgm_Stop(_022A4E58.bgm_handle, fade_ms);
            // _02099594 is "BgmStop  mode %d %d  num %d  time %d\n"
            Debug_Print0(_02099594, _022A4E58.me_mode, _022A4E58.bgm_state, _022A4E58.bgm_id, fade_frames);
        
            if (fade_frames == 0 || _022A4E58.me_mode != 0)
            {
                while (DseBgm_IsPlaying(_022A4E58.bgm_handle))
                {
                    sub_02002E98(&_020AFB28);
                    sub_02003AB0();
                    sub_02002CB4(&_020AFB28);
                }
                
                UnloadBgmResources();
                _022A4E58.bgm_state = 0;
                _022A4E58.bgm_id = 999;
            }
        }
    }
    
    sub_02002E98(&_020AFB28);
}

void ChangeBgm(u16 fade_frames, u16 volume)
{
    struct dse_sequence_params dse_params;

    sub_02002CB4(&_020AFB28);
    // _020995BC is "bgm change %3d %3d"
    Debug_Print(7, _020995BC, volume, fade_frames);
    
    if (_022A4E58.bgm_state != 0)
    {
        if (_022A4E58.me_mode == 0)
        {
            dse_params.control = DSE_PARAM_VOLUME;
            
            u16 duration = fade_frames * 1000 / 60;
            s32 scaled_volume = (volume * 127) >> 8;
            
            dse_params.volume = scaled_volume + (duration << 16);
            dse_params.control = DSE_PARAM_VOLUME;
            DseBgm_SetFades(_022A4E58.bgm_handle, &dse_params);
        }
        _022A4E58.bgm_volume = volume;
    }
    
    sub_02002E98(&_020AFB28);
}

bool8 PollBgmSignal(void)
{
    bool8 signal_ready;

    sub_02002CB4(&_020AFB28);

    if (_022A4E58.bgm_state != 0)
    {
        if ((s32) _022A4E58.pending_bgm_signals > 0)
        {
            signal_ready = TRUE;
            _022A4E58.pending_bgm_signals--;
        }
        else
        {
            signal_ready = FALSE;
        }
    }
    else
    {
        signal_ready = TRUE;
    }
    
    sub_02002E98(&_020AFB28);
    return signal_ready;
}

u16 GetCurrentBgm2Id(void)
{
    u16 bgm2_id;

    sub_02002CB4(&_020AFB28);
    bgm2_id = _022A4E58.bgm2_id;
    sub_02002E98(&_020AFB28);
    return bgm2_id;
}

void PlayBgm2(u16 bgm_id, u16 fade_frames, u16 volume)
{
    struct dse_sequence_params dse_params;
    u8 path[0x80];
    s32 bank_id;
    s32 wave_buffer_size;
    s32 sequence_id;

    sub_02002CB4(&_020AFB28);
    // _020995D0 is "bgm2 play %3d %3d %3d"
    Debug_Print(7, _020995D0, bgm_id, volume, fade_frames);
    
    if (bgm_id == _022A4E58.bgm_id)
    {
        sub_02002E98(&_020AFB28);
        StopBgm(0);
        sub_02002CB4(&_020AFB28);
    }
    
    if (_022A4E58.bgm2_id != 999)
    {
        sub_02002E98(&_020AFB28);
        StopBgm2(0);
        sub_02002CB4(&_020AFB28);
    }
    
    if ((bgm_id < 1) || (bgm_id > 0xC9))
    {
        _022A4E58.bgm2_state = 0;
        _022A4E58.bgm2_id = 999;
        sub_02002E98(&_020AFB28);
        return;
    }
    
    _022A4E58.bgm2_state = 1;
    _022A4E58.bgm2_id = bgm_id;
    _022A4E58.bgm2_volume = volume;
    
    if (_022A4E58.me_mode == 0)
    {
        sub_02002E98(&_020AFB28);
        sprintf(path, _02099554, bgm_id);
        LoadAudioFileAsObject(&_022A4EB4, path);
        sprintf(path, _0209956C, bgm_id);
        LoadAudioFileAsObject(&_022A4EA4, path);
        sub_02002CB4(&_020AFB28);
        bank_id = DseSwd_LoadBank(_022A4E58.bgm2_bank_file.iov_base, 0, 0);
        _022A4E58.bgm2_bank_handle = bank_id;
        wave_buffer_size = DseSwd_LoadWaves((u16) bank_id, 0);
        _022A4E58.bgm2_wave_file.iov_len = wave_buffer_size;
        _022A4E58.bgm2_wave_file.iov_base = MemLocateSet(_022A4E50->asset_arena, wave_buffer_size, 2);
        sub_02002E98(&_020AFB28);
        FileRom_InitDataTransfer();
        sub_02003AB0();
        DseSwd_LoadWaves((u16) _022A4E58.bgm2_bank_handle, _022A4E58.bgm2_wave_file.iov_base);
        
        do
        {
            sub_02003AB0();
        } while (DseSwd_IsBankLoading());
        
        FileRom_StopDataTransfer();
        sub_02002CB4(&_020AFB28);
        sequence_id = DseBgm_Load(_022A4E58.bgm2_sequence_file.iov_base);
        _022A4E58.bgm2_handle = sequence_id;
        DseBgm_SetSignalCallback(sequence_id, &BgmSignalCallback, 0);
        
        dse_params.control = DSE_PARAM_VOLUME;
        
        u16 duration = fade_frames * 1000 / 60;
        s32 scaled_volume = (volume * 127) >> 8;
        
        dse_params.volume = scaled_volume + (duration << 16);
        dse_params.control = DSE_PARAM_VOLUME;
        
        ResumeBgm(_022A4E58.bgm2_handle, &dse_params, 1);
    }
    
    _022A4E58.bgm2_state = 2;
    sub_02002E98(&_020AFB28);
}

void StopBgm2(u16 fade_frames)
{
    sub_02002CB4(&_020AFB28);
    // _020995E8 is "bgm2 stop %3d"
    Debug_Print(7, _020995E8, fade_frames);
    
    if (_022A4E58.bgm2_state != 0)
    {
        while (_022A4E58.bgm2_state == 1)
        {
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
        }

        if (_022A4E58.bgm2_state == 2)
        {
            u16 fade_ms = fade_frames * 1000 / 60;
        
            DseBgm_Stop(_022A4E58.bgm2_handle, fade_ms);
        
            if (fade_frames == 0 || _022A4E58.me_mode != 0)
            {
                while (DseBgm_IsPlaying(_022A4E58.bgm2_handle))
                {
                    sub_02002E98(&_020AFB28);
                    sub_02003AB0();
                    sub_02002CB4(&_020AFB28);
                }
                
                UnloadBgm2Resources();
                _022A4E58.bgm2_state = 0;
                _022A4E58.bgm2_id = 999;
            }
        }
    }
    
    sub_02002E98(&_020AFB28);
}

void ChangeBgm2(u16 fade_frames, u16 volume)
{
    struct dse_sequence_params dse_params;

    sub_02002CB4(&_020AFB28);
    // _020995F8 is "bgm2 change %3d %3d"
    Debug_Print(7, _020995F8, volume, fade_frames);
    
    if (_022A4E58.bgm2_state != 0)
    {
        if (_022A4E58.me_mode == 0)
        {
            dse_params.control = DSE_PARAM_VOLUME;
            
            u16 duration = fade_frames * 1000 / 60;
            s32 scaled_volume = (volume * 127) >> 8;
            
            dse_params.volume = scaled_volume + (duration << 16);
            
            dse_params.control = DSE_PARAM_VOLUME;
            
            DseBgm_SetFades(_022A4E58.bgm2_handle, &dse_params);
        }
        
        _022A4E58.bgm2_volume = volume;
    }
    
    sub_02002E98(&_020AFB28);
}

u16 GetCurrentMeId(void)
{
    u16 me_id;

    sub_02002CB4(&_020AFB28);
    me_id = _022A4E58.me_id;
    sub_02002E98(&_020AFB28);
    return me_id;
}

void PlayME(u16 me_id, u16 fade_frames, u16 volume)
{
    struct dse_sequence_params dse_params;
    u8 path[0x80];

    sub_02002CB4(&_020AFB28);
    // _0209960C is "me play %3d %3d %3d"
    Debug_Print(7, _0209960C, me_id, volume, fade_frames);
    
    if (me_id > 13)
    {
        me_id = 0;
    }
    
    if (_022A4E58.me_mode == 0)
    {
        _022A4E58.me_mode = 1;
        _022A4E58.me_state = 1;
        _022A4E58.me_id = (s16) me_id;

        while (TRUE)
        {
            s32 bgm_state = _022A4E58.bgm_state;
        
            if (bgm_state == 0)
                break;
        
            if (bgm_state == 2)
            {
                DseBgm_Stop(_022A4E58.bgm_handle, 0);
                break;
            }
        
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
        }

        while (TRUE)
        {
            s32 bgm2_state = _022A4E58.bgm2_state;
            
            if (bgm2_state == 0)
                break;

            if (_022A4E58.bgm2_state == 2)
            {
                DseBgm_Stop(_022A4E58.bgm2_handle, 0);
                break;
            }
            
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);

        } 
    }    
    else if (_022A4E58.me_state == 2)
    {
        sub_02002E98(&_020AFB28);
        StopME(0);
        sub_02002CB4(&_020AFB28);


        while (DseBgm_IsPlaying(_022A4E58.me_handle) != 0)
        {
            sub_02002E98(&_020AFB28);
            sub_02003AB0();
            sub_02002CB4(&_020AFB28);
        }
    
        UnloadMeResources();
    }
    
    _022A4E58.me_mode = 1;
    _022A4E58.me_state = 1;
    _022A4E58.me_id = (s16) me_id;
    sub_02002E98(&_020AFB28);
    sprintf(path, _02099620, me_id);
    LoadAudioFile(&_022A4ECC, path);
    sprintf(path, _02099634);
    LoadAudioFile(&_022A4EC4, path);
    sub_02002CB4(&_020AFB28);
    _022A4E58.me_bank_handle = DseSwd_LoadBank(_022A4E58.me_bank_file.iov_base, 0, 0);
    _022A4E58.me_handle = DseBgm_Load(_022A4E58.me_sequence_file.iov_base);

    dse_params.control = DSE_PARAM_VOLUME;
    u16 duration = fade_frames * 1000 / 60;
    dse_params.volume = duration << 16;
    dse_params.volume += (volume * 127) >> 8;
    dse_params.control = DSE_PARAM_VOLUME;
    ResumeBgm(_022A4E58.me_handle, &dse_params, 1);
    _022A4E58.me_state = 2;
    sub_02002E98(&_020AFB28);
}

void StopME(u16 fade_frames)
{
    sub_02002CB4(&_020AFB28);
    // _02099644 is "me stop %3d"
    Debug_Print(7, _02099644, fade_frames);
    
    if ((_022A4E58.me_mode == 1) && (_022A4E58.me_state == 2))
    {
        u16 fade_duration = fade_frames * 1000 / 60;
        DseBgm_Stop(_022A4E58.me_handle, fade_duration);
    }
    sub_02002E98(&_020AFB28);
}

bool8 IsSeActive(u16 se_id)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u32 se_category = (se_id >> 8) & 0xFF;
    u32 se_index = se_id & 0xFF;
    
    bool8 is_active = FALSE;
    sub_02002CB4(&_020AFB28);
    
    if ((se_index != 0) && (se_category != 0x3F))
    {
        if (se_category == 1)
        {
            if (DseSe_HasPlayingInstances(_022A4E58.motion_se_handle, (u16) se_index) > 0)
            {
                is_active = TRUE;
            }
        }
        else if (_022A4E58.dynamic_se_id == se_id)
        {
            is_active = TRUE;
        }
    }
    
    sub_02002E98(&_020AFB28);
    return is_active;
}

void PlaySe(u16 se_id, u16 volume)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u32 se_category = (se_id >> 8) & 0xFF;
    u32 se_index = se_id & 0xFF;
    s32 dse_se_id;
    struct dse_sequence_params dse_params;

    sub_02002CB4(&_020AFB28);
    // _02099650 is "se play %3d %3d"
    Debug_Print(8, _02099650, se_id, volume);
    
    dse_params.control = DSE_PARAM_VOLUME;
    dse_params.volume = (volume * 127) >> 8;
    dse_params.control = DSE_PARAM_VOLUME;

    if (se_index != 0)
    {
        if (se_category == 0x3F)
        {
            dse_se_id = _022A4E58.system_se_handle + (se_index << 16);
            _022A4E58.system_se_last_id = dse_se_id;
            DseSe_Play(dse_se_id, 0, &dse_params);
        }
        else if (se_category == 1)
        {
            dse_se_id = _022A4E58.motion_se_handle + (se_index << 16);
            _022A4E58.motion_se_last_id = dse_se_id;
            DseSe_Play(dse_se_id, 0, &dse_params);
        }
        else
        {
            u32 prev_dynamic_se_state = _022A4E58.dynamic_se_state;
            u32 prev_dynamic_se_id = _022A4E58.dynamic_se_id;

            _022A4E58.dynamic_se_state = 1;
            _022A4E58.dynamic_se_id = (u16) se_id;

            if ((prev_dynamic_se_state != 0) && (prev_dynamic_se_id != 0x3F00))
            {
                DseSe_Stop(_022A4E58.dynamic_se_dse_id, 0, 0);

                while (DseSe_HasPlayingInstances(_022A4E58.dynamic_se_dse_id, 0) > 0)
                {
                    sub_02002E98(&_020AFB28);
                    sub_02003AB0();
                    sub_02002CB4(&_020AFB28);
                }
            }

            if (PlaySeLoad(se_id) == 0)
            {
                _022A4E58.dynamic_se_state = 0;
                _022A4E58.dynamic_se_id = 0x3F00U;
            }
            else
            {
                _022A4E58.dynamic_se_state = 2;
                dse_se_id = _022A4E58.dynamic_se_handle + (se_index << 16);
                _022A4E58.dynamic_se_dse_id = dse_se_id;
                DseSe_Play(dse_se_id, 0, &dse_params);
            }
        }
    }

    sub_02002E98(&_020AFB28);
}

void PlaySeFullSpec(u16 se_id, u16 fade_frames, u16 volume, s16 pan)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u8 se_category = (se_id >> 8) & 0xFF;
    u8 se_index = se_id & 0xFF;
    s32 dse_se_id;
    struct dse_sequence_params dse_params;

    sub_02002CB4(&_020AFB28);
    // _02099660 is "se play full spec %3d %3d %3d %3d"
    Debug_Print(8, _02099660, se_id, fade_frames, volume, pan);
    
    dse_params.control = DSE_PARAM_VOLUME;
    u16 duration = fade_frames * 1000 / 60;
    dse_params.volume = duration << 16;
    dse_params.volume += (volume * 127) >> 8;
    dse_params.pan = pan * 63 / 256 + 64;
    dse_params.control = DSE_PARAM_VOLUME | DSE_PARAM_PAN;

    if (se_index != 0)
    {
        if (se_category == 0x3F)
        {
            dse_se_id = _022A4E58.system_se_handle + (se_index << 16);
            _022A4E58.system_se_last_id = dse_se_id;
            DseSe_Play(dse_se_id, 0, &dse_params);
        }
        else if (se_category == 1)
        {
            dse_se_id = _022A4E58.motion_se_handle + (se_index << 16);
            _022A4E58.motion_se_last_id = dse_se_id;
            DseSe_Play(dse_se_id, 0, &dse_params);
        }
        else
        {
            u32 prev_dynamic_se_state = _022A4E58.dynamic_se_state;
            u32 prev_dynamic_se_id = _022A4E58.dynamic_se_id;

            _022A4E58.dynamic_se_state = 1;
            _022A4E58.dynamic_se_id = (u16) se_id;

            if ((prev_dynamic_se_state != 0) && (prev_dynamic_se_id != 0x3F00))
            {
                DseSe_Stop(_022A4E58.dynamic_se_dse_id, 0, 0);

                while (DseSe_HasPlayingInstances(_022A4E58.dynamic_se_dse_id, 0) > 0)
                {
                    sub_02002E98(&_020AFB28);
                    sub_02003AB0();
                    sub_02002CB4(&_020AFB28);
                }
            }

            if (PlaySeLoad(se_id) == 0)
            {
                _022A4E58.dynamic_se_state = 0;
                _022A4E58.dynamic_se_id = 0x3F00;
            }
            else
            {
                _022A4E58.dynamic_se_state = 2;
                dse_se_id = _022A4E58.dynamic_se_handle + (se_index << 16);
                _022A4E58.dynamic_se_dse_id = dse_se_id;
                DseSe_Play(dse_se_id, 0, &dse_params);
            }
        }
    }

    sub_02002E98(&_020AFB28);
}

void SeChangeVolume(u16 se_id, u16 fade_frames, u16 volume)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u8 se_category = (se_id >> 8) & 0xFF;
    u8 se_index = se_id & 0xFF;
    s32 dse_se_id;
    struct dse_sequence_params dse_params;
    
    sub_02002CB4(&_020AFB28);
    // _02099684 is "se change volume %3d %3d %3d"
    Debug_Print(8, _02099684, se_id, fade_frames, volume);

    // Baffling assignment that does not do anything
    dse_params.control = DSE_PARAM_VOLUME;

    s32 milliseconds = fade_frames * 1000 / 60;
    u32 duration = (u16)milliseconds;
    u32 volume_data = (volume * 127) >> 8;

    // Somehow this unnecessary assignment needs to be done for matching
    dse_params.volume = (milliseconds << 16) + volume_data;
    
    dse_params.volume = duration << 16;
    dse_params.volume += volume_data;

    dse_params.control = DSE_PARAM_VOLUME;

    
    if (se_index != 0)
    {
        if (se_category == 0x3F)
        {
            dse_se_id = _022A4E58.system_se_handle + (se_index << 16);
        }
        else if (se_category == 1)
        {
            dse_se_id = _022A4E58.motion_se_handle + (se_index << 16);
        }
        else
        {
            dse_se_id = _022A4E58.dynamic_se_handle + (se_index << 16);
        }
        sub_0206F5C8(dse_se_id, 0, &dse_params);
    }
    sub_02002E98(&_020AFB28);
}

void SeChangePan(u16 se_id, u16 fade_frames, s16 pan)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u8 se_category = (se_id >> 8) & 0xFF;
    u8 se_index = se_id & 0xFF;
    s32 dse_se_id;
    struct dse_sequence_params dse_params;
    
    sub_02002CB4(&_020AFB28);
    // _020996A4 is "se change pan %3d %3d %3d"
    Debug_Print(8, _020996A4, se_id, fade_frames, pan);

    // Baffling assignment that does not do anything
    dse_params.control = DSE_PARAM_VOLUME;

    s32 milliseconds = fade_frames * 1000 / 60;
    s32 pan_offset = pan * 63 / 256;

    u32 duration = milliseconds << 16;

    dse_params.control = DSE_PARAM_PAN;

    s32 adjusted_pan = pan_offset + 64;
    u32 truncated_duration = duration >> 16;

    adjusted_pan += (truncated_duration << 16);

    // First assignment is completely useless, but somehow necessary to match
    dse_params.pan = adjusted_pan;
    dse_params.pan = (((u16)milliseconds & 0xFFFF) << 16) +
                   (pan_offset + 64);
    
    if (se_index != 0)
    {
        if (se_category == 0x3F)
        {
            dse_se_id = _022A4E58.system_se_handle + (se_index << 16);
        }
        else if (se_category == 1)
        {
            dse_se_id = _022A4E58.motion_se_handle + (se_index << 16);
        }
        else
        {
            dse_se_id = _022A4E58.dynamic_se_handle + (se_index << 16);
        }
        sub_0206F5C8(dse_se_id, 0, &dse_params);
    }
    sub_02002E98(&_020AFB28);
}

void StopSe(u16 se_id, u16 fade_frames)
{
    // SE id packs two values into its low 16 bits, the category selector
    // and the sound index within the selected SE resource
    u8 se_category = (se_id >> 8) & 0xFF;
    u8 se_index = se_id & 0xFF;
    s32 dse_se_id;
    
    sub_02002CB4(&_020AFB28);
    // _020996C0 is the string "se stop %3d %3d"
    Debug_Print(8, _020996C0, se_id, fade_frames);
    
    if (se_id == 0x3F00)
    {
        DseSe_StopAll(0);
    }
    else if (se_index != 0)
    {
        if (se_category == 0x3F)
        {
            dse_se_id = _022A4E58.system_se_handle + (se_index << 16);
        }
        else if (se_category == 1)
        {
            dse_se_id = _022A4E58.motion_se_handle + (se_index << 16);
        }
        else
        {
            dse_se_id = _022A4E58.dynamic_se_handle + (se_index << 16);
        }
        DseSe_Stop(dse_se_id, 0, (u16) ((s32) (fade_frames * 0x3E8) / 60));
    }
    sub_02002E98(&_020AFB28);
}

s32 IsNonDynamicSeCategory(u16 se_id)
{
    u8 se_category = (se_id >> 8) & 0xFF;

    return se_category == 0x3F || se_category == 1;
}

s32 BgmSignalCallback(void)
{
    _022A4E58.pending_bgm_signals++;
    return 0;
}
