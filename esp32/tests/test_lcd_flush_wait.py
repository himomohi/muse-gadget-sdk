"""실제 LCD 전송 함수로 완료 신호의 경합과 오류 경로를 검사한다."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "components/muse/boards/muse_lcd_bands.c"


def function(source, name):
    match = re.search(r"^static [^\n]*\b" + name + r"\([^)]*\)\n\{", source, re.M)
    if not match:
        raise AssertionError(f"함수가 없습니다: {name}")
    brace = source.index("{", match.start())
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


HARNESS = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#define IRAM_ATTR
#define pdFALSE 0
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
#define portENTER_CRITICAL(p) ((void)(p))
#define portEXIT_CRITICAL(p) ((void)(p))
#define portMAX_DELAY 0xffffffffu
#define ESP_OK 0
#define ESP_FAIL -1
#define portENTER_CRITICAL_SAFE(p) ((void)(p))
#define portEXIT_CRITICAL_SAFE(p) ((void)(p))
#define portYIELD_FROM_ISR() (++yields)
#define PIECE_SETTLE_MS 2
#define PIECE_WAIT_MS 100
#define SEND_AT(what) ((void)(what))
static const char *TAG = "lcd";
static inline void fake_log(const char *tag, const char *fmt, ...) { (void)tag; (void)fmt; }
#define ESP_LOGE(...) fake_log(__VA_ARGS__)
#define ESP_LOGW(...) fake_log(__VA_ARGS__)
#define vTaskDelay(ticks) ((void)(ticks))
typedef unsigned UBaseType_t;
typedef int BaseType_t;
typedef int esp_err_t;
typedef int lv_display_t;
typedef void *esp_lcd_panel_handle_t;
typedef void *esp_lcd_panel_io_handle_t;
typedef void esp_lcd_panel_io_event_data_t;
typedef struct { int count, max; } sem_t;
typedef struct { const uint8_t *data; int x1,y1,x2,y2; uint32_t gen; } band_t;
static sem_t chunk_free = {2,2}, band_done = {0,1}, call_done = {0,1};
static sem_t *s_chunk_free=&chunk_free, *s_band_done=&band_done, *s_call_done=&call_done;
static lv_display_t display;
static lv_display_t *s_disp=&display;
static void *s_panel, *s_bands;
static void (*s_call)(void *);
static void *s_call_arg;
static bool s_band_busy, s_settling, s_band_out, s_redraw, s_band_copying;
static int s_chunks_out, s_owed, s_lock, yields, ready, pending, queued, reject, fail_at, draws, waits;
static uint32_t s_lost_pieces, s_writes, s_band_gen, s_band_sending;
static void muse_display_fault(void) {}
static int64_t s_band_end, s_piece_end;
static size_t s_chunk_bytes=16;
static uint8_t a[16],b[16],pixels[48];
static uint8_t *s_chunk[2]={a,b};
static band_t job;
static jmp_buf stopped;
static void run_sender(void);
static bool on_chunk_sent(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void*);
static void complete(void) { assert(pending); pending=0; on_chunk_sent(NULL,NULL,NULL); }
static UBaseType_t uxSemaphoreGetCount(sem_t *s) { return (UBaseType_t)s->count; }
static int xSemaphoreGive(sem_t *s) { assert(s->count<s->max); ++s->count; return pdTRUE; }
static int xSemaphoreGiveFromISR(sem_t *s,BaseType_t *w) {
    *w=pdTRUE; return xSemaphoreGive(s);
}
static int xSemaphoreTake(sem_t *s,unsigned timeout) {
    if (!s->count && !timeout) return pdFALSE;
    if (!s->count) {
        assert(timeout==portMAX_DELAY || timeout==100);
        ++waits;
        if (s==s_band_done) run_sender();
        else complete();
    }
    assert(s->count>0);
    --s->count; return pdTRUE;
}
static int xQueueSend(void *q,const band_t *j,unsigned timeout) {
    (void)q; (void)timeout;
    if (reject) return pdFALSE;
    assert(!queued); job=*j; queued=1; return pdTRUE;
}
static int xQueueReceive(void *q,band_t *j,unsigned timeout) {
    (void)q; (void)timeout;
    if (!queued) { if (pending) complete(); longjmp(stopped,1); }
    *j=job; queued=0; return pdTRUE;
}
static int64_t esp_timer_get_time(void) { return 123; }
static void lv_display_flush_ready(lv_display_t *d) { assert(d==s_disp); ++ready; }
static bool esp_lv_adapter_display_notify_color_trans_done_from_isr(lv_display_t *d) {
    lv_display_flush_ready(d); return false;
}
static void te_band(int y1,int y2,size_t bytes) { (void)y1;(void)y2;(void)bytes; }
static int esp_lcd_panel_draw_bitmap(void *p,int x1,int y1,int x2,int y2,const void *data) {
    (void)p;(void)x1;(void)x2;(void)y1;(void)y2;(void)data;
    assert(!pending);
    ++draws;
    if (fail_at==draws) return ESP_FAIL;
    pending=1; return ESP_OK;
}
__FUNCTIONS__
static void run_sender(void) { if (!setjmp(stopped)) send_bands(NULL); }
static void enqueue(void) {
    assert(queue_band(s_disp,NULL,0,0,4,6,pixels,NULL)==ESP_OK);
}
int main(int argc,char **argv) {
    assert(argc==2);
    int which=atoi(argv[1]);
    if (which==0) {
        /* 높은 우선순위의 UI가 기다려야 전송 태스크가 실행될 수 있다. */
        enqueue(); wait_band(s_disp);
        assert(ready==1 && waits>0 && draws==3 && !pending);
    } else if (which==1) {
        /* 완료가 먼저 도착해도 다음 화면이 이전 신호로 풀리면 안 된다. */
        enqueue(); run_sender(); assert(band_done.count==1);
        enqueue(); assert(band_done.count==0);
        wait_band(s_disp); assert(ready==2 && draws==6);
    } else if (which==2) {
        /* 대기 직전에 완료된 경우에는 유실 없이 즉시 끝난다. */
        enqueue(); run_sender(); int before=waits;
        wait_band(s_disp); assert(waits==before && ready==1);
    } else if (which==3 || which==4) {
        /* 마지막 조각 실패는 태스크에서, 중간 실패는 마지막 ISR에서 깨운다. */
        fail_at=which==3 ? 3 : 2;
        enqueue(); wait_band(s_disp); assert(ready==1 && draws==3);
    } else if (which==5) {
        reject=1;
        assert(queue_band(s_disp,NULL,0,0,4,6,pixels,NULL)==ESP_FAIL);
        assert(!queued && !ready);
    } else return 2;
    assert(chunk_free.count==2 && s_chunks_out==0 && !s_band_busy);
    puts("PASS");
}
'''


class LcdFlushWait(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        source = SOURCE.read_text()
        names = ("chunk_done", "on_chunk_sent", "band_failed", "piece_lost", "take_chunk",
                 "wire_idle", "queue_band", "wait_band", "send_band_pieces", "send_band", "send_bands")
        c = Path(cls.tmp.name) / "flush.c"
        proto = "static void send_band_pieces(const band_t *b, int *k);\n"
        c.write_text(HARNESS.replace("__FUNCTIONS__", proto + "\n".join(function(source, n) for n in names)))
        cls.exe = Path(cls.tmp.name) / "flush"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Werror",
                        "-Wno-unused-parameter", str(c), "-o", str(cls.exe)], check=True, capture_output=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_transfer_completion_interleavings(self):
        for scenario in range(6):
            with self.subTest(scenario=scenario):
                result = subprocess.run([str(self.exe), str(scenario)], capture_output=True, text=True, timeout=5)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("PASS", result.stdout)

    def test_wait_callback_is_installed(self):
        source = SOURCE.read_text()
        self.assertIn("lv_display_set_flush_wait_cb(s_disp, flush_wait)", source)
        self.assertIn("s_band_done = xSemaphoreCreateBinary()", source)
        self.assertIn("!s_band_done", source)
