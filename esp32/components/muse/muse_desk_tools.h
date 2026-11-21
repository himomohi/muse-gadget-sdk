#pragma once

#include <stdbool.h>
#include <stdint.h>

/* 시계는 24시간제 HHMM과 현재 부팅의 단조 시각을 기준으로 한다. */
bool muse_desk_clock_set(const char *hhmm, int64_t now_us);
int muse_desk_clock_minutes(int64_t now_us);

void muse_desk_timer_start(uint32_t now_ms, unsigned seconds);
void muse_desk_timer_cancel(void);
/* 정지 상태는 -1, 종료 상태는 0을 반환한다. */
int muse_desk_timer_seconds(uint32_t now_ms);
bool muse_desk_timer_expire(uint32_t now_ms);
uint32_t muse_desk_timer_wait(uint32_t now_ms, uint32_t limit_ms);
