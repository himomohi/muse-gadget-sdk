"""1.75C 패널의 표시 명령과 절전 명령 순서를 검사한다."""

from pathlib import Path
import subprocess
import tempfile
import unittest

from test_muse_pmu import MUSE, cc, functions


class Waveshare175cPanelSleep(unittest.TestCase):
    def test_panel_commands_and_settling_delay(self):
        source = (MUSE / "boards" / "board_waveshare_s3_175c.c").read_text()
        command, = functions(source, "send_panel_command")
        sleep, = functions(source, "panel_sleep")
        harness = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define LCD_CMD_SLPIN 0x10
#define LCD_CMD_SLPOUT 0x11
#define LCD_CMD_DISPOFF 0x28
#define LCD_CMD_DISPON 0x29
#define ESP_OK 0
#define ESP_LOGW(tag, ...) ((void)(tag), (void)printf(__VA_ARGS__))
#define pdMS_TO_TICKS(ms) (ms)

typedef int esp_err_t;
static const char *TAG = "panel";
static int s_io, events[8], count;
static const char *esp_err_to_name(int code) { (void)code; return "error"; }

static int esp_lcd_panel_io_tx_param(int io, int command, const void *data, size_t size)
{
    assert(io == s_io && data == NULL && size == 0);
    assert((command & 0xff0000ff) == 0x02000000);
    events[count++] = (command >> 8) & 0xff;
    return ESP_OK;
}

static void muse_lcd_bands_run(void (*fn)(void *), void *arg) { fn(arg); }
static void vTaskDelay(int ms) { events[count++] = ms; }
""" + "\n" + command + "\n" + sleep + r"""
int main(void)
{
    panel_sleep(true);
    panel_sleep(false);
#if CONFIG_MUSE_BOARD_WAVESHARE_S3_175C
    assert(count == 6);
    assert(events[0] == LCD_CMD_DISPOFF && events[1] == LCD_CMD_SLPIN && events[2] == 120);
    assert(events[3] == LCD_CMD_SLPOUT && events[4] == 120 && events[5] == LCD_CMD_DISPON);
#else
    assert(count == 4);
    assert(events[0] == LCD_CMD_SLPIN && events[1] == 120 && events[2] == LCD_CMD_SLPOUT && events[3] == 120);
#endif
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "panel_sleep.c"
            binary = path.with_suffix("")
            path.write_text(harness)
            for enabled in (0, 1):
                flags = [f"-DCONFIG_MUSE_BOARD_WAVESHARE_S3_175C={enabled}"]
                subprocess.run([*cc(), "-std=c11", "-Wall", "-Wextra", "-Werror",
                                *flags, str(path), "-o", str(binary)], check=True)
                subprocess.run([binary], check=True)
