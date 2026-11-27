#ifndef PMDSKY_MAIN_020027E8_H
#define PMDSKY_MAIN_020027E8_H

#include "util.h"

struct thread_descriptor {
    /* 0x00 */ void (*entry)(void *);
    /* 0x04 */ void *stack_bottom;
    /* 0x08 */ u32 stack_size;
    /* 0x0C */ u32 priority;
    /* 0x10 */ s32 kind; // thread kind, checked by sub_02002878
}; // sizeof = 0x14

struct game_thread {
    /* 0x00 */ OSThread *thread;
    /* 0x04 */ struct thread_descriptor descriptor;
    /* 0x18 */ void *argument;
    /* 0x1C */ OSThread thread_storage;
}; // sizeof = 0xDC

struct priority_mutex {
    /* 0x00 */ OSMutex mutex;
    /* 0x18 */ struct game_thread *owner_task;
    /* 0x1C */ s32 saved_priority;
    /* 0x20 */ s32 lock_priority;
}; // sizeof = 0x24

struct counting_semaphore {
    /* 0x00 */ OSMessage *message_buffer;
    /* 0x04 */ OSMessage messages[32];
    /* 0x84 */ OSMessageQueue queue;
    /* 0xA4 */ s32 capacity;
    /* 0xA8 */ s32 initial_count;
}; // sizeof = 0xAC

struct allocated_message_queue {
    /* 0x00 */ OSMessageQueue queue;
    /* 0x20 */ OSMessage *allocated_messages;
    /* 0x24 */ s32 allocated_capacity;
}; // sizeof = 0x28

struct unk_0229B0E0 {
    s32 field_0x0;
    s32 field_0x4;
};

void sub_020027E8(struct game_thread *p);
u32 sub_020027F8(struct game_thread *p, u32 prio);
u32 sub_02002824(u32 prio);
void sub_02002858(struct game_thread *p, s32 v);
s32 sub_02002860(struct game_thread *p);
bool8 sub_02002878(s32 v);
void sub_020028AC(void);
void sub_020028B0(OSMutex *mutex);
void sub_020028F8(OSMutex *mutex);
void sub_02002904(OSMutex *mutex);

#endif
