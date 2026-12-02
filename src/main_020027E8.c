#include "main_020027E8.h"

extern volatile struct unk_0229B0E0 _0229B0E0;

extern void sub_02002670(void);

extern void sub_020026B8(void);

extern struct game_thread *sub_02002580(void);

void sub_020027E8(struct game_thread *p)
{
    OS_WakeupThreadDirect(p->thread);
}

u32 sub_020027F8(struct game_thread *p, u32 prio)
{
    u32 old;

    old = OS_GetThreadPriority(p->thread);
    OS_SetThreadPriority(p->thread, prio);
    return old;
}

u32 sub_02002824(u32 prio)
{
    OSThread *thread;
    u32 old;

    thread = OSi_ThreadInfo.current;
    old = OS_GetThreadPriority(thread);
    OS_SetThreadPriority(thread, prio);
    return old;
}

void sub_02002858(struct game_thread *p, s32 v)
{
    p->descriptor.kind = v;
}

s32 sub_02002860(struct game_thread *p)
{
    if (p != NULL && p->thread != NULL) {
        return p->descriptor.kind;
    }

    return 0;
}

bool8 sub_02002878(s32 v)
{
    struct game_thread *p;

    p = sub_02002580();

    if (p != NULL) {
        return p->descriptor.kind == v;
    }

    return 0;
}

void sub_020028AC(void)
{

}

void sub_020028B0(OSMutex *mutex)
{
    OS_InitMutex(mutex);
    OS_LockMutex(mutex);
    sub_02002670();
    _0229B0E0.field_0x0 += 1;

    if (_0229B0E0.field_0x0 > _0229B0E0.field_0x4) {
        _0229B0E0.field_0x4 = _0229B0E0.field_0x0;
    }

    sub_020026B8();
}

void sub_020028F8(OSMutex *mutex)
{
    OS_UnlockMutex(mutex);
}

void sub_02002904(OSMutex *mutex)
{
    OS_LockMutex(mutex);
}
