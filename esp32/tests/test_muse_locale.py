"""Exercise Korean format strings, English fallback, and UTF-8 truncation."""
import json
import gzip
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

class KoreanLocaleTest(unittest.TestCase):
    def test_catalog_formats_and_hangul_glyphs(self):
        catalog = json.loads((ROOT / 'components/muse/translations/ko.json').read_text())
        conversion = re.compile(r'%[-+#0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|j|z|t|L)?[diouxXcsfFeEgGaApn%]')
        for en, ko in catalog.items():
            self.assertEqual(conversion.findall(en), conversion.findall(ko), en)
        for name in ('muse_font_ko_24', 'muse_font_ko_ui_20'):
            font = gzip.decompress((ROOT / f'components/muse/fonts/{name}.c.gz').read_bytes()).decode()
            glyphs = {int(cp, 16) for cp in re.findall(r'/\* U\+([0-9A-F]+) ', font)}
            for ko in catalog.values():
                self.assertFalse({ord(c) for c in ko if '\uac00' <= c <= '\ud7a3'} - glyphs, (name, ko))

    def test_upstream_language_dispatch_uses_korean_catalog(self):
        code = r'''
#include <assert.h>
#include <string.h>
#include "muse_lang.h"
#include "muse_locale.h"
const lv_font_t *muse_locale_font(const lv_font_t *font) { return font; }
int main(void) {
    char text[100];
    assert(!strcmp(muse_lang_status("WORKING"), "작업 중"));
    assert(!strcmp(muse_lang_menu("Text size"), "글자 크기"));
    assert(!strcmp(muse_lang_message("PHONE SETUP OFF"), "휴대폰 연결 설정 꺼짐"));
    muse_locale_snprintf(text, sizeof(text), muse_lang_message("LISTENING %.1fs"), 1.5);
    assert(!strcmp(text, "듣는 중 1.5초"));
    assert(!strcmp(muse_lang_message("사용자 답변: 한글 100%"), "사용자 답변: 한글 100%"));
    assert(!strcmp(muse_lang_menu("나의 와이파이"), "나의 와이파이"));
    assert(!strcmp(muse_lang_message("wifi.connect"), "wifi.connect"));
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / 'sdkconfig.h').write_text('#define CONFIG_MUSE_LANGUAGE_KOREAN 1\n#define CONFIG_MUSE_UI_FREEINK 0\n')
            (folder / 'lvgl.h').write_text('#pragma once\ntypedef struct { int unused; } lv_font_t;\n')
            (folder / 'test.c').write_text(code)
            exe = folder / 'dispatch'
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-DESP_PLATFORM',
                            '-I', tmp, '-I', str(ROOT / 'components/muse'),
                            str(folder / 'test.c'), str(ROOT / 'components/muse/muse_lang.c'),
                            str(ROOT / 'components/muse/muse_locale.c'), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_catalog_matches_c_and_preserves_format_arguments(self):
        source = (ROOT / 'components/muse/muse_locale.c').read_text()
        catalog = json.loads((ROOT / 'components/muse/translations/ko.json').read_text())
        for en, ko in catalog.items():
            self.assertIn('{ ' + json.dumps(en, ensure_ascii=False) + ', ' +
                          json.dumps(ko, ensure_ascii=False) + ' },', source)

    def test_runtime_formats_and_fallback(self):
        code = r'''
#include <assert.h>
#include <string.h>
#include "muse_locale.h"
int main(void) {
    char buf[80];
#if CONFIG_MUSE_LANGUAGE_KOREAN
    assert(!strcmp(muse_tr("SETTINGS"), "설정"));
    assert(!strcmp(muse_tr("SLEEP"), "재우기"));
    assert(!strcmp(muse_tr("Pairing code"), "연결 코드"));
    assert(!strcmp(muse_tr("SDK token"), "SDK 토큰"));
    assert(!strcmp(muse_tr("Set here"), "직접 설정됨"));
    assert(!strcmp(muse_tr("Set"), "설정됨"));
    assert(!strcmp(muse_tr("Not a token"), "올바른 토큰이 아닙니다"));
    muse_locale_snprintf(buf, sizeof(buf), "CHARGING %d%%", 73);
    assert(!strcmp(buf, "충전 중 73%"));
    for (size_t n = 1; n < 10; ++n) {
        muse_locale_snprintf(buf, n, "SETTINGS");
        size_t size = strlen(buf);
        assert(size == 0 || size == 3 || size == 6);
    }
#else
    assert(!strcmp(muse_tr("SETTINGS"), "SETTINGS"));
    muse_locale_snprintf(buf, sizeof(buf), "CHARGING %d%%", 73);
    assert(!strcmp(buf, "CHARGING 73%"));
#endif
    assert(muse_tr(NULL) == NULL);
    assert(!strcmp(muse_tr("MuseGadget-ABC123"), "MuseGadget-ABC123"));
    assert(!strcmp(muse_tr("wifi.connect"), "wifi.connect"));
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'test.c'
            path.write_text(code)
            for korean in (0, 1):
                exe = Path(tmp) / f'locale-{korean}'
                subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                                f'-DCONFIG_MUSE_LANGUAGE_KOREAN={korean}',
                                '-I', str(ROOT / 'components/muse'), str(path),
                                str(ROOT / 'components/muse/muse_locale.c'), '-o', str(exe)],
                               check=True, capture_output=True, text=True)
                subprocess.run([str(exe)], check=True)

    def test_korean_voice_note_head_includes_korean_stt_hint(self):
        code = r'''
#include <stdio.h>
#include <assert.h>
#include "muse_chat_priv.h"
int main(void) {
    char head[MUSE_NOTE_HEAD_MAX];
    size_t n = muse_note_head(head, sizeof(head), "homelink-123456");
    assert(n > 0 && n < sizeof(head));
    printf("%s%s\n", head, MUSE_HATCH_NOTE_TAIL);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / 'muse_chat.h').write_text('#pragma once\ntypedef int muse_hatch_ev_t;\n')
            (folder / 'test.c').write_text(code)
            exe = folder / 'note_head'
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-DCONFIG_MUSE_LANGUAGE_KOREAN=1',
                            '-I', str(tmp), '-I', str(ROOT / 'components/muse'),
                            str(folder / 'test.c'), '-o', str(exe)],
                           check=True, capture_output=True, text=True)
            out = subprocess.check_output([str(exe)], text=True)
        payload = json.loads(out)
        self.assertEqual(payload['node_id'], 'homelink-123456')
        self.assertIn('한국어', payload['message'])
        self.assertEqual(len(payload['items']), 2)
        self.assertEqual(payload['items'][0]['type'], 'text')
        self.assertIn('한국어', payload['items'][0]['text'])
        self.assertEqual(payload['items'][1]['filename'], 'voice_note.wav')
