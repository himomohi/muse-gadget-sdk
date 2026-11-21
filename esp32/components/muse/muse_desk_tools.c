#include "muse_desk_tools.h"

#include <stdatomic.h>
#include <string.h>

#define MINUTE_US 60000000LL
#define DAY_MINUTES 1440
enum { TIMER_IDLE, TIMER_DONE };

/* 시계는 화면 작업만 접근하고, 타이머는 입력 작업에서도 읽는다. */
static bool clock_set;
static int64_t clock_offset_us;
static _Atomic uint32_t timer_deadline;

bool muse_desk_clock_set(const char *hhmm, int64_t now_us)
{
    if (strlen(hhmm) != 4 || strspn(hhmm, "0123456789") != 4) return false;
    int hour = (hhmm[0] - '0') * 10 + hhmm[1] - '0';
    int minute = (hhmm[2] - '0') * 10 + hhmm[3] - '0';
    if (hour >= 24 || minute >= 60) return false;
    clock_offset_us = (hour * 60 + minute) * MINUTE_US - now_us;
    clock_set = true;
    return true;
}

int muse_desk_clock_minutes(int64_t now_us)
{
    return clock_set ? (int)((now_us + clock_offset_us) / MINUTE_US % DAY_MINUTES) : -1;
}

void muse_desk_timer_start(uint32_t now_ms, unsigned seconds)
{
    if (!seconds || seconds > 3600) return;
    uint32_t deadline = now_ms + seconds * 1000U;
    /* 최대 1시간이어서 32비트 카운터가 넘쳐도 차이의 부호가 유효하다. */
    atomic_store(&timer_deadline, deadline <= TIMER_DONE ? TIMER_DONE + 1 : deadline);
}

void muse_desk_timer_cancel(void)
{
    atomic_store(&timer_deadline, TIMER_IDLE);
}

int muse_desk_timer_seconds(uint32_t now_ms)
{
    uint32_t deadline = atomic_load(&timer_deadline);
    if (deadline == TIMER_IDLE) return -1;
    if (deadline == TIMER_DONE) return 0;
    int32_t left = (int32_t)(deadline - now_ms);
    return left > 0 ? (left + 999) / 1000 : 0;
}

bool muse_desk_timer_expire(uint32_t now_ms)
{
    uint32_t deadline = atomic_load(&timer_deadline);
    return deadline > TIMER_DONE && (int32_t)(deadline - now_ms) <= 0 &&
           atomic_compare_exchange_strong(&timer_deadline, &deadline, TIMER_DONE);
}

uint32_t muse_desk_timer_wait(uint32_t now_ms, uint32_t limit_ms)
{
    uint32_t deadline = atomic_load(&timer_deadline);
    if (deadline <= TIMER_DONE) return limit_ms;
    int32_t left = (int32_t)(deadline - now_ms);
    if (left <= 0) return 1;
    return (uint32_t)left < limit_ms ? (uint32_t)left : limit_ms;
}
